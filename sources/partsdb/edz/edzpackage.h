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
#ifndef EDZPACKAGE_H
#define EDZPACKAGE_H

#include "../partsarchive.h"

#include <QHash>
#include <QList>
#include <QStringList>

/**
	A manufacturer's part package (.edz, a 7z archive): its manifest lists
	one or more articles, each with its part data (XML), connection points,
	manufacturer, picture, macros and documents.
*/
class EdzPackage
{
	public:
			/// A document of the package (a data sheet): not part of a .faspart
		struct Document {
			QString name;
			QByteArray content;
		};
			/// One article, as FaseCAD's parts database keeps it
		struct Article {
			PartsArchive::Content content;
			QList<Document> documents;
			QStringList remarks;	///< What was left out or guessed
		};

		bool open(const QString &path, QString *error);
		QStringList articleNames() const;
		Article article(int index) const;

	private:
		struct Item {
			QString type;
			QString name;
			QString locator;
		};
		struct Package {
			QString key;
			QString name;
			QList<Item> items;
		};

		QByteArray entry(const Item &item) const;
		QList<Item> itemsOf(const Package &package, const QString &type) const;

		QHash<QString, QByteArray> m_entries;	///< lower case path, '/'
		QList<Package> m_packages;
};

#endif // EDZPACKAGE_H
