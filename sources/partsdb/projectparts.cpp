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
#include "projectparts.h"

#include "partscabletypes.h"
#include "partslinks.h"
#include "../busbar/busbars.h"
#include "../cabinet/cabinetenclosure.h"
#include "../cabinet/cabinetitem.h"
#include "../cable/cable.h"
#include "../dataBase/projectdatabase.h"
#include "../diagram.h"
#include "../qetproject.h"

#include <QCryptographicHash>
#include <QDomDocument>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUuid>

namespace {
		/// Every ProjectParts there is: the copies the parts database
		/// reads behind it (PartsDatabase::openWithCopies())
	QList<ProjectParts *> &everyParts()
	{
		static QList<ProjectParts *> list;
		return list;
	}

	void registerSource()
	{
		static bool done = false;
		if (done) return;
		done = true;
		PartsDatabase::setCopiesSource([]() {
			QList<std::shared_ptr<const PartsDatabase>> result;
			for (const ProjectParts *parts : std::as_const(everyParts())) {
				if (parts->isEmpty()) continue;
				if (auto database = parts->database()) result << database;
			}
			return result;
		});
	}

	const QString parts_tag = QStringLiteral("parts");
	const QString part_tag = QStringLiteral("part");
}

ProjectParts::ProjectParts()
{
	registerSource();
	everyParts() << this;
}

ProjectParts::~ProjectParts()
{
	everyParts().removeAll(this);
}

QString ProjectParts::key(const QString &manufacturer, const QString &order_number)
{
	return manufacturer.trimmed().toLower() + QLatin1Char('\t')
			+ order_number.trimmed().toLower();
}

/**
	@brief ProjectParts::fingerprint
	@return the SHA-1 of what @p content says of its part: its data, its
	accessories, its files and its symbols, not the id the part has in a
	database nor where its symbols are in a collection
*/
QByteArray ProjectParts::fingerprint(const PartsArchive::Content &content)
{
	QJsonObject part = PartsDatabase::toJson(content.part);
	part.remove(QStringLiteral("id"));
	part.remove(QStringLiteral("symbols"));
	QCryptographicHash hash(QCryptographicHash::Sha1);
	hash.addData(QJsonDocument(part).toJson(QJsonDocument::Compact));
	for (const PartsArchive::Accessory &accessory : content.accessories) {
		hash.addData(QStringLiteral("\naccessory\t%1\t%2\t%3")
					 .arg(accessory.manufacturer, accessory.order_number)
					 .arg(accessory.quantity).toUtf8());
	}
	for (const PartsArchive::File &file : content.files) {
		hash.addData(QStringLiteral("\nfile\t%1\t%2\t%3\t%4\t")
					 .arg(int(file.kind)).arg(file.name, file.pose, file.plate).toUtf8());
		hash.addData(QCryptographicHash::hash(file.content, QCryptographicHash::Sha1));
	}
	for (const PartsArchive::SymbolFile &symbol : content.symbols) {
		hash.addData(QStringLiteral("\nsymbol\t%1\t").arg(symbol.name).toUtf8());
		hash.addData(QCryptographicHash::hash(symbol.definition, QCryptographicHash::Sha1));
	}
	return hash.result().toHex();
}

std::optional<ProjectParts::Copy> ProjectParts::copyOf(const PartsArchive::Content &content,
													   QString *error)
{
	Copy copy;
	copy.manufacturer = content.part.manufacturer;
	copy.order_number = content.part.order_number;
	copy.faspart = PartsArchive::toBytes(content, error);
	if (copy.faspart.isEmpty()) return std::nullopt;
	copy.fingerprint = fingerprint(content);
	return copy;
}

std::optional<PartsArchive::Content> ProjectParts::contentOf(const Copy &copy, QString *error)
{
	return PartsArchive::fromBytes(copy.faspart, error);
}

std::optional<ProjectParts::Copy> ProjectParts::copy(const QString &manufacturer,
													 const QString &order_number) const
{
	const auto it = m_copies.constFind(key(manufacturer, order_number));
	if (it == m_copies.cend()) return std::nullopt;
	return *it;
}

void ProjectParts::setCopies(const QList<Copy> &copies)
{
	QMap<QString, Copy> map;
	for (const Copy &copy : copies) {
		map.insert(key(copy.manufacturer, copy.order_number), copy);
	}
	if (map.keys() == m_copies.keys() && map.values() == m_copies.values()) return;
	m_copies = map;
	m_database.reset();
	m_database_dir.reset();
}

/**
	@brief ProjectParts::usedParts
	@return the parts @p project uses, without building a folio: those
	of the information of its devices (their manufacturer and reference,
	and their list of parts), those of its busbars, and the enclosures of
	its cabinet folios
*/
QList<QPair<QString, QString>> ProjectParts::usedParts(QETProject *project)
{
	QList<QPair<QString, QString>> result;
	QSet<QString> seen;
	const auto add = [&](const QString &manufacturer, const QString &order_number) {
		if (order_number.trimmed().isEmpty()) return;
		if (seen.contains(key(manufacturer, order_number))) return;
		seen.insert(key(manufacturer, order_number));
		result.append({manufacturer.trimmed(), order_number.trimmed()});
	};
	if (!project) return result;

	if (projectDataBase *database = project->dataBase()) {
		QSqlQuery query = database->newQuery(
					QStringLiteral("SELECT e.uuid FROM element e "
								   "JOIN diagram d ON d.uuid = e.diagram_uuid "
								   "ORDER BY d.pos, e.pos"));
		if (query.exec()) {
			while (query.next()) {
				const DiagramContext information =
						database->elementInformation(QUuid(query.value(0).toString()));
				add(information.value(QStringLiteral("manufacturer")).toString(),
					information.value(QStringLiteral("manufacturer_reference")).toString());
				for (const PartsLinks::Link &link : PartsLinks::decode(
						 information.value(PartsLinks::infoKey()).toString())) {
					add(link.manufacturer, link.order_number);
				}
			}
		}
	}

	for (const Busbars::TapRow &tap : Busbars::taps(project)) {
		const qsizetype tab = tap.part.indexOf(QLatin1Char('\t'));
		if (tab > 0) add(tap.part.left(tab), tap.part.mid(tab + 1));
	}

	const auto addEnclosure = [&](const QString &text) {
		if (text.isEmpty()) return;
		const CabinetEnclosure::Enclosure enclosure =
				CabinetEnclosure::Enclosure::fromString(text);
		if (enclosure.source == CabinetEnclosure::Enclosure::Source::Parts)
			add(enclosure.manufacturer, enclosure.order_number);
	};
	for (Diagram *folio : project->folios()) {
		if (!folio || !folio->isCabinetFolio()) continue;
		if (folio->isLoaded()) {
			for (QGraphicsItem *item : folio->items()) {
				if (auto *part = dynamic_cast<CabinetItem *>(item))
					addEnclosure(part->properties().enclosure);
			}
			continue;
		}
		const QDomElement xml = folio->deferredXml();
		const QDomNodeList items = xml.elementsByTagName(QStringLiteral("cabinet_item"));
		for (int i = 0 ; i < items.size() ; ++i) {
			addEnclosure(items.at(i).toElement().attribute(QStringLiteral("enclosure")));
		}
	}
	return result;
}

/**
	@brief ProjectParts::refresh
	Make the copies again for what @p project uses, from @p database: a
	part it has is copied as it is there, one it has not keeps the copy
	the project has. Copies of parts no more used go.
*/
bool ProjectParts::refresh(QETProject *project, const PartsDatabase &database)
{
	QList<QPair<QString, QString>> queue = usedParts(project);

		//The cable types of its cables which are parts of the database
	if (project && database.isOpen()) {
		QSet<QString> types;
		for (Cable *cable : project->cables()) {
			if (cable && !cable->type().trimmed().isEmpty())
				types.insert(cable->type().trimmed());
		}
		if (!types.isEmpty()) {
			for (const Part &part : database.parts()) {
				if (part.category != PartsDatabase::cablesCategory()
						&& !part.category.startsWith(PartsDatabase::cablesCategory() + QLatin1Char('/')))
					continue;
				if (types.contains(PartsCableTypes::typeName(part)))
					queue.append({part.manufacturer, part.order_number});
			}
		}
	}

	QMap<QString, Copy> copies;
	for (int i = 0 ; i < queue.size() ; ++i) {
		const QString manufacturer = queue.at(i).first;
		const QString order_number = queue.at(i).second;
		const QString k = key(manufacturer, order_number);
		if (copies.contains(k)) continue;

		std::optional<PartsArchive::Content> content;
		std::optional<Copy> made;
		const qint64 id = database.isOpen() ? database.findPart(manufacturer, order_number) : 0;
		if (id > 0) {
				//Its symbols are in the project's collection already
			content = PartsArchive::contentOf(database, id,
											  [](const QString &) {
												  return PartsArchive::SymbolFile();
											  });
			if (content) {
				const QByteArray print = fingerprint(*content);
				const auto old = m_copies.constFind(k);
					//The same part: the same bytes, a save changes nothing
				if (old != m_copies.cend() && old->fingerprint == print) made = *old;
				else made = copyOf(*content);
			}
		}
		if (!made) {
			const auto old = m_copies.constFind(k);
			if (old == m_copies.cend()) continue;
			made = *old;
			content = contentOf(*old);
		}
		copies.insert(k, *made);
		if (content) {
			for (const PartsArchive::Accessory &accessory : content->accessories)
				queue.append({accessory.manufacturer, accessory.order_number});
		}
	}

	if (copies.keys() == m_copies.keys() && copies.values() == m_copies.values())
		return false;
	setCopies(copies.values());
	return true;
}

QList<QPair<QString, QString>> ProjectParts::takenFromCopies(QETProject *project,
															 const PartsDatabase &database) const
{
	Q_UNUSED(project)
	QList<QPair<QString, QString>> result;
	for (const Copy &copy : m_copies) {
		if (!database.isOpen() || database.findPart(copy.manufacturer, copy.order_number) <= 0)
			result.append({copy.manufacturer, copy.order_number});
	}
	return result;
}

QString ProjectParts::fileEntry(const Copy &copy)
{
	return QStringLiteral("parts/%1.faspart").arg(QString::fromLatin1(copy.fingerprint));
}

/**
	@brief ProjectParts::toXml
	Write <parts> in @p root, a <part> for each copy, its .faspart in
	base64; nothing for a project without copies, as it was before
*/
void ProjectParts::toXml(QDomElement &root) const
{
	if (m_copies.isEmpty()) return;
	QDomDocument document = root.ownerDocument();
	QDomElement parts = document.createElement(parts_tag);
	for (const Copy &copy : m_copies) {
		QDomElement part = document.createElement(part_tag);
		part.setAttribute(QStringLiteral("manufacturer"), copy.manufacturer);
		part.setAttribute(QStringLiteral("order_number"), copy.order_number);
		part.setAttribute(QStringLiteral("fingerprint"), QString::fromLatin1(copy.fingerprint));
		part.appendChild(document.createTextNode(QString::fromLatin1(copy.faspart.toBase64())));
		parts.appendChild(part);
	}
	root.appendChild(parts);
}

void ProjectParts::fromXml(const QDomElement &root, const QHash<QString, QByteArray> &files)
{
	QList<Copy> copies;
	const QDomElement parts = root.firstChildElement(parts_tag);
	for (QDomElement part = parts.firstChildElement(part_tag) ; !part.isNull() ;
		 part = part.nextSiblingElement(part_tag)) {
		Copy copy;
		copy.manufacturer = part.attribute(QStringLiteral("manufacturer"));
		copy.order_number = part.attribute(QStringLiteral("order_number"));
		copy.fingerprint = part.attribute(QStringLiteral("fingerprint")).toLatin1();
		const QString file = part.attribute(QStringLiteral("file"));
		copy.faspart = file.isEmpty()
				? QByteArray::fromBase64(part.text().trimmed().toLatin1())
				: files.value(file);
		if (copy.order_number.isEmpty() || copy.faspart.isEmpty()) continue;
		if (copy.fingerprint.isEmpty()) {
			if (const auto content = contentOf(copy)) copy.fingerprint = fingerprint(*content);
		}
		copies << copy;
	}
	setCopies(copies);
}

/**
	@brief ProjectParts::database
	@return the copies as a database of their own, in a temporary folder,
	made when first asked for and again after the copies changed
*/
std::shared_ptr<const PartsDatabase> ProjectParts::database() const
{
	if (m_database) return m_database;
	if (m_copies.isEmpty()) return nullptr;
	auto dir = std::make_shared<QTemporaryDir>();
	if (!dir->isValid()) return nullptr;
	auto database = std::make_shared<PartsDatabase>();
	if (!database->open(dir->filePath(QStringLiteral("parts.sqlite")))) return nullptr;
	QList<PartsArchive::Content> contents;
	for (const Copy &copy : m_copies) {
		if (auto content = contentOf(copy)) contents << *content;
	}
		//Twice: the accessories are found once every part is there
	QHash<int, qint64> ids;
	for (int pass = 0 ; pass < 2 ; ++pass) {
		for (int i = 0 ; i < contents.size() ; ++i) {
			const qint64 id = PartsArchive::store(*database, contents.at(i), ids.value(i, 0),
												  PartsArchive::SymbolWriter());
			if (id > 0) ids.insert(i, id);
		}
	}
	m_database_dir = dir;
	m_database = database;
	return m_database;
}
