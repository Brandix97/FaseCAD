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
#include "partimages.h"

#include "../diagramcontext.h"
#include "partsdatabase.h"
#include "partslinks.h"

namespace {

	/// The first image file of the part, or an empty one
PartFile firstImage(const PartsDatabase *database,
					const QString &manufacturer,
					const QString &order_number)
{
	if (!database || !database->isOpen() || order_number.isEmpty()) {
		return PartFile();
	}
	const qint64 part = database->findPart(manufacturer, order_number);
	if (part <= 0) {
		return PartFile();
	}
	for (const PartFile &file : database->files(part)) {
		if (file.kind == PartFileKind::Image) {
			return file;
		}
	}
	return PartFile();
}

} // namespace

std::unique_ptr<PartsDatabase> PartImages::openDatabase()
{
	if (!PartsDatabase::isEnabled()) {
		return nullptr;
	}
	auto database = std::make_unique<PartsDatabase>();
	if (!database->open(PartsDatabase::path())) {
		return nullptr;
	}
	return database;
}

bool PartImages::mainPart(const DiagramContext &information,
						  QString *manufacturer, QString *order_number)
{
	const QList<PartsLinks::Link> links = PartsLinks::decode(
				information.value(PartsLinks::infoKey()).toString());
	QString m, o;
	if (!links.isEmpty()) {
		m = links.first().manufacturer;
		o = links.first().order_number;
	} else {
		m = information.value(QStringLiteral("manufacturer")).toString().trimmed();
		o = information.value(QStringLiteral("manufacturer_reference"))
				.toString().trimmed();
	}
	if (manufacturer) *manufacturer = m;
	if (order_number) *order_number = o;
	return !o.isEmpty();
}

QString PartImages::fileName(const PartsDatabase *database,
							 const QString &manufacturer,
							 const QString &order_number)
{
	return firstImage(database, manufacturer, order_number).file_name;
}

QImage PartImages::image(const PartsDatabase *database,
						 const QString &manufacturer,
						 const QString &order_number, int largest)
{
	const PartFile file = firstImage(database, manufacturer, order_number);
	if (file.id <= 0) {
		return QImage();
	}
	QImage image;
	if (!image.loadFromData(database->fileContent(file.id))) {
		return QImage();
	}
	if (image.width() > largest || image.height() > largest) {
		image = image.scaled(largest, largest, Qt::KeepAspectRatio,
							 Qt::SmoothTransformation);
	}
	return image;
}
