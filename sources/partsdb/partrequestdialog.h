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
#ifndef PARTREQUESTDIALOG_H
#define PARTREQUESTDIALOG_H

#include <QDialog>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

/**
	Ask the FaseCAD team to put a device into the official parts catalog
	(Brandon, 2026-12-29): its manufacturer and order number, a link and a
	comment. The server sends it to the team by email, as it does a bug
	report (FaseCadServices::send()).
*/
class PartRequestDialog : public QDialog
{
	Q_OBJECT

	public:
			/// @p manufacturer and @p article: what is written in the
			/// filters of the catalog, to begin with
		explicit PartRequestDialog(const QString &manufacturer = QString(),
								   const QString &article = QString(),
								   QWidget *parent = nullptr);
		void send();

	signals:
			/// The server took it
		void requested();

	private:
		bool isComplete() const;

		QLineEdit *m_manufacturer = nullptr;
		QLineEdit *m_article = nullptr;
		QLineEdit *m_link = nullptr;
		QPlainTextEdit *m_comments = nullptr;
		QLabel *m_status = nullptr;
		QPushButton *m_send = nullptr;
			/// Its message is on the way: the answer is for this window
		bool m_sending = false;
};

#endif // PARTREQUESTDIALOG_H
