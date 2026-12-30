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
#include "structureboxes.h"

#include "QPropertyUndoCommand/qpropertyundocommand.h"
#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "diagramview.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/qetshapeitem.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "undocommand/linkelementcommand.h"
#include "undocommand/addgraphicsobjectcommand.h"
#include "undocommand/changeelementinformationcommand.h"

#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSet>
#include <QUndoStack>

namespace {

	/// Ask the plant and location, starting from @p plant and @p location
bool ask(QWidget *parent, QString &plant, QString &location)
{
	QDialog dialog(parent);
	dialog.setWindowTitle(QCoreApplication::translate("StructureBoxes", "Structure box"));
	auto *layout = new QFormLayout(&dialog);
	layout->addRow(new QLabel(QCoreApplication::translate(
		"StructureBoxes", "The symbols in the box take this plant and location."), &dialog));
	auto *plant_edit = new QLineEdit(plant, &dialog);
	plant_edit->setPlaceholderText(QStringLiteral("A1"));
	auto *location_edit = new QLineEdit(location, &dialog);
	location_edit->setPlaceholderText(QStringLiteral("S1"));
	layout->addRow(QCoreApplication::translate("StructureBoxes", "Plant (=):"), plant_edit);
	layout->addRow(QCoreApplication::translate("StructureBoxes", "Location (+):"), location_edit);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	layout->addRow(buttons);
	if (dialog.exec() != QDialog::Accepted) {
		return false;
	}
		//Kept without their signs: the information holds A1, not =A1
	plant = plant_edit->text().trimmed();
	location = location_edit->text().trimmed();
	if (plant.startsWith(QLatin1Char('='))) plant.remove(0, 1);
	if (location.startsWith(QLatin1Char('+'))) location.remove(0, 1);
	return true;
}

}

QetShapeItem *StructureBoxes::boxAt(Diagram *folio, const QPointF &point)
{
	QetShapeItem *found = nullptr;
	qreal smallest = 0.0;
	if (!folio) {
		return found;
	}
	for (QGraphicsItem *item : folio->items()) {
		auto *shape = qgraphicsitem_cast<QetShapeItem *>(item);
		if (!shape || !shape->isStructureBox()) {
			continue;
		}
		const QRectF rect = shape->sceneBoundingRect();
		if (!rect.contains(point)) {
			continue;
		}
		const qreal area = rect.width() * rect.height();
		if (!found || area < smallest) {
			found = shape;
			smallest = area;
		}
	}
	return found;
}

void StructureBoxes::apply(Diagram *folio, QUndoCommand *parent, const QList<Element *> &only)
{
	if (!folio || !parent) {
		return;
	}
	bool any_box = false;
	for (QGraphicsItem *item : folio->items()) {
		auto *shape = qgraphicsitem_cast<QetShapeItem *>(item);
		any_box = any_box || (shape && shape->isStructureBox());
	}
	if (!any_box) {
		return;
	}
	QList<QetShapeItem *> boxes;
	for (QGraphicsItem *item : folio->items()) {
		auto *shape = qgraphicsitem_cast<QetShapeItem *>(item);
		if (shape && shape->isStructureBox()) {
			boxes << shape;
		}
	}
	const QList<Element *> elements = only.isEmpty() ? folio->elements() : only;
	QHash<Element *, DiagramContext> changed;
	for (Element *element : elements) {
		if (!element || element->diagram() != folio) {
			continue;
		}
		QetShapeItem *box = boxAt(folio, element->sceneBoundingRect().center());
			//With what @p parent already gives it: a part placed in a box
			//has its article there, not in the symbol yet
		const DiagramContext before = ChangeElementInformationCommand::pending(parent, element);
		DiagramContext after = before;
		if (!box) {
				//Taken out of a box (Brandon, 2026-12-22): what a box of
				//this folio gave it goes, it is in no structure any more
			const QString plant = before.value(QETInformation::ELMT_PLANT).toString().trimmed();
			const QString location = before.value(QETInformation::ELMT_LOCATION).toString().trimmed();
			for (QetShapeItem *given : std::as_const(boxes)) {
				const bool plant_given = given->structurePlant().isEmpty()
						|| given->structurePlant().trimmed() == plant;
				const bool location_given = given->structureLocation().isEmpty()
						|| given->structureLocation().trimmed() == location;
				if (!plant_given || !location_given) {
					continue;
				}
				if (!given->structurePlant().isEmpty()) {
					after.remove(QETInformation::ELMT_PLANT);
				}
				if (!given->structureLocation().isEmpty()) {
					after.remove(QETInformation::ELMT_LOCATION);
				}
				break;
			}
			if (after != before) {
				new ChangeElementInformationCommand(element, before, after, parent);
				changed.insert(element, after);
			}
			continue;
		}
		if (!box->structurePlant().isEmpty()) {
			after.addValue(QETInformation::ELMT_PLANT, box->structurePlant());
		}
		if (!box->structureLocation().isEmpty()) {
			after.addValue(QETInformation::ELMT_LOCATION, box->structureLocation());
		}
		if (after != before) {
			new ChangeElementInformationCommand(element, before, after, parent);
			changed.insert(element, after);
		}
	}

		//A symbol put in another structure loses its cross references to
		//the symbols of other structures: one step of undo with the change
	auto info = [&changed](Element *element) {
		return changed.contains(element) ? changed.value(element)
										 : element->elementInformations();
	};
	QSet<Element *> masters;
	for (auto it = changed.cbegin() ; it != changed.cend() ; ++it) {
		Element *element = it.key();
		if (element->linkType() == Element::Master) {
			masters.insert(element);
		} else if (element->linkType() == Element::Slave) {
			for (Element *master : element->linkedElements())
				masters.insert(master);
		}
	}
	for (Element *master : std::as_const(masters)) {
		QList<Element *> away;
		for (Element *slave : master->linkedElements()) {
			if (slave->linkType() == Element::Slave
				&& !sameStructure(info(master), info(slave))) {
				away << slave;
			}
		}
		if (!away.isEmpty()) {
			auto *unlink = new LinkElementCommand(master, parent);
			unlink->unlink(away);
		}
	}
}

bool StructureBoxes::sameStructure(const DiagramContext &a, const DiagramContext &b)
{
	const QString plant_a = a.value(QETInformation::ELMT_PLANT).toString().trimmed();
	const QString location_a = a.value(QETInformation::ELMT_LOCATION).toString().trimmed();
	const QString plant_b = b.value(QETInformation::ELMT_PLANT).toString().trimmed();
	const QString location_b = b.value(QETInformation::ELMT_LOCATION).toString().trimmed();
		//Outside any box is a structure too: a symbol in a box and one
		//outside are of different ones (Brandon, 2026-12-22)
	return plant_a.compare(plant_b, Qt::CaseInsensitive) == 0
			&& location_a.compare(location_b, Qt::CaseInsensitive) == 0;
}

DiagramContext StructureBoxes::structureOf(Element *element)
{
	DiagramContext info = element ? element->elementInformations() : DiagramContext();
	QetShapeItem *box = element && element->diagram()
			? boxAt(element->diagram(), element->sceneBoundingRect().center()) : nullptr;
	if (box && !box->structurePlant().isEmpty()) {
		info.addValue(QETInformation::ELMT_PLANT, box->structurePlant());
	}
	if (box && !box->structureLocation().isEmpty()) {
		info.addValue(QETInformation::ELMT_LOCATION, box->structureLocation());
	}
	return info;
}

bool StructureBoxes::sameStructure(const Element *a, const Element *b)
{
	if (!a || !b) {
		return true;
	}
	return sameStructure(a->elementInformations(), b->elementInformations());
}

int StructureBoxes::unlinkOtherStructures(QETProject *project)
{
	if (!project) {
		return 0;
	}
		//The folios not built holding a master linked across: built
		//first, the database knows their symbols and links
	if (project->unloadedFolioCount()) {
		projectDataBase *database = project->dataBase();
		QList<QUuid> unbuilt;
		for (Diagram *folio : project->folios())
			if (!folio->isLoaded())
				unbuilt << folio->uuid();
		QSet<QUuid> needed;
		for (const auto &symbol : database->symbolsOnFolios(unbuilt)) {
			if (!(ElementData::typeFromString(symbol.kind) & ElementData::Master)) {
				continue;
			}
			const DiagramContext info = database->elementInformation(symbol.uuid);
			for (const QUuid &link : database->linkedSymbols(symbol.uuid)) {
				if (!sameStructure(info, database->elementInformation(link))) {
					needed << symbol.uuid << link;
				}
			}
		}
		if (!needed.isEmpty()) {
			project->buildFoliosHoldingSymbols(needed);
		}
	}
	int removed = 0;
	for (Diagram *folio : project->builtFolios()) {
		for (Element *master : folio->elements()) {
			if (master->linkType() != Element::Master) {
				continue;
			}
			QList<Element *> away;
			for (Element *slave : master->linkedElements()) {
				if (slave->linkType() == Element::Slave && !sameStructure(master, slave)) {
					away << slave;
				}
			}
			if (away.isEmpty()) {
				continue;
			}
			LinkElementCommand unlink(master);
			unlink.unlink(away);
			unlink.redo();
			removed += away.size();
		}
	}
	return removed;
}

void StructureBoxes::insert(DiagramView *view)
{
	Diagram *folio = view ? view->diagram() : nullptr;
	if (!folio || folio->isReadOnly()) {
		return;
	}
	QString plant, location;
	if (!ask(view, plant, location)) {
		return;
	}
	auto *box = new QetShapeItem(QPointF(0, 0), QPointF(300, 200), QetShapeItem::Rectangle);
	QPen pen(Qt::black);
	pen.setStyle(Qt::DashDotLine);
	pen.setWidthF(1.0);
	pen.setCosmetic(true);
	box->setPen(pen);
	box->setStructureBox(true);
	box->setStructurePlant(plant);
	box->setStructureLocation(location);

	const QString text = QCoreApplication::translate("StructureBoxes", "Add a structure box");
	QUndoStack &stack = folio->undoStack();
	stack.beginMacro(text);
	stack.push(new AddGraphicsObjectCommand(box, folio, view->defaultPlacementPos() - QPointF(150, 100)));
		//Now on the folio: what it covers takes its plant and location
	auto *given = new QUndoCommand(text);
	apply(folio, given);
	if (given->childCount()) {
		stack.push(given);
	} else {
		delete given;
	}
	stack.endMacro();
}

void StructureBoxes::edit(QetShapeItem *box, QWidget *parent)
{
	Diagram *folio = box ? box->diagram() : nullptr;
	if (!folio || !box->isStructureBox() || folio->isReadOnly()) {
		return;
	}
	QString plant = box->structurePlant(), location = box->structureLocation();
	if (!ask(parent, plant, location)
		|| (plant == box->structurePlant() && location == box->structureLocation())) {
		return;
	}
	QUndoStack &stack = folio->undoStack();
	stack.beginMacro(QCoreApplication::translate("StructureBoxes", "Edit a structure box"));
	auto *changed = new QUndoCommand(QCoreApplication::translate("StructureBoxes", "Edit a structure box"));
	new QPropertyUndoCommand(box, "structurePlant", box->structurePlant(), plant, changed);
	new QPropertyUndoCommand(box, "structureLocation", box->structureLocation(), location, changed);
	stack.push(changed);
	auto *given = new QUndoCommand(changed->text());
	apply(folio, given);
	if (given->childCount()) {
		stack.push(given);
	} else {
		delete given;
	}
	stack.endMacro();
}
