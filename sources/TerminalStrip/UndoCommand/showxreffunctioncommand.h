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
#ifndef SHOWXREFFUNCTIONCOMMAND_H
#define SHOWXREFFUNCTIONCOMMAND_H

#include <QCoreApplication>
#include <QPointer>
#include <QUndoCommand>
#include <QVector>

class TerminalStripItem;

/**
	@brief The ShowXrefFunctionCommand class
	Show or hide the rows of cross references and functions of terminal
	strip summaries, in one step of undo
*/
class ShowXrefFunctionCommand : public QUndoCommand
{
	Q_DECLARE_TR_FUNCTIONS(ShowXrefFunctionCommand)

	public:
		ShowXrefFunctionCommand(const QVector<TerminalStripItem *> &items, bool show,
								QUndoCommand *parent = nullptr);

		void undo() override;
		void redo() override;

	private:
		QVector<QPointer<TerminalStripItem>> m_items;
		QVector<bool> m_before;
		bool m_show;
};

#endif // SHOWXREFFUNCTIONCOMMAND_H
