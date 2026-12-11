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
#ifndef CABINETPLATES_H
#define CABINETPLATES_H

#include "cabinetenclosure.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QUuid>

class CabinetItem;
class Diagram;
class QETProject;

/**
	The cabinets of a project as devices (Brandon, 2026-12-03): an
	enclosure taken from the parts database, kept in its first plate, with
	its label (-U1) and its other plates, placed on any cabinet sheet or
	still to place. Sheets not built are read without building them.
*/
class QUndoCommand;

namespace CabinetPlates
{
	struct Cabinet
	{
			/// Its first plate, and the sheet it is on
		QUuid plate;
		QUuid folio;
		CabinetEnclosure::Enclosure enclosure;
		bool isNull() const {return plate.isNull();}
	};

	struct Place
	{
		QUuid folio;
			/// 1 for the first sheet
		int folio_number = 0;
	};

		/// A device of a front panel
	struct FrontDevice
	{
		QUuid device;
		QString label;
			/// Its centre, mm from the top left corner of the panel
			/// seen from the front
		QPointF centre;
	};

		/// The enclosures of @p project, by their label
	QList<Cabinet> cabinets(QETProject *project);
		/// The one plate @p plate belongs to
	Cabinet cabinetOf(QETProject *project, const QUuid &plate);
		/// Where each plate drawn stands
	QHash<QUuid, Place> places(QETProject *project);
		/// The plate @p uuid, its sheet built for it with @p build
	CabinetItem *plateItem(QETProject *project, const QUuid &uuid, bool build = false);
	QSet<QString> labels(QETProject *project);
		/// The first "-U" label nothing carries
	QString nextLabel(QETProject *project);
		/// Give the enclosure of @p cabinet @p enclosure, one step of undo;
		/// with @p parent, done now as children of @p parent, which the
		/// caller pushes. False, and nothing done, when a folio it would
		/// change is read only
	bool change(QETProject *project, const Cabinet &cabinet,
				const CabinetEnclosure::Enclosure &enclosure, const QString &text,
				QUndoCommand *parent = nullptr);
		/// What is written on a plate called @p name: "-U1 · Left side"
	QString plateText(const CabinetEnclosure::Enclosure &enclosure, const QString &name);
		/// Take plate @p plate, drawn already and of no cabinet, for other
		/// plate @p index of @p cabinet
	bool take(QETProject *project, const Cabinet &cabinet, int index, const QUuid &plate);
		/// Take, for the other plates no sheet shows yet, the plates drawn
		/// of no cabinet and of their size, when there is no doubt which
		/// @return how many were taken
	int takeBySize(QETProject *project, QUndoCommand *parent = nullptr);
		/// Let the user put other plate @p index of @p cabinet down on
		/// @p folio, a cabinet sheet
	bool place(const Cabinet &cabinet, int index, Diagram *folio);
		/// The devices drawn on other plate @p index of @p cabinet when it
		/// is a front panel, taken from its sheet; empty otherwise
	QList<FrontDevice> frontDevices(QETProject *project, const Cabinet &cabinet, int index);
}

#endif // CABINETPLATES_H
