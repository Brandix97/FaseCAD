/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef NEXTFREELABEL_H
#define NEXTFREELABEL_H

#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace NextFreeLabel
{
	/**
		@brief labels
		The next @p count labels made of @p prefix and a number that none
		of @p used carries: after the highest in use, or from the lowest
		gap with @p fill_gaps. Only a label that is the prefix and a
		number counts ("-K1" and "-K1.2" use 1; "-KA1" and "-K" nothing),
		case ignored, as the engineer reads labels. Header-only so a test
		needs nothing else.
	*/
	inline QStringList labels(const QStringList &used, const QString &prefix,
				  int count = 1, bool fill_gaps = false)
	{
		const QRegularExpression pattern(
			QStringLiteral("^") + QRegularExpression::escape(prefix)
				+ QStringLiteral("(\\d+)(?!\\d)"),
			QRegularExpression::CaseInsensitiveOption);
		QSet<qint64> numbers;
		qint64 highest = 0;
		for (const QString &label : used) {
			const QRegularExpressionMatch m = pattern.match(label.trimmed());
			if (!m.hasMatch()) continue;
			const qint64 n = m.captured(1).toLongLong();
			numbers.insert(n);
			highest = qMax(highest, n);
		}
		count = qBound(1, count, 500);
		QStringList out;
		for (qint64 n = fill_gaps ? 1 : highest + 1 ; out.size() < count ; ++n)
			if (!numbers.contains(n)) out << prefix + QString::number(n);
		return out;
	}
}

#endif // NEXTFREELABEL_H
