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
#ifndef BUSBARSUMMARY_H
#define BUSBARSUMMARY_H

#include <QHash>
#include <QString>

class Diagram;
class QETProject;
class QetGraphicsTableItem;
class QWidget;

/**
	@brief The BusbarSummary namespace makes the busbar summary of a
	project, style "table" (Brandon, 2026-12-06): a folio at the end of the
	project with a summary table of every tap of every busbar (busbar,
	phase, device, terminal, section, folio), read from the
	project database.

	As the folio index (FolioIndex), the table follows the project, and
	when its rows no longer fit more folios are added after the last one,
	each with a table continuing the one before (its header repeated).
*/
namespace BusbarSummary
{
	QString query();
		/// The query of a summary made before the column of the length
	QString legacyQuery();
		/// The length of each busbar drawn on the cabinet folios, mm,
		/// by its name; the folios not built are read, not built
	QHash<QString, qreal> cabinetLengths(QETProject *project);
	bool isSummary(const QetGraphicsTableItem *table);
	QetGraphicsTableItem *headTable(QETProject *project);
		/// @p realistic: drawn as busbars (BusbarRealistic) instead of a
		/// table of texts. A project with a summary keeps it as it is
	Diagram *create(QETProject *project, bool realistic = false);
		/// "Busbar summary": the style asked (Table, Realistic) then
		/// create(). nullptr when cancelled
	Diagram *createAsked(QETProject *project, QWidget *parent);
	void grow(QetGraphicsTableItem *head);
	void scheduleGrow(QetGraphicsTableItem *head);
}

#endif // BUSBARSUMMARY_H
