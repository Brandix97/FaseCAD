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
#include "terminalparts.h"

#include "partsdatabase.h"
#include "partslinks.h"
#include "../TerminalStrip/physicalterminal.h"
#include "../TerminalStrip/realterminal.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminalelement.h"
#include "../terminals/faseterminal.h"
#include "../undocommand/changeelementinformationcommand.h"

#include <QSettings>

namespace
{
	QString cellKey(const QString &row, const QString &code)
	{
		return QStringLiteral("parts-database/default-terminal/%1-%2").arg(row, code);
	}

	PartsPlacement::Key read(const QString &key, const QString &order)
	{
		QSettings settings;
		PartsPlacement::Key part;
		part.manufacturer = settings.value(key + QStringLiteral("/manufacturer"),
										   QStringLiteral("FaseCAD")).toString();
		part.order_number = settings.value(key + QStringLiteral("/order-number"),
										   order).toString();
		return part;
	}

	void write(const QString &key, const QString &manufacturer, const QString &order)
	{
		QSettings settings;
		settings.setValue(key + QStringLiteral("/manufacturer"), manufacturer);
		settings.setValue(key + QStringLiteral("/order-number"), order);
	}

	bool same(const PartsLinks::Link &link, const PartsPlacement::Key &key)
	{
		return link.manufacturer.compare(key.manufacturer, Qt::CaseInsensitive) == 0
				&& link.order_number.compare(key.order_number, Qt::CaseInsensitive) == 0;
	}

		/// Whether the part of @p key is in the parts database in use
	bool exists(const PartsPlacement::Key &key)
	{
		if (!PartsDatabase::isAvailable() || key.order_number.isEmpty()) return false;
		PartsDatabase database;
		return database.openWithCopies()
				&& database.findPart(key.manufacturer, key.order_number) > 0;
	}
}

QStringList TerminalParts::rows()
{
	return {QStringLiteral("2.5"), QStringLiteral("4"), QStringLiteral("6"),
			QStringLiteral("10"), QStringLiteral("16"), QStringLiteral("2L"),
			QStringLiteral("3L"), QStringLiteral("4L")};
}

QStringList TerminalParts::colours(const QString &row)
{
	if (row.endsWith(QLatin1Char('L')))
		return {QStringLiteral("GY")}; //Grey only (Brandon, 2026-12-16)
	return {QStringLiteral("GY"), QStringLiteral("BU"), QStringLiteral("GNYE"),
			QStringLiteral("RD"), QStringLiteral("BK"), QStringLiteral("BG")};
}

void TerminalParts::forgetLevelColours()
{
	QSettings settings;
	for (const QString &row : {QStringLiteral("2L"), QStringLiteral("3L"), QStringLiteral("4L")})
		for (const QString &code : {QStringLiteral("BU"), QStringLiteral("GNYE")})
			settings.remove(cellKey(row, code));
}

PartsPlacement::Key TerminalParts::defaultPart(const QString &row, const QString &code)
{
	return read(cellKey(row, code), QStringLiteral("EX-TB-%1-%2").arg(row, code));
}

void TerminalParts::setDefaultPart(const QString &row, const QString &code,
								   const QString &manufacturer, const QString &order_number)
{
	write(cellKey(row, code), manufacturer, order_number);
}

PartsPlacement::Key TerminalParts::endBracket()
{
	return read(QStringLiteral("parts-database/default-end-bracket"), QStringLiteral("EX-TB-END"));
}

void TerminalParts::setEndBracket(const QString &manufacturer, const QString &order_number)
{
	write(QStringLiteral("parts-database/default-end-bracket"), manufacturer, order_number);
}

PartsPlacement::Key TerminalParts::defaultFor(const QString &section, const QString &color,
											  int levels)
{
	QString code = FaseTerminal::colorCode(color);
	if (levels > 1) {
		const QString row = QStringLiteral("%1L").arg(qBound(2, levels, 4));
		if (!colours(row).contains(code)) code = QStringLiteral("GY");
		return defaultPart(row, code);
	}
	if (!colours().contains(code)) code = QStringLiteral("GY");
	bool ok = false;
	const double value = QString(section).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
	QString row = QStringLiteral("2.5");
	for (const QString &each : rows())
		if (ok && !each.endsWith(QLatin1Char('L')) && qFuzzyCompare(each.toDouble(), value))
			row = each;
	return defaultPart(row, code);
}

bool TerminalParts::isAutomatic(const DiagramContext &info)
{
	const QList<PartsLinks::Link> links = PartsLinks::decode(
				info.value(PartsLinks::infoKey()).toString());
	if (links.isEmpty()) return true;
	if (links.size() != 1) return false;
	for (const QString &row : rows())
		for (const QString &code : colours(row))
			if (same(links.first(), defaultPart(row, code))) return true;
	return false;
}

bool TerminalParts::updateInfo(DiagramContext &info, int levels)
{
	if (!isAutomatic(info)) return false;
	const PartsPlacement::Key key = defaultFor(
				info.value(RealTerminal::sectionInfoKey()).toString(),
				info.value(RealTerminal::colorInfoKey()).toString(), levels);
	const QList<PartsLinks::Link> links = PartsLinks::decode(
				info.value(PartsLinks::infoKey()).toString());
	if (links.size() == 1 && same(links.first(), key)) return false;
	if (!exists(key)) return false;
	const DiagramContext after = PartsPlacement::withPart(info, key, true, true);
	if (after == info) return false;
	info = after;
	return true;
}

bool TerminalParts::isTerminal(const Element *element)
{
	return element && element->elementData().m_type == ElementData::Terminal;
}

int TerminalParts::levelsOf(const Element *element)
{
	auto *terminal = qobject_cast<const TerminalElement *>(element);
	const auto real = terminal ? terminal->realTerminal() : QSharedPointer<RealTerminal>();
	return real && real->physicalTerminal()
			? qMax(1, real->physicalTerminal()->realTerminalCount()) : 1;
}

void TerminalParts::giveDefault(Element *element, QUndoCommand *parent)
{
	if (!isTerminal(element)) return;
	const DiagramContext before = element->elementInformations();
	if (!before.value(PartsLinks::infoKey()).toString().trimmed().isEmpty()) return;
	DiagramContext after = before;
		//A terminal placed without section or colour is a grey one of
		//2.5 mm² (Brandon, 2026-12-17)
	if (after.value(RealTerminal::sectionInfoKey()).toString().isEmpty())
		after.addValue(RealTerminal::sectionInfoKey(), QStringLiteral("2.5"));
	if (after.value(RealTerminal::colorInfoKey()).toString().isEmpty()) {
		for (const FaseTerminal::ColorChoice &choice : FaseTerminal::colorChoices())
			if (choice.code == QLatin1String("GY"))
				after.addValue(RealTerminal::colorInfoKey(), choice.spec);
	}
	updateInfo(after, 1);
	if (after != before)
		new ChangeElementInformationCommand(element, before, after, parent);
}

void TerminalParts::applyDefaults(const QList<Element *> &elements, QUndoCommand *parent,
								  int levels)
{
	for (Element *element : elements)
	{
		if (!isTerminal(element)) continue;
		const DiagramContext before = element->elementInformations();
		DiagramContext after = before;
		if (updateInfo(after, levels > 0 ? levels : levelsOf(element)))
			new ChangeElementInformationCommand(element, before, after, parent);
	}
}
