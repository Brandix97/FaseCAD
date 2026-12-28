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
#include "accountbuttons.h"

#include "../projectview.h"
#include "../qetdiagrameditor.h"
#include "../qetproject.h"
#include "../qetresult.h"
#include "../utils/fasecadaccount.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {
		/// A person, head and shoulders, in @p color
	QIcon personIcon(const QColor &color)
	{
		QPixmap pixmap(64, 64);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.setPen(Qt::NoPen);
		painter.setBrush(color);
		painter.drawEllipse(QRectF(20, 6, 24, 24));
		QPainterPath body;
		body.moveTo(8, 60);
		body.cubicTo(8, 38, 56, 38, 56, 60);
		body.closeSubpath();
		painter.drawPath(body);
		return QIcon(pixmap);
	}

	QToolButton *button(const QString &name, const QString &text, const QIcon &icon, QWidget *parent)
	{
		auto *each = new QToolButton(parent);
		each->setObjectName(name);
		each->setText(text);
		each->setIcon(icon);
		each->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		each->setAutoRaise(true);
		return each;
	}
}

AccountButtons::AccountButtons(QWidget *parent) :
	QWidget(parent)
{
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(2);
	m_bug_icon = style()->standardIcon(QStyle::SP_MessageBoxWarning);
	m_support_icon = style()->standardIcon(QStyle::SP_DialogHelpButton);
	m_bug = button(QStringLiteral("account_report_bug"), tr("Report a bug"), m_bug_icon, this);
	m_sign_in = button(QStringLiteral("account_sign_in"), tr("Sign in"),
					   personIcon(palette().color(QPalette::ButtonText)), this);
	m_support = button(QStringLiteral("account_request_support"), tr("Request support"),
					   m_support_icon, this);
	layout->addWidget(m_bug);
	layout->addWidget(m_sign_in);
	layout->addWidget(m_support);

	connect(m_sign_in, &QToolButton::clicked, this, [this]() {signIn(window());});
	connect(m_bug, &QToolButton::clicked, this, [this]() {write(FaseCadServices::Kind::Bug);});
	connect(m_support, &QToolButton::clicked, this, [this]() {write(FaseCadServices::Kind::Support);});
	connect(FaseCadServices::instance(), &FaseCadServices::changed, this, &AccountButtons::update);
		//Signed in on another computer: said, without stopping the work
	connect(FaseCadServices::instance(), &FaseCadServices::sessionLost, this, [this]() {
		auto *box = new QMessageBox(QMessageBox::Information, tr("Session closed"),
									tr("Your account was opened on another computer, so this "
									   "session was closed: one computer at a time for each "
									   "account. Sign in again to go on here."),
									QMessageBox::Ok, window());
		box->setObjectName(QStringLiteral("account_session_lost"));
		box->setAttribute(Qt::WA_DeleteOnClose);
		box->open();
	});
	update();
	FaseCadServices::instance()->refresh();
}

void AccountButtons::update()
{
	FaseCadServices *services = FaseCadServices::instance();
		//Before the service opens too: the server lets the
		//administrators in, to try it
	m_sign_in->setEnabled(services->canSignIn());
	if (!services->serviceOn()) {
		m_sign_in->setText(tr("Sign in"));
		m_sign_in->setToolTip(services->canSignIn()
			? tr("The services of fasecad.com are not open yet: only administrators can sign in")
			: tr("The services of fasecad.com are not open yet"));
	} else if (services->signedIn()) {
		m_sign_in->setText(FaseCadAccount::user());
		m_sign_in->setToolTip(services->subscribed() && services->subscribedUntil().isValid()
							  ? tr("Signed in as %1, subscription until %2. Click to change or sign out.")
								.arg(FaseCadAccount::user(),
									 QLocale().toString(services->subscribedUntil(), QLocale::ShortFormat))
							  : tr("Signed in as %1. Click to change or sign out.").arg(FaseCadAccount::user()));
	} else {
		m_sign_in->setText(tr("Sign in"));
		m_sign_in->setToolTip(tr("Sign in to your fasecad.com account"));
	}
		//Not signed in yet: "Sign in" stands out
	const bool attention = services->serviceOn() && !services->signedIn();
	m_sign_in->setProperty("attention", attention);
	m_sign_in->setIcon(personIcon(attention ? palette().color(QPalette::Highlight)
											: palette().color(QPalette::ButtonText)));
	QFont font = m_sign_in->font();
	font.setBold(attention);
	m_sign_in->setFont(font);
		//Reporting a bug and asking for support: for an account signed
		//in. Before, they look off but say how to sign in when pressed
		//Support: for FaseCAD Pro only
	const bool open = services->serviceOn() && services->signedIn();
	const bool pro = open && services->subscribed();
	const QString closed = !services->serviceOn()
			? tr("The services of fasecad.com are not open yet")
			: tr("Sign in to your fasecad.com account to use it");
	m_bug->setEnabled(services->serviceOn());
	m_bug->setToolTip(open ? tr("Tell the FaseCAD team about something that does not work") : closed);
	showSignedIn(m_bug, m_bug_icon, open);
	m_support->setEnabled(services->serviceOn());
	m_support->setToolTip(pro ? tr("Ask the FaseCAD team for help")
						  : open ? tr("Support is part of FaseCAD Pro") : closed);
	showSignedIn(m_support, m_support_icon, pro);
}

void AccountButtons::showSignedIn(QToolButton *button, const QIcon &icon, bool on)
{
	button->setProperty("needs_sign_in", !on);
	if (on) {
		button->setIcon(icon);
		button->setPalette(QPalette());
		return;
	}
	const QSize size = button->iconSize();
	button->setIcon(QIcon(icon.pixmap(size, QIcon::Disabled)));
	QPalette off = palette();
	off.setColor(QPalette::ButtonText, off.color(QPalette::Disabled, QPalette::ButtonText));
	off.setColor(QPalette::WindowText, off.color(QPalette::Disabled, QPalette::WindowText));
	button->setPalette(off);
}

std::function<bool(QWidget *)> AccountButtons::askSignInFirst = [](QWidget *parent) {
		//The links open in the browser: an account, the customer area
	const QString links = QStringLiteral("<a href=\"%1\">%2</a> · <a href=\"%3\">%4</a>")
			.arg(QStringLiteral("https://my.fasecad.com/registro.php"), tr("Create an account"),
				 QStringLiteral("https://my.fasecad.com/"), tr("My FaseCAD"));
	QMessageBox box(QMessageBox::Information, tr("Sign in"),
					QStringLiteral("<p>%1</p><p>%2</p>")
					.arg(tr("To report a bug or to ask for support, sign in with your fasecad.com "
							"account. No account yet? Create one, it is free.").toHtmlEscaped(), links),
					QMessageBox::NoButton, parent);
	box.setObjectName(QStringLiteral("account_sign_in_first"));
	box.setTextFormat(Qt::RichText);
	box.setTextInteractionFlags(Qt::TextBrowserInteraction);
	QPushButton *sign_in = box.addButton(tr("Sign in..."), QMessageBox::AcceptRole);
	QPushButton *create = box.addButton(tr("Create an account"), QMessageBox::ActionRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(sign_in);
	box.exec();
	if (box.clickedButton() == create) {
		QDesktopServices::openUrl(QUrl(QStringLiteral("https://my.fasecad.com/registro.php")));
		return false;
	}
	return box.clickedButton() == sign_in;
};

std::function<void(QWidget *)> AccountButtons::tellProNeeded = [](QWidget *parent) {
	QMessageBox box(QMessageBox::Information, tr("Request support"),
					QStringLiteral("<p>%1</p><p><a href=\"%2\">%3</a> · <a href=\"%4\">%5</a></p>")
					.arg(tr("Support from the FaseCAD team is part of FaseCAD Pro. Subscribe to "
							"ask for help; reporting a bug stays open to every account.").toHtmlEscaped(),
						 QStringLiteral("https://fasecad.com/pro"), tr("About FaseCAD Pro"),
						 QStringLiteral("https://my.fasecad.com/"), tr("My FaseCAD")),
					QMessageBox::NoButton, parent);
	box.setObjectName(QStringLiteral("account_pro_needed"));
	box.setTextFormat(Qt::RichText);
	box.setTextInteractionFlags(Qt::TextBrowserInteraction);
	QPushButton *subscribe = box.addButton(tr("Subscribe..."), QMessageBox::AcceptRole);
	box.addButton(QMessageBox::Close);
	box.setDefaultButton(subscribe);
	box.exec();
	if (box.clickedButton() == subscribe)
		QDesktopServices::openUrl(QUrl(QStringLiteral("https://fasecad.com/pro")));
};

std::function<bool(QWidget *, const QString &, const QDateTime &)> AccountButtons::askTakeOver =
		[](QWidget *parent, const QString &computer, const QDateTime &since) {
	const QString where = computer.isEmpty() ? tr("another computer") : computer;
	const QString when = since.isValid()
			? QLocale().toString(since.toLocalTime(), QLocale::ShortFormat) : QString();
	const QString text = when.isEmpty()
			? tr("Your account is open on %1. One computer at a time can use an account: "
				 "close it there and go on here?").arg(where)
			: tr("Your account is open on %1 since %2. One computer at a time can use an "
				 "account: close it there and go on here?").arg(where, when);
	return QMessageBox::question(parent, tr("Account in use"), text,
								 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
};

bool AccountButtons::signIn(QWidget *parent)
{
	FaseCadServices *services = FaseCadServices::instance();
	const FaseCadAccount::Choice choice = FaseCadAccount::askSignIn(parent);
	if (choice == FaseCadAccount::Choice::Cancel) return false;
	if (choice == FaseCadAccount::Choice::SignOut) {
		services->signOut();
		return true;
	}
	QString error;
	if (!openSession(parent, &error) && !error.isEmpty())
		QMessageBox::warning(parent, tr("Sign in"), error);
	return true;
}

bool AccountButtons::openSession(QWidget *parent, QString *error)
{
	FaseCadServices *services = FaseCadServices::instance();
	error->clear();
	bool take = false;
	for (;;) {
		QEventLoop wait;
		FaseCadServices::SignIn result = FaseCadServices::SignIn::Unreachable;
		QString computer;
		QDateTime since;
		const QMetaObject::Connection done = QObject::connect(
					services, &FaseCadServices::signInDone, &wait,
					[&](FaseCadServices::SignIn answer, const QString &where, const QDateTime &when) {
			result = answer;
			computer = where;
			since = when;
			wait.quit();
		});
		services->signIn(take);
		wait.exec();
		QObject::disconnect(done);
		if (result == FaseCadServices::SignIn::Done) return true;
		if (result == FaseCadServices::SignIn::Busy && !take) {
				//Not wanted: nothing went wrong
			if (!askTakeOver(parent, computer, since)) return false;
			take = true;
			continue;
		}
		*error = services->accountError();
		return false;
	}
}

void AccountButtons::write(FaseCadServices::Kind kind)
{
		//Signed in first; then straight on to the message
	if (!FaseCadServices::instance()->signedIn()) {
		if (!askSignInFirst(window())) return;
		signIn(window());
		if (!FaseCadServices::instance()->signedIn()) return;
	}
	if (kind == FaseCadServices::Kind::Support && !FaseCadServices::instance()->subscribed()) {
		tellProNeeded(window());
		return;
	}
	auto *editor = qobject_cast<QETDiagramEditor *>(window());
	SupportDialog dialog(kind, editor ? editor->currentProjectView() : nullptr, window());
	dialog.exec();
}

SupportDialog::SupportDialog(FaseCadServices::Kind kind, ProjectView *project, QWidget *parent) :
	QDialog(parent),
	m_kind(kind),
	m_project(project)
{
	setObjectName(QStringLiteral("support_dialog"));
	const bool bug = kind == FaseCadServices::Kind::Bug;
	setWindowTitle(bug ? tr("Report a bug") : tr("Request support"));
	resize(560, 420);
	auto *layout = new QVBoxLayout(this);
	auto *intro = new QLabel(bug ? tr("Say what you did, what happened and what you expected. "
									  "The version of FaseCAD and of the system go with it.")
								 : tr("Say what you need help with. The version of FaseCAD and "
									  "of the system go with it."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);
	auto *form = new QFormLayout();
	m_subject = new QLineEdit(this);
	m_subject->setObjectName(QStringLiteral("support_subject"));
	m_subject->setMaxLength(200);
	form->addRow(tr("Subject:"), m_subject);
	layout->addLayout(form);
	m_text = new QPlainTextEdit(this);
	m_text->setObjectName(QStringLiteral("support_text"));
	layout->addWidget(m_text, 1);
		//The project, saved and sent with the message
	auto *project_row = new QHBoxLayout();
	m_attach = new QPushButton(tr("Send the project"), this);
	m_attach->setObjectName(QStringLiteral("support_attach_project"));
	m_attach->setCheckable(true);
	m_attach->setEnabled(m_project && m_project->project());
	m_attach->setToolTip(m_attach->isEnabled()
		? tr("Saves the project and sends it with the message, so the FaseCAD team "
			 "can see the problem")
		: tr("Open the project first"));
	project_row->addWidget(m_attach);
	m_attached_label = new QLabel(this);
	m_attached_label->setObjectName(QStringLiteral("support_attached_project"));
	project_row->addWidget(m_attached_label, 1);
	layout->addLayout(project_row);
	connect(m_attach, &QPushButton::toggled, this, [this](bool on) {
		if (on && !attachProject()) {
			const QSignalBlocker blocker(m_attach);
			m_attach->setChecked(false);
		} else if (!on) {
			m_attached.clear();
		}
		showAttached();
	});
	m_status = new QLabel(this);
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
	m_send = buttons->addButton(tr("Send"), QDialogButtonBox::AcceptRole);
	m_send->setEnabled(false);
	layout->addWidget(buttons);
	auto enable = [this]() {
		m_send->setEnabled(!m_subject->text().trimmed().isEmpty()
						   && !m_text->toPlainText().trimmed().isEmpty());
	};
	connect(m_subject, &QLineEdit::textChanged, this, enable);
	connect(m_text, &QPlainTextEdit::textChanged, this, enable);
	connect(buttons, &QDialogButtonBox::accepted, this, &SupportDialog::send);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(FaseCadServices::instance(), &FaseCadServices::sent, this, [this](bool ok, const QString &message) {
		m_send->setEnabled(true);
		if (ok) {
			QMessageBox::information(this, windowTitle(), tr("Sent. The FaseCAD team will answer you by email."));
			accept();
		} else {
			m_status->setText(message);
		}
	});
}

void SupportDialog::send()
{
	if (m_subject->text().trimmed().isEmpty() || m_text->toPlainText().trimmed().isEmpty()) return;
	m_send->setEnabled(false);
	m_status->setText(tr("Sending..."));
	if (!m_attached.isEmpty())
		m_status->setText(tr("Sending the message and the project..."));
	FaseCadServices::instance()->send(m_kind, m_subject->text(), m_text->toPlainText(), m_attached);
}

bool SupportDialog::attachProject()
{
	if (!m_project || !m_project->project()) return false;
	m_status->clear();
	const QETResult saved = m_project->save();
	if (!saved.isOk()) {
		m_status->setText(tr("The project could not be saved: %1").arg(saved.errorMessage()));
		return false;
	}
		//A new project whose "Save as" was cancelled has no file yet
	const QString path = m_project->project()->filePath();
	const QFileInfo file(path);
	if (path.isEmpty() || !file.isFile()) return false;
	if (file.size() > FaseCadServices::maxProjectBytes()) {
		m_status->setText(tr("The project is too large to send (at most %n MB).", nullptr,
							 int(FaseCadServices::maxProjectBytes() / (1024 * 1024))));
		return false;
	}
	m_attached = file.absoluteFilePath();
	return true;
}

void SupportDialog::showAttached()
{
	if (m_attached.isEmpty()) {
		m_attached_label->clear();
		return;
	}
	const QFileInfo file(m_attached);
	m_attached_label->setText(tr("%1 (%2), saved now")
							  .arg(file.fileName(), QLocale().formattedDataSize(file.size())));
}
