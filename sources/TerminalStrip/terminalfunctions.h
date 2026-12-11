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
#ifndef TERMINALFUNCTIONS_H
#define TERMINALFUNCTIONS_H

#include <QCoreApplication>
#include <QObject>
#include <QString>
#include <QStringList>

class Element;

/**
	@brief The TerminalFunctionsNotifier class
	Tells that the functions of the terminals may have changed: a
	function text moved, edited, added or removed, the languages of a
	project or its database changed. The summaries draw again.
*/
class TerminalFunctionsNotifier : public QObject
{
	Q_OBJECT

	public slots:
			/// Forget the functions found and send changed()
		void invalidate();

	signals:
		void changed();
};

/**
	@brief The TerminalFunctions class
	The function of a terminal in a terminal strip summary (Brandon,
	2026-12-11): the function text (FunctionTextItem) over the terminal in
	the same vertical band, else the nearest one to its left on the same
	folio, else "NOT FOUND FUNCTION". In the active language of the
	project, as the function text draws itself.
*/
class TerminalFunctions
{
	Q_DECLARE_TR_FUNCTIONS(TerminalFunctions)

	public:
			/// The function of the terminal @p terminal_element
		static QString functionOf(const Element *terminal_element);
			/// What is written when no function text is found
		static QString notFound();
			/// @p functions as written in a row of the summary: a function
			/// the same as the one before it is written "="
		static QStringList withRepeats(const QStringList &functions);
			/// The one notifier: invalidate() it when what a function
			/// depends on changes, listen to its changed()
		static TerminalFunctionsNotifier *notifier();
};

#endif // TERMINALFUNCTIONS_H
