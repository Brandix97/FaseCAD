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
#include <QPair>
#include <QUuid>

class DiagramContext;
class Diagram;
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
		/// "-XE1:L1": what joins two taps, the phase in capitals ("l1" is
		/// "L1"); empty for no tap or a tap without a label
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
		/// The busbar and phase chosen for the taps being placed
	struct TapChoice
	{
		QString busbar;
		QString phase;
	};
		/// Before a tap like @p tap is placed on @p diagram
		/// (DiagramEventAddElement): its busbar and phase asked, the last
		/// busbar used offered first when @p diagram's project has it,
		/// with its phase. @return false when the user cancels: nothing
		/// is placed
	bool chooseTap(const Element *tap, Diagram *diagram, QWidget *parent,
				   TapChoice *choice);
		/// Write @p choice in the element information of @p tap, once
		/// DeviceNaming has named it (the phase in capitals)
	void applyChoice(Element *tap, const TapChoice &choice);
		/// The symbol "Busbar tap" of the common collection
	QString tapSymbolPath();
		/// Replace the copy of the tap symbol a project embeds when it is
		/// older than the one of the collection, so that a new tap is drawn
		/// with the current symbol (2026-12-13). Taps already placed keep
		/// their drawing until they are reloaded.
	void refreshTapSymbol(QETProject *project);
		/// "-XE<n>": the first busbar name @p project has no tap of
	QString nextBusbarName(QETProject *project);
		/// The element information of a busbar's part, on each of its
		/// taps: "manufacturer<TAB>order number". Not "parts", which the
		/// bill of materials would count once per tap
	inline QString partInfo() {return QStringLiteral("busbar_part");}
		/// A tap of @p project, built or not (lazy folios)
	struct TapRow
	{
		QUuid uuid;
		QUuid folio;
		QString busbar;
		QString phase;
		QString part;	///< partInfo()
	};
		/// Every tap of @p project, read without building any folio
	QList<TapRow> taps(QETProject *project);
		/// The taps of @p busbar, their folios built first (those only)
	QList<Element *> busbarTaps(QETProject *project, const QString &busbar);
		/// Rename @p busbar @p name on every tap, one step of @p project's
		/// undo stack. false when there is no such busbar or @p name has
		/// taps already
	bool renameBusbar(QETProject *project, const QString &busbar, const QString &name);
		/// Give @p busbar the part @p manufacturer / @p order_number on
		/// every tap (partInfo()), one step of undo; empty to take it off
	bool setBusbarPart(QETProject *project, const QString &busbar,
					   const QString &manufacturer, const QString &order_number);
		/// The part of @p busbar: manufacturer and order number
	QPair<QString, QString> busbarPart(QETProject *project, const QString &busbar);

		/// The measures of one bar of a busbar, mm, and how many bars;
		/// 0 when not known
	struct BarSizes {
		qreal width = 0;
		qreal thickness = 0;
		int poles = 0;
	};
		/// The measures of the part of @p busbar in the parts database
		/// (2026-12-11), all 0 without one
	BarSizes barSizes(QETProject *project, const QString &busbar);
		/// Whether chooseTap() shows its dialog (off in the tests: it
		/// keeps what it would offer)
	void setAskOnPlacement(bool ask);
}

#endif // BUSBARS_H
