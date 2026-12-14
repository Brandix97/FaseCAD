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
#ifndef PROJECTPARTS_H
#define PROJECTPARTS_H

#include "partsarchive.h"

#include <QByteArray>
#include <QDomElement>
#include <QHash>
#include <QList>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <memory>
#include <optional>

class QETProject;

/**
	@brief The ProjectParts class keeps, in a project, a copy of each part
	of the parts database it uses (Brandon, 2026-12-14): its data, its
	accessories, its images, DXF drawings and 3D models, as a .faspart
	(PartsArchive). A project opened on a computer whose parts database
	has not these parts still reads them: PartsDatabase::openWithCopies()
	reads the copies of every open project behind the database.

	The copies are written by a save, from the parts database, and kept
	as they are when the database has not the part. They are never put
	in the parts database but by the user (PartsSyncDialog).
*/
class ProjectParts
{
	public:
			/// A copy: the part named by its manufacturer and its order
			/// number, its .faspart, and what tells two copies apart
		struct Copy {
			QString manufacturer;
			QString order_number;
			QByteArray faspart;
			QByteArray fingerprint;
			bool operator==(const Copy &other) const {
				return manufacturer == other.manufacturer
						&& order_number == other.order_number
						&& faspart == other.faspart;
			}
		};

		ProjectParts();
		~ProjectParts();
		ProjectParts(const ProjectParts &) = delete;
		ProjectParts &operator=(const ProjectParts &) = delete;

		static QString key(const QString &manufacturer, const QString &order_number);
			/// What tells two contents apart, wherever they are: the ids of
			/// a database and the places of the symbols left out
		static QByteArray fingerprint(const PartsArchive::Content &content);
		static std::optional<Copy> copyOf(const PartsArchive::Content &content,
										  QString *error = nullptr);
		static std::optional<PartsArchive::Content> contentOf(const Copy &copy,
															  QString *error = nullptr);

		bool isEmpty() const {return m_copies.isEmpty();}
		QList<Copy> copies() const {return m_copies.values();}
		std::optional<Copy> copy(const QString &manufacturer,
								 const QString &order_number) const;
		void setCopies(const QList<Copy> &copies);

			/// The parts @p project uses: of its devices, of its busbars,
			/// the enclosures of its cabinets; manufacturer, order number
		static QList<QPair<QString, QString>> usedParts(QETProject *project);
			/// The copies made again from @p database for what @p project
			/// uses, the accessories of its parts and the cable types of
			/// its cables with them; a part @p database has not keeps the
			/// copy there is. True when the copies changed.
		bool refresh(QETProject *project, const PartsDatabase &database);
			/// The parts of @p project read from its copies: @p database
			/// has them not
		QList<QPair<QString, QString>> takenFromCopies(QETProject *project,
														const PartsDatabase &database) const;

			/// <parts>, the copies in it; nothing without copies
		void toXml(QDomElement &root) const;
			/// The copies of <parts> of @p root; one whose content is not
			/// in the element is read from @p files (a container)
		void fromXml(const QDomElement &root,
					 const QHash<QString, QByteArray> &files = {});
			/// The entry of a container the copy @p copy is written to
		static QString fileEntry(const Copy &copy);

			/// The copies as a database of their own, made when first read
		std::shared_ptr<const PartsDatabase> database() const;

	private:
		QMap<QString, Copy> m_copies;
		mutable std::shared_ptr<PartsDatabase> m_database;
		mutable std::shared_ptr<class QTemporaryDir> m_database_dir;
};

#endif // PROJECTPARTS_H
