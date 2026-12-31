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
#ifndef CABINETITEM_H
#define CABINETITEM_H

#include "../qetgraphicsitem/qetgraphicsitem.h"

#include <QColor>
#include <QList>
#include <QMarginsF>
#include <QPainterPath>
#include <QPen>
#include <QSet>
#include <QUuid>
#include <QVector>

class QDomDocument;
class QDomElement;

/**
	@brief The CabinetItem class
	A part of the construction of a cabinet, drawn on a cabinet folio: a
	mounting plate, a DIN rail, a wire duct, or the drawing of a device
	read from a DXF file (DxfReader).

	Its measures are kept in millimetres, as the part is in the cabinet,
	and it is drawn at the scale of its folio (Diagram::pixelsPerMm()):
	changing that scale redraws it, its measures stay.
*/
class CabinetItem : public QetGraphicsItem
{
	Q_OBJECT

	public:
		enum { Type = UserType + 1016 };
		int type() const override { return Type; }

		enum class Kind { MountingPlate, DinRail, WireDuct, Drawing, Busbar };

		/// What the part is, in millimetres
		struct Properties {
			Kind kind = Kind::MountingPlate;
				/// Along the part; the width of a mounting plate
			qreal length = 100;
				/// Across the part; the height of a mounting plate
			qreal width = 35;
				/// How far it stands off the plate: the height of a wire
				/// duct, the depth of a rail. 0 if not known.
			qreal depth = 0;
				/// The way the length runs. A plate is always horizontal.
			Qt::Orientation orientation = Qt::Horizontal;
				/// The profile of a rail (TH35-7.5...), free otherwise
			QString profile;
				/// The lines of a drawing, in millimetres, its top left
				/// corner at 0; its size is length x width
			QPainterPath drawing;
				/// The name of the file a drawing was read from
			QString source;
				/// The device of the schematic a drawing stands for (the
				/// uuid of its symbol), null for a drawing on its own
			QUuid device;
				/// The label of that device, written in the middle of
				/// the drawing; it follows the device when renamed
			QString device_label;
				/// A drawing standing for no device: the parts it is
				/// made of, as PartsLinks writes them, for its model in
				/// 3D -- the end bracket of a row of terminal blocks
				/// (Brandon, 2026-12-14)
			QString parts;
				/// A drawing of a row of terminal blocks: its strip
				/// ("-X1"), written once in 3D for the whole row
			QString row;
				/// A drawing: the quarter turns it was given clockwise
				/// on the folio, 0 to 3, which its 3D model takes too
				/// (Brandon, 2026-12-19)
			int turn = 0;
				/// A mounting plate: the enclosure it stands in, in 3D,
				/// and what is hidden there (CabinetEnclosure, as JSON)
			QString enclosure;
				/// A mounting plate: where wires leave it for another one,
				/// mm from its top left corner (Brandon, 2026-12-03)
			QVector<QPointF> passages;
				/// Another plate of a cabinet: what is written on it (the
				/// first one says it through its enclosure)
			QString plate_label;
				/// A busbar (2026-12-11): the busbar of the schematic it
				/// stands for ("-XE1"), its bars (one per phase), the
				/// distance between the middles of two bars, and the
				/// width and thickness of one bar. Its width above is
				/// what all its bars take across (busbarWidth())
			QString busbar;
			int poles = 3;
			qreal pitch = 60;
			qreal bar_width = 30;
			qreal bar_thickness = 10;

			bool operator==(const Properties &other) const;
			bool operator!=(const Properties &other) const {return !(*this == other);}
		};

		/// A profile of DIN rail and its measures in millimetres
		struct RailProfile {
			QString name;
			qreal width;
			qreal depth;
		};
			/// @p properties of a drawing a quarter turn clockwise: its
			/// lines turned, its width and height swapped
		static Properties turnedClockwise(const Properties &properties);
			/// The clearance @p margins of a part, turned like its drawing
		static QMarginsF turnedMargins(const QMarginsF &margins, int turn);
		static QList<RailProfile> railProfiles();
		static RailProfile railProfile(const QString &name);
		static QString defaultRailProfile();

		explicit CabinetItem(QGraphicsItem *parent = nullptr);
		explicit CabinetItem(const Properties &properties,
							 QGraphicsItem *parent = nullptr);
		~CabinetItem() override;

		Properties properties() const {return m_properties;}
		void setProperties(const Properties &properties);
		Kind kind() const {return m_properties.kind;}
			/// A part drawn from one end to the other: a rail, a duct
		bool isLinear() const {return isLinear(m_properties.kind);}
		static bool isLinear(Kind kind)
		{return kind == Kind::DinRail || kind == Kind::WireDuct
					|| kind == Kind::Busbar;}
			/// What @p poles bars of @p bar_width mm, their middles
			/// @p pitch mm apart, take across, mm
		static qreal busbarWidth(int poles, qreal pitch, qreal bar_width)
		{return (qMax(1, poles) - 1) * pitch + bar_width;}

		QSizeF sizeMm() const;
		QRectF rect() const;
		QRectF sceneRect() const;
		qreal pixelsPerMm() const;
		void scaleChanged(qreal ratio);

			/// A drawing standing for a device of the schematic
		bool isDevice() const
		{return m_properties.kind == Kind::Drawing
					&& (!m_properties.device.isNull()
						|| !m_properties.device_label.isEmpty());}
		void followDevice();
		QRectF deviceLabelRect(const QFont &base) const;

		QUuid uuid() const {return m_uuid;}
		void setUuid(const QUuid &uuid) {m_uuid = uuid; emit uuidChanged();}
		void newUuid() {setUuid(QUuid::createUuid());}

		QDomElement toXml(QDomDocument &document) const;
		bool fromXml(const QDomElement &element);
		static QString kindToString(Kind kind);
		static Kind kindFromString(const QString &text, bool *ok = nullptr);

		QRectF boundingRect() const override;
		QPainterPath shape() const override;
		void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
				   QWidget *widget = nullptr) override;

		void editProperty() override;

			/// The free space the part of a device asks around it, mm,
			/// drawn dashed around its drawing while the free spaces are
			/// shown (Brandon, 2026-11-21); not saved, the parts database
			/// has it
		void setClearance(const QMarginsF &clearance);
		QMarginsF clearance() const {return m_clearance;}
		static void setClearancesShown(bool shown) {s_clearances_shown = shown;}
		static bool clearancesShown() {return s_clearances_shown;}
			/// While a DXF is placed, the free space each part asks is
			/// drawn in red (CabinetClearances::startPlacing())
		static void setPlacingShown(bool shown) {s_placing_shown = shown;}
		static bool placingShown() {return s_placing_shown;}
			/// Its bounds again after one of the two above changed
		void refreshClearance() {prepareGeometryChange(); update();}
		QString name() const override;
		QString description() const;
		static QString busbarPhase(int index, int poles);
		static QColor busbarColor(const QString &phase);

		using QetGraphicsItem::setPos;
		void setPos(const QPointF &p) override;
		void placeAt(const QPointF &p);

	signals:
		void propertiesChanged();
		void uuidChanged();

	protected:
		QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;

	private:
		void paintPlate(QPainter *painter, const QRectF &rect) const;
		void paintRail(QPainter *painter, const QRectF &rect) const;
		void paintDuct(QPainter *painter, const QRectF &rect) const;
		void paintBusbar(QPainter *painter, const QRectF &rect) const;
		void paintDrawing(QPainter *painter, const QWidget *widget) const;
		bool paintDrawingImage(QPainter *painter) const;
		void strokeDrawing(QPainter *painter, const QRectF &visible) const;
		QPen drawingPen() const;
		const QVector<QPainterPath> &drawingLines() const;
		void drawingChanged();
		QPainterPath hiddenByDrawings() const;
		void paintCaption(QPainter *painter, const QRectF &rect) const;
		QFont captionFont(const QFont &base) const;
		qreal captionWidth(const QFont &base, qreal lod) const;
		QFont deviceLabelFont(const QFont &base) const;
		void paintDeviceLabel(QPainter *painter) const;
		void watchDevice();

		Properties m_properties;
		QUuid m_uuid;
		QMarginsF m_clearance;
			/// The lines of the drawing one by one, made when first
			/// painted, and the number its images are kept under
		mutable QVector<QPainterPath> m_drawing_lines;
		quint64 m_drawing_id = 0;
		static bool s_clearances_shown;
		static bool s_placing_shown;
			/// Follows the labels of the project, for a device's drawing
		QMetaObject::Connection m_device_connection;
};

#endif // CABINETITEM_H
