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
#include "edzpackage.h"
#include "macrodxf.h"

#include <QCoreApplication>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <cmath>

namespace {

	/// Nothing sensible is that big; a damaged archive could claim anything
constexpr qint64 max_total_size = qint64(1) << 30;

bool readArchive(const QString &path, QHash<QString, QByteArray> *entries, QString *error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		*error = QCoreApplication::translate("EdzPackage", "Cannot read the file: %1").arg(file.errorString());
		return false;
	}
	const QByteArray bytes = file.readAll();

	archive *a = archive_read_new();
	archive_read_support_format_7zip(a);
	archive_read_support_format_zip(a);
	archive_read_support_filter_all(a);
	if (archive_read_open_memory(a, bytes.constData(), size_t(bytes.size())) != ARCHIVE_OK) {
		*error = QCoreApplication::translate("EdzPackage", "Not a valid part package: %1")
				.arg(QString::fromUtf8(archive_error_string(a)));
		archive_read_free(a);
		return false;
	}

	qint64 total = 0;
	archive_entry *header = nullptr;
	int status = ARCHIVE_OK;
	while ((status = archive_read_next_header(a, &header)) == ARCHIVE_OK) {
		if (archive_entry_filetype(header) != AE_IFREG) {
			archive_read_data_skip(a);
			continue;
		}
		const wchar_t *wide = archive_entry_pathname_w(header);
		QString name = wide ? QString::fromWCharArray(wide)
							: QString::fromUtf8(archive_entry_pathname(header));
		name.replace(QLatin1Char('\\'), QLatin1Char('/'));

		QByteArray data;
		if (archive_entry_size_is_set(header) && archive_entry_size(header) > 0
				&& archive_entry_size(header) < max_total_size)
			data.reserve(qsizetype(archive_entry_size(header)));
		char buffer[1 << 16];
		la_ssize_t read = 0;
		while ((read = archive_read_data(a, buffer, sizeof buffer)) > 0) {
			data.append(buffer, qsizetype(read));
			total += read;
			if (total > max_total_size) {
				*error = QCoreApplication::translate("EdzPackage", "The package is too large.");
				archive_read_free(a);
				return false;
			}
		}
		if (read < 0) {
			*error = QCoreApplication::translate("EdzPackage", "Cannot unpack %1: %2")
					.arg(name, QString::fromUtf8(archive_error_string(a)));
			archive_read_free(a);
			return false;
		}
		entries->insert(name.toLower(), data);
	}
	if (status != ARCHIVE_EOF) {
		*error = QCoreApplication::translate("EdzPackage", "The package is damaged: %1")
				.arg(QString::fromUtf8(archive_error_string(a)));
		archive_read_free(a);
		return false;
	}
	archive_read_free(a);
	return true;
}

	/// "de_DE@text;en_US@text;" (or "??_??@{{text}};") as language -> text
QHash<QString, QString> languages(const QString &value)
{
	static const QRegularExpression pattern(
		QStringLiteral("([a-z?]{2}_[A-Z?]{2})@(.*?);(?=[a-z?]{2}_[A-Z?]{2}@|$)"),
		QRegularExpression::DotMatchesEverythingOption);
	QHash<QString, QString> result;
	auto it = pattern.globalMatch(value);
	while (it.hasNext()) {
		const QRegularExpressionMatch match = it.next();
		QString text = match.captured(2);
		if (text.startsWith(QLatin1String("{{")) && text.endsWith(QLatin1String("}}")))
			text = text.mid(2, text.size() - 4);
		result.insert(match.captured(1), text.trimmed());
	}
	return result;
}

	/// The Spanish text of a value in several languages, else English...
QString local(const QString &value)
{
	if (!value.contains(QLatin1Char('@'))) return value.trimmed();
	const QHash<QString, QString> texts = languages(value);
	for (const char *language : {"es_ES", "??_??", "en_US", "de_DE"}) {
		const QString text = texts.value(QLatin1String(language));
		if (!text.isEmpty()) return text;
	}
	for (const QString &text : texts) {
		if (!text.isEmpty()) return text;
	}
	return QString();
}

	/// The number at the start of @p value ("3.6 W", "0,75"), if any
std::optional<double> number(const QString &value)
{
	static const QRegularExpression pattern(
		QStringLiteral("^\\s*([-+]?\\d*[.,]?\\d+(?:[eE][-+]?\\d+)?)"));
	const QRegularExpressionMatch match = pattern.match(value);
	if (!match.hasMatch()) return std::nullopt;
	bool ok = false;
	const double result = match.captured(1).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
	if (!ok) return std::nullopt;
	return result;
}

	/// @p value when it says something ("0" and "" say nothing)
QString given(const QString &value)
{
	const QString text = value.trimmed();
	const std::optional<double> n = number(text);
	if (text.isEmpty() || (n && *n == 0 && text.size() <= 3)) return QString();
	return text;
}

std::optional<double> positive(const QString &value, double factor = 1)
{
	const std::optional<double> n = number(value);
	if (!n || *n <= 0) return std::nullopt;
	return *n * factor;
}

std::optional<double> scaled(const QString &value, double factor = 1)
{
	const std::optional<double> n = number(value);
	if (!n) return std::nullopt;
	return *n * factor;
}

	/// A pin as the device marks it: the catalogues add dots ("N.") only to
	/// keep two pins of the same name apart
QString pinName(QString pin)
{
	pin = pin.trimmed();
	while (pin.size() > 1 && pin.endsWith(QLatin1Char('.'))) pin.chop(1);
	return pin;
}

QString safeFileName(const QString &name)
{
	QString safe = name.trimmed();
	safe.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")), QStringLiteral("_"));
	return safe.isEmpty() ? QStringLiteral("part") : safe;
}

struct KnownFunction {
	int category, group, id;
	PartFunctionKind kind;
};

	/// Function definitions of the catalogues whose meaning is known
const KnownFunction known_functions[] = {
	{300, 2, 5, PartFunctionKind::SupplyPlus},
	{300, 2, 6, PartFunctionKind::SupplyMinus},
	{300, 2, 4, PartFunctionKind::FunctionalEarth},
	{300, 3, 5, PartFunctionKind::SupplyPlus},
	{300, 3, 6, PartFunctionKind::SupplyMinus},
	{300, 1, 2, PartFunctionKind::DigitalInput},
	{300, 1, 3, PartFunctionKind::DigitalOutput},
	{300, 1, 4, PartFunctionKind::AnalogInput},
	{300, 1, 5, PartFunctionKind::AnalogOutput},
	{300, 4, 1, PartFunctionKind::BusPort},
};

std::optional<PartFunctionKind> knownKind(int category, int group, int id)
{
	for (const KnownFunction &known : known_functions) {
		if (known.category == category && known.group == group && known.id == id)
			return known.kind;
	}
	return std::nullopt;
}

	/// What a pin of a function of several pins most likely is, by its name
PartFunctionKind kindByPin(const QString &pin, int category)
{
	const QString upper = pin.toUpper();
	if (upper == QLatin1String("N")) return PartFunctionKind::Neutral;
	if (upper == QLatin1String("PE")) return PartFunctionKind::ProtectiveEarth;
	if (upper == QLatin1String("FE")) return PartFunctionKind::FunctionalEarth;
	if (upper == QLatin1String("A1") || upper == QLatin1String("A2")) return PartFunctionKind::Coil;
	if (upper == QLatin1String("L+")) return PartFunctionKind::SupplyPlus;
		// Protective devices (circuit breakers): numbered poles are phases
	if (category == 501 && QRegularExpression(QStringLiteral("^\\d+$")).match(pin).hasMatch())
		return PartFunctionKind::Phase;
	return PartFunctionKind::Other;
}

QDomElement firstChild(const QDomNode &node, const QString &tag)
{
	return node.firstChildElement(tag);
}

}

bool EdzPackage::open(const QString &path, QString *error)
{
	m_entries.clear();
	m_packages.clear();
	if (!readArchive(path, &m_entries, error)) return false;

	QDomDocument manifest;
	if (!m_entries.contains(QStringLiteral("manifest.xml"))
			|| !manifest.setContent(m_entries.value(QStringLiteral("manifest.xml")))) {
		*error = QCoreApplication::translate("EdzPackage", "The package has no readable list of contents (manifest.xml).");
		return false;
	}
	const QDomNodeList packages = manifest.elementsByTagName(QStringLiteral("package"));
	for (int i = 0 ; i < packages.size() ; ++i) {
		const QDomElement element = packages.at(i).toElement();
		if (element.attribute(QStringLiteral("type")) != QLatin1String("part")) continue;
		Package package;
		package.key = element.attribute(QStringLiteral("key"));
		package.name = element.attribute(QStringLiteral("name"), package.key);
		const QDomNodeList items = element.elementsByTagName(QStringLiteral("item"));
		for (int j = 0 ; j < items.size() ; ++j) {
			const QDomElement item = items.at(j).toElement();
			package.items.append({item.attribute(QStringLiteral("type")),
								  item.attribute(QStringLiteral("name")),
								  item.attribute(QStringLiteral("locator"))});
		}
		m_packages << package;
	}
	if (m_packages.isEmpty()) {
		*error = QCoreApplication::translate("EdzPackage", "The package holds no part.");
		return false;
	}
	return true;
}

QStringList EdzPackage::articleNames() const
{
	QStringList names;
	for (const Package &package : m_packages) {
		QString name = package.name;
		const int dot = name.indexOf(QLatin1Char('.'));
		names << (dot > 0 && dot < 5 ? name.mid(dot + 1) : name);
	}
	return names;
}

QByteArray EdzPackage::entry(const Item &item) const
{
	QString locator = item.locator;
	locator.replace(QLatin1Char('\\'), QLatin1Char('/'));
	const QString path = (QStringLiteral("items/") + item.type + QLatin1Char('/') + locator).toLower();
	if (m_entries.contains(path)) return m_entries.value(path);
		// Some packages put the items elsewhere: find the file by its name
	const QString tail = QLatin1Char('/') + locator.section(QLatin1Char('/'), -1).toLower();
	for (auto it = m_entries.cbegin() ; it != m_entries.cend() ; ++it) {
		if (it.key().endsWith(tail)) return it.value();
	}
	return QByteArray();
}

QList<EdzPackage::Item> EdzPackage::itemsOf(const Package &package, const QString &type) const
{
	QList<Item> items;
	for (const Item &item : package.items) {
		if (item.type == type) items << item;
	}
	return items;
}

EdzPackage::Article EdzPackage::article(int index) const
{
	Article result;
	if (index < 0 || index >= m_packages.size()) return result;
	const Package &package = m_packages.at(index);
	Part &part = result.content.part;

	QDomElement part_element, variant, manufacturer, terminals;
	QString length_unit, weight_unit;
	for (const Item &item : itemsOf(package, QStringLiteral("partxml"))) {
		QDomDocument document;
		if (!document.setContent(entry(item))) continue;
		const QDomElement root = document.documentElement();
		if (item.name == QLatin1String("part")) {
			length_unit = root.attribute(QStringLiteral("length-unit"), QStringLiteral("mm"));
			weight_unit = root.attribute(QStringLiteral("weight-unit"), QStringLiteral("kg"));
			for (QDomElement p = firstChild(root, QStringLiteral("part")) ; !p.isNull() ;
				 p = p.nextSiblingElement(QStringLiteral("part"))) {
				if (part_element.isNull()
						|| p.attribute(QStringLiteral("P_ARTICLE_PARTNR")) == package.key)
					part_element = p;
			}
			variant = firstChild(part_element, QStringLiteral("variant"));
		} else if (item.name == QLatin1String("manufacturer")) {
			manufacturer = firstChild(root, QStringLiteral("address"));
		} else if (item.name == QLatin1String("connectionpoints")) {
			terminals = firstChild(root, QStringLiteral("terminal"));
		}
	}
	if (part_element.isNull()) {
		result.remarks << QCoreApplication::translate("EdzPackage", "The package does not hold the data of the part.");
		return result;
	}

		// The variant's value first: it is the more precise one
	auto value = [&](const char *name) {
		const QString key = QLatin1String(name);
		if (!variant.isNull() && variant.hasAttribute(key)) return variant.attribute(key);
		return part_element.attribute(key);
	};
	const double length = length_unit.compare(QLatin1String("inch"), Qt::CaseInsensitive) == 0
			? 25.4 : 1.0;
	double weight = 1.0;
	if (weight_unit.compare(QLatin1String("g"), Qt::CaseInsensitive) == 0) weight = 0.001;
	else if (weight_unit.compare(QLatin1String("lb"), Qt::CaseInsensitive) == 0) weight = 0.45359237;

		// --- General
	part.manufacturer = manufacturer.attribute(QStringLiteral("P_PART_ADDRESS_LONGNAME"));
	if (part.manufacturer.isEmpty())
		part.manufacturer = manufacturer.attribute(QStringLiteral("P_PART_ADDRESS_NAME1"));
	if (part.manufacturer.isEmpty())
		part.manufacturer = value("P_ARTICLE_MANUFACTURER");
	part.order_number = value("P_ARTICLE_ORDERNR");
	part.designation = value("P_ARTICLE_TYPENR");

	const QString note = local(value("P_ARTICLE_NOTE"));
	const QString description1 = local(value("P_ARTICLE_DESCR1"));
	if (!note.isEmpty() && note.size() <= 100) {
		part.description = note;
	} else {
		part.description = description1.isEmpty() ? note : description1;
		if (part.description != note) part.notes = note;
	}
	part.model = local(value("P_ARTICLE_DESCR2"));

		// The description and the model in the other languages the package
		// has (FaseCAD 1.1, schema 6): the ones FaseCAD offers, where they
		// say something else than the part's own text
	{
		const QHash<QString, QString> notes = languages(value("P_ARTICLE_NOTE"));
		const QHash<QString, QString> descriptions = languages(value("P_ARTICLE_DESCR1"));
		const QHash<QString, QString> models = languages(value("P_ARTICLE_DESCR2"));
		const QStringList offered = PartTranslations::languages();
			// "en_US" -> "en"; the first of a language wins ("pt_PT", "pt_BR");
			// a language-neutral "??_??" text is every language's that has
			// none of its own, as for the part's own text
		auto byLanguage = [&offered](const QHash<QString, QString> &texts) {
			QMap<QString, QString> result;
			QStringList codes = texts.keys();
			codes.sort();
			for (const QString &code : std::as_const(codes)) {
				const QString language = code.left(2);
				if (!offered.contains(language) || texts.value(code).isEmpty()) continue;
				if (!result.contains(language)) result.insert(language, texts.value(code));
			}
			const QString neutral = texts.value(QStringLiteral("??_??"));
			if (!neutral.isEmpty()) {
				for (const QString &language : offered) {
					if (!result.contains(language)) result.insert(language, neutral);
				}
			}
			return result;
		};
		const QMap<QString, QString> note_in = byLanguage(notes);
		const QMap<QString, QString> description1_in = byLanguage(descriptions);
		const QMap<QString, QString> model_in = byLanguage(models);
		for (const QString &language : offered) {
				// As the part's own description: the note when it is short
			const QString n = note_in.value(language), d = description1_in.value(language);
			const QString description = !n.isEmpty() && n.size() <= 100 ? n : (d.isEmpty() ? n : d);
			if (!description.isEmpty() && description != part.description)
				PartTranslations::setTranslation(part, QStringLiteral("description"), language, description);
			const QString model = model_in.value(language);
			if (!model.isEmpty() && model != part.model)
				PartTranslations::setTranslation(part, QStringLiteral("model"), language, model);
		}
	}
	const QString voltage = given(value("P_ARTICLE_VOLTAGE"));
	if (!voltage.isEmpty()) {
		const QString type = given(value("P_ARTICLE_VOLTAGETYPE"));
		part.voltage = type.isEmpty() || voltage.contains(type) ? voltage
															   : voltage + QLatin1Char(' ') + type;
	}
	part.current = given(value("P_ARTICLE_ELECTRICALCURRENT"));
	part.unit = local(value("P_ARTICLE_QUANTITYUNIT")).toLower();
	part.gtin = given(value("P_ARTICLE_IDENTCODE"));
	part.code_letter = value("P_ARTICLE_CODELETTER").trimmed();

		// Data sheet link: a web page, the Spanish one when there is one
	QString first_url;
	for (int i = 1 ; i <= 30 ; ++i) {
		const QString url = value(QStringLiteral("P_ARTICLE_EXTERNAL_DOCUMENT_%1").arg(i).toLatin1())
				.section(QLatin1Char('\n'), 0, 0).trimmed();
		if (!url.startsWith(QLatin1String("http"), Qt::CaseInsensitive)) continue;
		if (first_url.isEmpty()) first_url = url;
		if (url.contains(QLatin1String("/es/")) || url.contains(QLatin1String("lang=es"))) {
			part.datasheet_url = url;
			break;
		}
	}
	if (part.datasheet_url.isEmpty()) part.datasheet_url = first_url;

		// --- Mounting
	part.width = positive(value("P_ARTICLE_WIDTH"), length);
	part.height = positive(value("P_ARTICLE_HEIGHT"), length);
	part.depth = positive(value("P_ARTICLE_DEPTH"), length);
	part.weight = positive(value("P_ARTICLE_WEIGHT"), weight);
	part.power_loss = positive(value("P_ARTICLE_POWERDISSIPATION"));
	part.clearance_top = scaled(value("P_ARTICLE_SPACING_ABOVE"), length);
	part.clearance_bottom = scaled(value("P_ARTICLE_SPACING_BELOW"), length);
	part.clearance_left = scaled(value("P_ARTICLE_SPACING_LEFT"), length);
	part.clearance_right = scaled(value("P_ARTICLE_SPACING_RIGHT"), length);
	part.clearance_front = scaled(value("P_ARTICLE_SPACING_FRONT"), length);
	part.clearance_rear = scaled(value("P_ARTICLE_SPACING_REAR"), length);

		// --- Technical data the fields above do not hold
	const QString description3 = local(value("P_ARTICLE_DESCR3"));
	if (!description3.isEmpty())
		part.technical_data.append({QCoreApplication::translate("EdzPackage", "Additional description"), description3});
	const QString section = given(value("P_ARTICLE_CONNECTIONCROSSSECTION"));
	if (!section.isEmpty())
		part.technical_data.append({QCoreApplication::translate("EdzPackage", "Connection cross-section"), section});
	const QString plc = given(value("P_ARTICLE_PLCTYPE"));
	if (!plc.isEmpty())
		part.technical_data.append({QCoreApplication::translate("EdzPackage", "PLC type"), plc});

		// --- Functions
	QList<QDomElement> templates;
	for (QDomElement t = firstChild(variant, QStringLiteral("functiontemplate")) ; !t.isNull() ;
		 t = t.nextSiblingElement(QStringLiteral("functiontemplate")))
		templates << t;
	std::stable_sort(templates.begin(), templates.end(), [](const QDomElement &a, const QDomElement &b) {
		return a.attribute(QStringLiteral("pos")).toInt() < b.attribute(QStringLiteral("pos")).toInt();
	});
	int unknown = 0;
	for (const QDomElement &t : templates) {
		const int category = t.attribute(QStringLiteral("functiondefcategory")).toInt();
		const int group = t.attribute(QStringLiteral("functiondefgroup")).toInt();
		const int id = t.attribute(QStringLiteral("functiondefid")).toInt();
		if (category == 301) continue;	// the PLC box itself, no pin
		const std::optional<PartFunctionKind> known = knownKind(category, group, id);
		const QString plug = t.attribute(QStringLiteral("terminalNr")).trimmed();

		if (known == PartFunctionKind::BusPort) {
			const QString text = t.attribute(QStringLiteral("connectiondescription")).trimmed();
			part.functions.append({PartFunctionKind::BusPort,
								   t.attribute(QStringLiteral("plcbusinterface")).trimmed(), plug,
								   text.isEmpty() ? QCoreApplication::translate("EdzPackage", "Bus port") : text, QString()});
			continue;
		}
		const QStringList pins = t.attribute(QStringLiteral("connectionDesignation"))
				.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		const QStringList texts = t.attribute(QStringLiteral("connectiondescription"))
				.split(QLatin1Char('\n'));
		int phases = 0, neutrals = 0;
		for (int i = 0 ; i < pins.size() ; ++i) {
			PartFunction function;
			function.pin = pinName(pins.at(i));
			if (function.pin.isEmpty()) continue;
			function.plug = plug;
			function.kind = known ? *known : kindByPin(function.pin, category);
			function.description = texts.value(i).trimmed();
			if (function.description.isEmpty() && function.kind == PartFunctionKind::Phase)
				function.description = (phases++ % 2) ? QCoreApplication::translate("EdzPackage", "L out") : QCoreApplication::translate("EdzPackage", "L in");
			if (function.description.isEmpty() && function.kind == PartFunctionKind::Neutral)
				function.description = (neutrals++ % 2) ? QCoreApplication::translate("EdzPackage", "N out") : QCoreApplication::translate("EdzPackage", "N in");
			if (function.kind == PartFunctionKind::Other) ++unknown;
			part.functions << function;
		}
	}
	if (unknown)
		result.remarks << QCoreApplication::translate("EdzPackage", "%1 function(s) of no known kind (\"Other\"): check them in Functions.").arg(unknown);

		// --- Connection points, from the top left corner of the front
	const double height = part.height.value_or(0);
	QList<QDomElement> points;
	for (QDomElement p = firstChild(terminals, QStringLiteral("terminalPosition")) ; !p.isNull() ;
		 p = p.nextSiblingElement(QStringLiteral("terminalPosition")))
		points << p;
	std::stable_sort(points.begin(), points.end(), [](const QDomElement &a, const QDomElement &b) {
		return a.attribute(QStringLiteral("pos")).toInt() < b.attribute(QStringLiteral("pos")).toInt();
	});
	for (const QDomElement &p : points) {
		PartConnection connection;
		connection.plug = p.attribute(QStringLiteral("devicetag")).trimmed();
		connection.pin = pinName(p.attribute(QStringLiteral("name")));
		connection.section_min = positive(p.attribute(QStringLiteral("mincrosssection")));
		connection.section_max = positive(p.attribute(QStringLiteral("maxcrosssection")));
		if (const auto wires = positive(p.attribute(QStringLiteral("maxwirecount"))))
			connection.max_wires = int(*wires);
		connection.strip_length = positive(p.attribute(QStringLiteral("strippinglength")), length);
		connection.torque = positive(p.attribute(QStringLiteral("maxtorque")));
		connection.screwdriver = p.attribute(QStringLiteral("screwdrives")).trimmed()
				.replace(QRegularExpression(QStringLiteral("(\\d)(mm)")), QStringLiteral("\\1 \\2"));
		const auto x = scaled(p.attribute(QStringLiteral("xpos")), length);
		const auto y = scaled(p.attribute(QStringLiteral("ypos")), length);
		const auto z = scaled(p.attribute(QStringLiteral("zpos")), length);
		if (x) connection.x = std::round(*x * 1000) / 1000;
		if (y) connection.y = std::round((height - *y) * 1000) / 1000;	// theirs goes up
		if (z) connection.z = std::round(*z * 1000) / 1000;
		const double dx = number(p.attribute(QStringLiteral("xdir"))).value_or(0);
		const double dy = -number(p.attribute(QStringLiteral("ydir"))).value_or(0);
		const double dz = number(p.attribute(QStringLiteral("zdir"))).value_or(0);
		connection.direction = QStringLiteral("%1 %2 %3").arg(dx + 0.0).arg(dy + 0.0).arg(dz + 0.0);
		part.connections << connection;
	}

		// --- Files
	const QString base = safeFileName(part.order_number.isEmpty() ? package.key : part.order_number);
	const QList<Item> pictures = itemsOf(package, QStringLiteral("picture"));
	if (!pictures.isEmpty()) {
		const QByteArray data = entry(pictures.first());
		if (!data.isEmpty()) {
			const QString suffix = QFileInfo(pictures.first().locator).suffix().toLower();
			result.content.files.append({PartFileKind::Image,
										 base + QLatin1Char('.') + (suffix.isEmpty() ? QStringLiteral("png") : suffix),
										 data});
		}
	}

	bool front = false;
	for (const Item &item : itemsOf(package, QStringLiteral("macro"))) {
		const QByteArray data = entry(item);
		if (data.isEmpty() || data.size() > 64 * 1024 * 1024) continue;
		const MacroDxf::Result dxf = MacroDxf::fromMacro(data);
		if (!dxf.ok) continue;
		result.content.files.append({PartFileKind::Dxf, base + QStringLiteral("_front.dxf"), dxf.dxf});
		result.remarks << QCoreApplication::translate("EdzPackage", "Front view DXF made from the 2D view of the package: "
										 "%1 × %2 mm, %3 lines, %4 polylines, %5 arcs%6.")
						  .arg(QLocale().toString(dxf.size.width(), 'f', 1),
							   QLocale().toString(dxf.size.height(), 'f', 1))
						  .arg(dxf.lines).arg(dxf.polylines).arg(dxf.arcs)
						  .arg(dxf.texts ? QCoreApplication::translate("EdzPackage", " (%n text(s) left out)", nullptr, dxf.texts)
										 : QString());
		front = true;
		break;
	}

	for (const Item &item : itemsOf(package, QStringLiteral("document"))) {
		const QByteArray data = entry(item);
		if (data.isEmpty()) continue;
		const QString name = QFileInfo(QString(item.locator).replace(QLatin1Char('\\'), QLatin1Char('/'))).fileName();
		const QString suffix = QFileInfo(name).suffix().toLower();
		if (suffix == QLatin1String("dxf")) {
			result.content.files.append({PartFileKind::Dxf, name, data});
			front = true;
		} else if (suffix == QLatin1String("stp") || suffix == QLatin1String("step")) {
			result.content.files.append({PartFileKind::Step, name, data});
		} else {
			result.documents.append({name, data});
		}
	}
	if (!front)
		result.remarks << QCoreApplication::translate("EdzPackage", "The package has no front view: add a DXF in Files "
										 "if you want one for the cabinet.");
	if (!result.documents.isEmpty())
		result.remarks << QCoreApplication::translate("EdzPackage", "It holds %n document(s) (data sheets), not imported.", nullptr, int(result.documents.size()));
	return result;
}
