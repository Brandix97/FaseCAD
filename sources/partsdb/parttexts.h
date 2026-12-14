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
#ifndef PARTTEXTS_H
#define PARTTEXTS_H

#include <QFont>
#include <QPointF>
#include <QCoreApplication>
#include <QList>
#include <QString>

class Element;
class PartsDatabase;
struct Part;

/**
	@brief The texts of a symbol which show data of one of its parts
	(DynamicElementTextItem::PartInfo, Brandon, 2026-11-16): the
	description, the rated voltage, a line of technical data... of a part
	of the parts database the element is made of.

	A text names the part by its manufacturer and order number, as the
	"parts" information of the element does (PartsLinks), and the data by
	an id: a field of the part ("description", "voltage"...) or a line of
	its technical data ("data:" and the name of the line). It keeps the
	value it last read, so it shows the same on a computer without the
	parts database; it reads it again when its folio is built and when the
	parts manager writes the database.
*/
class PartTexts
{
	Q_DECLARE_TR_FUNCTIONS(PartTexts)

	public:
			/// A piece of data of a part, which a text may show
		struct Field
		{
			QString manufacturer;
			QString order_number;
			QString id;
			QString name;
			QString value;

				/// What a text saves to find it again
			QString reference() const;
		};

		static QString reference(const QString &manufacturer,
								 const QString &order_number,
								 const QString &id);
		static bool decode(const QString &reference, QString *manufacturer,
						   QString *order_number, QString *id);
		/// How far a text showing @p text moves when it becomes empty, its
		/// point of alignment staying where it is
		static QPointF emptiedShift(const QString &text, const QFont &font,
						 Qt::Alignment alignment, qreal rotation);
			/// The data @p id of the main part of the element, whichever it
			/// is: what a text of a symbol drawn in the element editor
			/// saves (no manufacturer and no order number)
		static QString mainPartReference(const QString &id);
		static bool isMainPart(const QString &reference);
			/// The data every part has, as (id, name), for a text of a
			/// symbol to show
		static QList<QPair<QString, QString>> standardFields();
			/// What a text of a symbol drawn in the element editor may
			/// show of the main part: every piece of data a part has, its
			/// image and, from @p database when it is open, the lines of
			/// technical data the parts have
		static QList<Field> symbolFields(const PartsDatabase *database);
			/// The image of the main part, whichever file it is
		static QString firstImageId();
			/// The name of the data @p id, as the user reads it
		static QString fieldName(const QString &id);
			/// The name of the data @p id as the editor showed it before
			/// "Textual description" and "Model" were renamed (Brandon,
			/// 2026-12-14): where an old symbol's text stands depends
			/// on it
		static QString savedFieldName(const QString &id);
			/// "Rated voltage, K-24": what a text reads
		static QString describe(const QString &reference);

		static QString valueOf(const Part &part, const QString &id);
			/// Every piece of data @p part has a value for
		static QList<Field> fieldsOf(const Part &part);
			/// Every piece of data of every part of @p element; the parts
			/// not in @p database are left out
		static QList<Field> fieldsOf(const Element *element,
									 const PartsDatabase &database);
			/// True when @p element is made of at least one part
		static bool hasParts(const Element *element);

			/// An image of a part (Brandon, 2026-11-20): the id of the
			/// data is "image:" and the name of its file
		static bool isImage(const QString &id);
		static QString imageId(const QString &file_name);
			/// The image @p id of the part, from @p database, as a PNG no
			/// larger than @p largest pixels; empty when it has none
		static QByteArray imageOf(const PartsDatabase &database, const QString &manufacturer,
								  const QString &order_number, const QString &id,
								  int largest = 512);

			/// Read again the data the texts of @p elements show, from
			/// the parts database when it is used. Nothing is opened when
			/// none of them shows data of a part.
			/// @return how many texts changed
		static int refresh(const QList<Element *> &elements);
};

#endif // PARTTEXTS_H
