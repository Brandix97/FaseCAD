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
#include "projectview.h"
#include "qetdiagrameditor.h"
#include "qetproject.h"
#include "ui/accountbuttons.h"
#include "utils/fasecadaccount.h"
#include "utils/fasecadservices.h"
#include "utils/qetsettings.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>
#include <QToolButton>

/**
	The buttons of the account by the command tabs (Brandon, 2026-11-26):
	"Sign in" standing out once the web service is open and until signed
	in, before that for administrators only, "Report a bug" for any account signed in and "Request
	support" for FaseCAD Pro (2026-12-27), one computer at a time for each
	account, and the message sent, with the project or without. The server
	here answers as cuenta.php of the site does.
*/
class tst_accountbuttons : public QObject
{
	Q_OBJECT

	QTcpServer m_server;
	bool m_service = false;
		/// The account is an administrator's: in before the service opens
	bool m_admin = false;
	bool m_subscription = false;
		/// The session open on the server, and the computer that has it
	QByteArray m_session;
	QString m_computer;
	QString m_computer_name;
	QList<QByteArray> m_heads;
	QList<QJsonObject> m_bodies;
		/// The whole body of the last request
	QByteArray m_raw;

	static QByteArray header(const QByteArray &head, const QByteArray &name)
	{
		for (const QByteArray &line : head.split('\n'))
			if (line.toLower().startsWith(name.toLower() + ':'))
				return line.mid(name.size() + 1).trimmed();
		return QByteArray();
	}

	void answer(QTcpSocket *socket)
	{
		QByteArray &request = *static_cast<QByteArray *>(socket->property("buffer").value<void *>());
		request += socket->readAll();
		const int head_end = int(request.indexOf("\r\n\r\n"));
		if (head_end < 0) return;
		const QByteArray head = request.left(head_end);
		const int length = header(head, "Content-Length").toInt();
		if (request.size() < head_end + 4 + length) return;
		m_raw = request.mid(head_end + 4, length);
		QByteArray json = m_raw;
			//A form ("Send the project"): the message is in "datos"
		if (header(head, "Content-Type").startsWith("multipart/form-data")) {
			const int part = int(m_raw.indexOf("name=\"datos\""));
			const int from = int(m_raw.indexOf("\r\n\r\n", part)) + 4;
			json = m_raw.mid(from, m_raw.indexOf("\r\n--", from) - from);
		}
		const QJsonObject asked = QJsonDocument::fromJson(json).object();
		m_heads << head;
		m_bodies << asked;
		const QByteArray first = head.left(head.indexOf('\r'));
		const bool good = header(head, "X-FaseCAD-Acceso")
				== QByteArray("taller:clave-del-taller").toBase64();
		const bool session = !m_session.isEmpty() && header(head, "X-FaseCAD-Sesion") == m_session;
		int code = 200;
		QJsonObject body;
		if (first.contains("?estado")) {
			body = {{QStringLiteral("servicio"), m_service}};
		} else if (!m_service && !(m_admin && good)) {
			code = 503;
		} else if (!good) {
			code = 401;
		} else if (first.contains("?entrar")) {
			const QString computer = asked.value(QStringLiteral("equipo")).toString();
			if (!m_session.isEmpty() && m_computer != computer && !asked.value(QStringLiteral("forzar")).toBool()) {
				code = 409;
				body = {{QStringLiteral("ocupada"), true}, {QStringLiteral("equipo"), m_computer_name},
						{QStringLiteral("desde"), QStringLiteral("2026-11-26T08:00:00+00:00")}};
			} else {
				m_session = QByteArray::number(QRandomGenerator::global()->generate64(), 16);
				m_computer = computer;
				m_computer_name = asked.value(QStringLiteral("nombre")).toString();
				body = {{QStringLiteral("sesion"), QString::fromLatin1(m_session)},
						{QStringLiteral("usuario"), QStringLiteral("taller")},
						{QStringLiteral("suscripcion"), m_subscription},
						{QStringLiteral("hasta"), m_subscription ? QStringLiteral("2027-11-26") : QString()}};
			}
		} else if (first.contains("?salir")) {
			if (session) m_session.clear();
			body = {{QStringLiteral("ok"), true}};
		} else if (!session) {
			code = 409;
		} else if (first.contains("?yo")) {
			body = {{QStringLiteral("usuario"), QStringLiteral("taller")},
					{QStringLiteral("suscripcion"), m_subscription},
					{QStringLiteral("hasta"), m_subscription ? QStringLiteral("2027-11-26") : QString()}};
		} else if (first.contains("?soporte")) {
			if (!m_subscription && asked.value(QStringLiteral("tipo")).toString() != QStringLiteral("error"))
				code = 402;
			else body = {{QStringLiteral("ok"), true}};
		}
		const QByteArray data = QJsonDocument(body).toJson(QJsonDocument::Compact);
		socket->write("HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Type: application/json\r\n"
					  "Content-Length: " + QByteArray::number(data.size()) + "\r\nConnection: close\r\n\r\n" + data);
		socket->disconnectFromHost();
	}

	bool waitFor(const std::function<void()> &ask)
	{
		QSignalSpy changed(FaseCadServices::instance(), &FaseCadServices::changed);
			//The buttons ask the server when they are made: those answers
			//first, not taken for the one of this question
		while (changed.wait(250)) {}
		changed.clear();
		ask();
		return !changed.isEmpty() || changed.wait(10000);
	}

	FaseCadServices::SignIn signIn(bool take = false)
	{
		QSignalSpy done(FaseCadServices::instance(), &FaseCadServices::signInDone);
		FaseCadServices::instance()->signIn(take);
		if (!done.wait(10000)) return FaseCadServices::SignIn::Unreachable;
		return done.first().first().value<FaseCadServices::SignIn>();
	}

	void signedOutEverywhere()
	{
		FaseCadAccount::set(QString(), QString());
		FaseCadAccount::setSession(QString());
		m_session.clear();
		m_computer.clear();
	}

private slots:
	void initTestCase()
	{
		qRegisterMetaType<FaseCadServices::SignIn>();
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
		FaseCadServices::setServerUrl(QUrl(QStringLiteral("http://127.0.0.1:%1/cuenta.php")
										   .arg(m_server.serverPort())));
		signedOutEverywhere();
	}

	void theButtonsStandByTheCommandSearch()
	{
		QETDiagramEditor *editor = QetAppTest::editor();
		QVERIFY(editor);
			//With the command tabs
		QetSettings::setCommandTabs(true);
		QMetaObject::invokeMethod(editor, "updateCommandTabs");
		QVERIFY(editor->findChild<QToolButton *>(QStringLiteral("account_sign_in")));
		QVERIFY(editor->findChild<QToolButton *>(QStringLiteral("account_report_bug")));
		QVERIFY(editor->findChild<QToolButton *>(QStringLiteral("account_request_support")));
	}

	void theOfficialCatalogWaitsForTheService()
	{
		QETDiagramEditor *editor = QetAppTest::editor();
		QVERIFY(editor);
		QAction *catalog = nullptr;
		for (QAction *action : editor->findChildren<QAction *>())
			if (action->text() == QStringLiteral("Official parts catalog..."))
				catalog = action;
		QVERIFY(catalog);
		FaseCadServices *services = FaseCadServices::instance();

		m_service = false;
		QVERIFY(waitFor([services]() {services->refresh();}));
		QVERIFY(!catalog->isEnabled());

		m_service = true;
		QVERIFY(waitFor([services]() {services->refresh();}));
		QVERIFY(catalog->isEnabled());
		m_service = false;
		QVERIFY(waitFor([services]() {services->refresh();}));
	}

	void signingInWaitsForTheService()
	{
		signedOutEverywhere();
		AccountButtons buttons;
		auto *sign_in = buttons.findChild<QToolButton *>(QStringLiteral("account_sign_in"));
		auto *bug = buttons.findChild<QToolButton *>(QStringLiteral("account_report_bug"));
		auto *support = buttons.findChild<QToolButton *>(QStringLiteral("account_request_support"));
		FaseCadServices *services = FaseCadServices::instance();

		m_service = false;
		QVERIFY(waitFor([services]() {services->refresh();}));
		QVERIFY(sign_in->isEnabled());
		QVERIFY(!sign_in->property("attention").toBool());
		QVERIFY(!bug->isEnabled());
		QVERIFY(!support->isEnabled());

			//On, not signed in: "Sign in" stands out; the other two look
			//off but can be pressed, to say how to sign in
		m_service = true;
		QVERIFY(waitFor([services]() {services->refresh();}));
		QVERIFY(sign_in->isEnabled());
		QVERIFY(sign_in->property("attention").toBool());
		QVERIFY(bug->isEnabled());
		QVERIFY(bug->property("needs_sign_in").toBool());
		QVERIFY(support->property("needs_sign_in").toBool());

			//Signed in, no subscription: a session for this computer
		FaseCadAccount::set(QStringLiteral("taller"), QStringLiteral("clave-del-taller"));
		m_subscription = false;
		QCOMPARE(signIn(), FaseCadServices::SignIn::Done);
		QVERIFY(services->signedIn());
		QCOMPARE(FaseCadAccount::session().toLatin1(), m_session);
		QCOMPARE(m_computer, FaseCadAccount::computerId());
		QCOMPARE(sign_in->text(), QStringLiteral("taller"));
		QVERIFY(!sign_in->property("attention").toBool());
			//A bug is for every account, support for FaseCAD Pro
		QVERIFY(!bug->property("needs_sign_in").toBool());
		QVERIFY(support->property("needs_sign_in").toBool());

			//With a subscription; the session goes with each request
		m_subscription = true;
		QVERIFY(waitFor([services]() {services->refresh();}));
		QCOMPARE(header(m_heads.last(), "X-FaseCAD-Sesion"), m_session);
		QVERIFY(!bug->property("needs_sign_in").toBool());
		QVERIFY(!support->property("needs_sign_in").toBool());
		QCOMPARE(services->subscribedUntil(), QDate(2027, 11, 26));

			//A wrong password
		FaseCadAccount::set(QStringLiteral("taller"), QStringLiteral("otra"));
		QCOMPARE(signIn(), FaseCadServices::SignIn::Wrong);
		QVERIFY(!services->signedIn());
		QVERIFY(bug->property("needs_sign_in").toBool());
		signedOutEverywhere();
	}

		/// "Send the project" saves the project and keeps its file
	void sendingTheProjectSavesIt()
	{
		QTemporaryDir dir;
		QETProject project;
		project.addNewDiagram();
		const QString path = dir.filePath(QStringLiteral("reporte.edrwz"));
		project.setFilePath(path);
		ProjectView view(&project);
		SupportDialog dialog(FaseCadServices::Kind::Bug, &view);
		auto *attach = dialog.findChild<QPushButton *>(QStringLiteral("support_attach_project"));
		QVERIFY(attach->isEnabled());
		QVERIFY(!QFile::exists(path));
		attach->click();
		QVERIFY(attach->isChecked());
		QVERIFY(QFile::exists(path));
		QCOMPARE(dialog.attachedProject(), QFileInfo(path).absoluteFilePath());
		QVERIFY(dialog.findChild<QLabel *>(QStringLiteral("support_attached_project"))
				->text().contains(QStringLiteral("reporte.edrwz")));
			//Pressed again: nothing sent with the message
		attach->click();
		QVERIFY(dialog.attachedProject().isEmpty());
	}

		/// Before the service opens: an administrator signs in and has it
		/// all, also after starting again; nobody else gets in
	void administratorsGetInBeforeItOpens()
	{
		signedOutEverywhere();
		m_service = m_admin = false;
		m_subscription = true;
		AccountButtons buttons;
		auto *sign_in = buttons.findChild<QToolButton *>(QStringLiteral("account_sign_in"));
		auto *bug = buttons.findChild<QToolButton *>(QStringLiteral("account_report_bug"));
		FaseCadServices *services = FaseCadServices::instance();
		QVERIFY(waitFor([services]() {services->refresh();}));
		QVERIFY(sign_in->isEnabled());
		QVERIFY(!services->serviceOn());

		FaseCadAccount::set(QStringLiteral("taller"), QStringLiteral("clave-del-taller"));
		QCOMPARE(signIn(), FaseCadServices::SignIn::Closed);
		QVERIFY(!services->serviceOn());
		QVERIFY(!bug->isEnabled());

		m_admin = true;
		QCOMPARE(signIn(), FaseCadServices::SignIn::Done);
		QVERIFY(services->serviceOn());
		QVERIFY(bug->isEnabled());
		QVERIFY(waitFor([services]() {services->refresh();}));
		QVERIFY(services->signedIn());
		QVERIFY(bug->isEnabled());

			//No administrator any more: out at the next check
		m_admin = false;
		QVERIFY(waitFor([services]() {services->refresh();}));
		QVERIFY(!services->signedIn());
		QVERIFY(!bug->isEnabled());

			//Signing out: closed again for this computer
		m_admin = true;
		QCOMPARE(signIn(), FaseCadServices::SignIn::Done);
		services->signOut();
		QVERIFY(!services->serviceOn());
		QVERIFY(sign_in->isEnabled());
		m_admin = false;
		signedOutEverywhere();
	}

		/// Pressed before signing in: the window to sign in or create an
		/// account; "Request support" without Pro: the window about Pro
	void theButtonsSayWhatIsMissing()
	{
		signedOutEverywhere();
		m_service = true;
		m_subscription = false;
		AccountButtons buttons;
		FaseCadServices *services = FaseCadServices::instance();
		QVERIFY(waitFor([services]() {services->refresh();}));
		auto *bug = buttons.findChild<QToolButton *>(QStringLiteral("account_report_bug"));
		auto *support = buttons.findChild<QToolButton *>(QStringLiteral("account_request_support"));
		const auto ask_was = AccountButtons::askSignInFirst;
		const auto tell_was = AccountButtons::tellProNeeded;
		int asked = 0;
		int told = 0;
		AccountButtons::askSignInFirst = [&asked](QWidget *) {++asked; return false;};
		AccountButtons::tellProNeeded = [&told](QWidget *) {++told;};
		bug->click();
		support->click();
		QCOMPARE(asked, 2);
		QCOMPARE(told, 0);
			//Signed in without Pro: support says it is part of Pro
		FaseCadAccount::set(QStringLiteral("taller"), QStringLiteral("clave-del-taller"));
		QCOMPARE(signIn(), FaseCadServices::SignIn::Done);
		support->click();
		QCOMPARE(asked, 2);
		QCOMPARE(told, 1);
		AccountButtons::askSignInFirst = ask_was;
		AccountButtons::tellProNeeded = tell_was;
		signedOutEverywhere();
	}

	void oneComputerAtATime()
	{
		signedOutEverywhere();
		m_service = m_subscription = true;
		FaseCadServices *services = FaseCadServices::instance();
		QVERIFY(waitFor([services]() {services->refresh();}));
		FaseCadAccount::set(QStringLiteral("taller"), QStringLiteral("clave-del-taller"));
		QCOMPARE(signIn(), FaseCadServices::SignIn::Done);

			//Someone signs in on another computer: this session is closed,
			//noticed at the next check, the account kept to sign in again
		m_session = "de-la-oficina";
		m_computer = QStringLiteral("otro-equipo");
		m_computer_name = QStringLiteral("PC-OFICINA");
		QSignalSpy lost(services, &FaseCadServices::sessionLost);
		QVERIFY(waitFor([services]() {services->checkAccount();}));
		QCOMPARE(lost.size(), 1);
		QVERIFY(!services->signedIn());
		QVERIFY(FaseCadAccount::session().isEmpty());
		QVERIFY(FaseCadAccount::isSet());

			//Signing in here again: the account is in use there
		QSignalSpy done(services, &FaseCadServices::signInDone);
		services->signIn(false);
		QVERIFY(done.wait(10000));
		QCOMPARE(done.first().at(0).value<FaseCadServices::SignIn>(), FaseCadServices::SignIn::Busy);
		QCOMPARE(done.first().at(1).toString(), QStringLiteral("PC-OFICINA"));
		QVERIFY(done.first().at(2).toDateTime().isValid());
		QVERIFY(!services->signedIn());
		QCOMPARE(m_session, QByteArray("de-la-oficina"));

			//... taken over: closed there, open here
		QCOMPARE(signIn(true), FaseCadServices::SignIn::Done);
		QVERIFY(services->signedIn());
		QCOMPARE(m_computer, FaseCadAccount::computerId());
		QCOMPARE(FaseCadAccount::session().toLatin1(), m_session);

			//Signing out frees the account on the server
		QVERIFY(waitFor([services]() {services->signOut();}));
		QTRY_VERIFY(m_session.isEmpty());
		QVERIFY(!FaseCadAccount::isSet());
		QVERIFY(!services->signedIn());
	}

	void theSignInWindowAsksBeforeTakingOver()
	{
		signedOutEverywhere();
		m_service = true;
		FaseCadServices *services = FaseCadServices::instance();
		QVERIFY(waitFor([services]() {services->refresh();}));
		m_session = "de-la-oficina";
		m_computer = QStringLiteral("otro-equipo");
		m_computer_name = QStringLiteral("PC-OFICINA");
		QString asked_about;
		bool answer = false;
		const auto was = AccountButtons::askTakeOver;
		AccountButtons::askTakeOver = [&](QWidget *, const QString &computer, const QDateTime &) {
			asked_about = computer;
			return answer;
		};
			//The sign-in window, filled and accepted
		auto fill = []() {
			QTimer::singleShot(0, []() {
				for (QWidget *top : QApplication::topLevelWidgets()) {
					if (top->objectName() != QLatin1String("fasecad_sign_in") || !top->isVisible()) continue;
					top->findChild<QLineEdit *>(QStringLiteral("account_user"))->setText(QStringLiteral("taller"));
					top->findChild<QLineEdit *>(QStringLiteral("account_password"))
							->setText(QStringLiteral("clave-del-taller"));
					static_cast<QDialog *>(top)->accept();
				}
			});
		};
		fill();
		QVERIFY(AccountButtons::signIn(nullptr));
		QCOMPARE(asked_about, QStringLiteral("PC-OFICINA"));
		QVERIFY(!services->signedIn());
		QCOMPARE(m_session, QByteArray("de-la-oficina"));

		answer = true;
		fill();
		QVERIFY(AccountButtons::signIn(nullptr));
		QVERIFY(services->signedIn());
		QCOMPARE(m_computer, FaseCadAccount::computerId());
		AccountButtons::askTakeOver = was;
		signedOutEverywhere();
	}

	void aBugReportIsSent()
	{
		signedOutEverywhere();
		FaseCadAccount::set(QStringLiteral("taller"), QStringLiteral("clave-del-taller"));
		m_service = m_subscription = true;
		FaseCadServices *services = FaseCadServices::instance();
			//No session kept: one opened quietly
		QSignalSpy done(services, &FaseCadServices::signInDone);
		services->refresh();
		QVERIFY(done.wait(10000));
		QVERIFY(services->signedIn());
			//The window: Send once a subject and a text are written
		{
			SupportDialog dialog(FaseCadServices::Kind::Bug);
			auto *box = dialog.findChild<QDialogButtonBox *>();
			QPushButton *send = nullptr;
			for (QAbstractButton *each : box->buttons())
				if (box->buttonRole(each) == QDialogButtonBox::AcceptRole)
					send = qobject_cast<QPushButton *>(each);
			QVERIFY(send);
			QVERIFY(!send->isEnabled());
			dialog.findChild<QLineEdit *>(QStringLiteral("support_subject"))->setText(QStringLiteral("Se cierra"));
			QVERIFY(!send->isEnabled());
			dialog.findChild<QPlainTextEdit *>(QStringLiteral("support_text"))
					->setPlainText(QStringLiteral("Al abrir el 3D."));
			QVERIFY(send->isEnabled());
		}
		m_bodies.clear();
		QSignalSpy sent(services, &FaseCadServices::sent);
		services->send(FaseCadServices::Kind::Bug, QStringLiteral("Se cierra"), QStringLiteral("Al abrir el 3D."));
		QVERIFY(sent.wait(10000));
		QVERIFY(sent.first().first().toBool());
		const QJsonObject body = m_bodies.last();
		QCOMPARE(body.value(QStringLiteral("tipo")).toString(), QStringLiteral("error"));
		QCOMPARE(body.value(QStringLiteral("asunto")).toString(), QStringLiteral("Se cierra"));
		QVERIFY(!body.value(QStringLiteral("version")).toString().isEmpty());
		QVERIFY(!header(m_heads.last(), "Content-Type").startsWith("multipart"));

			//"Send the project": grey without a project; the file goes in
			//the same request as the message
		{
			SupportDialog dialog(FaseCadServices::Kind::Bug);
			QVERIFY(!dialog.findChild<QPushButton *>(QStringLiteral("support_attach_project"))->isEnabled());
		}
		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("ejemplo.edrwz"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		const QByteArray project = QByteArray("PK proyecto de prueba ").repeated(2000);
		file.write(project);
		file.close();
		sent.clear();
		services->send(FaseCadServices::Kind::Bug, QStringLiteral("Ruteado"), QStringLiteral("Mira."), path);
		QVERIFY(sent.wait(10000));
		QVERIFY(sent.first().first().toBool());
		QVERIFY(header(m_heads.last(), "Content-Type").startsWith("multipart/form-data"));
		QCOMPARE(m_bodies.last().value(QStringLiteral("asunto")).toString(), QStringLiteral("Ruteado"));
		QVERIFY(m_raw.contains("name=\"proyecto\"; filename=\"ejemplo.edrwz\""));
		QVERIFY(m_raw.contains(project));
			//A file that is not there: said, nothing sent
		sent.clear();
		const int requests = m_heads.size();
		services->send(FaseCadServices::Kind::Bug, QStringLiteral("a"), QStringLiteral("b"),
					   dir.filePath(QStringLiteral("no-existe.edrwz")));
		QCOMPARE(sent.size(), 1);
		QVERIFY(!sent.first().first().toBool());
		QCOMPARE(m_heads.size(), requests);

			//A bug without a subscription goes too
		m_subscription = false;
		sent.clear();
		services->send(FaseCadServices::Kind::Bug, QStringLiteral("Sin Pro"), QStringLiteral("Falla."));
		QVERIFY(sent.wait(10000));
		QVERIFY(sent.first().first().toBool());

			//Support without a subscription: the server refuses
		sent.clear();
		services->send(FaseCadServices::Kind::Support, QStringLiteral("Ayuda"), QStringLiteral("¿Cómo?"));
		QVERIFY(sent.wait(10000));
		QVERIFY(!sent.first().first().toBool());
		QVERIFY(sent.first().at(1).toString().contains(QStringLiteral("subscription")));
		signedOutEverywhere();
	}
};

QET_APP_TEST_MAIN(tst_accountbuttons)
#include "tst_accountbuttons.moc"
