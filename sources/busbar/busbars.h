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
#ifndef BUSBARS_H
#define BUSBARS_H

#include <QList>
#include <QString>
#include <QStringList>

class DiagramContext;
class Element;
class QETProject;
class Terminal;
class QWidget;

/**
	@brief The Busbars namespace: the taps of a busbar (Brandon,
	2026-12-06).
	A busbar is drawn in pieces all over the schematic: each piece is a
	symbol "Busbar tap" (a bar through a circle, the tap going down), with
	the element information busbar_tap. Its label names the busbar (-XE1,
	the device, which carries the part of the parts database) and the
	information busbar_phase its phase (L1). Every tap of one busbar and
	one phase is one potential, on any folio, the way two linked folio
	reports are.
*/
namespace Busbars
{
		/// The element information which makes a symbol a busbar tap
	inline QString tapInfo() {return QStringLiteral("busbar_tap");}
		/// The element information holding the phase of a tap
	inline QString phaseInfo() {return QStringLiteral("busbar_phase");}
		/// The phases offered: L1, L2, L3, N, PE
	QStringList phases();
	bool isTap(const DiagramContext &information);
	bool isTap(const Element *element);
		/// "-XE1:L1": what joins two taps; empty for no tap or a tap
		/// without a label
	QString key(const DiagramContext &information);
	QString key(const Element *element);
		/// The other taps of the project with the key of @p tap, only
		/// those of its folio unless @p all_diagram. Folios not built yet
		/// (lazy folios) are built only when the project database says
		/// they hold a tap of that key
	QList<Element *> sameTaps(const Element *tap, bool all_diagram);
		/// The terminals on the potential of @p terminal of a tap: the
		/// other two of its symbol and those of sameTaps()
	QList<Terminal *> relatedTerminals(const Terminal *terminal, bool all_diagram);
		/// The busbars of @p project (the labels of its taps), sorted
	QStringList busbarNames(QETProject *project);
		/// A tap being placed (DiagramEventAddElement): its busbar and
		/// phase asked, the last ones used offered first. Writes the
		/// label and the phase in the element information of @p tap
		/// (still out of the undo stack, as its label from DeviceNaming)
	void askNewTap(Element *tap, QWidget *parent);
		/// Whether askNewTap() shows its dialog (off in the tests: the
		/// tap keeps the last busbar and phase used)
	void setAskOnPlacement(bool ask);
}

#endif // BUSBARS_H
