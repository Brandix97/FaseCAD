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
#ifndef FOLIOCOPY_H
#define FOLIOCOPY_H

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>

class Diagram;
class Element;
class QETProject;

/**
	@brief The FolioCopy namespace copies whole folios and pastes them,
	in their project or in another one (Brandon, 2026-12-11): elements,
	wires, texts, pictures, shapes, tables, title block and border.

	A copy carries the definitions of the symbols of its project's
	collection it uses and the title block templates of the project it
	uses, so it can be pasted in another project, even once the first one
	is closed.

	Pasted folios go after a folio, in one step of undo. Devices keep
	their names, unless the project has a device of that name already:
	then they take the next name free (-K1 there gives -K2). Contacts,
	folio references and the texts showing a master's name follow their
	master. A device which follows a numbering gets the next numbers of
	that numbering instead, as on a paste of elements. Partners pasted together are linked to each other: a link to
	a symbol which was not copied is dropped, never kept to the folio the
	copy came from.

	Terminal strips, cables, bridges and cabinets are not copied with the
	folios (Brandon, 2026-12-11). Folios of the project which are not
	built yet (lazy folios) stay so: only the copied folios are built.
*/
namespace FolioCopy
{
		/// The type of a copy of folios on the clipboard
	QString mimeType();
		/// A copy of @p folios, in that order; those not built yet are
		/// built first
	QByteArray copy(const QList<Diagram *> &folios);
	void copyToClipboard(const QList<Diagram *> &folios);
	bool clipboardHasFolios();
		/// Paste the folios of @p data in @p project, from index
		/// @p position (-1: at the end), as one step of the project's
		/// undo stack. @return the folios pasted, none if @p data holds
		/// no folio or the project is read only
	QList<Diagram *> paste(QETProject *project, const QByteArray &data,
						   int position = -1);
	QList<Diagram *> pasteFromClipboard(QETProject *project, int position = -1);
		/// Give each device of @p elements, pasted, the name it has if no
		/// other device of its project carries it, else the next name
		/// free; devices of one name keep one name. Those of @p numbered,
		/// numbered by the numbering they follow, are left as they are
	void keepOrRenamePasted(const QList<Element *> &elements,
							const QSet<Element *> &numbered = QSet<Element *>());
}

#endif // FOLIOCOPY_H
