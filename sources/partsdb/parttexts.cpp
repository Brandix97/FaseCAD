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
#include "parttexts.h"

#include "partsdatabase.h"
#include "partslinks.h"
#include "partsplacement.h"
#include "../qetgraphicsitem/dynamicelementtextitem.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/elementtextitemgroup.h"

#include <QTextDocument>
#include <QTransform>
#include <QBuffer>
#include <QHash>
#include <QImage>

#include <optional>

namespace
{
	const QString data_prefix = QStringLiteral("data:");
	const QString image_prefix = QStringLiteral("image:");

		/// The fields of a part a text may show, in the order they are
		/// offered
	struct FieldName
	{
		const char *id;
		const char *name;
	};
	const FieldName field_names[] = {
		{"description", QT_TRANSLATE_NOOP("PartTexts", "Short description")},
		{"designation", QT_TRANSLATE_NOOP("PartTexts", "Article number")},
		{"manufacturer", QT_TRANSLATE_NOOP("PartTexts", "Manufacturer")},
		{"order_number", QT_TRANSLATE_NOOP("PartTexts", "Order number")},
		{"internal_reference", QT_TRANSLATE_NOOP("PartTexts", "Internal number")},
		{"supplier", QT_TRANSLATE_NOOP("PartTexts", "Supplier")},
		{"supplier_reference", QT_TRANSLATE_NOOP("PartTexts", "Supplier reference")},
		{"category", QT_TRANSLATE_NOOP("PartTexts", "Category")},
		{"model", QT_TRANSLATE_NOOP("PartTexts", "Description")},
		{"voltage", QT_TRANSLATE_NOOP("PartTexts", "Rated voltage")},
		{"current", QT_TRANSLATE_NOOP("PartTexts", "Rated current")},
		{"unit", QT_TRANSLATE_NOOP("PartTexts", "Unity")},
		{"code_letter", QT_TRANSLATE_NOOP("PartTexts", "Device letter")},
		{"gtin", QT_TRANSLATE_NOOP("PartTexts", "GTIN / EAN")},
		{"width", QT_TRANSLATE_NOOP("PartTexts", "Width (mm)")},
		{"height", QT_TRANSLATE_NOOP("PartTexts", "Height (mm)")},
		{"depth", QT_TRANSLATE_NOOP("PartTexts", "Depth (mm)")},
		{"weight", QT_TRANSLATE_NOOP("PartTexts", "Weight (kg)")},
		{"power_loss", QT_TRANSLATE_NOOP("PartTexts", "Power loss (W)")},
		{"cooling_power", QT_TRANSLATE_NOOP("PartTexts", "Cooling power (W)")},
		{"airflow", QT_TRANSLATE_NOOP("PartTexts", "Airflow (m³/h)")},
		{"price", QT_TRANSLATE_NOOP("PartTexts", "Price")},
		{"core_count", QT_TRANSLATE_NOOP("PartTexts", "Number of cores")},
		{"core_colors", QT_TRANSLATE_NOOP("PartTexts", "Core colors")},
		{"section", QT_TRANSLATE_NOOP("PartTexts", "Cross-section")},
		{"sheath_color", QT_TRANSLATE_NOOP("PartTexts", "Sheath color")},
		{"datasheet_url", QT_TRANSLATE_NOOP("PartTexts", "Datasheet")},
		{"notes", QT_TRANSLATE_NOOP("PartTexts", "Notes")}
	};

	QString number(const std::optional<double> &value)
	{
		return value ? QString::number(*value) : QString();
	}

		/// Every text of @p element, the ones of its groups too
	QList<DynamicElementTextItem *> textsOf(const Element *element)
	{
		QList<DynamicElementTextItem *> texts = element->dynamicTextItems();
		for (ElementTextItemGroup *group : element->textGroups()) {
			texts << group->texts();
		}
		return texts;
	}
}

QString PartTexts::Field::reference() const
{
	return PartTexts::reference(manufacturer, order_number, id);
}

QString PartTexts::reference(const QString &manufacturer,
							 const QString &order_number,
							 const QString &id)
{
	return manufacturer + QLatin1Char('\t') + order_number
			+ QLatin1Char('\t') + id;
}

bool PartTexts::decode(const QString &reference, QString *manufacturer,
					   QString *order_number, QString *id)
{
	const QStringList parts = reference.split(QLatin1Char('\t'));
	if (parts.size() != 3 || parts.at(2).isEmpty()) {
		return false;
	}
	if (manufacturer) *manufacturer = parts.at(0);
	if (order_number) *order_number = parts.at(1);
	if (id) *id = parts.at(2);
	return true;
}

QString PartTexts::mainPartReference(const QString &id)
{
	return reference(QString(), QString(), id);
}

bool PartTexts::isMainPart(const QString &reference)
{
	QString manufacturer, order_number;
	return decode(reference, &manufacturer, &order_number, nullptr)
			&& manufacturer.isEmpty() && order_number.isEmpty();
}

QString PartTexts::firstImageId()
{
	return image_prefix;
}

QList<PartTexts::Field> PartTexts::symbolFields(const PartsDatabase *database)
{
	QList<Field> fields;
	auto add = [&fields](const QString &id) {
		Field field;
		field.id = id;
		field.name = fieldName(id);
		fields << field;
	};
	for (const FieldName &field : field_names) {
		add(QString::fromLatin1(field.id));
	}
	add(firstImageId());
	if (database && database->isOpen()) {
		for (const QString &name : database->dataNames()) {
			add(data_prefix + name);
		}
	}
	return fields;
}

QList<QPair<QString, QString>> PartTexts::standardFields()
{
	QList<QPair<QString, QString>> fields;
	for (const FieldName &field : field_names) {
		fields << qMakePair(QString::fromLatin1(field.id),
							QCoreApplication::translate("PartTexts", field.name));
	}
	return fields;
}

QString PartTexts::fieldName(const QString &id)
{
	if (id.startsWith(data_prefix)) {
		return id.mid(data_prefix.size());
	}
	if (isImage(id)) {
		return id == image_prefix ? tr("Image")
								  : tr("Image: %1").arg(id.mid(image_prefix.size()));
	}
	for (const FieldName &field : field_names) {
		if (id == QLatin1String(field.id)) {
			return QCoreApplication::translate("PartTexts", field.name);
		}
	}
	return id;
}

QString PartTexts::savedFieldName(const QString &id)
{
	if (id == QLatin1String("description")) {
		return QCoreApplication::translate("PartTexts", QT_TRANSLATE_NOOP("PartTexts", "Textual description"));
	}
	if (id == QLatin1String("model")) {
		return QCoreApplication::translate("PartTexts", QT_TRANSLATE_NOOP("PartTexts", "Model"));
	}
	return fieldName(id);
}

QString PartTexts::describe(const QString &reference)
{
	QString manufacturer, order_number, id;
	if (!decode(reference, &manufacturer, &order_number, &id)) {
		return QString();
	}
	if (manufacturer.isEmpty() && order_number.isEmpty()) {
		return tr("%1, main part", "the data a text of a symbol shows, of"
				  " whichever part the element is made of first").arg(fieldName(id));
	}
	return tr("%1, %2", "the data a text shows (rated voltage...), then the"
					   " order number of the part").arg(fieldName(id), order_number);
}

QString PartTexts::valueOf(const Part &part, const QString &id)
{
	if (id.startsWith(data_prefix))
	{
		const QString name = id.mid(data_prefix.size());
		for (const auto &line : part.technical_data) {
			if (line.first == name) {
				return line.second;
			}
		}
		return QString();
	}

		//In the language of the program when the part has it, as the
		//information of the element and the parts collection show it
	if (PartTranslations::fields().contains(id)) {
		return PartTranslations::text(part, id, PartsPlacement::shownLanguage());
	}
	if (id == QLatin1String("designation")) return part.designation;
	if (id == QLatin1String("manufacturer")) return part.manufacturer;
	if (id == QLatin1String("order_number")) return part.order_number;
	if (id == QLatin1String("internal_reference")) return part.internal_reference;
	if (id == QLatin1String("supplier")) return part.supplier;
	if (id == QLatin1String("supplier_reference")) return part.supplier_reference;
	if (id == QLatin1String("category")) return part.category;
	if (id == QLatin1String("voltage")) return part.voltage;
	if (id == QLatin1String("current")) return part.current;
	if (id == QLatin1String("unit")) return part.unit;
	if (id == QLatin1String("code_letter")) return part.code_letter;
	if (id == QLatin1String("gtin")) return part.gtin;
	if (id == QLatin1String("width")) return number(part.width);
	if (id == QLatin1String("height")) return number(part.height);
	if (id == QLatin1String("depth")) return number(part.depth);
	if (id == QLatin1String("weight")) return number(part.weight);
	if (id == QLatin1String("power_loss")) return number(part.power_loss);
	if (id == QLatin1String("cooling_power")) return number(part.cooling_power);
	if (id == QLatin1String("airflow")) return number(part.airflow);
	if (id == QLatin1String("price")) return number(part.price);
	if (id == QLatin1String("core_count")) {
		return part.core_count > 0 ? QString::number(part.core_count) : QString();
	}
	if (id == QLatin1String("core_colors")) return part.core_colors;
	if (id == QLatin1String("section")) return part.section;
	if (id == QLatin1String("sheath_color")) return part.sheath_color;
	if (id == QLatin1String("datasheet_url")) return part.datasheet_url;
	if (id == QLatin1String("notes")) return part.notes;
	return QString();
}

QList<PartTexts::Field> PartTexts::fieldsOf(const Part &part)
{
	QList<Field> fields;
	auto add = [&fields, &part](const QString &id, const QString &name) {
		const QString value = valueOf(part, id);
		if (value.isEmpty()) {
			return;
		}
		Field field;
		field.manufacturer = part.manufacturer;
		field.order_number = part.order_number;
		field.id = id;
		field.name = name;
		field.value = value;
		fields << field;
	};

	for (const FieldName &field : field_names) {
		add(QLatin1String(field.id),
			QCoreApplication::translate("PartTexts", field.name));
	}
	QStringList seen;
	for (const auto &line : part.technical_data) {
		if (line.first.isEmpty() || seen.contains(line.first)) {
			continue;
		}
		seen << line.first;
		add(data_prefix + line.first, line.first);
	}
	return fields;
}

QList<PartTexts::Field> PartTexts::fieldsOf(const Element *element,
											const PartsDatabase &database)
{
	QList<Field> fields;
	if (!element) {
		return fields;
	}
	const QList<PartsLinks::Link> links = PartsLinks::decode(
				element->elementInformations().value(PartsLinks::infoKey()).toString());
	for (const PartsLinks::Link &link : links) {
		const qint64 id = database.findPart(link.manufacturer, link.order_number);
		if (const std::optional<Part> part = database.part(id)) {
			fields << fieldsOf(*part);
				//Its images, to be shown as they are
			for (const PartFile &file : database.files(id)) {
				if (file.kind != PartFileKind::Image) {
					continue;
				}
				Field field;
				field.manufacturer = part->manufacturer;
				field.order_number = part->order_number;
				field.id = imageId(file.file_name);
				field.name = fieldName(field.id);
				field.value = tr("(image)");
				fields << field;
			}
		}
	}
	return fields;
}

bool PartTexts::isImage(const QString &id)
{
	return id.startsWith(image_prefix);
}

QString PartTexts::imageId(const QString &file_name)
{
	return image_prefix + file_name;
}

QByteArray PartTexts::imageOf(const PartsDatabase &database, const QString &manufacturer,
							  const QString &order_number, const QString &id, int largest)
{
	if (!isImage(id)) {
		return QByteArray();
	}
	const QString name = id.mid(image_prefix.size());
	const qint64 part = database.findPart(manufacturer, order_number);
	if (part <= 0) {
		return QByteArray();
	}
	for (const PartFile &file : database.files(part)) {
		if (file.kind != PartFileKind::Image || file.file_name != name) {
			continue;
		}
		QImage image;
		if (!image.loadFromData(database.fileContent(file.id))) {
			return QByteArray();
		}
			//Small enough to be kept in the project
		if (image.width() > largest || image.height() > largest) {
			image = image.scaled(largest, largest, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
		QByteArray png;
		QBuffer buffer(&png);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
		return png;
	}
	return QByteArray();
}

bool PartTexts::hasParts(const Element *element)
{
	return element && !PartsLinks::decode(
				element->elementInformations().value(PartsLinks::infoKey()).toString()).isEmpty();
}

int PartTexts::refresh(const QList<Element *> &elements)
{
	QList<DynamicElementTextItem *> texts;
	for (const Element *element : elements) {
		if (!element) {
			continue;
		}
		for (DynamicElementTextItem *text : textsOf(element)) {
			if (text->textFrom() == DynamicElementTextItem::PartInfo) {
				texts << text;
			}
		}
	}
	if (texts.isEmpty() || !PartsDatabase::isAvailable()) {
		return 0;
	}

	PartsDatabase database;
	if (!database.openWithCopies()) {
		return 0;
	}

		//One reading per part, however many texts show it
	QHash<QString, std::optional<Part>> read;
	int changed = 0;
	for (DynamicElementTextItem *text : std::as_const(texts))
	{
		QString manufacturer, order_number, id;
		if (!decode(text->partField(), &manufacturer, &order_number, &id)) {
			continue;
		}
			//A text of the symbol: the main part, the first the element
			//is made of
		if (manufacturer.isEmpty() && order_number.isEmpty()) {
			const Element *element = text->parentElement();
			const QList<PartsLinks::Link> links = element
					? PartsLinks::decode(element->elementInformations()
										 .value(PartsLinks::infoKey()).toString())
					: QList<PartsLinks::Link>();
			if (links.isEmpty()) {
				if (!text->partValue().isEmpty()) {
					text->setPartValue(QString());
					++changed;
				}
				continue;
			}
			manufacturer = links.first().manufacturer;
			order_number = links.first().order_number;
		}
		const QString key = manufacturer + QLatin1Char('\t') + order_number;
		if (!read.contains(key)) {
			read.insert(key, database.part(database.findPart(manufacturer, order_number)));
		}
		const std::optional<Part> part = read.value(key);
			//A part no longer in the database: the text keeps what it
			//showed
		if (!part) {
			continue;
		}
		if (isImage(id)) {
				//The image of the main part: its first one
			QString image_id = id;
			if (id == image_prefix) {
				const qint64 part_id = database.findPart(manufacturer, order_number);
				for (const PartFile &file : database.files(part_id)) {
					if (file.kind == PartFileKind::Image) {
						image_id = imageId(file.file_name);
						break;
					}
				}
				if (image_id == image_prefix) continue;
			}
				//An image gone from the part: the copy kept stays
			const QByteArray image = imageOf(database, manufacturer, order_number, image_id);
			if (!image.isEmpty() && image != text->partImage()) {
				text->setPartImage(image);
				++changed;
			}
			continue;
		}
		const QString value = valueOf(*part, id);
		if (value != text->partValue()) {
			text->setPartValue(value);
			++changed;
		}
	}
	return changed;
}

QPointF PartTexts::emptiedShift(const QString &text, const QFont &font,
								Qt::Alignment alignment, qreal rotation)
{
	QTextDocument document;
	document.setDefaultFont(font);
	document.setPlainText(text);
	const QSizeF full = document.size();
	document.clear();
	const QSizeF empty = document.size();
	QPointF shift;
	if (alignment & Qt::AlignRight) shift.setX(full.width() - empty.width());
	else if (alignment & Qt::AlignHCenter) shift.setX((full.width() - empty.width()) / 2);
	if (alignment & Qt::AlignBottom) shift.setY(full.height() - empty.height());
	else if (alignment & Qt::AlignVCenter) shift.setY((full.height() - empty.height()) / 2);
	return QTransform().rotate(rotation).map(shift);
}
