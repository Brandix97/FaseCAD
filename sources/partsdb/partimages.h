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
#ifndef PARTIMAGES_H
#define PARTIMAGES_H

#include <QImage>
#include <QString>

#include <memory>

class DiagramContext;
class PartsDatabase;

/**
	@brief The PartImages namespace gives the reports (the device list and
	the bill of materials) the image of a part (Brandon, 2026-12-14): an
	optional column showing the first image file of the part in the parts
	database.
	Every report reads the images through here, so that where a part is
	looked up is decided in one place.
*/
namespace PartImages
{
		/// The column of the device list (element_nomenclature_view)
	inline QString deviceListKey() {return QStringLiteral("part_image");}
		/// The column of the bill of materials (PartsBom)
	inline QString bomKey() {return QStringLiteral("image");}
		/// The height of a table row showing an image, and the width of
		/// its column, in scene units
	inline int cellSide() {return 40;}
		/// The database the reports read the images from: the parts
		/// database of the user when it is used, null otherwise
	std::unique_ptr<PartsDatabase> openDatabase();
		/// The main part of a device: the first part of its Parts tab,
		/// otherwise its article; false when it has none
	bool mainPart(const DiagramContext &information,
				  QString *manufacturer, QString *order_number);
		/// The file name of the first image of the part, empty when
		/// @p database does not know it or it has no image
	QString fileName(const PartsDatabase *database,
					 const QString &manufacturer,
					 const QString &order_number);
		/// The first image of the part, no larger than @p largest pixels;
		/// a null image when there is none
	QImage image(const PartsDatabase *database,
				 const QString &manufacturer,
				 const QString &order_number,
				 int largest = 256);
}

#endif // PARTIMAGES_H
