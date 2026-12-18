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
#include "partsdbsymbols.h"

#include "partsdatabase.h"

#include <QDomDocument>
#include <QFileInfo>
#include <QUrl>

namespace PartsDbSymbols
{
namespace
{
	const QString prefix = QStringLiteral("partsdb:");

	QString encode(const QString &text)
	{
		return QString::fromLatin1(QUrl::toPercentEncoding(text));
	}
}

bool isStored(const QString &location)
{
	return location.startsWith(prefix);
}

QString location(qint64 part_id, const QString &file_name)
{
	return prefix + QString::number(part_id) + QLatin1Char('/') + encode(file_name);
}

bool decode(const QString &location, qint64 *part_id, QString *file_name)
{
	if (!isStored(location)) return false;
	const QStringList parts = location.mid(prefix.size()).split(QLatin1Char('/'));
	bool ok = false;
	const qint64 id = parts.size() == 2 ? parts.at(0).toLongLong(&ok) : 0;
	if (!ok || id <= 0 || parts.at(1).isEmpty()) return false;
	if (part_id) *part_id = id;
	if (file_name) *file_name = QUrl::fromPercentEncoding(parts.at(1).toLatin1());
	return true;
}

QString fileName(const QString &location)
{
	QString name;
	return decode(location, nullptr, &name) ? name : QString();
}

bool isSymbol(const QByteArray &definition)
{
	QDomDocument document;
	if (!document.setContent(definition)) return false;
	const QDomElement root = document.documentElement();
	return root.tagName() == QLatin1String("definition")
			&& root.attribute(QStringLiteral("type")) == QLatin1String("element");
}

PartsArchive::SymbolFile read(const PartsDatabase &database, const QString &location)
{
	PartsArchive::SymbolFile symbol;
	qint64 part = 0;
	QString name;
	if (!decode(location, &part, &name)) return symbol;
	for (const PartFile &file : database.files(part))
	{
		if (file.kind != PartFileKind::Symbol || file.file_name != name) continue;
		symbol.name = name;
		symbol.definition = database.fileContent(file.id);
		return symbol;
	}
	return symbol;
}
QString copyBaseName(const Part &part)
{
	QStringList words;
	for (const QString &word : {part.manufacturer.trimmed(), part.order_number.trimmed()})
		if (!word.isEmpty()) words << word;
	QString name = words.join(QLatin1Char('-'));
	for (QChar &c : name)
		if (QStringLiteral("\\/:*?\"<>|").contains(c) || c.unicode() < 32)
			c = QLatin1Char('_');
	return name;
}

QString store(PartsDatabase &database, qint64 part_id, const QString &base_name,
			  const QByteArray &definition, QString *error)
{
	const QString base = base_name.isEmpty() ? QStringLiteral("symbol") : base_name;
	const QList<PartFile> files = database.files(part_id);
	for (int attempt = 1 ; attempt < 1000 ; ++attempt) {
		const QString candidate = attempt == 1
				? base + QStringLiteral(".elmt")
				: QStringLiteral("%1-%2.elmt").arg(base).arg(attempt);
		bool taken = false;
		for (const PartFile &existing : files) {
			if (existing.kind != PartFileKind::Symbol || existing.file_name != candidate)
				continue;
			if (database.fileContent(existing.id) == definition)
				return location(part_id, candidate);
			taken = true;
			break;
		}
		if (taken) continue;
		if (database.addFile(part_id, PartFileKind::Symbol, candidate, definition, error) <= 0)
			return QString();
		return location(part_id, candidate);
	}
	return QString();
}

int copyLinked(PartsDatabase &database, const PartsArchive::SymbolReader &reader)
{
	int copied = 0;
	if (!reader) return copied;
	for (const Part &listed : database.parts()) {
		std::optional<Part> part = database.part(listed.id);
		if (!part) continue;
		bool changed = false;
		for (QString &symbol : part->symbols) {
			if (symbol.trimmed().isEmpty() || isStored(symbol)) continue;
			const PartsArchive::SymbolFile file = reader(symbol);
			if (!isSymbol(file.definition)) continue;
			QString name = copyBaseName(*part);
			if (name.isEmpty()) name = QFileInfo(file.name).completeBaseName();
			const QString stored = store(database, part->id, name, file.definition, nullptr);
			if (stored.isEmpty()) continue;
			symbol = stored;
			changed = true;
			++copied;
		}
		if (changed) database.updatePart(*part);
	}
	return copied;
}

bool replace(PartsDatabase &database, const QString &location,
			 const QByteArray &definition, QString *error)
{
	qint64 part = 0;
	QString name;
	if (!decode(location, &part, &name) || !isSymbol(definition)) return false;
	for (const PartFile &file : database.files(part))
	{
		if (file.kind != PartFileKind::Symbol || file.file_name != name) continue;
		if (database.fileContent(file.id) == definition) return true;
		if (!database.removeFile(file.id, error)) return false;
		return database.addFile(part, PartFileKind::Symbol, name, definition, error) > 0;
	}
	return false;
}

	//resolve() is in partssymbolfiles.cpp, with the collection: what is
	//here is read by the tests of the database alone
}
