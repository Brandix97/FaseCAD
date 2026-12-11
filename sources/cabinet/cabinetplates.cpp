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
#include "cabinetplates.h"

#include "cabinetcommands.h"
#include "cabinetdevices.h"
#include "cabinetitem.h"
#include "../autoNum/elementautonumschemecommand.h"
#include "../devicenaming.h"
#include "../diagram.h"
#include "../diagramevent/diagrameventaddcabinetitem.h"
#include "../qetproject.h"

#include <QCoreApplication>
#include <QDomElement>
#include <QGraphicsItem>
#include <QPointer>

#include <algorithm>

namespace
{
		/// Each mounting plate of @p project: its uuid, its enclosure and
		/// its sheet; the one a tool still moves left out
	template <typename Visitor>
	void eachPlate(QETProject *project, Visitor visit)
	{
		if (!project) return;
		for (Diagram *folio : CabinetDevices::cabinetFolios(project))
		{
			if (folio->isLoaded())
			{
				const CabinetItem *preview = nullptr;
				if (auto *tool = qobject_cast<DiagramEventAddCabinetItem *>(folio->eventInterface()))
					preview = tool->preview();
				for (QGraphicsItem *item : folio->items()) {
					auto *part = qgraphicsitem_cast<CabinetItem *>(item);
					if (part && part != preview && part->kind() == CabinetItem::Kind::MountingPlate)
						visit(folio, part->uuid(), part->properties().enclosure);
				}
				continue;
			}
			const QDomNodeList items = folio->deferredXml().elementsByTagName(QStringLiteral("cabinet_item"));
			for (int i = 0 ; i < items.size() ; ++i) {
				const QDomElement item = items.at(i).toElement();
				if (item.attribute(QStringLiteral("kind")) == QLatin1String("mounting_plate"))
					visit(folio, QUuid(item.attribute(QStringLiteral("uuid"))),
						  item.attribute(QStringLiteral("enclosure")));
			}
		}
	}
}

QList<CabinetPlates::Cabinet> CabinetPlates::cabinets(QETProject *project)
{
	QList<Cabinet> result;
	eachPlate(project, [&result](Diagram *folio, const QUuid &uuid, const QString &enclosure) {
		if (enclosure.isEmpty()) return;
		Cabinet cabinet;
		cabinet.plate = uuid;
		cabinet.folio = folio->uuid();
		cabinet.enclosure = CabinetEnclosure::Enclosure::fromString(enclosure);
		if (cabinet.enclosure.hasModel()) result << cabinet;
	});
	std::stable_sort(result.begin(), result.end(), [](const Cabinet &a, const Cabinet &b) {
		return QString::compare(a.enclosure.label, b.enclosure.label, Qt::CaseInsensitive) < 0;
	});
	return result;
}

CabinetPlates::Cabinet CabinetPlates::cabinetOf(QETProject *project, const QUuid &plate)
{
	for (const Cabinet &cabinet : cabinets(project))
	{
		if (cabinet.plate == plate) return cabinet;
		for (const CabinetEnclosure::OtherPlate &other : cabinet.enclosure.others)
			if (other.item == plate) return cabinet;
	}
	return Cabinet();
}

QHash<QUuid, CabinetPlates::Place> CabinetPlates::places(QETProject *project)
{
	QHash<QUuid, Place> result;
	eachPlate(project, [&result, project](Diagram *folio, const QUuid &uuid, const QString &) {
		Place place;
		place.folio = folio->uuid();
		place.folio_number = project->folioIndex(folio) + 1;
		result.insert(uuid, place);
	});
	return result;
}

CabinetItem *CabinetPlates::plateItem(QETProject *project, const QUuid &uuid, bool build)
{
	if (!project || uuid.isNull()) return nullptr;
	Diagram *holder = nullptr;
	eachPlate(project, [&](Diagram *folio, const QUuid &plate, const QString &) {
		if (plate == uuid && !holder) holder = folio;
	});
	if (!holder || (!holder->isLoaded() && !build)) return nullptr;
	holder->ensureLoaded();
	for (QGraphicsItem *item : holder->items()) {
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (part && part->uuid() == uuid) return part;
	}
	return nullptr;
}

QSet<QString> CabinetPlates::labels(QETProject *project)
{
	QSet<QString> result;
	for (const Cabinet &cabinet : cabinets(project))
		if (!cabinet.enclosure.label.isEmpty()) result.insert(cabinet.enclosure.label);
	return result;
}

QString CabinetPlates::nextLabel(QETProject *project)
{
		//The cabinets' own labels are among those held
	return DeviceNaming::nextLabel(QStringLiteral("-U"),
								   ElementAutoNumSchemeCommand::labelsHeldBesides(project, nullptr));
}

QString CabinetPlates::plateText(const CabinetEnclosure::Enclosure &enclosure, const QString &name)
{
	QStringList parts{enclosure.label.trimmed(), name.trimmed()};
	parts.removeAll(QString());
	return parts.join(QStringLiteral(" · "));
}

bool CabinetPlates::take(QETProject *project, const Cabinet &cabinet, int index, const QUuid &plate)
{
	if (index < 0 || index >= cabinet.enclosure.others.size() || plate.isNull()
			|| !cabinetOf(project, plate).isNull()) return false;
	CabinetEnclosure::Enclosure enclosure = cabinet.enclosure;
	enclosure.others[index].item = plate;
	return change(project, cabinet, enclosure,
				  QCoreApplication::translate("CabinetPlates", "Place a mounting plate"));
}

int CabinetPlates::takeBySize(QETProject *project, QUndoCommand *parent)
{
	const QList<Cabinet> all = cabinets(project);
	const QHash<QUuid, Place> drawn = places(project);
	QList<CabinetItem *> free;
	for (auto it = drawn.constBegin() ; it != drawn.constEnd() ; ++it)
	{
		if (!cabinetOf(project, it.key()).isNull()) continue;
		CabinetItem *item = plateItem(project, it.key(), !all.isEmpty());
		if (item && item->properties().enclosure.isEmpty()) free << item;
	}
	auto sameSize = [](const CabinetEnclosure::OtherPlate &other, CabinetItem *item) {
		const QSizeF size = item->sizeMm();
		return (qAbs(size.width() - other.width) < 0.6 && qAbs(size.height() - other.height) < 0.6)
			|| (qAbs(size.width() - other.height) < 0.6 && qAbs(size.height() - other.width) < 0.6);
	};
	auto missing = [&drawn](const CabinetEnclosure::OtherPlate &other) {
		return other.width > 0 && (other.item.isNull() || !drawn.contains(other.item));
	};
	int taken = 0;
	for (const Cabinet &cabinet : all)
	{
		CabinetEnclosure::Enclosure enclosure = cabinet.enclosure;
		int here = 0;
		for (int i = 0 ; i < enclosure.others.size() ; ++i)
		{
			if (!missing(cabinet.enclosure.others.at(i))) continue;
			CabinetItem *match = nullptr;
			int items = 0;
			for (CabinetItem *item : std::as_const(free))
				if (sameSize(cabinet.enclosure.others.at(i), item)) {match = item; ++items;}
			int wanted = 0;
			if (match)
				for (const Cabinet &each : all)
					for (const CabinetEnclosure::OtherPlate &other : each.enclosure.others)
						if (missing(other) && sameSize(other, match)) ++wanted;
			if (items != 1 || wanted != 1) continue;
			enclosure.others[i].item = match->uuid();
			++here;
		}
		if (here && change(project, cabinet, enclosure,
						   QCoreApplication::translate("CabinetPlates", "Place a mounting plate"),
						   parent))
			taken += here;
	}
	return taken;
}

bool CabinetPlates::change(QETProject *project, const Cabinet &cabinet,
						   const CabinetEnclosure::Enclosure &enclosure, const QString &text,
						   QUndoCommand *parent)
{
	CabinetItem *item = plateItem(project, cabinet.plate, true);
	auto *folio = item ? qobject_cast<Diagram *>(item->scene()) : nullptr;
	if (!folio || folio->isReadOnly()) return false;
	CabinetItem::Properties properties = item->properties();
	properties.enclosure = enclosure.toString();
	QList<QPair<CabinetItem *, CabinetItem::Properties>> changes;
	if (properties != item->properties()) changes << qMakePair(item, properties);
		//What the other plates are called, written on them
	for (const CabinetEnclosure::OtherPlate &other : enclosure.others)
	{
		CabinetItem *plate = plateItem(project, other.item, true);
		if (!plate) continue;
		CabinetItem::Properties named = plate->properties();
		named.plate_label = plateText(enclosure, other.front && other.name.isEmpty()
				? QCoreApplication::translate("CabinetPlates", "Front panel") : other.name);
		if (named != plate->properties()) changes << qMakePair(plate, named);
	}
		//A plate no longer one of the others: its name goes
	for (const CabinetEnclosure::OtherPlate &old : cabinet.enclosure.others)
	{
		if (old.item.isNull()) continue;
		bool still = false;
		for (const CabinetEnclosure::OtherPlate &other : enclosure.others)
			if (other.item == old.item) still = true;
		if (still) continue;
		CabinetItem *plate = plateItem(project, old.item, true);
		if (!plate || plate->properties().plate_label.isEmpty()) continue;
		CabinetItem::Properties named = plate->properties();
		named.plate_label.clear();
		changes << qMakePair(plate, named);
	}
		//Every folio changed must be writable, or nothing is done
	for (const auto &each : std::as_const(changes)) {
		auto *on = qobject_cast<Diagram *>(each.first->scene());
		if (!on || on->isReadOnly()) return false;
	}
	if (changes.isEmpty()) return true;
	if (parent) {
			//Done now, where the user is (no jump to the cabinet sheet),
			//not again when the parent is pushed
		for (const auto &each : std::as_const(changes)) {
			auto *command = new ChangeCabinetItemCommand(each.first, each.second, parent);
			each.first->setProperties(each.second);
			command->setDone();
		}
		return true;
	}
	folio->undoStack().beginMacro(text);
	for (const auto &each : std::as_const(changes))
		folio->undoStack().push(new ChangeCabinetItemCommand(each.first, each.second));
	folio->undoStack().endMacro();
	return true;
}

bool CabinetPlates::place(const Cabinet &cabinet, int index, Diagram *folio)
{
	QETProject *project = folio ? folio->project() : nullptr;
	if (!project || folio->isReadOnly() || !folio->isCabinetFolio()
			|| index < 0 || index >= cabinet.enclosure.others.size()) return false;
	const CabinetEnclosure::OtherPlate other = cabinet.enclosure.others.at(index);
	CabinetItem::Properties properties;
	properties.kind = CabinetItem::Kind::MountingPlate;
	properties.length = other.width > 0 ? other.width : 500;
	properties.width = other.height > 0 ? other.height : 700;
	const QSet<QUuid> before = [project]() {
		const QList<QUuid> list = places(project).keys();
		return QSet<QUuid>(list.begin(), list.end());
	}();
	auto *tool = new DiagramEventAddCabinetItem(folio, properties);
	QPointer<QETProject> kept(project);
	const QUuid main = cabinet.plate;
	const QString node = other.node;
	QObject::connect(tool, &DiagramEventInterface::finish, project, [kept, tool, before, main, node]() {
		if (!kept || tool->ending() != DiagramEventAddCabinetItem::Ending::Placed) return;
		QUuid placed;
		const QList<QUuid> now = places(kept).keys();
		for (const QUuid &uuid : now)
			if (!before.contains(uuid)) placed = uuid;
		const Cabinet current = cabinetOf(kept, main);
		if (placed.isNull() || current.isNull()) return;
		CabinetEnclosure::Enclosure enclosure = current.enclosure;
		for (CabinetEnclosure::OtherPlate &each : enclosure.others)
			if (each.node == node) each.item = placed;
		change(kept, current, enclosure, QCoreApplication::translate("CabinetPlates", "Place a mounting plate"));
	});
		//After: the folio deletes the tool when it finishes
	folio->setEventInterface(tool);
	return true;
}

QList<CabinetPlates::FrontDevice> CabinetPlates::frontDevices(QETProject *project,
															 const Cabinet &cabinet, int index)
{
	QList<FrontDevice> result;
	if (index < 0 || index >= cabinet.enclosure.others.size()
			|| !cabinet.enclosure.others.at(index).front) return result;
	CabinetItem *panel = plateItem(project, cabinet.enclosure.others.at(index).item, true);
	if (!panel || !panel->scene() || panel->pixelsPerMm() <= 0) return result;
	const QRectF area = panel->sceneRect();
	for (QGraphicsItem *each : panel->scene()->items(area))
	{
		auto *item = dynamic_cast<CabinetItem *>(each);
		if (!item || !item->isDevice() || !area.contains(item->sceneRect().center())) continue;
		FrontDevice device;
		device.device = item->properties().device;
		device.label = item->properties().device_label;
		device.centre = (item->sceneRect().center() - area.topLeft()) / panel->pixelsPerMm();
		result << device;
	}
	std::sort(result.begin(), result.end(), [](const FrontDevice &a, const FrontDevice &b) {
		return a.centre.y() != b.centre.y() ? a.centre.y() < b.centre.y()
											: a.centre.x() < b.centre.x();
	});
	return result;
}
