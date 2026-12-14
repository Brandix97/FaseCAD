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
#ifndef CABINETTERMINALROW_H
#define CABINETTERMINALROW_H

#include "cabinetitem.h"

#include <QCoreApplication>
#include <QList>
#include <QPointF>

class Element;
class TerminalStrip;

/**
	@brief A terminal strip of the schematic as a row of drawings on a
	cabinet folio (Brandon, 2026-12-14): the end bracket of the settings
	(TerminalParts) first, then a drawing for each terminal of the strip
	in its order -- one for the levels of a terminal of several levels --
	side by side, each from the DXF of its own part, their middles on one
	line. Each terminal's drawing names its symbol, so its model in 3D is
	its own part's; the end bracket carries its part itself.
*/
class CabinetTerminalRow
{
	Q_DECLARE_TR_FUNCTIONS(CabinetTerminalRow)

	public:
		struct Row {
				/// The drawings, the end bracket first
			QList<CabinetItem::Properties> items;
				/// Where each one goes, mm from the top left corner of
				/// the row
			QList<QPointF> positions;
				/// The whole row as one drawing, to follow the mouse
			CabinetItem::Properties outline;
				/// The terminals without a part: they get the one their
				/// drawing was made of, the default of their section and
				/// colour, when the row is put down
			QList<Element *> without_part;
				/// The name of the strip, as the project writes it
			QString name;
		};
			/// The row of @p strip; no items when it has no terminal
		static Row of(TerminalStrip *strip);
};

#endif // CABINETTERMINALROW_H
