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
#ifndef CHANGETERMINALLEVEL_H
#define CHANGETERMINALLEVEL_H

#include <QUndoCommand>
#include <QPointer>
#include "../terminalstrip.h"

class ChangeTerminalLevel : public QUndoCommand
{
	public:
		ChangeTerminalLevel(TerminalStrip *strip,
							const QWeakPointer<RealTerminal> &real_terminal,
							int level,
							QUndoCommand *parent = nullptr);

		void undo() override;
		void redo() override;

	private:
		QPointer<TerminalStrip> m_strip;
		QWeakPointer<RealTerminal> m_real_terminal;
		int m_new_level, m_old_level;
};

/**
 * @brief The ReorderLevelsCommand class
 * Give the levels of multi-level terminals of a strip the order of their
 * place on the plan (TerminalStrip::levelsByPosition()); undo gives the
 * old order back. A terminal with a level in a bridge keeps its order.
 */
class ReorderLevelsCommand : public QUndoCommand
{
	public:
		ReorderLevelsCommand(TerminalStrip *strip,
							 const QVector<QSharedPointer<PhysicalTerminal>> &terminals,
							 QUndoCommand *parent = nullptr);

		void undo() override;
		void redo() override;
			/// How many terminals change order
		int count() const {return m_before.size();}

	private:
		QPointer<TerminalStrip> m_strip;
		QVector<QSharedPointer<PhysicalTerminal>> m_terminals;
		QVector<QVector<QSharedPointer<RealTerminal>>> m_before, m_after;
};

#endif // CHANGETERMINALLEVEL_H
