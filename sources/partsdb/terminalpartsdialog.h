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
#ifndef TERMINALPARTSDIALOG_H
#define TERMINALPARTSDIALOG_H

#include "partsplacement.h"

#include <QDialog>
#include <QHash>

class QLineEdit;
class QTableWidget;

/**
	@brief The default terminal blocks (Brandon, 2026-12-14): a table of
	the sections of one level and the terminals of 2, 3 and 4 levels by
	the six colours, each cell the part a terminal of them gets by itself
	(TerminalParts), changed by clicking it; and the end bracket. From
	Devices › Terminals › Settings.
*/
class TerminalPartsDialog : public QDialog
{
	Q_OBJECT

	public:
		explicit TerminalPartsDialog(QWidget *parent = nullptr);
			/// The part shown in the cell of @p row and @p code
		PartsPlacement::Key part(const QString &row, const QString &code) const;
		void setPart(const QString &row, const QString &code, const PartsPlacement::Key &key);
		PartsPlacement::Key endBracket() const {return m_bracket;}
		void setEndBracket(const PartsPlacement::Key &key);
		QTableWidget *table() const {return m_table;}
			/// Keep what is shown in the settings
		void save();

	private:
		void chooseCell(int row, int column);
		bool pick(const QString &purpose, PartsPlacement::Key *key);

		QTableWidget *m_table = nullptr;
		QLineEdit *m_bracket_shown = nullptr;
		QHash<QString, PartsPlacement::Key> m_parts;
		PartsPlacement::Key m_bracket;
};

#endif // TERMINALPARTSDIALOG_H
