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
#include "dxfimport.h"

#include <QHash>
#include <QVector>

#include <algorithm>

#include <QTransform>

QList<DxfImport::Piece> DxfImport::pieces(const QPainterPath &drawing,
										  double pixels_per_mm)
{
	QList<Piece> result;
	if (drawing.isEmpty() || pixels_per_mm <= 0) return result;

	const QPointF centre = drawing.boundingRect().center();
	QTransform transform;
	transform.scale(pixels_per_mm, pixels_per_mm);
	transform.translate(-centre.x(), -centre.y());

	for (QPolygonF polygon : drawing.toSubpathPolygons(transform)) {
			//Points repeated one after the other say nothing
		QPolygonF points;
		for (const QPointF &p : polygon) {
			if (points.isEmpty() || QLineF(points.last(), p).length() > 1e-6)
				points << p;
		}
		if (points.size() < 2) continue;
		Piece piece;
		if (points.size() > 3 && QLineF(points.first(), points.last()).length() < 1e-6) {
			points.removeLast();
			piece.closed = true;
		}
		piece.points = points;
		result << piece;
	}
	return chained(result);
}

/**
	@brief DxfImport::chained
	The open pieces of @p pieces joined end to end where exactly two of them
	meet (Brandon, 2026-11-29): a drawing of loose segments (most DXF files)
	becomes fewer polylines, quicker to draw, the same lines. A point where
	three or more meet is left as it is; a chain coming back to its start is
	closed.
*/
QList<DxfImport::Piece> DxfImport::chained(const QList<Piece> &pieces)
{
	using Key = QPair<qint64, qint64>;
	auto key = [](const QPointF &p) {
		return Key(qRound64(p.x() * 1000.0), qRound64(p.y() * 1000.0));
	};
		//The open pieces ending at each point
	QHash<Key, QList<int>> at;
	for (int i = 0 ; i < pieces.size() ; ++i) {
		const Piece &piece = pieces.at(i);
		if (piece.closed) continue;
		at[key(piece.points.first())] << i;
		at[key(piece.points.last())] << i;
	}
	QList<Piece> result;
	QVector<bool> used(pieces.size(), false);
		//The other piece ending at @p point, when exactly two do
	auto next = [&](const QPointF &point, int from) {
		const QList<int> &ends = at.value(key(point));
		if (ends.size() != 2) return -1;
		const int other = ends.at(0) == from ? ends.at(1) : ends.at(0);
		return (other == from || used.at(other)) ? -1 : other;
	};
	for (int i = 0 ; i < pieces.size() ; ++i) {
		if (used.at(i)) continue;
		const Piece &piece = pieces.at(i);
		used[i] = true;
		if (piece.closed) {
			result << piece;
			continue;
		}
		QPolygonF points = piece.points;
			//Forwards from its last point, then backwards from its first
		for (int direction = 0 ; direction < 2 ; ++direction) {
			int current = i;
			for (;;) {
				const QPointF end = direction == 0 ? points.last() : points.first();
				const int other = next(end, current);
				if (other < 0) break;
				used[other] = true;
				QPolygonF more = pieces.at(other).points;
				const bool starts_here = key(more.first()) == key(end);
				if (direction == 0) {
					if (!starts_here) std::reverse(more.begin(), more.end());
					points += more.mid(1);
				} else {
					if (starts_here) std::reverse(more.begin(), more.end());
					more.removeLast();
					points = more + points;
				}
				current = other;
			}
		}
		Piece joined;
		if (points.size() > 3 && key(points.first()) == key(points.last())) {
			points.removeLast();
			joined.closed = true;
		}
		joined.points = points;
		result << joined;
	}
	return result;
}
