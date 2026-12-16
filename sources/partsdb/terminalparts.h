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
#ifndef TERMINALPARTS_H
#define TERMINALPARTS_H

#include "partsplacement.h"

#include <QList>
#include <QStringList>

class DiagramContext;
class Element;
class QUndoCommand;

/**
	@brief The parts a terminal gets by itself (Brandon, 2026-12-14): the
	terminal block of its cross-section and its colour, from a table the
	user sets (Devices › Terminals › Settings). The rows are the sections
	of one level (2.5 to 16 mm²) and the terminal blocks of 2, 3 and 4
	levels (2.5 mm² only), the columns the six colours; a section not in
	the table takes 2.5 mm², a colour not in it grey, and the terminals of
	several levels come in grey, blue and green-yellow only.

	A terminal placed without a part gets its default; one whose section,
	colour or levels change gets the new default, unless its part was
	chosen by hand: only no part, or a part of the table, is replaced.
	The cabinet puts the end bracket set here at the start of a row of
	terminal blocks.
*/
namespace TerminalParts
{
		/// The rows of the table: "2.5" ... "16", then "2L", "3L", "4L"
	QStringList rows();
		/// The colour codes of @p row: GY, BU, GNYE, RD, BK, BG, or the
		/// grey only for a row of several levels (Brandon, 2026-12-16)
	QStringList colours(const QString &row = QString());
		/// The blue and green-yellow cells of several levels forgotten:
		/// those parts are no more (2026-12-16)
	void forgetLevelColours();
		/// The default of a cell: unless the user chose, EX-TB-<row>-<code>
	PartsPlacement::Key defaultPart(const QString &row, const QString &code);
	void setDefaultPart(const QString &row, const QString &code,
						const QString &manufacturer, const QString &order_number);
		/// The end bracket, EX-TB-END unless the user chose
	PartsPlacement::Key endBracket();
	void setEndBracket(const QString &manufacturer, const QString &order_number);

		/// The default of a terminal of cross-section @p section ("2.5",
		/// a comma taken too), colour @p color (a TerminalColor spec) and
		/// @p levels levels
	PartsPlacement::Key defaultFor(const QString &section, const QString &color,
								   int levels);
		/// Whether the parts of @p info are none or one of the table
	bool isAutomatic(const DiagramContext &info);
		/// @p info of a terminal of @p levels levels with the default of
		/// its section and colour, when its part is automatic and that
		/// default is in the parts database. @return whether it changed
	bool updateInfo(DiagramContext &info, int levels);

		/// Whether @p element is a terminal symbol
	bool isTerminal(const Element *element);
		/// The levels of the terminal @p element is one of, 1 alone
	int levelsOf(const Element *element);
		/// @p element, a terminal placed without a part, gets its default,
		/// as a child of @p parent
	void giveDefault(Element *element, QUndoCommand *parent);
		/// @p elements get the default of their section, colour and
		/// levels (@p levels, or those of their terminal with 0) where
		/// their part is automatic, as children of @p parent
	void applyDefaults(const QList<Element *> &elements, QUndoCommand *parent,
					   int levels = 0);
}

#endif // TERMINALPARTS_H
