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
#ifndef PARTSDBSYMBOLS_H
#define PARTSDBSYMBOLS_H

#include "partsarchive.h"

#include <QString>

class PartsDatabase;
struct Part;

/**
	@brief Symbols kept inside the parts database (Brandon, 2026-11-20): a
	symbol file (.elmt) imported for a part, which need not be in the
	collection. It is a file of the part (PartFileKind::Symbol), and the
	part names it among its symbols as "partsdb:" + the id of the part and
	the file name, so it follows the part renamed. Where a symbol of the
	collection is needed (an icon, a drag, a placement) it is put in the
	collection, under "Imported parts" as a .faspart's symbols are, and
	that one is used: so on every computer sharing the database.
*/
namespace PartsDbSymbols
{
	bool isStored(const QString &location);
	QString location(qint64 part_id, const QString &file_name);
	bool decode(const QString &location, qint64 *part_id, QString *file_name);
		/// The file name of a stored symbol, empty for another one
	QString fileName(const QString &location);

		/// Whether @p definition is the definition of a symbol
	bool isSymbol(const QByteArray &definition);
		/// The stored symbol @p location, from @p database; empty when
		/// it is not there
	PartsArchive::SymbolFile read(const PartsDatabase &database, const QString &location);
		/// The symbol of the collection @p location stands for: a symbol
		/// of the collection as it is, a stored one put in the collection
		/// first; empty when it cannot be
	QString resolve(const PartsDatabase &database, const QString &location);
		/// "Manufacturer-Order number" of @p part, fit for a file name: the
		/// name of the copy of a symbol kept for it (Brandon, 2026-12-17)
	QString copyBaseName(const Part &part);
		/// Keep @p definition among the symbols of part @p part_id, named
		/// after @p base_name, the same one kept before used again; its
		/// location, empty when it cannot
	QString store(PartsDatabase &database, qint64 part_id, const QString &base_name,
				  const QByteArray &definition, QString *error = nullptr);
		/// Each symbol of the collection a part is linked to, replaced by a
		/// copy kept with the part: a symbol edited for one part does not
		/// change the others; how many were copied
	int copyLinked(PartsDatabase &database, const PartsArchive::SymbolReader &reader);
		/// The stored symbol @p location given @p definition, edited in
		/// the symbol editor (Brandon, 2026-12-18); false when it is not
		/// there or cannot be written
	bool replace(PartsDatabase &database, const QString &location,
				 const QByteArray &definition, QString *error = nullptr);
}

#endif // PARTSDBSYMBOLS_H
