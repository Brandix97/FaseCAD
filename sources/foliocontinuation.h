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
#ifndef FOLIOCONTINUATION_H
#define FOLIOCONTINUATION_H

#include <QString>

class Diagram;

/**
	@brief The FolioContinuation namespace: what goes on from one folio to
	the next when it does not fit (Brandon, 2026-12-06), shared by the
	summaries drawn over several folios (busbar summary, terminal strip
	summary).
*/
namespace FolioContinuation
{
		/// The folio where what does not fit on @p folio goes on: the
		/// folio after it when it is empty and of the same kind, else a
		/// new folio put after it, of its kind, with its title block
		/// (title included). nullptr without a project
	Diagram *nextFolio(Diagram *folio);
		/// How @p folio is named in the texts below: the folio of its
		/// title block ("3", "=A1/12"), else its place from 1
	QString folioName(const Diagram *folio);
		/// "Continues on folio %1", "Comes from folio %1"; empty for no
		/// folio
	QString continuesOn(const Diagram *next);
	QString comesFrom(const Diagram *previous);
}

#endif // FOLIOCONTINUATION_H
