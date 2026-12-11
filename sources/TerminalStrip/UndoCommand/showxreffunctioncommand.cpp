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
#include "showxreffunctioncommand.h"

#include "../GraphicsItem/terminalstripitem.h"

ShowXrefFunctionCommand::ShowXrefFunctionCommand(const QVector<TerminalStripItem *> &items,
												 bool show, QUndoCommand *parent) :
	QUndoCommand(parent),
	m_show(show)
{
	for (TerminalStripItem *item : items) {
		m_items << item;
		m_before << item->showXrefFunction();
	}
	setText(show ? tr("Show cross references and functions")
				 : tr("Hide cross references and functions"));
}

void ShowXrefFunctionCommand::undo()
{
	for (int i = 0; i < m_items.size(); ++i) {
		if (m_items.at(i)) {
			m_items.at(i)->setShowXrefFunction(m_before.at(i));
		}
	}
}

void ShowXrefFunctionCommand::redo()
{
	for (const auto &item : std::as_const(m_items)) {
		if (item) {
			item->setShowXrefFunction(m_show);
		}
	}
}
