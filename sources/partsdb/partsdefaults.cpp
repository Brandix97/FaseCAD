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
#include "partsdefaults.h"

#include "partcategories.h"
#include "partsdatabase.h"
#include "partsmanagerdialog.h"
#include "../cabinet/cabinetstep.h"
#include "../qetapp.h"

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QMap>
#include <QSettings>
#include <QTranslator>
#include <QTemporaryDir>

namespace
{
	struct Default {const char *icon; const char *name;};

	const Default categories[] = {
		{"cable", QT_TRANSLATE_NOOP("PartsDefaults", "Cables")},
		{"signal_conditioner", QT_TRANSLATE_NOOP("PartsDefaults", "Signal conditioners")},
		{"signal_tower", QT_TRANSLATE_NOOP("PartsDefaults", "Signal towers")},
		{"terminal_block", QT_TRANSLATE_NOOP("PartsDefaults", "Terminal blocks")},
		{"din_rail", QT_TRANSLATE_NOOP("PartsDefaults", "Wire ducts and DIN rails")},
		{"fan", QT_TRANSLATE_NOOP("PartsDefaults", "Climate control")},
		{"connector", QT_TRANSLATE_NOOP("PartsDefaults", "Connectors")},
		{"contactor", QT_TRANSLATE_NOOP("PartsDefaults", "Contactors")},
		{"rcd", QT_TRANSLATE_NOOP("PartsDefaults", "Residual current devices")},
		{"busbar", QT_TRANSLATE_NOOP("PartsDefaults", "Busbars and distribution")},
		{"enclosure", QT_TRANSLATE_NOOP("PartsDefaults", "Enclosures and accessories")},
		{"power_supply", QT_TRANSLATE_NOOP("PartsDefaults", "Power supplies")},
		{"fuse", QT_TRANSLATE_NOOP("PartsDefaults", "Fuses and fuse holders")},
		{"motor_protector", QT_TRANSLATE_NOOP("PartsDefaults", "Motor protection switches")},
		{"tools", QT_TRANSLATE_NOOP("PartsDefaults", "Tools")},
		{"hydraulics", QT_TRANSLATE_NOOP("PartsDefaults", "Hydraulics")},
		{"hmi", QT_TRANSLATE_NOOP("PartsDefaults", "HMI and panels")},
		{"lighting", QT_TRANSLATE_NOOP("PartsDefaults", "Lighting and sockets")},
		{"circuit_breaker", QT_TRANSLATE_NOOP("PartsDefaults", "Circuit breakers")},
		{"ferrule", QT_TRANSLATE_NOOP("PartsDefaults", "Wiring material")},
		{"motor", QT_TRANSLATE_NOOP("PartsDefaults", "Motors")},
		{"pneumatics", QT_TRANSLATE_NOOP("PartsDefaults", "Pneumatics")},
		{"other", QT_TRANSLATE_NOOP("PartsDefaults", "Others")},
		{"plc", QT_TRANSLATE_NOOP("PartsDefaults", "PLC")},
		{"pilot_light", QT_TRANSLATE_NOOP("PartsDefaults", "Push buttons and pilot lights")},
		{"network", QT_TRANSLATE_NOOP("PartsDefaults", "Industrial networks")},
		{"relay", QT_TRANSLATE_NOOP("PartsDefaults", "Relays")},
		{"disconnector", QT_TRANSLATE_NOOP("PartsDefaults", "Disconnectors")},
		{"sensor", QT_TRANSLATE_NOOP("PartsDefaults", "Sensors")},
		{"drive", QT_TRANSLATE_NOOP("PartsDefaults", "Drives and starters")},
	};

	QString tr(const char *text)
	{
		return QCoreApplication::translate("PartsDefaults", text);
	}

		/// The category with the icon @p icon, the one the user renamed too
	QString categoryWith(const PartsDatabase &database, const QByteArray &icon)
	{
		for (const PartCategory &category : database.categoryList())
			if (!icon.isEmpty() && category.icon == icon) return category.name;
		return QString();
	}
}

void PartsDefaults::atStart()
{
	PartsDatabase::setDisplayLanguage(QETApp::langFromSetting());
	QSettings settings;
	if (!settings.contains(QStringLiteral("parts-database/enabled")))
		PartsDatabase::setEnabled(true);
	if (!PartsDatabase::isEnabled()) return;
	PartsDatabase database;
	if (!database.open(PartsDatabase::path())) return;
	bool changed = false;
	if (database.metaValue(QStringLiteral("default_categories")).isEmpty()) {
		addCategories(database);
		database.setMetaValue(QStringLiteral("default_categories"), QStringLiteral("1"));
		changed = true;
	}
	if (database.metaValue(QStringLiteral("example_enclosure")).isEmpty() && addEnclosure(database)) {
		database.setMetaValue(QStringLiteral("example_enclosure"), QStringLiteral("1"));
		changed = true;
	}
	if (database.metaValue(QStringLiteral("default_category_texts")).isEmpty()) {
		translateCategories(database, QETApp::languagesPath());
		database.setMetaValue(QStringLiteral("default_category_texts"), QStringLiteral("1"));
		changed = true;
	}
	if (changed) emit PartsDatabaseChanges::instance()->changed();
}

void PartsDefaults::addCategories(PartsDatabase &database)
{
	for (const Default &each : categories)
	{
		const QByteArray icon = PartCategoryIcons::builtinData(QLatin1String(each.icon));
		if (!categoryWith(database, icon).isEmpty()) continue;
		const QString name = tr(each.name);
			//One of that name is there: only its icon is missing
		database.addCategory(name);
		for (const PartCategory &category : database.categoryList())
			if (category.name.compare(name, Qt::CaseInsensitive) == 0 && category.icon.isEmpty())
				database.setCategoryIcon(category.name, icon);
	}
}

void PartsDefaults::translateCategories(PartsDatabase &database, const QString &folder)
{
	const QStringList languages{"es", "en", "de", "fr", "it", "pt", "tr", "zh", "ru", "uk", "pl", "cs"};
	QHash<QString, QMap<QString, QString>> found;
	for (const QString &language : languages)
	{
		QTranslator translator;
		const bool loaded = translator.load(QStringLiteral("qet_") + language, folder);
		if (!loaded && language != QLatin1String("en")) continue;
		for (const Default &each : categories)
		{
			const QString text = language == QLatin1String("en") ? QString::fromLatin1(each.name)
					: translator.translate("PartsDefaults", each.name);
			const QString category = categoryWith(database, PartCategoryIcons::builtinData(QLatin1String(each.icon)));
			if (!text.isEmpty() && !category.isEmpty()) found[category].insert(language, text);
		}
	}
	for (auto it = found.constBegin() ; it != found.constEnd() ; ++it)
	{
			//What the user translated, or the name itself in its language
		QMap<QString, QString> texts = it.value();
		const QMap<QString, QString> own = database.categoryTexts(it.key());
		for (auto kept = own.constBegin() ; kept != own.constEnd() ; ++kept)
			texts.insert(kept.key(), kept.value());
		database.setCategoryTexts(it.key(), texts);
	}
}

bool PartsDefaults::addEnclosure(PartsDatabase &database)
{
	const QString manufacturer = QStringLiteral("FaseCAD");
	const QString order_number = QStringLiteral("EXAMPLE-1000x1000x300");
	if (database.findPart(manufacturer, order_number) > 0) return true;
	if (!CabinetStep::available()) return false;

		//A box of sheet open at the front, and its plate; y up, z out
	const float w = 1000, h = 1000, d = 300, t = 2;
	auto box = [](const QString &name, const QVector3D &min, const QVector3D &max, const QColor &color) {
		Cabinet3d::Solid solid;
		solid.kind = Cabinet3d::Solid::Kind::Device;
		solid.name = name;
		solid.min = min;
		solid.max = max;
		solid.color = color;
		return solid;
	};
	const QColor grey(197, 199, 196);
	const QString plate_name = QStringLiteral("Mounting plate");
	const QList<Cabinet3d::Solid> solids = {
		box(QStringLiteral("Rear"), {0, 0, 0}, {w, h, t}, grey),
		box(QStringLiteral("Left side"), {0, 0, t}, {t, h, d}, grey),
		box(QStringLiteral("Right side"), {w - t, 0, t}, {w, h, d}, grey),
		box(QStringLiteral("Bottom"), {t, 0, t}, {w - t, t, d}, grey),
		box(QStringLiteral("Top"), {t, h - t, t}, {w - t, h, d}, grey),
		box(plate_name, {50, 50, 25}, {w - 50, h - 50, 28}, QColor(222, 224, 226))};
	QTemporaryDir folder;
	const QString path = folder.filePath(QStringLiteral("example-enclosure-1000x1000x300.stp"));
	if (!folder.isValid() || !CabinetStep::write(solids, path)) return false;
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) return false;
	const QByteArray step = file.readAll();
	file.close();
	QString plate;
	const CabinetStep::Model model = CabinetStep::read(step);
	for (const CabinetStep::Node &node : model.nodes)
		if (node.name == plate_name) plate = node.id;
	if (plate.isEmpty()) return false;

	Part part;
	part.manufacturer = manufacturer;
	part.order_number = order_number;
	part.description = tr("Example enclosure, 1000 x 1000 x 300 mm, mounting plate 900 x 900 mm");
	part.category = categoryWith(database, PartCategoryIcons::builtinData(QStringLiteral("enclosure")));
	part.width = w;
	part.height = h;
	part.depth = d;
	const qint64 id = database.addPart(part);
	if (id <= 0) return false;
	const qint64 model_file = database.addFile(id, PartFileKind::Step,
			QStringLiteral("example-enclosure-1000x1000x300.stp"), step);
	return model_file > 0 && database.setStepPlate(model_file, plate);
}
