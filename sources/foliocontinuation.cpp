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
#include "foliocontinuation.h"

#include "diagram.h"
#include "qetproject.h"
#include "titleblockproperties.h"

#include <QCoreApplication>

Diagram *FolioContinuation::nextFolio(Diagram *folio)
{
	QETProject *project = folio ? folio->project() : nullptr;
	if (!project) {
		return nullptr;
	}
	const QList<Diagram *> folios = project->folios();
	const int index = folios.indexOf(folio);
	if (index >= 0 && index + 1 < folios.size()) {
		Diagram *next = folios.at(index + 1);
		if (next->isLoaded() && next->folioKind() == folio->folioKind()
				&& next->isEmpty()) {
			return next;
		}
	}
	Diagram *next = project->addNewDiagram(index + 1);
	if (!next) {
		return nullptr;
	}
	if (next->folioKind() != folio->folioKind()) {
		next->setFolioKind(folio->folioKind());
	}
	TitleBlockProperties properties = folio->border_and_titleblock.exportTitleBlock();
		//Its own folio number, as a new folio has
	properties.folio = next->border_and_titleblock.exportTitleBlock().folio;
	next->border_and_titleblock.importTitleBlock(properties);
	return next;
}

QString FolioContinuation::folioName(const Diagram *folio)
{
	if (!folio) {
		return QString();
	}
	const QString name = folio->border_and_titleblock.finalfolio().trimmed();
	if (!name.isEmpty()) {
		return name;
	}
	QETProject *project = folio->project();
	return project ? QString::number(project->folioIndex(folio) + 1) : QString();
}

QString FolioContinuation::continuesOn(const Diagram *next)
{
	return next ? QCoreApplication::translate("FolioContinuation", "Continues on folio %1")
				  .arg(folioName(next))
				: QString();
}

QString FolioContinuation::comesFrom(const Diagram *previous)
{
	return previous ? QCoreApplication::translate("FolioContinuation", "Comes from folio %1")
					  .arg(folioName(previous))
					: QString();
}
