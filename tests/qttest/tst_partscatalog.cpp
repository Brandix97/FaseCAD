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
#include "partsdb/partsarchive.h"
#include "partsdb/partpickerdialog.h"
#include "partsdb/partscatalogdialog.h"
#include "utils/fasecadaccount.h"
#include "utils/fasecadservices.h"
#include "partsdb/partsdatabase.h"
#include "partsdb/partsdefaults.h"
#include "partsdb/partsmanagerdialog.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFrame>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QUrlQuery>

/**
	The official parts catalog (Brandon, 2026-11-25): the list the server
	gives, the photo of a part, the part put into the parts database, and
	the fasecad.com account once the server asks for it. The server here answers
	as catalogo.php of the site does.

	Since 2026-12-24 the catalog is part of FaseCAD Pro: a search without it
	says why. An administrator uploads parts, changes their data and removes
	them.
*/
class tst_partscatalog : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	QTcpServer m_server;
	QByteArray m_faspart;
	QString m_faspart_path;
	QByteArray m_photo;
	bool m_wants_key = false;
	bool m_pro = true;
	bool m_admin = false;
	QList<QJsonObject> m_requests;	///< what cuenta.php?soporte was sent
	int m_request_code = 200;
	QStringList m_asked;
	bool m_gate = false;
	QJsonArray m_makers{QStringLiteral("Acme"), QStringLiteral("R&D + Co")};
	QJsonArray m_categories{QStringLiteral("Power supplies")};
		/// The categories of each manufacturer, told when it is asked for
	QJsonObject m_maker_categories;
	QHash<QTcpSocket *, QByteArray> m_pending;
	QList<QByteArray> m_uploads;
	QStringList m_removed;

		/// The request of @p socket once it is whole: its headers and as
		/// many bytes of body as Content-Length says
	void read(QTcpSocket *socket)
	{
		QByteArray &request = m_pending[socket];
		request += socket->readAll();
		const qsizetype end = request.indexOf("\r\n\r\n");
		if (end < 0) return;
		qsizetype length = 0;
		for (const QByteArray &line : request.left(end).split('\n')) {
			if (line.toLower().startsWith("content-length:"))
				length = line.mid(15).trimmed().toLongLong();
		}
		if (request.size() < end + 4 + length) return;
		const QByteArray whole = request;
		m_pending.remove(socket);
		answer(socket, whole.left(end), whole.mid(end + 4, length));
	}

	void answer(QTcpSocket *socket, const QByteArray &request, const QByteArray &sent)
	{
		const QList<QByteArray> lines = request.split('\n');
		if (lines.isEmpty()) return;
		const QList<QByteArray> first = lines.first().split(' ');
		if (first.size() < 2) return;
		const bool posted = first.first() == "POST";
		const QUrl url(QString::fromLatin1(first.at(1)));
		const QUrlQuery query(url);
		m_asked << url.query();
		const bool keyed = request.toLower().contains("x-fasecad-acceso: "
				+ QByteArray("taller:clave-del-taller").toBase64().toLower());
		const QJsonObject part_data{{QStringLiteral("manufacturer"), QStringLiteral("Acme")},
									{QStringLiteral("order_number"), QStringLiteral("PS-30")},
									{QStringLiteral("description"), QStringLiteral("Power supply 24 V")},
									{QStringLiteral("width"), 45.5}};
		QByteArray body;
		QByteArray type = "application/json";
		int code = 200;
		const bool changing = query.hasQueryItem(QStringLiteral("subir"))
				|| query.hasQueryItem(QStringLiteral("borrar"))
				|| (posted && query.hasQueryItem(QStringLiteral("datos")));
		if (query.hasQueryItem(QStringLiteral("entrar"))) {
			code = keyed ? 200 : 401;
			body = keyed ? "{\"sesion\":\"0123456789abcdef0123456789abcdef\",\"suscripcion\":true}"
						 : "{\"error\":\"No.\"}";
		} else if (m_gate && !(keyed && request.toLower().contains("x-fasecad-sesion: "))) {
			code = 401;
			body = "{\"error\":\"Hace falta una cuenta.\"}";
		} else if (query.hasQueryItem(QStringLiteral("soporte"))) {
			m_requests << QJsonDocument::fromJson(sent).object();
			code = m_request_code;
			body = code == 200 ? "{\"ok\":true}" : "{\"error\":\"No.\"}";
		} else if (changing && !m_admin) {
			code = 403;
			body = "{\"error\":\"Solo los administradores pueden cambiar el catálogo.\"}";
		} else if (query.hasQueryItem(QStringLiteral("subir"))) {
			m_uploads << sent;
			body = "{\"ok\":true,\"id\":\"acme-ps-30\",\"nueva\":false}";
		} else if (query.hasQueryItem(QStringLiteral("borrar"))) {
			m_removed << query.queryItemValue(QStringLiteral("borrar"));
			body = "{\"ok\":true}";
		} else if (query.hasQueryItem(QStringLiteral("datos"))) {
			QJsonObject part = part_data;
			body = QJsonDocument(QJsonObject{{QStringLiteral("ok"), true},
											 {QStringLiteral("id"), QStringLiteral("acme-ps-30")},
											 {QStringLiteral("part"), part}}).toJson();
		} else if (query.hasQueryItem(QStringLiteral("lista")) && !m_pro) {
			code = 402;
			body = "{\"error\":\"El catálogo oficial de piezas es parte de FaseCAD Pro.\"}";
		} else if (query.hasQueryItem(QStringLiteral("lista"))) {
			QJsonObject part{{QStringLiteral("id"), QStringLiteral("acme-ps-30")},
							 {QStringLiteral("manufacturer"), QStringLiteral("Acme")},
							 {QStringLiteral("order_number"), QStringLiteral("PS-30")},
							 {QStringLiteral("description"), QStringLiteral("Power supply 24 V")},
							 {QStringLiteral("category"), QStringLiteral("Power supplies")},
							 {QStringLiteral("photo"), true}};
			const bool found = !query.hasQueryItem(QStringLiteral("articulo"))
					|| QStringLiteral("acme ps-30 power supply").contains(query.queryItemValue(QStringLiteral("articulo")).toLower());
			QJsonObject list{
				{QStringLiteral("total"), found ? 1 : 0},
				{QStringLiteral("pagina"), 1},
				{QStringLiteral("por_pagina"), 60},
				{QStringLiteral("admin"), m_admin},
				{QStringLiteral("fabricantes"), m_makers},
				{QStringLiteral("categorias"), m_categories},
				{QStringLiteral("piezas"), found ? QJsonArray{part} : QJsonArray{}}};
			const QString maker = query.queryItemValue(QStringLiteral("fabricante"), QUrl::FullyDecoded);
			if (m_maker_categories.contains(maker))
				list.insert(QStringLiteral("categorias_fabricante"), m_maker_categories.value(maker));
			body = QJsonDocument(list).toJson();
		} else if (query.queryItemValue(QStringLiteral("foto")) == QLatin1String("acme-ps-30")) {
			body = m_photo;
			type = "image/png";
		} else if (query.queryItemValue(QStringLiteral("pieza")) == QLatin1String("acme-ps-30")) {
			if (m_wants_key && !keyed) {
				code = 401;
				body = "{\"error\":\"licencia\"}";
			} else {
				body = m_faspart;
				type = "application/octet-stream";
			}
		} else {
			code = 404;
			body = "{}";
		}
		QByteArray reply = "HTTP/1.1 " + QByteArray::number(code) + (code == 200 ? " OK" : " Error")
				+ "\r\nContent-Type: " + type + "\r\nContent-Length: " + QByteArray::number(body.size())
				+ "\r\nConnection: close\r\n\r\n" + body;
		socket->write(reply);
		socket->disconnectFromHost();
	}

private slots:
	void initTestCase()
	{
		QVERIFY(m_dir.isValid());
		QVERIFY(m_server.listen(QHostAddress::LocalHost));
		connect(&m_server, &QTcpServer::newConnection, this, [this]() {
			while (QTcpSocket *socket = m_server.nextPendingConnection()) {
				connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {read(socket);});
				connect(socket, &QTcpSocket::disconnected, this, [this, socket]() {
					m_pending.remove(socket);
					socket->deleteLater();
				});
			}
		});
		PartsCatalogDialog::setServerUrl(QUrl(QStringLiteral("http://127.0.0.1:%1/catalogo.php")
											  .arg(m_server.serverPort())));

		FaseCadServices::setServerUrl(QUrl(QStringLiteral("http://127.0.0.1:%1/cuenta.php")
										   .arg(m_server.serverPort())));

			//The part the catalog offers, as a .faspart with its photo
		QImage image(16, 16, QImage::Format_ARGB32);
		image.fill(Qt::red);
		QBuffer buffer(&m_photo);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
		PartsArchive::Content content;
		content.part.manufacturer = QStringLiteral("Acme");
		content.part.order_number = QStringLiteral("PS-30");
		content.part.description = QStringLiteral("Power supply 24 V");
		content.part.power_loss = 7.5;
		content.part.category = QStringLiteral("Power supplies");
		content.files.append({PartFileKind::Image, QStringLiteral("ps-30.png"), m_photo});
		const QString path = m_dir.filePath(QStringLiteral("acme-ps-30.faspart"));
		m_faspart_path = path;
		QString error;
		QVERIFY2(PartsArchive::write(path, content, &error), qPrintable(error));
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		m_faspart = file.readAll();

		PartsDatabase::setConfiguredPath(m_dir.filePath(QStringLiteral("parts.sqlite")));
		PartsDatabase::setEnabled(true);
	}

	void aPartOfTheCatalogGoesIntoTheDatabase()
	{
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QCOMPARE(dialog.listed().size(), 1);
		auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("catalog_table"));
		QVERIFY(table);
		QCOMPARE(table->item(0, 2)->text(), QStringLiteral("PS-30"));
			//Its photo comes after the list
		QTRY_VERIFY_WITH_TIMEOUT(!table->item(0, 0)->icon().isNull(), 10000);

		table->selectRow(0);
		QSignalSpy added(&dialog, &PartsCatalogDialog::partsAdded);
		dialog.addSelected();
		QVERIFY(added.wait(10000));
		QCOMPARE(added.first().first().toInt(), 1);
		PartsDatabase database;
		QVERIFY(database.open(PartsDatabase::path()));
		const qint64 id = database.findPart(QStringLiteral("Acme"), QStringLiteral("PS-30"));
		QVERIFY(id > 0);
		QCOMPARE(database.part(id)->power_loss, std::optional<double>(7.5));
		QCOMPARE(database.files(id).size(), 1);

			//Already there: left as it is
		dialog.addSelected();
		QVERIFY(added.wait(10000));
		QCOMPARE(added.last().first().toInt(), 0);
		QVERIFY(dialog.status().contains(QStringLiteral("already")));
	}

		/// The category of the catalog is shown, and kept, as the parts
		/// database of the user calls it (2026-12-24)
	void aCategoryIsShownInTheLanguageOfTheUser()
	{
		PartsDatabase database;
		QVERIFY(database.open(PartsDatabase::path()));
		QVERIFY(database.removePart(database.findPart(QStringLiteral("Acme"), QStringLiteral("PS-30"))));
		const QString mine = QStringLiteral("Alimentación");
		QVERIFY(database.addCategory(mine));
		QVERIFY(database.setCategoryTexts(mine, {{QStringLiteral("en"), QStringLiteral("Power supplies")},
												 {QStringLiteral("de"), QStringLiteral("Netzteile")}}));
		PartsDatabase::setDisplayLanguage(QStringLiteral("de"));

		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		PartsDatabase::setDisplayLanguage(QString());
		auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("catalog_table"));
		QVERIFY(table);
		QCOMPARE(table->item(0, 4)->text(), QStringLiteral("Netzteile"));
		auto *tree = dialog.findChild<QTreeWidget *>(QStringLiteral("catalog_category"));
		QVERIFY(tree);
		const auto found = tree->findItems(QStringLiteral("Netzteile"), Qt::MatchExactly | Qt::MatchRecursive);
		QCOMPARE(found.size(), 1);
			//The server is asked for it as it calls it
		const qsizetype before = m_asked.size();
		tree->setCurrentItem(found.first());
		QVERIFY(listed.wait(10000));
		const QStringList lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 1);
		QCOMPARE(QUrlQuery(lists.first()).queryItemValue(QStringLiteral("categoria[]"), QUrl::FullyDecoded),
				 QStringLiteral("Power supplies"));

		table->selectRow(0);
		QSignalSpy added(&dialog, &PartsCatalogDialog::partsAdded);
		dialog.addSelected();
		QVERIFY(added.wait(10000));
		const qint64 id = database.findPart(QStringLiteral("Acme"), QStringLiteral("PS-30"));
		QVERIFY(id > 0);
		QCOMPARE(database.part(id)->category, mine);
	}

	void theAccountIsSentOnceAsked()
	{
		PartsDatabase database;
		QVERIFY(database.open(PartsDatabase::path()));
		QVERIFY(database.removePart(database.findPart(QStringLiteral("Acme"), QStringLiteral("PS-30"))));

		m_wants_key = true;
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("catalog_table"));
		table->selectRow(0);
		QSignalSpy added(&dialog, &PartsCatalogDialog::partsAdded);
		dialog.addSelected();
		QVERIFY(added.wait(10000));
		QCOMPARE(added.last().first().toInt(), 0);
		QVERIFY2(dialog.status().contains(QStringLiteral("sign in")), qPrintable(dialog.status()));

		FaseCadAccount::set(QStringLiteral("taller"), QStringLiteral("clave-del-taller"));
		dialog.addSelected();
		QVERIFY(added.wait(10000));
		QCOMPARE(added.last().first().toInt(), 1);
		FaseCadAccount::set(QString(), QString());
		m_wants_key = false;
	}

	void aSearchAsksTheServer()
	{
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		auto *search = dialog.findChild<QLineEdit *>(QStringLiteral("catalog_search"));
		QVERIFY(search);
		search->setText(QStringLiteral("nothing like it"));
		const qsizetype before = m_asked.size();
		dialog.search();
		QVERIFY(listed.wait(10000));
		QCOMPARE(dialog.listed().size(), 0);
			//The photos of the first list may still be asked after it
		const QStringList after = m_asked.mid(before);
		QVERIFY2(!after.filter(QStringLiteral("articulo=nothing")).isEmpty(),
			qPrintable(after.join(QLatin1Char('|'))));
	}

		/// The categories which come with FaseCAD are on the left, in a tree;
		/// one asks for its subcategories too, one without parts is grey
	void theCategoriesAreATree()
	{
		{
			PartsDatabase database;
			QVERIFY(database.open(PartsDatabase::path()));
			PartsDefaults::addCategories(database);
			PartsDefaults::addSubcategories(database);
			QVERIFY(database.addCategory(QStringLiteral("Only mine")));
		}
		m_categories = QJsonArray{QStringLiteral("Circuit breakers › 1 Pole"),
								  QStringLiteral("Circuit breakers"), QStringLiteral("Unknown › Kind")};
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		m_categories = QJsonArray{QStringLiteral("Power supplies")};
		auto *tree = dialog.findChild<QTreeWidget *>(QStringLiteral("catalog_category"));
		QVERIFY(tree);
		const auto item = [tree](const char *name) {
			return tree->findItems(QLatin1String(name), Qt::MatchExactly | Qt::MatchRecursive).value(0);
		};
		QTreeWidgetItem *breakers = item("Circuit breakers");
		QTreeWidgetItem *relays = item("Relays");
		QVERIFY(breakers && relays && item("Kind"));
		QCOMPARE(item("1 Pole")->parent(), breakers);
		QCOMPARE(item("Kind")->parent(), item("Unknown"));
		QVERIFY(!breakers->icon(0).isNull());
		QVERIFY(!item("Only mine"));
		QVERIFY(relays->foreground(0) != breakers->foreground(0));

		qsizetype before = m_asked.size();
		tree->setCurrentItem(breakers);
		QVERIFY(listed.wait(10000));
		QStringList lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 1);
		QCOMPARE(QUrlQuery(lists.first()).allQueryItemValues(QStringLiteral("categoria[]"), QUrl::FullyDecoded),
				 QStringList({QStringLiteral("Circuit breakers"), QStringLiteral("Circuit breakers › 1 Pole")}));
			//Still the chosen one, and "Clear filters" leaves it
		QCOMPARE(tree->currentItem()->text(0), QStringLiteral("Circuit breakers"));
		before = m_asked.size();
		dialog.findChild<QPushButton *>(QStringLiteral("catalog_clear_pb"))->click();
		QVERIFY(listed.wait(10000));
		lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 1);
		QVERIFY(!lists.first().contains(QStringLiteral("categoria")));
	}

		/// With a manufacturer chosen, only the categories it has parts in
		/// are left in the tree
	void theCategoriesAreThoseOfTheManufacturer()
	{
		m_categories = QJsonArray{QStringLiteral("Breakers › 1 Pole"), QStringLiteral("Breakers › 2 Poles"),
								  QStringLiteral("Relays")};
		m_maker_categories = QJsonObject{
			{QStringLiteral("Acme"), QJsonArray{QStringLiteral("Breakers › 1 Pole")}},
			{QStringLiteral("R&D + Co"), QJsonArray{QStringLiteral("Relays")}}};
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		auto *maker = dialog.findChild<QComboBox *>(QStringLiteral("catalog_manufacturer"));
		auto *tree = dialog.findChild<QTreeWidget *>(QStringLiteral("catalog_category"));
		QVERIFY(maker && tree);
		const auto shown = [tree]() {
			QStringList names;
			for (QTreeWidgetItemIterator it(tree) ; *it ; ++it) names << (*it)->text(0);
			return names;
		};
		const auto item = [tree](const QString &name) {
			return tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).value(0);
		};
		const QStringList every = shown();
		QVERIFY(every.contains(QStringLiteral("2 Poles")) && every.contains(QStringLiteral("Relays")));
		item(QStringLiteral("Breakers"))->setExpanded(false);

			//The category it is in is kept with it
		maker->setCurrentIndex(maker->findText(QStringLiteral("Acme")));
		dialog.search();
		QVERIFY(listed.wait(10000));
		QCOMPARE(shown(), QStringList({QStringLiteral("Every category"), QStringLiteral("Breakers"),
									   QStringLiteral("1 Pole")}));

			//The chosen one is still there: it stays chosen
		tree->setCurrentItem(item(QStringLiteral("Breakers")));
		QVERIFY(listed.wait(10000));
		QCOMPARE(tree->currentItem()->text(0), QStringLiteral("Breakers"));

			//The other manufacturer has nothing in it: all its parts
		const qsizetype before = m_asked.size();
		maker->setCurrentIndex(maker->findText(QStringLiteral("R&D + Co")));
		dialog.search();
		QVERIFY(listed.wait(10000));
		QCOMPARE(shown(), QStringList({QStringLiteral("Every category"), QStringLiteral("Relays")}));
		QCOMPARE(tree->currentItem()->text(0), QStringLiteral("Every category"));
		const QStringList lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 2);
		QVERIFY(!lists.last().contains(QStringLiteral("categoria")));
		QVERIFY(lists.last().contains(QStringLiteral("fabricante")));

			//Every manufacturer: all of them again, as they were
		maker->setCurrentIndex(0);
		dialog.search();
		QVERIFY(listed.wait(10000));
		QCOMPARE(shown(), every);
		QVERIFY(!item(QStringLiteral("Breakers"))->isExpanded());
		m_categories = QJsonArray{QStringLiteral("Power supplies")};
		m_maker_categories = {};
	}

		/// The manufacturer and the article are filters of their own
	void theManufacturerAndTheArticleAreFilters()
	{
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		auto *maker = dialog.findChild<QComboBox *>(QStringLiteral("catalog_manufacturer"));
		auto *article = dialog.findChild<QLineEdit *>(QStringLiteral("catalog_search"));
		auto *clear = dialog.findChild<QPushButton *>(QStringLiteral("catalog_clear_pb"));
		QVERIFY(maker && article && clear);
		QCOMPARE(maker->count(), 3);
		QCOMPARE(maker->itemText(1), QStringLiteral("Acme"));

		qsizetype before = m_asked.size();
		maker->setCurrentIndex(2);
		article->setText(QStringLiteral("ps-30"));
		dialog.search();
		QVERIFY(listed.wait(10000));
		QStringList lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 1);
		const QUrlQuery query(lists.first());
		QCOMPARE(query.queryItemValue(QStringLiteral("articulo")), QStringLiteral("ps-30"));
		QCOMPARE(query.queryItemValue(QStringLiteral("fabricante"), QUrl::FullyDecoded),
				 QStringLiteral("R&D + Co"));
			//Raw, no "+" for the server to read as a space
		QVERIFY2(!lists.first().contains(QLatin1Char('+')), qPrintable(lists.first()));
			//The one chosen stays chosen with the new list
		QCOMPARE(maker->currentText(), QStringLiteral("R&D + Co"));

		before = m_asked.size();
		clear->click();
		QVERIFY(listed.wait(10000));
		lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 1);
		QVERIFY(!lists.first().contains(QStringLiteral("fabricante")));
		QVERIFY(!lists.first().contains(QStringLiteral("articulo")));
		QCOMPARE(maker->currentIndex(), 0);
	}

		/// The list of manufacturers opens with a field to write in: only
		/// those with that text are left, and only they can be chosen
	void theManufacturerIsSearchedInItsList()
	{
		m_makers = {QStringLiteral("ABB"), QStringLiteral("Acme"), QStringLiteral("Weidmüller")};
		PartsCatalogDialog dialog;
		dialog.show();
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		auto *maker = dialog.findChild<QComboBox *>(QStringLiteral("catalog_manufacturer"));
		QVERIFY(maker);
		auto *popup = maker->findChild<QFrame *>(QStringLiteral("search_popup"));
		auto *field = maker->findChild<QLineEdit *>(QStringLiteral("search_le"));
		auto *list = maker->findChild<QListWidget *>(QStringLiteral("search_list"));
		QVERIFY(popup && field && list);
		QVERIFY(!field->actions().isEmpty() && !field->actions().first()->icon().isNull());
		const auto shown = [list]() {
			QStringList names;
			for (int i = 0 ; i < list->count() ; ++i)
				if (!list->item(i)->isHidden()) names << list->item(i)->text();
			return names;
		};

		maker->showPopup();
		QVERIFY(popup->isVisible());
			//The field is over the list
		QVERIFY(field->geometry().bottom() < list->geometry().top());
		QCOMPARE(shown(), QStringList({QStringLiteral("Every manufacturer"), QStringLiteral("ABB"),
									   QStringLiteral("Acme"), QStringLiteral("Weidmüller")}));

			//None with that text: nothing to choose, nothing asked
		qsizetype before = m_asked.size();
		QTest::keyClicks(field, QStringLiteral("nobody"));
		QVERIFY(shown().isEmpty());
		QTest::keyClick(field, Qt::Key_Return);
		QCOMPARE(maker->currentIndex(), 0);
		QVERIFY(popup->isVisible());

			//In the middle of the name, without its accent
		field->clear();
		QTest::keyClicks(field, QStringLiteral("MULL"));
		QCOMPARE(shown(), QStringList{QStringLiteral("Weidmüller")});
		QTest::keyClick(field, Qt::Key_Return);
		QVERIFY(!popup->isVisible());
		QVERIFY(listed.wait(10000));
		QCOMPARE(maker->currentText(), QStringLiteral("Weidmüller"));
		QStringList lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 1);
		QCOMPARE(QUrlQuery(lists.first()).queryItemValue(QStringLiteral("fabricante"), QUrl::FullyDecoded),
				 QStringLiteral("Weidmüller"));

			//Opened again nothing is written, and a click chooses
		before = m_asked.size();
		maker->showPopup();
		QVERIFY(field->text().isEmpty());
		QCOMPARE(shown().size(), 4);
		QCOMPARE(list->currentRow(), 3);
		QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(0)).center());
		QVERIFY(listed.wait(10000));
		QCOMPARE(maker->currentIndex(), 0);
		lists = m_asked.mid(before).filter(QStringLiteral("lista"));
		QCOMPARE(lists.size(), 1);
		QVERIFY(!lists.first().contains(QStringLiteral("fabricante")));

			//Escape closes it and changes nothing
		maker->showPopup();
		QTest::keyClicks(field, QStringLiteral("abb"));
		if (qEnvironmentVariableIsSet("CAT_SHOT")) {QTest::qWait(300); popup->grab().save(qEnvironmentVariable("CAT_SHOT"));}
		QTest::keyClick(field, Qt::Key_Escape);
		QVERIFY(!popup->isVisible());
		QCOMPARE(maker->currentIndex(), 0);
		m_makers = {QStringLiteral("Acme"), QStringLiteral("R&D + Co")};
	}

	void aSearchWithoutProSaysWhy()
	{
		m_pro = false;
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QCOMPARE(dialog.listed().size(), 0);
		QCOMPARE(dialog.findChild<QTableWidget *>(QStringLiteral("catalog_table"))->rowCount(), 0);
		QVERIFY2(dialog.status().contains(QStringLiteral("FaseCAD Pro")), qPrintable(dialog.status()));
		QVERIFY2(dialog.status().contains(QStringLiteral("my.fasecad.com")), qPrintable(dialog.status()));
		QVERIFY(!dialog.isAdmin());
		m_pro = true;
	}

		/// Without an account there is a sign-in screen in the place of the
		/// catalog; signing in there shows it (2026-12-24)
	void withoutAnAccountThereIsASignInScreen()
	{
		FaseCadAccount::set(QString(), QString());
		m_gate = true;
		PartsCatalogDialog dialog;
		dialog.show();
		auto *gate = dialog.findChild<QWidget *>(QStringLiteral("catalog_gate"));
		auto *table = dialog.findChild<QWidget *>(QStringLiteral("catalog_table"));
		auto *user = dialog.findChild<QLineEdit *>(QStringLiteral("catalog_user"));
		auto *password = dialog.findChild<QLineEdit *>(QStringLiteral("catalog_password"));
		auto *error = dialog.findChild<QLabel *>(QStringLiteral("catalog_gate_error"));
		auto *subscribe = dialog.findChild<QWidget *>(QStringLiteral("catalog_subscribe_pb"));
		auto *add = dialog.findChild<QWidget *>(QStringLiteral("catalog_add_pb"));
		auto *request = dialog.findChild<QWidget *>(QStringLiteral("catalog_request_pb"));
		QVERIFY(gate && table && user && password && error && subscribe && add && request);
			//From the start, before the server says anything
		QVERIFY(gate->isVisible());
		QVERIFY(!table->isVisible());
		QVERIFY(!add->isVisible());
			//A device is asked for from an account: nobody to answer yet
		QVERIFY(!request->isVisible());
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QVERIFY(gate->isVisible());
		QVERIFY(!error->isVisible());
		QVERIFY(!subscribe->isVisible());
		if (qEnvironmentVariableIsSet("CAT_SHOT2")) {QTest::qWait(300); dialog.grab().save(qEnvironmentVariable("CAT_SHOT2"));}

			//A wrong password is said there
		QTest::keyClicks(user, QStringLiteral("taller"));
		QTest::keyClicks(password, QStringLiteral("other"));
		QTest::keyClick(password, Qt::Key_Return);
		QVERIFY(gate->isVisible());
		QVERIFY(error->isVisible());
		QVERIFY(!error->text().isEmpty());

		password->clear();
		QTest::keyClicks(password, QStringLiteral("clave-del-taller"));
		QTest::keyClick(password, Qt::Key_Return);
		QVERIFY(listed.wait(10000));
		QVERIFY(table->isVisible());
		QVERIFY(!gate->isVisible());
		QVERIFY(add->isVisible());
		QVERIFY(request->isVisible());
		QCOMPARE(dialog.listed().size(), 1);

			//Without FaseCAD Pro, what is offered is subscribing
		m_pro = false;
		dialog.search();
		QVERIFY(listed.wait(10000));
		QVERIFY(gate->isVisible());
		QVERIFY(subscribe->isVisible());
		QVERIFY(!user->isVisible());
		m_pro = true;
		dialog.search();
		QVERIFY(listed.wait(10000));
		QVERIFY(table->isVisible());

			//The account opened on another computer
		FaseCadServices::instance()->sessionClosed();
		QVERIFY(gate->isVisible());
		QVERIFY(user->isVisible());
		QVERIFY(error->text().contains(QStringLiteral("another computer")));

		FaseCadAccount::set(QString(), QString());
		m_gate = false;
	}

		//A device the catalog has not is asked for (Brandon, 2026-12-29)
	void aDeviceIsRequested()
	{
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		auto *button = dialog.findChild<QPushButton *>(QStringLiteral("catalog_request_pb"));
		QVERIFY(button);
		QVERIFY(!button->isHidden());
		dialog.findChild<QLineEdit *>(QStringLiteral("catalog_search"))->setText(QStringLiteral("XY-99"));
		button->click();
		QPointer<QDialog> request = dialog.findChild<QDialog *>(QStringLiteral("part_request_dialog"));
		QVERIFY(request);
			//The article searched is there; it waits for the manufacturer
		QCOMPARE(request->findChild<QLineEdit *>(QStringLiteral("request_article"))->text(),
				 QStringLiteral("XY-99"));
		auto *send = request->findChild<QPushButton *>(QStringLiteral("request_send_pb"));
		QVERIFY(!send->isEnabled());
		request->findChild<QLineEdit *>(QStringLiteral("request_manufacturer"))->setText(QStringLiteral("Acme"));
		request->findChild<QLineEdit *>(QStringLiteral("request_link"))->setText(QStringLiteral("https://example.com/xy"));
		QVERIFY(send->isEnabled());

			//Refused: said, and what was written stays
		m_requests.clear();
		m_request_code = 429;
		QSignalSpy sent(FaseCadServices::instance(), &FaseCadServices::sent);
		send->click();
		QVERIFY(!send->isEnabled());
		QVERIFY(sent.wait(10000));
		m_request_code = 200;
		QVERIFY(request && request->isVisible());
		QVERIFY(!request->findChild<QLabel *>(QStringLiteral("request_status"))->text().isEmpty());
		QVERIFY(send->isEnabled());

			//Taken: closed, and the catalog says so
		send->click();
		QVERIFY(sent.wait(10000));
		QCOMPARE(m_requests.size(), 2);
		const QJsonObject message = m_requests.last();
		QCOMPARE(message.value(QStringLiteral("tipo")).toString(), QStringLiteral("dispositivo"));
		QCOMPARE(message.value(QStringLiteral("asunto")).toString(), QStringLiteral("Acme XY-99"));
		QCOMPARE(message.value(QStringLiteral("texto")).toString(),
				 QStringLiteral("Manufacturer: Acme\nOrder number: XY-99\nLink: https://example.com/xy"));
		QTRY_VERIFY(!request);
		QVERIFY(!dialog.status().isEmpty());
	}

	void theAdministratorButtonsAreForAdministrators()
	{
		{
			PartsCatalogDialog dialog;
			QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
			QVERIFY(listed.wait(10000));
			QVERIFY(!dialog.isAdmin());
			QVERIFY(dialog.findChild<QWidget *>(QStringLiteral("catalog_admin"))->isHidden());
		}
		m_admin = true;
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QVERIFY(dialog.isAdmin());
		QVERIFY(!dialog.findChild<QWidget *>(QStringLiteral("catalog_admin"))->isHidden());
			//Editing and removing wait for a row
		auto *edit = dialog.findChild<QPushButton *>(QStringLiteral("catalog_edit_pb"));
		auto *remove = dialog.findChild<QPushButton *>(QStringLiteral("catalog_remove_pb"));
		QVERIFY(!edit->isEnabled());
		QVERIFY(!remove->isEnabled());
		dialog.findChild<QTableWidget *>(QStringLiteral("catalog_table"))->selectRow(0);
		QVERIFY(edit->isEnabled());
		QVERIFY(remove->isEnabled());
		m_admin = false;
	}

	void anAdministratorUploadsParts()
	{
		m_admin = true;
		m_uploads.clear();
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QSignalSpy changed(&dialog, &PartsCatalogDialog::catalogChanged);
			//One part, and a file that is not there
		dialog.upload({m_faspart_path, m_dir.filePath(QStringLiteral("missing.faspart"))});
		QVERIFY(changed.wait(10000));
		QCOMPARE(changed.first().first().toBool(), false);
		QCOMPARE(m_uploads.size(), 1);
		QCOMPARE(m_uploads.first(), m_faspart);
		QVERIFY(listed.wait(10000));
		QVERIFY2(dialog.status().contains(QStringLiteral("1 part(s) uploaded")), qPrintable(dialog.status()));
		QVERIFY2(dialog.status().contains(QStringLiteral("missing.faspart")), qPrintable(dialog.status()));
		m_admin = false;
	}

		/// The parts of the parts database go up as their .faspart, without
		/// what is only the user's own
	void anAdministratorUploadsPartsOfTheDatabase()
	{
		m_admin = true;
		m_uploads.clear();
		QList<qint64> ids;
		{
			PartsDatabase database;
			QVERIFY(database.open(PartsDatabase::path()));
			for (const char *number : {"UP-1", "UP-2"}) {
				Part part;
				part.manufacturer = QStringLiteral("Local");
				part.order_number = QLatin1String(number);
				part.category = QStringLiteral("Power supplies");
				part.voltage = QStringLiteral("24 V");
				part.internal_reference = QStringLiteral("ERP-7");
				part.supplier = QStringLiteral("My shop");
				part.supplier_reference = QStringLiteral("S-7");
				part.price = 12.5;
				ids << database.addPart(part);
				QVERIFY(ids.last() > 0);
				QVERIFY(database.addFile(ids.last(), PartFileKind::Image, QStringLiteral("a.png"), m_photo) > 0);
			}

				//Several may be chosen in the list
			PartPickerDialog picker(&database);
			picker.allowSeveral();
			auto *table = picker.findChild<QTableWidget *>();
			QVERIFY(table);
			table->selectAll();
			QCOMPARE(picker.selectedIds().size(), table->rowCount());
			QVERIFY(picker.selectedIds().contains(ids.first()));
			QVERIFY(picker.selectedIds().contains(ids.last()));
		}
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QVERIFY(dialog.findChild<QAction *>(QStringLiteral("catalog_upload_database")));
		QVERIFY(dialog.findChild<QAction *>(QStringLiteral("catalog_upload_files")));
		QSignalSpy changed(&dialog, &PartsCatalogDialog::catalogChanged);
		dialog.uploadParts(ids);
		QVERIFY(changed.wait(10000));
		QCOMPARE(changed.first().first().toBool(), true);
		QCOMPARE(m_uploads.size(), 2);
		const auto sent = PartsArchive::fromBytes(m_uploads.first());
		QVERIFY(sent);
		QCOMPARE(sent->part.order_number, QStringLiteral("UP-1"));
		QCOMPARE(sent->part.voltage, QStringLiteral("24 V"));
		QCOMPARE(sent->files.size(), 1);
		QCOMPARE(sent->files.first().content, m_photo);
		QVERIFY(sent->part.internal_reference.isEmpty());
		QVERIFY(sent->part.supplier.isEmpty());
		QVERIFY(sent->part.supplier_reference.isEmpty());
		QVERIFY(!sent->part.price);
		{
				//The part of the user keeps it
			PartsDatabase database;
			QVERIFY(database.open(PartsDatabase::path()));
			QCOMPARE(database.part(ids.first())->supplier, QStringLiteral("My shop"));
		}
		QVERIFY(listed.wait(10000));
		QVERIFY2(dialog.status().contains(QStringLiteral("2 part(s) uploaded")), qPrintable(dialog.status()));
		m_admin = false;
	}

		/// Every data of a part is the same after going from one parts
		/// database to the catalog and from there to another one
	void aPartIsTheSameThroughTheCatalog()
	{
		m_admin = true;
		m_uploads.clear();
		const QStringList texts{"unit", "description", "designation", "category", "model",
			"voltage", "current", "datasheet_url", "notes", "core_colors", "section",
			"sheath_color", "gtin", "code_letter", "climate_kind"};
		const QStringList numbers{"width", "height", "depth", "weight", "power_loss",
			"clearance_top", "clearance_bottom", "clearance_left", "clearance_right",
			"clearance_front", "clearance_rear", "max_current", "bar_width", "bar_thickness",
			"bar_length", "bar_poles", "cooling_power", "airflow"};
		QJsonObject every{{"manufacturer", "Local"}, {"order_number", "ALL-1"}, {"core_count", 5},
			{"translations", "{\"description\":{\"de\":\"Netzteil\"}}"},
			{"technical_data", QJsonArray{QJsonArray{"Poles", "3"}, QJsonArray{"Curve", "C"}}},
			{"functions", QJsonArray{QJsonObject{{"kind", "supply_plus"}, {"plug", "X1"}, {"pin", "1"},
				{"description", "L+"}, {"address", "I0.0"}}}},
			{"connections", QJsonArray{QJsonObject{{"plug", "X1"}, {"pin", "1"}, {"screwdriver", "PH2"},
				{"direction", "up"}, {"section_min", 0.5}, {"section_max", 2.5}, {"strip_length", 9.5},
				{"torque", 0.6}, {"x", 1.5}, {"y", 2.5}, {"z", 3.5}, {"max_wires", 2}}}}};
		for (const QString &name : texts) every.insert(name, QStringLiteral("%1 Ø ñ").arg(name));
		every.insert(QStringLiteral("notes"), QString(5000, QLatin1Char('n')));
		double value = 1.25;
		for (const QString &name : numbers) every.insert(name, value += 1);

		PartsDatabase from;
		QVERIFY(from.open(PartsDatabase::path()));
		const qint64 id = from.addPart(PartsDatabase::fromJson(every));
		QVERIFY(id > 0);
		QCOMPARE(PartsDatabase::toJson(*from.part(id)), every);
		QVERIFY(from.addFile(id, PartFileKind::Image, QStringLiteral("a.png"), m_photo) > 0);
		const qint64 step = from.addFile(id, PartFileKind::Step, QStringLiteral("a.step"), "ISO-10303-21;");
		QVERIFY(step > 0);
		from.setStepPlate(step, QStringLiteral("plate"));

		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QSignalSpy changed(&dialog, &PartsCatalogDialog::catalogChanged);
		dialog.uploadParts({id});
		QVERIFY(changed.wait(10000));
		QCOMPARE(m_uploads.size(), 1);
		QVERIFY(listed.wait(10000));

		PartsDatabase to;
		QVERIFY(to.open(m_dir.filePath(QStringLiteral("another.sqlite"))));
		const auto content = PartsArchive::fromBytes(m_uploads.first());
		QVERIFY(content);
		const qint64 there = PartsArchive::store(to, *content, 0, {}, nullptr);
		QVERIFY(there > 0);
		QCOMPARE(PartsDatabase::toJson(*to.part(there)), every);
		const QList<PartFile> mine = from.files(id);
		const QList<PartFile> theirs = to.files(there);
		QCOMPARE(theirs.size(), mine.size());
		for (int i = 0 ; i < mine.size() ; ++i) {
			QCOMPARE(theirs.at(i).file_name, mine.at(i).file_name);
			QCOMPARE(to.fileContent(theirs.at(i).id), from.fileContent(mine.at(i).id));
			QCOMPARE(to.stepPlate(theirs.at(i).id), from.stepPlate(mine.at(i).id));
		}
		m_admin = false;
	}

	void aUserWhoIsNotAdministratorCannotUpload()
	{
		m_uploads.clear();
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		QSignalSpy changed(&dialog, &PartsCatalogDialog::catalogChanged);
		dialog.upload({m_faspart_path});
		QVERIFY(changed.wait(10000));
		QCOMPARE(changed.first().first().toBool(), false);
		QVERIFY(m_uploads.isEmpty());
		QVERIFY(listed.wait(10000));
		QVERIFY2(dialog.status().contains(QStringLiteral("administrators")), qPrintable(dialog.status()));
	}

		/// A part of the catalog is edited in the form of the parts manager,
		/// whole: what it has and is not touched stays, and the parts
		/// database of the user is not written
	void anAdministratorEditsAPart()
	{
		const QByteArray before_part = m_faspart;
		const QByteArray symbol = "<definition type=\"element\" width=\"20\" height=\"20\"/>";
		const QByteArray other_symbol = "<definition type=\"element\" width=\"40\" height=\"20\"/>";
		QString error;
		{
			auto content = PartsArchive::fromBytes(m_faspart, &error);
			QVERIFY2(content, qPrintable(error));
				//In the words of another language: they stay
			content->part.category = QStringLiteral("Netzteile");
			content->files.append({PartFileKind::Step, QStringLiteral("ps-30.stp"), "ISO-10303-21;",
								   QStringLiteral("pose"), QStringLiteral("plate")});
			content->files.append({PartFileKind::Symbol, QStringLiteral("Acme-PS-30.elmt"), symbol});
			content->symbols.append({QStringLiteral("Acme-PS-30.elmt"), symbol});
			content->symbols.append({QStringLiteral("other.elmt"), other_symbol});
			content->accessories.append({QStringLiteral("Acme"), QStringLiteral("LID-1"), 2});
			m_faspart = PartsArchive::toBytes(*content, &error);
			QVERIFY2(!m_faspart.isEmpty(), qPrintable(error));
		}
		int mine = 0;
		{
			PartsDatabase database;
			QVERIFY(database.open(PartsDatabase::path()));
			mine = int(database.parts().size());
		}
		m_admin = true;
		m_uploads.clear();
		auto *dialog = new PartsCatalogDialog;
		dialog->show();
		QSignalSpy listed(dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		dialog->findChild<QTableWidget *>(QStringLiteral("catalog_table"))->selectRow(0);
		dialog->findChild<QPushButton *>(QStringLiteral("catalog_edit_pb"))->click();
		QPointer<PartsManagerDialog> editor;
		QElapsedTimer opening;
		opening.start();
		QTRY_VERIFY_WITH_TIMEOUT((editor = dialog->findChild<PartsManagerDialog *>()), 20000);
		qInfo("opened in %lld ms", opening.elapsed());
		if (qEnvironmentVariableIsSet("CAT_SHOT3")) {QTest::qWait(300); editor->grab().save(qEnvironmentVariable("CAT_SHOT3"));}

		auto *symbols = editor->findChild<QListWidget *>(QStringLiteral("symbols_list"));
		auto *notes = editor->findChild<QPlainTextEdit *>();
		auto *texts = editor->findChild<QTableWidget *>(QStringLiteral("translations_table"));
		auto *category = editor->findChild<QComboBox *>(QStringLiteral("category_cb"));
		auto *save = editor->findChild<QPushButton *>(QStringLiteral("save_part_pb"));
		auto *revert = editor->findChild<QPushButton *>(QStringLiteral("revert_part_pb"));
		QVERIFY(symbols && notes && texts && category && save && revert);
		QVERIFY(editor->findChild<QPushButton *>(QStringLiteral("step_axes")));
		QVERIFY(editor->findChild<QPushButton *>(QStringLiteral("step_plate")));
		QCOMPARE(symbols->count(), 2);
		QVERIFY(category->count() > 10);
		QVERIFY(!save->isEnabled());

			//Discarded: the symbol removed is back
		symbols->setCurrentRow(1);
		editor->findChild<QPushButton *>(QStringLiteral("remove_symbol_pb"))->click();
		QCOMPARE(symbols->count(), 1);
		QVERIFY(save->isEnabled());
		revert->click();
		QCOMPARE(symbols->count(), 2);
		QVERIFY(!save->isEnabled());

			//Refused: said, and nothing written is lost
		notes->setPlainText(QStringLiteral("Seen by all"));
		int german = -1;
		for (int row = 0 ; row < texts->rowCount() ; ++row)
			if (texts->item(row, 0)->data(Qt::UserRole).toString() == QLatin1String("de")) german = row;
		QVERIFY(german >= 0);
		texts->item(german, 1)->setText(QStringLiteral("Netzteil 24 V"));
		m_admin = false;
		QString said;
		QTimer closer;
		connect(&closer, &QTimer::timeout, this, [&said]() {
			if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
				said = box->text();
				box->reject();
			}
		});
		closer.start(50);
		QSignalSpy changed(dialog, &PartsCatalogDialog::catalogChanged);
		save->click();
		QVERIFY(changed.wait(10000));
		closer.stop();
		QCOMPARE(changed.takeFirst().first().toBool(), false);
		QVERIFY2(said.contains(QStringLiteral("administrators")), qPrintable(said));
		QVERIFY(m_uploads.isEmpty());
		QVERIFY(save->isEnabled());
		QCOMPARE(notes->toPlainText(), QStringLiteral("Seen by all"));

			//Saved: in its own place, with all it had
		m_admin = true;
		const qsizetype asked = m_asked.size();
		save->click();
		QVERIFY(changed.wait(10000));
		QCOMPARE(changed.first().first().toBool(), true);
		QCOMPARE(m_uploads.size(), 1);
		QVERIFY(!save->isEnabled());
		const QStringList sent_to = m_asked.mid(asked).filter(QStringLiteral("subir"));
		QCOMPARE(sent_to.size(), 1);
		QCOMPARE(QUrlQuery(sent_to.first()).queryItemValue(QStringLiteral("id")), QStringLiteral("acme-ps-30"));
		const auto sent = PartsArchive::fromBytes(m_uploads.first(), &error);
		QVERIFY2(sent, qPrintable(error));
		QCOMPARE(sent->part.notes, QStringLiteral("Seen by all"));
		QCOMPARE(PartTranslations::translation(sent->part, QStringLiteral("description"), QStringLiteral("de")),
				 QStringLiteral("Netzteil 24 V"));
		QCOMPARE(sent->part.power_loss, std::optional<double>(7.5));
		QCOMPARE(sent->part.category, QStringLiteral("Netzteile"));
		QCOMPARE(sent->accessories.size(), 1);
		QCOMPARE(sent->accessories.first().order_number, QStringLiteral("LID-1"));
		QCOMPARE(sent->symbols.size(), 2);
		QCOMPARE(sent->symbols.at(0).definition, symbol);
		QCOMPARE(sent->symbols.at(1).definition, other_symbol);
		bool model = false;
		for (const PartsArchive::File &file : sent->files) {
			if (file.kind != PartFileKind::Step) continue;
			model = true;
			QCOMPARE(file.pose, QStringLiteral("pose"));
			QCOMPARE(file.plate, QStringLiteral("plate"));
		}
		QVERIFY(model);
		{
			PartsDatabase database;
			QVERIFY(database.open(PartsDatabase::path()));
			QCOMPARE(int(database.parts().size()), mine);
		}

			//The catalog closed takes the part with it
		dialog->reject();
		QVERIFY(!dialog->isVisible());
		QTRY_VERIFY(editor.isNull());
		delete dialog;
		m_faspart = before_part;
		m_admin = false;
	}

	void anAdministratorRemovesParts()
	{
		m_admin = true;
		m_removed.clear();
		QStringList asked;
		const auto ask = PartsCatalogDialog::askRemove;
		bool agree = false;
		PartsCatalogDialog::askRemove = [&asked, &agree](QWidget *, const QStringList &names) {
			asked = names;
			return agree;
		};
		PartsCatalogDialog dialog;
		QSignalSpy listed(&dialog, &PartsCatalogDialog::listShown);
		QVERIFY(listed.wait(10000));
		dialog.findChild<QTableWidget *>(QStringLiteral("catalog_table"))->selectRow(0);

			//Asked, and not agreed: nothing goes to the server
		dialog.removeSelected();
		QCOMPARE(asked, QStringList{QStringLiteral("Acme PS-30")});
		QVERIFY(m_removed.isEmpty());

		agree = true;
		QSignalSpy changed(&dialog, &PartsCatalogDialog::catalogChanged);
		dialog.removeSelected();
		QVERIFY(changed.wait(10000));
		QCOMPARE(changed.first().first().toBool(), true);
		QCOMPARE(m_removed, QStringList{QStringLiteral("acme-ps-30")});
		QVERIFY(listed.wait(10000));
		QVERIFY2(dialog.status().contains(QStringLiteral("removed")), qPrintable(dialog.status()));
		PartsCatalogDialog::askRemove = ask;
		m_admin = false;
	}
};

QET_APP_TEST_MAIN(tst_partscatalog)
#include "tst_partscatalog.moc"
