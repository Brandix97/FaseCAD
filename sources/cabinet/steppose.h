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
#ifndef STEPPOSE_H
#define STEPPOSE_H

#include <QMatrix4x4>
#include <QString>
#include <QStringList>
#include <QVector3D>

/**
	How the STEP model of a part stands in the cabinet, set by hand in the
	parts manager (Brandon, 2026-12-02): its axes turned, and its origin
	moved, mm. Cabinet axes: X to the right, Y up, Z out of the plate. Not
	set, the model is turned the way its size best matches the drawing.
*/
struct StepPose
{
	bool set = false;
	QMatrix4x4 turn;
	QVector3D move;

	bool operator==(const StepPose &other) const
	{return set == other.set && (!set || (turn == other.turn && move == other.move));}

		/// The cabinet axis @p row of the model: 1 to 3 for its X, Y and
		/// Z, negative when it goes the other way
	int axis(int row) const
	{
		int best = 0;
		for (int i = 1 ; i < 3 ; ++i)
			if (qAbs(turn(row, i)) > qAbs(turn(row, best))) best = i;
		return turn(row, best) < 0 ? -(best + 1) : best + 1;
	}

		/// The width and the height of the cabinet along the axes
		/// @p width and @p height of the model, which must differ
	void setAxes(int width, int height)
	{
		QVector3D x, y;
		x[qAbs(width) - 1] = width < 0 ? -1 : 1;
		y[qAbs(height) - 1] = height < 0 ? -1 : 1;
		const QVector3D z = QVector3D::crossProduct(x, y);
		turn = QMatrix4x4(x.x(), x.y(), x.z(), 0,
						  y.x(), y.y(), y.z(), 0,
						  z.x(), z.y(), z.z(), 0,
						  0, 0, 0, 1);
	}

		/// A quarter turn around the axis @p axis (0 to 2) of the cabinet
	void quarterTurn(int axis, bool backwards)
	{
		QVector3D around;
		around[axis] = 1;
		QMatrix4x4 quarter;
		quarter.rotate(backwards ? -90.0f : 90.0f, around);
		turn = quarter * turn;
		for (int row = 0 ; row < 3 ; ++row)
			for (int column = 0 ; column < 3 ; ++column)
				turn(row, column) = float(qRound(turn(row, column)));
	}

		/// Empty when not set
	QString toString() const
	{
		if (!set) return QString();
		return QStringLiteral("%1 %2 %3 %4 %5").arg(axis(0)).arg(axis(1))
				.arg(double(move.x())).arg(double(move.y())).arg(double(move.z()));
	}

	static StepPose fromString(const QString &text)
	{
		StepPose pose;
		const QStringList values = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
		if (values.size() != 5) return pose;
		const int width = values.at(0).toInt();
		const int height = values.at(1).toInt();
		if (qAbs(width) < 1 || qAbs(width) > 3 || qAbs(height) < 1 || qAbs(height) > 3
				|| qAbs(width) == qAbs(height))
			return pose;
		pose.set = true;
		pose.setAxes(width, height);
		pose.move = QVector3D(values.at(2).toFloat(), values.at(3).toFloat(), values.at(4).toFloat());
		return pose;
	}
};

#endif // STEPPOSE_H
