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
#ifndef ACCOUNTBUTTONS_H
#define ACCOUNTBUTTONS_H

#include "../utils/fasecadservices.h"

#include <QDialog>
#include <QPointer>
#include <QWidget>

#include <functional>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QToolButton;
class ProjectView;

/**
	The buttons of the account at the right of the command tabs (Brandon,
	2026-11-26): "Report a bug", "Sign in" and "Request support". Signing
	in is offered when the web service of fasecad.com answers; before it
	opens the server lets only the administrators in (2026-12-27). Then
	reporting a bug is for any account signed in, asking for support for
	FaseCAD Pro. Until then "Sign in" stands out and the other two look off;
	pressing one says to sign in or create an account, and "Request support"
	without Pro says it is part of FaseCAD Pro.
*/
class AccountButtons : public QWidget
{
	Q_OBJECT

	public:
		explicit AccountButtons(QWidget *parent = nullptr);
			/// Follow what FaseCadServices knows
		void update();
			/// The sign-in window, then the session of this computer on
			/// the server: when the account is open on another computer,
			/// asks whether to close it there. Signing out too. True when
			/// the account changed
		static bool signIn(QWidget *parent);
			/// Open the session with the user and the password kept
			/// (FaseCadAccount::set()), asking before closing the one of
			/// another computer; false with @p error said when it cannot
		static bool openSession(QWidget *parent, QString *error);
			/// The question asked when the account is open on @p computer
			/// since @p since; true to close it there. The tests change it
		static std::function<bool(QWidget *, const QString &, const QDateTime &)> askTakeOver;
			/// "Report a bug" or "Request support" pressed before signing
			/// in: says to sign in, with the links to sign in and to create
			/// an account; true to sign in now. The tests change it
		static std::function<bool(QWidget *)> askSignInFirst;
			/// "Request support" pressed by an account without FaseCAD
			/// Pro: says support is part of Pro. The tests change it
		static std::function<void(QWidget *)> tellProNeeded;

	private:
		void write(FaseCadServices::Kind kind);
		void showSignedIn(QToolButton *button, const QIcon &icon, bool on);

		QToolButton *m_bug = nullptr;
		QToolButton *m_sign_in = nullptr;
		QToolButton *m_support = nullptr;
		QIcon m_bug_icon;
		QIcon m_support_icon;
};

/**
	The window to write a bug report or a request for support, sent to
	fasecad.com with the version of FaseCAD and the system. "Send the
	project" (Brandon, 2026-12-27) saves the project shown and sends its
	file with the message.
*/
class SupportDialog : public QDialog
{
	Q_OBJECT

	public:
			/// @p project: the project "Send the project" saves and sends;
			/// none, the button is grey
		SupportDialog(FaseCadServices::Kind kind, ProjectView *project = nullptr,
					  QWidget *parent = nullptr);
		void send();
			/// Save the project and keep its file to send; false when it
			/// was not saved (cancelled, failed, too large)
		bool attachProject();
			/// The file sent with the message, empty for none
		QString attachedProject() const {return m_attached;}

	private:
		void showAttached();

		FaseCadServices::Kind m_kind;
		QPointer<ProjectView> m_project;
		QString m_attached;
		QLineEdit *m_subject = nullptr;
		QPlainTextEdit *m_text = nullptr;
		QPushButton *m_attach = nullptr;
		QLabel *m_attached_label = nullptr;
		QLabel *m_status = nullptr;
		QPushButton *m_send = nullptr;
};

#endif // ACCOUNTBUTTONS_H
