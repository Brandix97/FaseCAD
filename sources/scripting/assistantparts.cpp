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
#include "assistantparts.h"

#include "../partsdb/partscatalogdialog.h"
#include "../partsdb/partsdatabase.h"
#include "../utils/fasecadaccount.h"
#include "../utils/fasecadservices.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>
#include <QUrlQuery>

namespace {
constexpr int max_rows = 40;

QJsonObject failed(const QString &error)
{
	return {{QStringLiteral("error"), error}};
}

QJsonObject tool(const QString &name, const QString &description, const QList<QPair<QString, QString>> &fields)
{
	QJsonObject properties;
	QJsonArray required;
	for (const auto &field : fields) {
		QJsonObject property{{QStringLiteral("type"), QStringLiteral("string")},
							 {QStringLiteral("description"), field.second}};
		if (field.first == QLatin1String("source"))
			property.insert(QStringLiteral("enum"), QJsonArray{QStringLiteral("mine"), QStringLiteral("official")});
		properties.insert(field.first, property);
		required.append(field.first);
	}
	return {{QStringLiteral("name"), name},
			{QStringLiteral("description"), description},
			{QStringLiteral("strict"), true},
			{QStringLiteral("input_schema"), QJsonObject{
				{QStringLiteral("type"), QStringLiteral("object")},
				{QStringLiteral("properties"), properties},
				{QStringLiteral("required"), required},
				{QStringLiteral("additionalProperties"), false}}}};
}

	//A value of a query, a + in it kept as one
QString asked(const QString &value)
{
	return QString::fromLatin1(QUrl::toPercentEncoding(value));
}

QUrl catalogUrl(const QList<QPair<QString, QString>> &items)
{
	QUrlQuery query;
	for (const auto &item : items)
		if (!item.second.isEmpty() || item.first == QLatin1String("lista"))
			query.addQueryItem(item.first, asked(item.second));
	QUrl url = PartsCatalogDialog::serverUrl();
	url.setQuery(query);
	return url;
}

QJsonObject withoutOwn(QJsonObject part)
{
	for (const char *key : {"internal_reference", "supplier", "supplier_reference", "price",
							"notes", "translations", "connections"})
		part.remove(QLatin1String(key));
	return part;
}

QString nameOf(const Part &part)
{
	return (part.manufacturer + QLatin1Char(' ') + part.order_number).trimmed();
}
}

AssistantParts::AssistantParts(QNetworkAccessManager *network, QObject *parent) :
	QObject(parent),
	m_network(network)
{}

QJsonArray AssistantParts::tools()
{
	const QPair<QString, QString> source{QStringLiteral("source"), QStringLiteral(
		"mine: the parts database of the user. official: the catalog of fasecad.com")};
	return {
		tool(QStringLiteral("search_parts"), QStringLiteral(
				"Search real articles by manufacturer in the parts database of the user or in the "
				"official FaseCAD catalog. Returns at most 40 rows, the total, and, when nothing "
				"matches, the manufacturers and categories there are."),
			 {source,
			  {QStringLiteral("text"), QStringLiteral("Words that must all be in the order number, description, designation, category or ratings; empty for any")},
			  {QStringLiteral("manufacturer"), QStringLiteral("The manufacturer, empty for any")},
			  {QStringLiteral("category"), QStringLiteral("The category as listed, empty for any")}}),
		tool(QStringLiteral("part_details"), QStringLiteral(
				"All the technical data of one article: ratings, size, functions pin by pin, and, for "
				"one of the user, the symbols it is placed with (locations for qet.addElement)."),
			 {source,
			  {QStringLiteral("manufacturer"), QStringLiteral("Of the user's article; empty for the official catalog")},
			  {QStringLiteral("order_number"), QStringLiteral("Of the user's article; empty for the official catalog")},
			  {QStringLiteral("id"), QStringLiteral("The id of the official article; empty for the user's")}}),
		tool(QStringLiteral("add_official_part"), QStringLiteral(
				"Put an article of the official catalog into the parts database of the user, with its "
				"symbols, photo and models, so qet.setElementPart() can give it to a symbol. One already "
				"there is kept as it is. Returns its details."),
			 {{QStringLiteral("id"), QStringLiteral("The id search_parts gave")}})};
}

bool AssistantParts::handles(const QString &tool)
{
	return tool == QLatin1String("search_parts") || tool == QLatin1String("part_details")
			|| tool == QLatin1String("add_official_part");
}

QJsonObject AssistantParts::described(const Part &part)
{
	QJsonObject object = withoutOwn(PartsDatabase::toJson(part));
	object.insert(QStringLiteral("symbols"), QJsonArray::fromStringList(part.symbols));
	return object;
}

void AssistantParts::abort()
{
	if (!m_reply) return;
	QNetworkReply *reply = m_reply;
	m_reply = nullptr;
	reply->abort();
	reply->deleteLater();
}

void AssistantParts::run(const QString &tool, const QJsonObject &input, const Done &done)
{
	const auto value = [&input](const char *key) {
		return input.value(QLatin1String(key)).toString().trimmed();
	};
	const bool official = value("source") == QLatin1String("official");
	if (tool == QLatin1String("search_parts")) {
		if (!official) {
			done(searchMine(input));
			return;
		}
		askCatalog(catalogUrl({{QStringLiteral("lista"), QString()},
							   {QStringLiteral("q"), value("text")},
							   {QStringLiteral("fabricante"), value("manufacturer")},
							   {QStringLiteral("categoria"), value("category")}}), done,
				   [](const QByteArray &data) {
			const QJsonObject list = QJsonDocument::fromJson(data).object();
			QJsonArray rows;
			for (const QJsonValue &row : list.value(QStringLiteral("piezas")).toArray()) {
				if (rows.size() >= max_rows) break;
				QJsonObject part;
				for (const char *key : {"id", "manufacturer", "order_number", "designation",
										"description", "category", "voltage", "current"}) {
					const QJsonValue shown = row.toObject().value(QLatin1String(key));
					if (!shown.toString().isEmpty()) part.insert(QLatin1String(key), shown);
				}
				rows.append(part);
			}
			QJsonObject answer{{QStringLiteral("total"), list.value(QStringLiteral("total"))},
							   {QStringLiteral("parts"), rows}};
			if (rows.isEmpty()) {
				answer.insert(QStringLiteral("manufacturers"), list.value(QStringLiteral("fabricantes")));
				answer.insert(QStringLiteral("categories"), list.value(QStringLiteral("categorias")));
			}
			return answer;
		});
		return;
	}
	if (tool == QLatin1String("part_details") && !official) {
		done(detailsMine(value("manufacturer"), value("order_number")));
		return;
	}
	const QString id = value("id");
	if (id.isEmpty()) {
		done(failed(QStringLiteral("no id given")));
		return;
	}
	if (tool == QLatin1String("part_details")) {
		askCatalog(catalogUrl({{QStringLiteral("datos"), id}}), done, [](const QByteArray &data) {
			const QJsonObject answer = QJsonDocument::fromJson(data).object();
			return QJsonObject{{QStringLiteral("id"), answer.value(QStringLiteral("id"))},
							   {QStringLiteral("part"), withoutOwn(answer.value(QStringLiteral("part")).toObject())}};
		});
		return;
	}
	if (!PartsDatabase::isEnabled()) {
		done(failed(QStringLiteral("the parts database is turned off in the settings of FaseCAD")));
		return;
	}
	askCatalog(catalogUrl({{QStringLiteral("pieza"), id}}), done, [this](const QByteArray &data) {
		QString error;
		Part part;
		const int stored = PartsCatalogDialog::store(data, false, &error, &part);
		if (stored < 0) return failed(error);
		if (stored > 0) emit added(nameOf(part));
		QJsonObject answer = detailsMine(part.manufacturer, part.order_number);
		answer.insert(QStringLiteral("added"), stored > 0);
		return answer;
	});
}

QJsonObject AssistantParts::searchMine(const QJsonObject &input) const
{
	if (!PartsDatabase::isEnabled())
		return failed(QStringLiteral("the parts database is turned off in the settings of FaseCAD"));
	PartsDatabase database;
	QString error;
	if (!database.open(PartsDatabase::path(), &error)) return failed(error);
	const QString manufacturer = input.value(QStringLiteral("manufacturer")).toString().trimmed();
	const QString category = input.value(QStringLiteral("category")).toString().trimmed();
	const QStringList words = input.value(QStringLiteral("text")).toString()
			.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
	int total = 0;
	QJsonArray rows;
	for (const Part &part : database.parts()) {
		if (!manufacturer.isEmpty() && part.manufacturer.compare(manufacturer, Qt::CaseInsensitive) != 0) continue;
			//A category by the name the database has, or as it is shown
		if (!category.isEmpty() && !PartCategoryPath::isWithin(part.category, category)
			&& !PartCategoryPath::isWithin(database.categoryLabel(part.category), category)) continue;
		const QString text = QStringList{part.manufacturer, part.order_number, part.designation,
										 part.description, part.model, part.category,
										 database.categoryLabel(part.category), part.voltage,
										 part.current}.join(QLatin1Char(' '));
		bool all = true;
		for (const QString &word : words) all = all && text.contains(word, Qt::CaseInsensitive);
		if (!all) continue;
		++total;
		if (rows.size() >= max_rows) continue;
		QJsonObject row{{QStringLiteral("manufacturer"), part.manufacturer},
						{QStringLiteral("order_number"), PartsDatabase::orderKey(part.id, part.order_number)}};
		const std::pair<const char *, QString> shown[] = {
			{"designation", part.designation}, {"description", part.description},
			{"category", part.category}, {"voltage", part.voltage}, {"current", part.current},
			{"code_letter", part.code_letter}};
		for (const auto &[key, value] : shown)
			if (!value.isEmpty()) row.insert(QLatin1String(key), value);
		rows.append(row);
	}
	QJsonObject answer{{QStringLiteral("total"), total}, {QStringLiteral("parts"), rows}};
	if (rows.isEmpty()) {
		answer.insert(QStringLiteral("manufacturers"), QJsonArray::fromStringList(database.manufacturers()));
		answer.insert(QStringLiteral("categories"), QJsonArray::fromStringList(database.categories()));
	}
	return answer;
}

QJsonObject AssistantParts::detailsMine(const QString &manufacturer, const QString &order_number) const
{
	if (!PartsDatabase::isEnabled())
		return failed(QStringLiteral("the parts database is turned off in the settings of FaseCAD"));
	PartsDatabase database;
	QString error;
	if (!database.open(PartsDatabase::path(), &error)) return failed(error);
	const std::optional<Part> part = database.part(database.findPart(manufacturer, order_number));
	if (!part) return failed(QStringLiteral("the parts database has no such article"));
	QJsonObject object = described(*part);
	object.insert(QStringLiteral("order_number"), PartsDatabase::orderKey(part->id, part->order_number));
	return {{QStringLiteral("part"), object}};
}

void AssistantParts::askCatalog(const QUrl &url, const Done &done,
								const std::function<QJsonObject(const QByteArray &data)> &read)
{
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FaseCAD"));
	request.setTransferTimeout(60000);
	FaseCadAccount::applyTo(request);
	QNetworkReply *reply = m_network->get(request);
	m_reply = reply;
	connect(reply, &QNetworkReply::finished, this, [this, reply, done, read]() {
		if (m_reply != reply) return;   //aborted
		m_reply = nullptr;
		reply->deleteLater();
		if (reply->error() == QNetworkReply::NoError) {
			done(read(reply->readAll()));
			return;
		}
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		QString error = QStringLiteral("the official catalog cannot be reached: ") + reply->errorString();
		if (status == 401)
			error = QStringLiteral("the official catalog needs the user to sign in to fasecad.com");
		else if (status == 402)
			error = QStringLiteral("the official catalog is part of FaseCAD Pro, which this account has not");
		else if (status == 404)
			error = QStringLiteral("the official catalog has no such article");
		else if (status == 409) {
			error = QStringLiteral("the session was closed: the account is open on another computer");
			FaseCadServices::instance()->sessionClosed();
		} else if (status == 429)
			error = QStringLiteral("too many requests to the official catalog: try again in an hour");
		else if (status == 503)
			error = QStringLiteral("the official catalog is not open yet");
		done(failed(error));
	});
}
