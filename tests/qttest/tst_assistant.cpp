/*
	Copyright 2026 The FaseCAD Team
	This file is part of FaseCAD.

	FaseCAD is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	FaseCAD is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with FaseCAD.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "qetapptest.h"
#include "qetproject.h"
#include "diagram.h"
#include "cabinet/cabinetitem.h"
#include "diagramview.h"
#include "partsdb/partsarchive.h"
#include "partsdb/partscatalogdialog.h"
#include "partsdb/partsdatabase.h"
#include "projectview.h"
#include "qetgraphicsitem/dimensionitem.h"
#include "qetdiagrameditor.h"
#include "qetgraphicsitem/independenttextitem.h"
#include "scripting/assistantpanel.h"
#include "scripting/assistantsession.h"
#include "utils/fasecadlicence.h"
#include "utils/fasecadaccount.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QMdiArea>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QToolButton>

/**
	The "IA" panel (Brandon, 2026-11-25): an instruction sent to the AI
	service, the script it answers with run on the open project as one
	undo step, the result sent back with the conversation as it came, its
	text shown. The service here answers as ia.php does, streaming the
	events of the Claude API.
*/
class tst_assistant : public QObject
{
	Q_OBJECT

	QTcpServer m_server;
	QList<QJsonObject> m_bodies;
	QList<QByteArray> m_headers;
	QList<QByteArray> m_answers;	///< one per request, as the service streams it
	int m_status = 200;
	QByteArray m_conversation;	///< the name the service gives, if any
	QByteArray m_error;	///< the refusal it answers, a plain one when empty
	QTemporaryDir m_dir;
	QByteArray m_faspart;	///< the article the catalog gives
	QList<QByteArray> m_catalog_asked;
	int m_catalog_status = 200;
	bool m_catalog_silent = false;

	static QJsonObject resultOf(const QJsonObject &body, int index = 0)
	{
		const QJsonObject result = body.value(QStringLiteral("messages")).toArray().last().toObject()
				.value(QStringLiteral("content")).toArray().at(index).toObject();
		QJsonObject answer = QJsonDocument::fromJson(result.value(QStringLiteral("content")).toString().toUtf8()).object();
		answer.insert(QStringLiteral("is_error"), result.value(QStringLiteral("is_error")).toBool());
		return answer;
	}

	static QByteArray event(const QString &name, const QJsonObject &data)
	{
		return "event: " + name.toUtf8() + "\ndata: "
				+ QJsonDocument(data).toJson(QJsonDocument::Compact) + "\n\n";
	}

	static QByteArray toolCall(const QString &id, const QString &title, const QString &code)
	{
		return toolCall(id, QStringLiteral("run_script"),
						QJsonObject{{QStringLiteral("title"), title}, {QStringLiteral("code"), code}});
	}

	static QByteArray toolCall(const QString &id, const QString &name, const QJsonObject &with)
	{
		const QByteArray input = QJsonDocument(with).toJson(QJsonDocument::Compact);
		QByteArray stream = event(QStringLiteral("message_start"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("message_start")},
			{QStringLiteral("message"), QJsonObject{{QStringLiteral("id"), QStringLiteral("msg_1")},
													{QStringLiteral("role"), QStringLiteral("assistant")},
													{QStringLiteral("content"), QJsonArray()}}}});
			//Its thinking, the text not shown, its signature
		stream += event(QStringLiteral("content_block_start"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_start")}, {QStringLiteral("index"), 0},
			{QStringLiteral("content_block"), QJsonObject{{QStringLiteral("type"), QStringLiteral("thinking")},
														  {QStringLiteral("thinking"), QString()},
														  {QStringLiteral("signature"), QString()}}}});
		stream += event(QStringLiteral("content_block_delta"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_delta")}, {QStringLiteral("index"), 0},
			{QStringLiteral("delta"), QJsonObject{{QStringLiteral("type"), QStringLiteral("signature_delta")},
												  {QStringLiteral("signature"), QStringLiteral("SIG")}}}});
		stream += event(QStringLiteral("content_block_stop"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_stop")}, {QStringLiteral("index"), 0}});
		stream += event(QStringLiteral("content_block_start"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_start")}, {QStringLiteral("index"), 1},
			{QStringLiteral("content_block"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tool_use")},
														  {QStringLiteral("id"), id},
														  {QStringLiteral("name"), name},
														  {QStringLiteral("input"), QJsonObject()}}}});
			//The input in two pieces, as it streams
		const int half = int(input.size() / 2);
		for (const QByteArray &piece : {input.left(half), input.mid(half)}) {
			stream += event(QStringLiteral("content_block_delta"), QJsonObject{
				{QStringLiteral("type"), QStringLiteral("content_block_delta")}, {QStringLiteral("index"), 1},
				{QStringLiteral("delta"), QJsonObject{{QStringLiteral("type"), QStringLiteral("input_json_delta")},
													  {QStringLiteral("partial_json"), QString::fromUtf8(piece)}}}});
		}
		stream += event(QStringLiteral("content_block_stop"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_stop")}, {QStringLiteral("index"), 1}});
		stream += event(QStringLiteral("message_delta"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("message_delta")},
			{QStringLiteral("delta"), QJsonObject{{QStringLiteral("stop_reason"), QStringLiteral("tool_use")}}}});
		stream += event(QStringLiteral("message_stop"), QJsonObject{{QStringLiteral("type"), QStringLiteral("message_stop")}});
		return stream;
	}

	static QByteArray text(const QString &said)
	{
		QByteArray stream = event(QStringLiteral("message_start"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("message_start")},
			{QStringLiteral("message"), QJsonObject{{QStringLiteral("id"), QStringLiteral("msg_2")},
													{QStringLiteral("content"), QJsonArray()}}}});
		stream += event(QStringLiteral("content_block_start"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_start")}, {QStringLiteral("index"), 0},
			{QStringLiteral("content_block"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
														  {QStringLiteral("text"), QString()}}}});
		stream += event(QStringLiteral("content_block_delta"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_delta")}, {QStringLiteral("index"), 0},
			{QStringLiteral("delta"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text_delta")},
												  {QStringLiteral("text"), said}}}});
		stream += event(QStringLiteral("content_block_stop"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("content_block_stop")}, {QStringLiteral("index"), 0}});
		stream += event(QStringLiteral("message_delta"), QJsonObject{
			{QStringLiteral("type"), QStringLiteral("message_delta")},
			{QStringLiteral("delta"), QJsonObject{{QStringLiteral("stop_reason"), QStringLiteral("end_turn")}}}});
		stream += event(QStringLiteral("message_stop"), QJsonObject{{QStringLiteral("type"), QStringLiteral("message_stop")}});
		return stream;
	}

	void answer(QTcpSocket *socket)
	{
		QByteArray &request = *static_cast<QByteArray *>(socket->property("buffer").value<void *>());
		request += socket->readAll();
		const int head_end = int(request.indexOf("\r\n\r\n"));
		if (head_end < 0) return;
		const QByteArray head = request.left(head_end);
		int length = 0;
		for (const QByteArray &line : head.split('\n'))
			if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toInt();
		if (request.size() < head_end + 4 + length) return;
		const QByteArray first_line = head.left(head.indexOf('\r'));
		if (first_line.contains("/catalogo.php")) {
			m_catalog_asked << first_line;
			if (m_catalog_silent) return;
			const QByteArray data = m_catalog_status != 200 ? QByteArray("{\"error\":\"no\"}")
					: first_line.contains("pieza=") ? m_faspart
					: first_line.contains("datos=")
						? QByteArray("{\"id\":\"acme-k9\",\"part\":{\"manufacturer\":\"Acme\",\"order_number\":\"K-9\",\"current\":\"9 A\",\"price\":12}}")
						: QByteArray("{\"total\":1,\"piezas\":[{\"id\":\"acme-k9\",\"manufacturer\":\"Acme\",\"order_number\":\"K-9\",\"description\":\"Contactor 9 A\"}],\"fabricantes\":[\"Acme\"],\"categorias\":[]}");
			socket->write("HTTP/1.1 " + QByteArray::number(m_catalog_status) + " X\r\nContent-Length: "
						  + QByteArray::number(data.size()) + "\r\nConnection: close\r\n\r\n" + data);
			socket->disconnectFromHost();
			return;
		}
		m_headers << head;
		m_bodies << QJsonDocument::fromJson(request.mid(head_end + 4, length)).object();
		const QByteArray body = m_status == 200
				? (m_answers.isEmpty() ? QByteArray() : m_answers.takeFirst())
				: !m_error.isEmpty() ? m_error
				: QByteArray("{\"type\":\"error\",\"error\":{\"type\":\"fasecad\",\"message\":\"licence\"}}");
		const QByteArray reply = "HTTP/1.1 " + QByteArray::number(m_status) + " X\r\nContent-Type: "
				+ (m_status == 200 ? "text/event-stream" : "application/json")
				+ (m_conversation.isEmpty() ? QByteArray() : "\r\nX-FaseCAD-Conversacion: " + m_conversation)
				+ "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
		socket->write(reply);
		socket->disconnectFromHost();
	}

private slots:
	void initTestCase()
	{
		QVERIFY(m_server.listen(QHostAddress::LocalHost));
		connect(&m_server, &QTcpServer::newConnection, this, [this]() {
			while (QTcpSocket *socket = m_server.nextPendingConnection()) {
				auto *buffer = new QByteArray;
				socket->setProperty("buffer", QVariant::fromValue(static_cast<void *>(buffer)));
				connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {answer(socket);});
				connect(socket, &QTcpSocket::disconnected, socket, [socket, buffer]() {
					delete buffer;
					socket->deleteLater();
				});
			}
		});
		AssistantSession::setServerUrl(QUrl(QStringLiteral("http://127.0.0.1:%1/ia.php").arg(m_server.serverPort())));
		QVERIFY(QetAppTest::diagram());
	}

		//Real articles (Brandon, 2026-12-29): found in the user's database
		//and in the official catalog, put into the database, given to a symbol
	void realArticlesAreFoundAndGiven()
	{
		QVERIFY(m_dir.isValid());
		const bool enabled = PartsDatabase::isEnabled();
		const QString configured = PartsDatabase::configuredPath();
		const QUrl catalog = PartsCatalogDialog::serverUrl();
		PartsDatabase::setEnabled(true);
		PartsDatabase::setConfiguredPath(m_dir.filePath(QStringLiteral("parts.sqlite")));
		PartsCatalogDialog::setServerUrl(QUrl(QStringLiteral("http://127.0.0.1:%1/catalogo.php").arg(m_server.serverPort())));
		const auto back = qScopeGuard([&]() {
			PartsDatabase::setEnabled(enabled);
			PartsDatabase::setConfiguredPath(configured);
			PartsCatalogDialog::setServerUrl(catalog);
		});
		{
			PartsDatabase database;
			QVERIFY(database.open(PartsDatabase::path()));
			Part part;
			part.manufacturer = QStringLiteral("Acme");
			part.order_number = QStringLiteral("Q-16");
			part.description = QStringLiteral("Circuit breaker 16 A");
			part.supplier = QStringLiteral("SECRET-SUPPLIER");
			part.price = 33.25;
			part.symbols = QStringList{QStringLiteral("common://10_electric/05_iec_60617_cuadros/02_bobinas/bobina.elmt")};
			QVERIFY(database.addPart(part) > 0);
		}
		PartsArchive::Content content;
		content.part.manufacturer = QStringLiteral("Acme");
		content.part.order_number = QStringLiteral("K-9");
		content.part.description = QStringLiteral("Contactor 9 A");
		const QString archive = m_dir.filePath(QStringLiteral("k9.faspart"));
		QVERIFY(PartsArchive::write(archive, content));
		QFile file(archive);
		QVERIFY(file.open(QIODevice::ReadOnly));
		m_faspart = file.readAll();

		const auto with = [](const QString &source, const QString &text) {
			return QJsonObject{{QStringLiteral("source"), source}, {QStringLiteral("text"), text},
							   {QStringLiteral("manufacturer"), QString()}, {QStringLiteral("category"), QString()}};
		};
		const QJsonObject of{{QStringLiteral("source"), QStringLiteral("mine")},
							 {QStringLiteral("manufacturer"), QStringLiteral("Acme")},
							 {QStringLiteral("order_number"), QStringLiteral("Q-16")}, {QStringLiteral("id"), QString()}};
		m_answers = {toolCall(QStringLiteral("t1"), QStringLiteral("search_parts"), with(QStringLiteral("mine"), QStringLiteral("breaker 16"))),
					 toolCall(QStringLiteral("t2"), QStringLiteral("part_details"), of),
					 toolCall(QStringLiteral("t3"), QStringLiteral("search_parts"), with(QStringLiteral("official"), QStringLiteral("contactor"))),
					 toolCall(QStringLiteral("t4"), QStringLiteral("add_official_part"), QJsonObject{{QStringLiteral("id"), QStringLiteral("acme-k9")}}),
					 toolCall(QStringLiteral("t5"), QStringLiteral("Bobina"), QStringLiteral(
						"var u = qet.addElement(qet.currentFolio(), 'common://10_electric/05_iec_60617_cuadros/02_bobinas/bobina.elmt', 200, 200);"
						"qet.log('dado ' + qet.setElementPart(qet.currentFolio(), u, 'Acme', 'K-9') + ' ' + qet.elementInfo(qet.currentFolio(), u, 'manufacturer_reference')"
						" + ' ' + qet.setElementPart(qet.currentFolio(), u, 'Acme', 'NONE'));")),
					 text(QStringLiteral("Hecho."))};
		m_bodies.clear();
		m_catalog_asked.clear();
		AssistantSession session(QetAppTest::editor());
		QSignalSpy added(&session, &AssistantSession::partAdded);
		QSignalSpy finished(&session, &AssistantSession::finished);
		session.ask(QStringLiteral("Pon un contactor"));
		QVERIFY(finished.wait(20000));
		QCOMPARE(finished.first().first().toString(), QStringLiteral("end_turn"));
		QCOMPARE(m_bodies.size(), 6);

		QCOMPARE(resultOf(m_bodies.at(1)).value(QStringLiteral("total")).toInt(), 1);
		const QJsonObject details = resultOf(m_bodies.at(2)).value(QStringLiteral("part")).toObject();
		QCOMPARE(details.value(QStringLiteral("symbols")).toArray().size(), 1);
			//What is only the user's own is not told
		const QByteArray all = QJsonDocument(m_bodies.last()).toJson();
		QVERIFY(!all.contains("SECRET-SUPPLIER"));
		QVERIFY(!all.contains("33.25"));
		QCOMPARE(resultOf(m_bodies.at(3)).value(QStringLiteral("parts")).toArray().first().toObject()
				 .value(QStringLiteral("id")).toString(), QStringLiteral("acme-k9"));
		QVERIFY(resultOf(m_bodies.at(4)).value(QStringLiteral("added")).toBool());
		QCOMPARE(added.size(), 1);
		QVERIFY(m_catalog_asked.first().contains("q=contactor"));
		{
			PartsDatabase database;
			QVERIFY(database.open(PartsDatabase::path()));
			QVERIFY(database.findPart(QStringLiteral("Acme"), QStringLiteral("K-9")) > 0);
		}
		const QString log = resultOf(m_bodies.at(5)).value(QStringLiteral("log")).toArray().last().toString();
		QCOMPARE(log, QStringLiteral("dado true K-9 false"));

			//The catalog refuses: the AI is told why
		m_catalog_status = 402;
		m_answers = {toolCall(QStringLiteral("t6"), QStringLiteral("search_parts"), with(QStringLiteral("official"), QString())),
					 text(QStringLiteral("No puedo."))};
		session.ask(QStringLiteral("Busca"));
		QVERIFY(finished.wait(15000));
		m_catalog_status = 200;
		QVERIFY(resultOf(m_bodies.last()).value(QStringLiteral("is_error")).toBool());
		QVERIFY(resultOf(m_bodies.last()).value(QStringLiteral("error")).toString().contains(QStringLiteral("Pro")));

			//Stopped while the catalog is asked: the call has its result
		m_catalog_silent = true;
		const qsizetype asked = m_catalog_asked.size();
		m_answers = {toolCall(QStringLiteral("t7"), QStringLiteral("search_parts"), with(QStringLiteral("official"), QString()))};
		session.ask(QStringLiteral("Busca otra vez"));
		QTRY_VERIFY_WITH_TIMEOUT(m_catalog_asked.size() > asked, 15000);
		session.stop();
		m_catalog_silent = false;
		QVERIFY(!session.isRunning());
		const QJsonObject last = session.messages().last().toObject();
		QCOMPARE(last.value(QStringLiteral("content")).toArray().first().toObject()
				 .value(QStringLiteral("tool_use_id")).toString(), QStringLiteral("t7"));
	}

	void anInstructionIsCarriedOut()
	{
		QETDiagramEditor *editor = QetAppTest::editor();
		QETProject *project = editor->currentProject();
		QVERIFY(project);
		Diagram *folio = QetAppTest::view()->diagram();
		auto texts = [folio]() {
			int count = 0;
			for (QGraphicsItem *item : folio->items())
				count += qgraphicsitem_cast<IndependentTextItem *>(item) != nullptr;
			return count;
		};
		const int before = texts();

		AssistantSession session(editor);
		m_answers = {toolCall(QStringLiteral("toolu_1"), QStringLiteral("Añadir un texto"),
							  QStringLiteral("var i = qet.addText(qet.currentFolio(), 'Hola IA', 100, 100); qet.log('hecho ' + i);")),
					 text(QStringLiteral("He añadido un texto."))};
		m_bodies.clear();
		m_headers.clear();
		QSignalSpy said(&session, &AssistantSession::said);
		QSignalSpy ran(&session, &AssistantSession::scriptRan);
		QSignalSpy finished(&session, &AssistantSession::finished);
		session.ask(QStringLiteral("Añade un texto"));
		QVERIFY(finished.wait(15000));
		QCOMPARE(finished.first().first().toString(), QStringLiteral("end_turn"));

			//The script ran on the project, one undo step
		QCOMPARE(texts(), before + 1);
		QCOMPARE(ran.size(), 1);
		QVERIFY(ran.first().at(1).toBool());
		QVERIFY(!ran.first().at(2).toString().isEmpty());
		QCOMPARE(said.size(), 1);
		QCOMPARE(said.first().first().toString(), QStringLiteral("He añadido un texto."));

			//What went: the model, thinking, the fallback, the tools
		QCOMPARE(m_bodies.size(), 2);
		const QJsonObject first = m_bodies.first();
		QCOMPARE(first.value(QStringLiteral("model")).toString(), QStringLiteral("claude-opus-5-5"));
		QVERIFY(first.value(QStringLiteral("stream")).toBool());
		QCOMPARE(first.value(QStringLiteral("thinking")).toObject().value(QStringLiteral("type")).toString(),
				 QStringLiteral("adaptive"));
		QCOMPARE(first.value(QStringLiteral("fallbacks")).toString(), QStringLiteral("default"));
		QCOMPARE(first.value(QStringLiteral("tools")).toArray().size(), 5);
		QVERIFY(first.value(QStringLiteral("system")).toArray().first().toObject()
				.value(QStringLiteral("text")).toString().contains(QStringLiteral("addElement")));
		QVERIFY(m_headers.first().toLower().contains("anthropic-beta: server-side-fallback-2026-07-01"));

			//The second: the answer as it came, thinking signature and
			//all, then the result of the script, in one message
		const QJsonArray messages = m_bodies.at(1).value(QStringLiteral("messages")).toArray();
		QCOMPARE(messages.size(), 3);
		const QJsonArray assistant = messages.at(1).toObject().value(QStringLiteral("content")).toArray();
		QCOMPARE(assistant.at(0).toObject().value(QStringLiteral("signature")).toString(), QStringLiteral("SIG"));
		QCOMPARE(assistant.at(1).toObject().value(QStringLiteral("input")).toObject()
				 .value(QStringLiteral("title")).toString(), QStringLiteral("Añadir un texto"));
		const QJsonObject result = messages.at(2).toObject().value(QStringLiteral("content")).toArray()
				.first().toObject();
		QCOMPARE(result.value(QStringLiteral("type")).toString(), QStringLiteral("tool_result"));
		QCOMPARE(result.value(QStringLiteral("tool_use_id")).toString(), QStringLiteral("toolu_1"));
		QVERIFY(result.value(QStringLiteral("content")).toString().contains(QStringLiteral("hecho")));
		QVERIFY(!result.value(QStringLiteral("is_error")).toBool());
		QCOMPARE(session.messages().size(), 4);

			//One undo takes the script back
		project->undoStack()->undo();
		QCOMPARE(texts(), before);
	}

		//With no project window active -- another program in front, the focus
		//in the panel -- the script still runs on the project the
		//instruction was given on (Brandon, 2026-12-29)
	void theProjectIsKeptWithoutActiveWindow()
	{
		QETDiagramEditor *editor = QetAppTest::editor();
		auto *workspace = editor->findChild<QMdiArea *>();
		QVERIFY(workspace);
		QMdiSubWindow *window = workspace->activeSubWindow();
		QVERIFY(window);
		AssistantSession session(editor);
		m_answers = {toolCall(QStringLiteral("toolu_3"), QStringLiteral("Leer"),
							  QStringLiteral("qet.log('folios ' + qet.folioCount() + ' actual ' + qet.currentFolio());")),
					 text(QStringLiteral("Leído."))};
		m_bodies.clear();
		QSignalSpy ran(&session, &AssistantSession::scriptRan);
		QSignalSpy finished(&session, &AssistantSession::finished);
		session.ask(QStringLiteral("Lee"));
		workspace->setActiveSubWindow(nullptr);
		QVERIFY(!editor->currentProject());
		const bool done = finished.wait(15000);
		workspace->setActiveSubWindow(window);
		QVERIFY(done);
		QCOMPARE(ran.size(), 1);
		QVERIFY2(ran.first().at(1).toBool(), qPrintable(ran.first().at(3).toString()));
		QVERIFY(!ran.first().at(3).toString().contains(QStringLiteral("actual -1")));
	}

		//The parts of a cabinet and the dimensions are told, not left out
		//as if the folio were empty
	void theOtherItemsAreListed()
	{
		Diagram *folio = QetAppTest::view()->diagram();
		CabinetItem::Properties rail;
		rail.kind = CabinetItem::Kind::DinRail;
		rail.length = 200;
		auto *item = new CabinetItem(rail);
		folio->addItem(item);
		auto *dimension = new DimensionItem(QPointF(0, 0), QPointF(100, 0));
		folio->addItem(dimension);
		AssistantSession session(QetAppTest::editor());
		m_answers = {toolCall(QStringLiteral("toolu_4"), QStringLiteral("Leer"),
							  QStringLiteral("qet.log(qet.otherItems(qet.currentFolio()).join('|'));")),
					 text(QStringLiteral("Leído."))};
		m_bodies.clear();
		QSignalSpy ran(&session, &AssistantSession::scriptRan);
		QSignalSpy finished(&session, &AssistantSession::finished);
		session.ask(QStringLiteral("Lee"));
		const bool done = finished.wait(15000);
		folio->removeItem(item);
		folio->removeItem(dimension);
		delete item;
		delete dimension;
		QVERIFY(done);
		QCOMPARE(ran.size(), 1);
		const QString log = ran.first().at(3).toString();
		QVERIFY2(log.contains(QStringLiteral("cabinet_")) && log.contains(QStringLiteral("200.0 x")), qPrintable(log));
		QVERIFY2(log.contains(QStringLiteral("dimension:")), qPrintable(log));
		QVERIFY(m_bodies.first().value(QStringLiteral("system")).toArray().first().toObject()
				.value(QStringLiteral("text")).toString().contains(QStringLiteral("otherItems(int folioIndex)")));
	}

	void noFileIsWritten()
	{
		QETDiagramEditor *editor = QetAppTest::editor();
		AssistantSession session(editor);
		m_answers = {toolCall(QStringLiteral("toolu_2"), QStringLiteral("Guardar"),
							  QStringLiteral("qet.log(qet.save('C:/fasecad-test.qet') ? 'saved' : 'refused');")),
					 text(QStringLiteral("No puedo guardar."))};
		m_bodies.clear();
		QSignalSpy finished(&session, &AssistantSession::finished);
		session.ask(QStringLiteral("Guarda el proyecto"));
		QVERIFY(finished.wait(15000));
		const QJsonArray messages = m_bodies.at(1).value(QStringLiteral("messages")).toArray();
		const QString result = messages.at(2).toObject().value(QStringLiteral("content")).toArray()
				.first().toObject().value(QStringLiteral("content")).toString();
		QVERIFY2(result.contains(QStringLiteral("refused")), qPrintable(result));
		QVERIFY(!QFile::exists(QStringLiteral("C:/fasecad-test.qet")));
	}

	void theServiceSaysWhyItRefuses()
	{
		AssistantSession session(QetAppTest::editor());
		m_status = 403;
		QSignalSpy finished(&session, &AssistantSession::finished);
		session.ask(QStringLiteral("Hola"));
		QVERIFY(finished.wait(15000));
		QCOMPARE(finished.first().first().toString(), QStringLiteral("error"));
		QVERIFY2(finished.first().at(1).toString().contains(QStringLiteral("user and password")),
				 qPrintable(finished.first().at(1).toString()));
		m_status = 200;
	}

		//The name the service gives a conversation goes back with it, not one
		//of a refusal, and a new conversation starts without
	void theConversationKeepsItsName()
	{
		const auto sent = [this]() {return m_headers.last().toLower().contains("x-fasecad-conversacion: a-1");};
		const auto back = qScopeGuard([this]() {m_conversation.clear(); m_error.clear(); m_status = 200;});
		AssistantSession session(QetAppTest::editor());
		QSignalSpy finished(&session, &AssistantSession::finished);
		const auto ask = [&]() {
			m_answers = {text(QStringLiteral("Hola."))};
			finished.clear();
			session.ask(QStringLiteral("Hola"));
			return finished.wait(15000);
		};
		m_conversation = "a-1";
		QVERIFY(ask());
		QVERIFY(!m_headers.last().toLower().contains("x-fasecad-conversacion"));
		m_conversation = "b-2";
		m_status = 503;
		m_error = "{\"error\":{\"code\":\"ia_ocupada\",\"message\":\"ocupada\",\"api_status\":529,"
				  "\"api_type\":\"overloaded_error\",\"request_id\":\"req_1\"}}";
		QVERIFY(ask());
		QVERIFY(sent());
		QCOMPARE(finished.first().at(1).toString(),
				 QStringLiteral("The AI is busy right now: try again in a while. (529, overloaded_error, req_1)"));
		m_status = 429;
		m_error = "{\"error\":{\"code\":\"limite_mes\",\"message\":\"mes\"}}";
		QVERIFY(ask());
		QCOMPARE(finished.first().at(1).toString(), QStringLiteral("The AI included this month is used up."));
		m_status = 200;
		m_conversation.clear();
		QVERIFY(ask());
		QVERIFY(sent());
		session.clear();
		QVERIFY(ask());
		QVERIFY(!m_headers.last().toLower().contains("x-fasecad-conversacion"));
	}

	void theAccountGoesWithEachRequest()
	{
		FaseCadAccount::set(QStringLiteral("ingeniería"), QStringLiteral("s3cr3t:ñ"));
		QCOMPARE(FaseCadAccount::password(), QStringLiteral("s3cr3t:ñ"));
		{
			QSettings settings;
			const QByteArray stored = settings.value(QStringLiteral("fasecad/account-password")).toByteArray();
			QVERIFY2(stored.startsWith("dpapi:"), stored.constData());
			QVERIFY(!QByteArray::fromBase64(stored.mid(6)).contains("s3cr3t"));
		}
		AssistantSession session(QetAppTest::editor());
		m_answers = {text(QStringLiteral("Hola."))};
		m_headers.clear();
		QSignalSpy finished(&session, &AssistantSession::finished);
		session.ask(QStringLiteral("Hola"));
		QVERIFY(finished.wait(15000));
		const QByteArray expected = "x-fasecad-acceso: "
				+ QStringLiteral("ingeniería:s3cr3t:ñ").toUtf8().toBase64().toLower();
		QVERIFY2(m_headers.first().toLower().contains(expected), m_headers.first().constData());

		m_status = 401;
		AssistantSession refused(QetAppTest::editor());
		QSignalSpy refusal(&refused, &AssistantSession::finished);
		refused.ask(QStringLiteral("Hola"));
		QVERIFY(refusal.wait(15000));
		QVERIFY2(refusal.first().at(1).toString().contains(QStringLiteral("does not accept")),
				 qPrintable(refusal.first().at(1).toString()));
		m_status = 200;
		FaseCadAccount::set(QString(), QString());
		QVERIFY(!FaseCadAccount::isSet());
		QVERIFY(FaseCadAccount::header().isEmpty());
	}

	void theButtonShowsThePanel()
	{
		QETDiagramEditor *editor = QetAppTest::editor();
		auto *button = editor->findChild<QToolButton *>(QStringLiteral("assistant_button"));
		QVERIFY(button);
		auto *panel = editor->findChild<AssistantPanel *>();
		QVERIFY(panel);
		editor->show();
			//The rings go round the button, under it, letting the mouse
			//through, and rest while the panel is open
		AssistantRipple *ripple = panel->ripple();
		QVERIFY(ripple->isRunning());
		QVERIFY(ripple->testAttribute(Qt::WA_TransparentForMouseEvents));
		QCOMPARE(ripple->geometry().center(), button->geometry().center());
		QVERIFY(ripple->parentWidget()->rect().contains(ripple->geometry()));
		const QWidgetList siblings = [&]() {
			QWidgetList list;
			for (QObject *child : button->parentWidget()->children())
				if (auto *w = qobject_cast<QWidget *>(child)) list << w;
			return list;
		}();
		QVERIFY(siblings.indexOf(ripple) < siblings.indexOf(button));
		button->click();
		QTRY_VERIFY(panel->isVisible());
		QVERIFY(!ripple->isRunning());
		button->click();
		QTRY_VERIFY(!panel->isVisible());
		QVERIFY(ripple->isRunning());
	}
};

	/// The symbols of the repository's collection, set before the
	/// application starts: it reads the folder once
static void useTheCollection()
{
	QETApp::overrideCommonElementsDir(QStringLiteral(QET_ELEMENTS_DIR));
}

QET_APP_TEST_MAIN_PREPARED(tst_assistant, useTheCollection)
#include "tst_assistant.moc"
