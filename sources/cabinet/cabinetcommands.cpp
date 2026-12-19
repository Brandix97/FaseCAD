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
#include "cabinetcommands.h"

#include "../diagram.h"

ChangeCabinetItemCommand::ChangeCabinetItemCommand(
		CabinetItem *item, const CabinetItem::Properties &properties,
		QUndoCommand *parent) :
	QUndoCommand(parent),
	m_item(item),
	m_old(item->properties()),
	m_new(properties)
{
	setText(QObject::tr("Change %1", "undo caption - %1 is a part of a cabinet")
			.arg(item->name()));
}

void ChangeCabinetItemCommand::undo()
{
	if (!m_item) return;
	if (m_item->diagram()) m_item->diagram()->showMe();
	m_item->setProperties(m_old);
}

void ChangeCabinetItemCommand::redo()
{
	if (m_done) {
		m_done = false;
		return;
	}
	if (!m_item) return;
	if (m_item->diagram()) m_item->diagram()->showMe();
	m_item->setProperties(m_new);
}

TurnCabinetItemsCommand::TurnCabinetItemsCommand(
		const QList<CabinetItem *> &items, QUndoCommand *parent) :
	QUndoCommand(parent)
{
	for (CabinetItem *item : items) {
		if (!item || item->kind() != CabinetItem::Kind::Drawing) continue;
		m_turned << Turned{item, item->properties(),
						   CabinetItem::turnedClockwise(item->properties()),
						   item->pos(), turnedPos(item)};
	}
	setText(QObject::tr("Rotate %n part(s)", "undo caption", int(m_turned.size())));
}

QPointF TurnCabinetItemsCommand::turnedPos(const CabinetItem *item)
{
	const QRectF rect = item->rect();
	return item->pos() + rect.center() - QPointF(rect.height() / 2, rect.width() / 2);
}

void TurnCabinetItemsCommand::undo()
{
	for (const Turned &each : std::as_const(m_turned)) {
		if (!each.item) continue;
		each.item->setProperties(each.old_properties);
		each.item->setPos(each.old_pos);
		each.item->setClearance(CabinetItem::turnedMargins(each.item->clearance(), 3));
	}
}

void TurnCabinetItemsCommand::redo()
{
	for (const Turned &each : std::as_const(m_turned)) {
		if (!each.item) continue;
		each.item->setProperties(each.new_properties);
		each.item->setPos(each.new_pos);
		each.item->setClearance(CabinetItem::turnedMargins(each.item->clearance(), 1));
	}
}

ChangeCabinetScaleCommand::ChangeCabinetScaleCommand(
		Diagram *diagram, qreal scale, QUndoCommand *parent) :
	QUndoCommand(parent),
	m_diagram(diagram),
	m_old(diagram->cabinetScale()),
	m_new(scale)
{
	setText(QObject::tr("Change the scale of the cabinet to 1:%1", "undo caption")
			.arg(QString::number(scale)));
}

void ChangeCabinetScaleCommand::undo()
{
	if (!m_diagram) return;
	m_diagram->showMe();
	m_diagram->setCabinetScale(m_old);
}

void ChangeCabinetScaleCommand::redo()
{
	if (!m_diagram) return;
	m_diagram->showMe();
	m_diagram->setCabinetScale(m_new);
}
