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
#ifndef PARTSDBSETTINGSDIALOG_H
#define PARTSDBSETTINGSDIALOG_H

#include "partsdatabase.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;

/**
	Where the parts database is (Brandon, 2026-12-13): a file on this
	computer or a shared one, or a PostgreSQL server and how to connect
	to it. The same settings as the General page of the configuration,
	at hand from the Master data tab.
*/
class PartsDbSettingsDialog : public QDialog
{
	Q_OBJECT

	public:
		explicit PartsDbSettingsDialog(QWidget *parent = nullptr);
			/// Keep what is shown in the settings
		void save();

	private:
		void whereChanged();

		QCheckBox *m_enabled = nullptr;
		QComboBox *m_where = nullptr;
		QLineEdit *m_path = nullptr;
		QPushButton *m_browse = nullptr;
		QPushButton *m_server_pb = nullptr;
		PartsDatabase::Server m_server;
};

#endif // PARTSDBSETTINGSDIALOG_H
