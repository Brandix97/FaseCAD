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
#include "elementscatalog.h"

#include "../qetapp.h"

#include "../diagramcontext.h"

#include "pugixml.hpp"

#include <QCoreApplication>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QSaveFile>

namespace
{
	const quint32 magic = 0x46434154;	// "FCAT"
	const quint32 version = 1;

	void writeEntry(QDataStream &out, const ElementsCatalog::Entry &entry)
	{
		out << entry.ok;
		const QList<QString> langs = entry.names.langs();
		out << qint32(langs.size());
		for (const QString &lang : langs)
			out << lang << entry.names[lang];
		out << entry.informations;
	}

	ElementsCatalog::Entry readEntry(QDataStream &in)
	{
		ElementsCatalog::Entry entry;
		qint32 count = 0;
		in >> entry.ok >> count;
		for (int i = 0 ; i < count && in.status() == QDataStream::Ok ; ++i) {
			QString lang, name;
			in >> lang >> name;
			entry.names.addName(lang, name);
		}
		in >> entry.informations;
		return entry;
	}

	bool readHeader(QDataStream &in, qint32 &count)
	{
		in.setVersion(QDataStream::Qt_6_0);
		quint32 file_magic = 0, file_version = 0;
		in >> file_magic >> file_version >> count;
		return in.status() == QDataStream::Ok && file_magic == magic
				&& file_version == version && count >= 0;
	}
}

QString ElementsCatalog::Entry::information(const QString &key) const
{
	for (const auto &pair : informations)
		if (pair.first == key) return pair.second;
	return QString();
}

QString ElementsCatalog::userPath()
{
	return QETApp::dataDir() + QStringLiteral("/elements.catalog");
}

QString ElementsCatalog::packagedPath()
{
	return QETApp::commonElementsDirN() + QStringLiteral(".catalog");
}

ElementsCatalog &ElementsCatalog::instance()
{
		//Made once, whichever thread asks first
	static ElementsCatalog *catalog = []() {
		auto *made = new ElementsCatalog();
		made->load(userPath());
		made->loadPackaged(packagedPath(), QETApp::commonElementsDirN());
		return made;
	}();
	return *catalog;
}

/**
	@brief ElementsCatalog::read
	Read through QFile rather than pugi's load_file(), which fails on
	Windows once the full path reaches 260 characters.
*/
ElementsCatalog::Entry ElementsCatalog::read(const QString &file)
{
	Entry entry;
	QFile device(file);
	if (!device.open(QIODevice::ReadOnly)) return entry;
	const QByteArray data = device.readAll();
	pugi::xml_document document;
	if (data.isEmpty() || !document.load_buffer(data.constData(), data.size()))
		return entry;
	const pugi::xml_node root = document.document_element();
	const QString tag = QString::fromUtf8(root.name());
	entry.ok = tag == QLatin1String("qet-directory") || tag == QLatin1String("definition");
	if (entry.ok)
		entry.names.fromXml(root);
	DiagramContext context;
	context.fromXml(root.child("elementInformations"), QStringLiteral("elementInformation"));
	for (const QString &key : context.keys())
		entry.informations << qMakePair(key, context.value(key).toString());
	return entry;
}

ElementsCatalog::Entry ElementsCatalog::entry(const QString &file)
{
		//Its size and date come from the folder: the file is not opened
	const QFileInfo info(file);
	const qint64 size = info.exists() ? info.size() : -1;
	const qint64 date = info.exists() ? info.lastModified().toMSecsSinceEpoch() : 0;
	{
		QMutexLocker locker(&m_mutex);
		m_asked.insert(file);
		const auto kept = m_kept.constFind(file);
		if (kept != m_kept.constEnd() && kept->size == size && kept->date == date)
			return kept->entry;
		if (kept == m_kept.constEnd() && size >= 0 && !m_root.isEmpty()
				&& file.startsWith(m_root + QLatin1Char('/')))
		{
			const auto packaged = m_packaged.constFind(file.mid(m_root.size() + 1));
			if (packaged != m_packaged.constEnd() && packaged->size == size) {
				Kept known = *packaged;
				known.date = date;
				m_kept.insert(file, known);
				m_changed = true;
				return known.entry;
			}
		}
	}
	const Entry entry = read(file);
	QMutexLocker locker(&m_mutex);
	m_kept.insert(file, Kept{size, date, entry});
	m_changed = true;
	++m_read_count;
	return entry;
}

bool ElementsCatalog::load(const QString &path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return false;
		//At once: read piece by piece it would be slow
	const QByteArray data = file.readAll();
	QDataStream in(data);
	qint32 count = 0;
	if (!readHeader(in, count)) return false;
	QHash<QString, Kept> kept;
	for (int i = 0 ; i < count && in.status() == QDataStream::Ok ; ++i)
	{
		QString name;
		Kept each;
		in >> name >> each.size >> each.date;
		each.entry = readEntry(in);
		kept.insert(name, each);
	}
	if (in.status() != QDataStream::Ok) return false;
	QMutexLocker locker(&m_mutex);
	m_kept = kept;
	m_asked.clear();
	m_changed = false;
	return true;
}

bool ElementsCatalog::save(const QString &path)
{
	QMutexLocker locker(&m_mutex);
	if (!m_changed) return true;
	QByteArray data;
	{
		QDataStream out(&data, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_6_0);
		qint32 count = 0;
		for (auto it = m_kept.constBegin() ; it != m_kept.constEnd() ; ++it)
			count += m_asked.contains(it.key());
		out << magic << version << count;
		for (auto it = m_kept.constBegin() ; it != m_kept.constEnd() ; ++it)
		{
			if (!m_asked.contains(it.key())) continue;
			out << it.key() << it->size << it->date;
			writeEntry(out, it->entry);
		}
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return false;
	file.write(data);
	if (!file.commit()) return false;
	m_changed = false;
	return true;
}

bool ElementsCatalog::loadPackaged(const QString &path, const QString &root)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return false;
	const QByteArray data = file.readAll();
	QDataStream in(data);
	qint32 count = 0;
	if (!readHeader(in, count)) return false;
	QHash<QString, Kept> packaged;
	for (int i = 0 ; i < count && in.status() == QDataStream::Ok ; ++i)
	{
		QString name;
		Kept each;
		in >> name >> each.size;
		each.entry = readEntry(in);
		packaged.insert(name, each);
	}
	if (in.status() != QDataStream::Ok) return false;
	QMutexLocker locker(&m_mutex);
	m_packaged = packaged;
	m_root = root;
	return true;
}

bool ElementsCatalog::writePackaged(const QString &root, const QString &path, int *count)
{
	const QDir folder(root);
	QStringList files;
	QDirIterator it(root, {QStringLiteral("*.elmt"), QStringLiteral("qet_directory")},
					QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext())
		files << folder.relativeFilePath(it.next());
	files.sort();
	QByteArray data;
	{
		QDataStream out(&data, QIODevice::WriteOnly);
		out.setVersion(QDataStream::Qt_6_0);
		out << magic << version << qint32(files.size());
		for (const QString &file : std::as_const(files))
		{
			const QString full = folder.filePath(file);
			out << file << QFileInfo(full).size();
			writeEntry(out, read(full));
		}
	}
	if (count) *count = int(files.size());
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return false;
	file.write(data);
	return file.commit();
}
