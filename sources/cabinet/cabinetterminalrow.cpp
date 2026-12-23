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
#include "cabinetterminalrow.h"

#include "cabinetdevices.h"
#include "../TerminalStrip/physicalterminal.h"
#include "../TerminalStrip/realterminal.h"
#include "../TerminalStrip/terminalstrip.h"
#include "../partsdb/partslinks.h"
#include "../partsdb/terminalparts.h"
#include "../qetgraphicsitem/element.h"

namespace
{
		/// The drawing of @p parts, a box of a terminal block of 2.5 mm²
		/// when they have none
	CabinetItem::Properties drawingOf(const QString &parts)
	{
		CabinetItem::Properties properties;
		properties.kind = CabinetItem::Kind::Drawing;
		if (!CabinetDevices::drawingFromParts(parts, properties)) {
			QPainterPath outline;
			outline.addRect(QRectF(0, 0, 5.2, 45));
			properties.drawing = outline;
			properties.length = 5.2;
			properties.width = 45;
		}
		properties.kind = CabinetItem::Kind::Drawing;
		return properties;
	}

	QString encoded(const PartsPlacement::Key &key)
	{
		return PartsLinks::encode({{key.manufacturer, key.order_number, 1}});
	}
}

CabinetTerminalRow::Row CabinetTerminalRow::of(TerminalStrip *strip)
{
	Row row;
	if (!strip || !strip->physicalTerminalCount()) return row;

	const QString bracket_parts = encoded(TerminalParts::endBracket());
	CabinetItem::Properties bracket = drawingOf(bracket_parts);
	bracket.parts = bracket_parts;
	row.items << bracket;

	for (const auto &physical : strip->physicalTerminal())
	{
		if (!physical) continue;
			//The levels of a terminal are one block: the first of them
			//with a part stands for it
		Element *element = nullptr;
		QString parts;
		for (const auto &real : physical->realTerminals())
		{
			Element *each = real ? real->element() : nullptr;
			if (!each) continue;
			if (!element) element = each;
			const DiagramContext each_info = each->elementInformations();
			const QString own = each_info.value(PartsLinks::infoKey()).toString();
				//A terminal of several levels is one block: a part given
				//automatically to one level alone (a terminal of one level,
				//before its levels were grouped) does not stand for it,
				//the block of its levels does (Brandon, 2026-12-23)
			if (physical->realTerminalCount() > 1 && TerminalParts::isAutomatic(each_info)) {
				continue;
			}
			if (!own.trimmed().isEmpty()) {
				element = each;
				parts = own;
				break;
			}
		}
		if (parts.isEmpty()) {
				//Its default, of its section and colour
			const DiagramContext info = element ? element->elementInformations() : DiagramContext();
			parts = encoded(TerminalParts::defaultFor(
								info.value(RealTerminal::sectionInfoKey()).toString(),
								info.value(RealTerminal::colorInfoKey()).toString(),
								physical->realTerminalCount()));
		}
			//Those of its levels without a part get the one drawn
		for (const auto &real : physical->realTerminals()) {
			Element *each = real ? real->element() : nullptr;
			if (each && (each->elementInformations().value(PartsLinks::infoKey())
					.toString().trimmed().isEmpty()
					|| (physical->realTerminalCount() > 1
						&& TerminalParts::isAutomatic(each->elementInformations()))))
				row.without_part << each;
		}
		CabinetItem::Properties properties = drawingOf(parts);
		if (element) {
			properties.device = element->uuid();
			properties.device_label = element->actualLabel();
		}
			//The part it is drawn of, for its model in 3D whatever its
			//symbol says
		properties.parts = parts;
		row.items << properties;
	}

		//Side by side, their middles on one line
	qreal height = 0;
	for (const CabinetItem::Properties &item : std::as_const(row.items))
		height = qMax(height, item.width);
	qreal x = 0;
	QPainterPath all;
	for (const CabinetItem::Properties &item : std::as_const(row.items))
	{
		const QPointF at(x, (height - item.width) / 2);
		row.positions << at;
		all.addPath(item.drawing.translated(at));
		x += item.length;
	}
	row.outline.kind = CabinetItem::Kind::Drawing;
	row.outline.drawing = all;
	row.outline.length = x;
	row.outline.width = height;
	row.outline.source = tr("Terminal strip %1").arg(strip->name());
		//The strip, written once on the row in 2D and in 3D, without
		//the dash ("X1"; Brandon, 2026-12-14)
	row.name = strip->name().trimmed();
	while (row.name.startsWith(QLatin1Char('-'))) row.name.remove(0, 1);
	for (CabinetItem::Properties &item : row.items)
		item.row = row.name;
	return row;
}
