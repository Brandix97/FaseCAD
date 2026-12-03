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
#ifndef ELEMENTSCATALOG_H
#define ELEMENTSCATALOG_H

#include "../NameList/nameslist.h"

#include <QHash>
#include <QList>
#include <QMutex>
#include <QPair>
#include <QSet>
#include <QString>

/**
	What the collection panel shows of each symbol and folder of the
	collections -- its names and its information -- kept in one file, so
	that the program starts without opening thousands of files, each of
	which an antivirus may check (Brandon, 2026-12-02).

	A file is read again when its size or its date changed. The catalog
	that comes with the program (packaged beside the elements folder,
	"elements.catalog") says what a collection just installed holds, by
	size alone, since unpacking changes dates; without it, or with a
	damaged one, the files are read, once.

	Safe to use from the threads that load the collection.
*/
class ElementsCatalog
{
	public:
		struct Entry
		{
				/// Whether the file could be read
			bool ok = false;
			NamesList names;
				/// The element informations, in their order
			QList<QPair<QString, QString>> informations;

			QString information(const QString &key) const;
			bool operator==(const Entry &other) const
			{return ok == other.ok && names == other.names && informations == other.informations;}
		};

			/// The catalog of the program, read from its data folder, and
			/// from the one packaged
		static ElementsCatalog &instance();
		ElementsCatalog() = default;

			/// The entry of @p file, a symbol or a qet_directory
		Entry entry(const QString &file);
			/// The same, always read from the file
		static Entry read(const QString &file);

			/// Read the catalog written to @p path by save()
		bool load(const QString &path);
			/// Write it to @p path, when something changed; only what was
			/// asked for since it was loaded
		bool save(const QString &path);
			/// Read the packaged catalog @p path of the collection @p root
		bool loadPackaged(const QString &path, const QString &root);
			/// Write the packaged catalog of the collection @p root
		static bool writePackaged(const QString &root, const QString &path, int *count = nullptr);

			/// How many files were read for want of an entry
		int readCount() const {return m_read_count;}
		static QString userPath();
		static QString packagedPath();

	private:
		struct Kept
		{
			qint64 size = -1;
			qint64 date = 0;
			Entry entry;
		};
		QMutex m_mutex;
		QHash<QString, Kept> m_kept;
			/// By the path in the collection
		QHash<QString, Kept> m_packaged;
		QString m_root;
		QSet<QString> m_asked;
		bool m_changed = false;
		int m_read_count = 0;
};

#endif // ELEMENTSCATALOG_H
