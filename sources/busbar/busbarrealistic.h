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
#ifndef BUSBARREALISTIC_H
#define BUSBARREALISTIC_H

#include <QRectF>

class QPainter;
class QetGraphicsTableItem;

/**
	@brief The BusbarRealistic namespace draws the busbar summary, style
	realistic (Brandon, 2026-12-06): for each busbar its copper bars, one
	per phase, and each tap going down from its phase to the device, its
	terminal, the section of the wire and the phase. A row of the summary
	(BusbarSummary::query()) is a column of the drawing: a table showing
	rows n to m draws the taps n to m, so a summary which does not fit goes
	on in the next table, on the next folio, as the table style does.
	The copper and the colours of the phases are drawn as they are in a
	dark view (DarkImageRendering::paintAsIs).
*/
namespace BusbarRealistic
{
		/// The width of one tap
	int columnWidth();
		/// The room of the names of the phases, at the left
	int labelWidth();
		/// The height of the drawing
	int height();
		/// How many taps a drawing of @p width holds
	int columnsIn(int width);
	void paint(const QetGraphicsTableItem *table, QPainter *painter, const QRectF &rect);
		/// The text of a busbar's part, "Cu 30×10 mm · 1000 mm · 400 A",
		/// kept until forget()
	QString partText(const QetGraphicsTableItem *table, const QString &busbar);
		/// The project changed: read the parts again
	void forget();
}

#endif // BUSBARREALISTIC_H
