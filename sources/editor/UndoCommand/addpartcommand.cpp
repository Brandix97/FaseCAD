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
#include "addpartcommand.h"
#include "../elementscene.h"

/**
 * @brief AddPartCommand::AddPartCommand
 * @param text : text of the undo command
 * @param scene : scene where @a part must be added
 * @param part : part to add
 * @param parent : parent undo command
 */
AddPartCommand::AddPartCommand(const QString &text,
							   QPointer<ElementScene> scene,
							   QGraphicsItem *part,
							   QUndoCommand *parent) :
	QUndoCommand{parent},
	m_scene{scene},
	m_part{part}
{
	setText(text);
	m_scene->qgiManager().manage(part);
}

AddPartCommand::AddPartCommand(const QString &text,
							   QPointer<ElementScene> scene,
							   const QVector<QGraphicsItem *> &parts,
							   QUndoCommand *parent) :
	QUndoCommand{parent},
	m_scene{scene},
	m_part{parts}
{
	setText(text);
	for (QGraphicsItem *part : parts) {
		m_scene->qgiManager().manage(part);
	}
}

/**
 * @brief AddPartCommand::~AddPartCommand
 */
AddPartCommand::~AddPartCommand()
{
	if (m_scene) {
		for (QGraphicsItem *part : std::as_const(m_part)) {
			m_scene->qgiManager().release(part);
		}
	}
}

/**
 * @brief AddPartCommand::undo
 */
void AddPartCommand::undo()
{
	if (m_scene) {
		m_scene->removeItems(m_part);
	}
}

/**
 * @brief AddPartCommand::redo
 */
void AddPartCommand::redo()
{
	if (!m_scene) {
		return;
	}

	if (m_first_redo && !m_part.isEmpty())
	{
			// the added parts with no specific zValue already defined go
			// above existing items (but still under terminals), one above the
			// other in their order: the items sorted once, not once a part
		qreal z_ = 0;
		bool z_known = false;
		for (QGraphicsItem *part_ : std::as_const(m_part)) {
			if (part_->zValue()) {
				continue;
			}
			if (!z_known) {
				const auto existing_items = m_scene->zItems(ElementScene::SortByZValue | ElementScene::SelectedOrNot);
				z_ = existing_items.count() ? existing_items.last()->zValue() + 1 : 1;
				z_known = true;
			} else {
				z_ += 1;
			}
			part_->setZValue(z_);
		}
		m_scene->clearSelection();
		m_first_redo = false;
	}
	m_scene->addItems(m_part);
}
