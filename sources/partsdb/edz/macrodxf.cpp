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
#include "macrodxf.h"

#include <QList>
#include <QPointF>
#include <QStringList>
#include <QXmlStreamReader>

#include <cmath>

namespace {

struct Arc {
	QPointF center;
	double radius = 0;
	double start = 0;	///< radians, anticlockwise, y up
	double end = 0;		///< same as start: a whole circle
};

QList<QPointF> points(const QStringView &value)
{
	QList<QPointF> result;
	const QList<QStringView> parts = value.split(u';', Qt::SkipEmptyParts);
	for (const QStringView &part : parts) {
		const QList<QStringView> xy = part.split(u'/');
		if (xy.size() < 2) continue;
		bool ok_x = false, ok_y = false;
		const double x = xy.at(0).toDouble(&ok_x);
		const double y = xy.at(1).toDouble(&ok_y);
		if (ok_x && ok_y) result << QPointF(x, y);
	}
	return result;
}

QByteArray fmt(double value)
{
	QByteArray text = QByteArray::number(value, 'f', 6);
	while (text.endsWith('0')) text.chop(1);
	if (text.endsWith('.')) text.chop(1);
	if (text == "-0") text = "0";
	return text;
}

}

MacroDxf::Result MacroDxf::fromMacro(const QByteArray &xml)
{
	Result result;
	QList<QPair<QPointF, QPointF>> lines;
	QList<QList<QPointF>> polylines;
	QList<Arc> arcs;

	QXmlStreamReader reader(xml);
	bool inside = false;	// in the first panel layout variant
	bool done = false;
	while (!reader.atEnd() && !done) {
		reader.readNext();
		if (reader.isStartElement()) {
			const QStringView name = reader.name();
			const QXmlStreamAttributes attributes = reader.attributes();
			if (name == u"MacroVariant") {
				inside = attributes.value(u"DocumentType") == u"8";
			} else if (!inside) {
				continue;
			} else if (name == u"S31x5") {
				const QList<QPointF> a = points(attributes.value(u"A531"));
				const QList<QPointF> b = points(attributes.value(u"A532"));
				if (!a.isEmpty() && !b.isEmpty() && a.first() != b.first())
					lines.append({a.first(), b.first()});
			} else if (name == u"S34x5") {
				const QList<QPointF> pts = points(attributes.value(u"A621"));
				if (pts.size() >= 2) polylines << pts;
			} else if (name == u"S32x5") {
				const QList<QPointF> c = points(attributes.value(u"A555"));
				const QList<QPointF> r = points(attributes.value(u"A556"));
				if (c.isEmpty() || r.isEmpty() || r.first().x() <= 0) continue;
				Arc arc;
				arc.center = c.first();
				arc.radius = r.first().x();
				arc.start = attributes.value(u"A553").toDouble();
				arc.end = attributes.value(u"A554").toDouble();
				arcs << arc;
			} else if (name == u"S30x5") {
				++result.texts;
			}
		} else if (reader.isEndElement() && reader.name() == u"MacroVariant") {
				// The first panel layout is the front view
			if (inside && (!lines.isEmpty() || !polylines.isEmpty() || !arcs.isEmpty()))
				done = true;
			inside = false;
		}
	}
	if (lines.isEmpty() && polylines.isEmpty() && arcs.isEmpty()) {
		return result;
	}

		// Bounds of what is drawn
	double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
	auto grow = [&](const QPointF &p) {
		x0 = std::min(x0, p.x()); y0 = std::min(y0, p.y());
		x1 = std::max(x1, p.x()); y1 = std::max(y1, p.y());
	};
	for (const auto &line : lines) { grow(line.first); grow(line.second); }
	for (const auto &pts : polylines) for (const QPointF &p : pts) grow(p);
	for (const Arc &arc : arcs) {
		double sweep = arc.end - arc.start;
		if (std::abs(sweep) < 1e-9) sweep = 2 * M_PI;
		while (sweep < 0) sweep += 2 * M_PI;
		for (int i = 0 ; i <= 32 ; ++i) {
			const double a = arc.start + sweep * i / 32;
			grow(arc.center + QPointF(arc.radius * std::cos(a), arc.radius * std::sin(a)));
		}
	}
	const QPointF origin(x0, y0);

	QList<QByteArray> rows = {
		"0", "SECTION", "2", "HEADER",
		"9", "$ACADVER", "1", "AC1009",
		"9", "$INSUNITS", "70", "4",
		"9", "$EXTMIN", "10", "0", "20", "0", "30", "0",
		"9", "$EXTMAX", "10", fmt(x1 - x0), "20", fmt(y1 - y0), "30", "0",
		"0", "ENDSEC",
		"0", "SECTION", "2", "TABLES",
		"0", "TABLE", "2", "LAYER", "70", "1",
		"0", "LAYER", "2", "FRONT", "70", "0", "62", "7", "6", "CONTINUOUS",
		"0", "ENDTAB", "0", "ENDSEC",
		"0", "SECTION", "2", "ENTITIES"};
	for (const auto &line : lines) {
		const QPointF a = line.first - origin, b = line.second - origin;
		rows << "0" << "LINE" << "8" << "FRONT"
			 << "10" << fmt(a.x()) << "20" << fmt(a.y()) << "30" << "0"
			 << "11" << fmt(b.x()) << "21" << fmt(b.y()) << "31" << "0";
	}
	for (const auto &pts : polylines) {
		rows << "0" << "POLYLINE" << "8" << "FRONT" << "66" << "1"
			 << "10" << "0" << "20" << "0" << "30" << "0" << "70" << "0";
		for (const QPointF &p : pts) {
			const QPointF q = p - origin;
			rows << "0" << "VERTEX" << "8" << "FRONT"
				 << "10" << fmt(q.x()) << "20" << fmt(q.y()) << "30" << "0";
		}
		rows << "0" << "SEQEND" << "8" << "FRONT";
	}
	for (const Arc &arc : arcs) {
		const QPointF c = arc.center - origin;
		if (std::abs(arc.end - arc.start) < 1e-9) {
			rows << "0" << "CIRCLE" << "8" << "FRONT"
				 << "10" << fmt(c.x()) << "20" << fmt(c.y()) << "30" << "0"
				 << "40" << fmt(arc.radius);
		} else {
			rows << "0" << "ARC" << "8" << "FRONT"
				 << "10" << fmt(c.x()) << "20" << fmt(c.y()) << "30" << "0"
				 << "40" << fmt(arc.radius)
				 << "50" << fmt(arc.start * 180.0 / M_PI)
				 << "51" << fmt(arc.end * 180.0 / M_PI);
		}
	}
	rows << "0" << "ENDSEC" << "0" << "EOF";

	for (const QByteArray &row : rows) {
		result.dxf += row;
		result.dxf += "\r\n";
	}
	result.ok = true;
	result.lines = int(lines.size());
	result.polylines = int(polylines.size());
	result.arcs = int(arcs.size());
	result.size = QSizeF(x1 - x0, y1 - y0);
	return result;
}
