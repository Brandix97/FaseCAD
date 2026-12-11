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
#include "cabinetcommands.h"
#include "cabinetstep.h"
#include "cabinetenclosure.h"
#include "cabinetplates.h"
#include "cabinetrouting.h"

#include "cabinetitem.h"
#include "cabinetrouter.h"
#include "../diagram.h"
#include "../qetapp.h"
#include "../qetproject.h"
#include "../wiringlistexport.h"

#include <limits>
#include <QGraphicsSceneContextMenuEvent>
#include <QMatrix4x4>
#include <QDomDocument>
#include <QFile>
#include <QFileDialog>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QHash>
#include <QInputDialog>
#include <QLineEdit>
#include <QLineF>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPathStroker>
#include <QSet>
#include <QSharedPointer>
#include <QStyleOptionGraphicsItem>
#include <QTextStream>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <functional>

namespace
{
	QString tr(const char *text, const char *comment = nullptr, int n = -1)
	{
		return QCoreApplication::translate("CabinetRouting", text, comment, n);
	}

		/// Where the top left corner of the plate stands on a routing sheet
	QPointF originOf(const Diagram *routing)
	{
		if (routing->routingPlate().isNull()) return QPointF();
		const QRectF inside = routing->border_and_titleblock.insideBorderRect();
		return inside.isValid() ? inside.topLeft() + QPointF(20, 20) : QPointF(50, 50);
	}

		/// A sheet of every plate of its cabinet sheet
	bool wholeSheet(const Diagram *routing)
	{
		return routing->routingPlate().isNull();
	}

	QString mmText(qreal value)
	{
		return QString::number(qRound(value));
	}

	/**
		@brief The plate of a routing sheet and what stands on it, drawn as
		it is on its cabinet sheet: read from there each time it is painted,
		never kept here, never saved with the routing sheet.
	*/
	class RoutingBackdrop : public QGraphicsObject
	{
		public:
			enum { Type = QGraphicsItem::UserType + 1023 };
			int type() const override {return Type;}

			explicit RoutingBackdrop(Diagram *routing) :
				m_routing(routing)
			{
				setZValue(-1000);
				setAcceptedMouseButtons(Qt::NoButton);
				setFlag(ItemIsSelectable, false);
				watchSource();
			}

				/// The cable passages: where wires leave the plate
			void contextMenuEvent(QGraphicsSceneContextMenuEvent *event) override
			{
				const QPointF sheet_mm = CabinetRouting::toMm(m_routing, event->scenePos());
				CabinetItem *plate = CabinetRouting::plateOf(m_routing);
				QPointF corner;
				if (plate && wholeSheet(m_routing)) {
					plate = nullptr;
					for (CabinetItem *each : CabinetRouting::platesOf(CabinetRouting::sourceOf(m_routing))) {
						const QRectF rect = CabinetRouting::plateRect(m_routing, each->uuid());
						if (!rect.contains(sheet_mm)) continue;
						plate = each;
						corner = rect.topLeft();
					}
				}
				auto *source = plate ? qobject_cast<Diagram *>(plate->scene()) : nullptr;
				const QPointF mm = sheet_mm - corner;
				if (!source || source->isReadOnly()
						|| !QRectF(QPointF(), plate->sizeMm()).contains(mm)) {
					event->ignore();
					return;
				}
				int near = -1;
				const QVector<QPointF> passages = plate->properties().passages;
				for (int i = 0 ; i < passages.size() ; ++i)
					if (QLineF(passages.at(i), mm).length() < 15) near = i;
				QMenu menu;
				QAction *action = menu.addAction(near < 0
						? QCoreApplication::translate("CabinetRouting", "Cable passage here")
						: QCoreApplication::translate("CabinetRouting", "Remove this cable passage"));
				event->accept();
				if (menu.exec(event->screenPos()) != action) return;
				CabinetItem::Properties properties = plate->properties();
				if (near < 0) properties.passages << QPointF(qRound(mm.x()), qRound(mm.y()));
				else properties.passages.removeAt(near);
				auto *command = new ChangeCabinetItemCommand(plate, properties);
				command->setText(QCoreApplication::translate("CabinetRouting", "Change the cable passages"));
				source->undoStack().push(command);
			}

				/// Drawn again: the sheet's scale changed
			void refresh()
			{
				prepareGeometryChange();
				update();
			}

			void watchSource()
			{
				Diagram *source = CabinetRouting::sourceOf(m_routing);
				if (source == m_source) {
					return;
				}
				if (m_source) {
					disconnect(m_source, nullptr, this, nullptr);
				}
				m_source = source;
				if (m_source) {
						//What moves on the cabinet sheet moves here
					connect(m_source, &QGraphicsScene::changed, this, [this]() {
						prepareGeometryChange();
						update();
						CabinetRouting::arrange(m_routing);
					});
				}
			}

			QRectF boundingRect() const override
			{
				CabinetItem *plate = CabinetRouting::plateOf(m_routing);
				if (!plate) {
					return QRectF(CabinetRouting::toScene(m_routing, QPointF()), QSizeF(400, 60));
				}
				if (wholeSheet(m_routing)) {
					const qreal ratio = m_routing->pixelsPerMm() / plate->pixelsPerMm();
					QRectF all;
					for (QGraphicsItem *item : CabinetRouting::sourceOf(m_routing)->items())
						if (auto *part = qgraphicsitem_cast<CabinetItem *>(item)) all |= part->sceneRect();
					return QRectF(all.topLeft() * ratio, all.size() * ratio).adjusted(-10, -10, 10, 10);
				}
				const QSizeF size = plate->sizeMm() * m_routing->pixelsPerMm();
				return QRectF(CabinetRouting::toScene(m_routing, QPointF()), size)
						.adjusted(-10, -10, 10, 10);
			}

			void paint(QPainter *painter, const QStyleOptionGraphicsItem *,
					   QWidget *) override
			{
				Diagram *source = CabinetRouting::sourceOf(m_routing);
				if (source && !source->isLoaded()) {
						//Its cabinet sheet built once, the first time the
						//plate is drawn (an export to a picture too)
					static bool building = false;
					if (building) {
						return;
					}
					building = true;
					source->ensureLoaded();
					building = false;
					watchSource();
				}
				CabinetItem *plate = CabinetRouting::plateOf(m_routing);
				if (!plate) {
					painter->setPen(QColor(200, 30, 30));
					painter->drawText(boundingRect(), Qt::AlignLeft | Qt::AlignTop,
									  QCoreApplication::translate("CabinetRouting",
										  "The mounting plate of this routing sheet is no longer on its cabinet sheet."));
					return;
				}
				const qreal source_pixels = plate->pixelsPerMm();
				const qreal ratio = m_routing->pixelsPerMm() / source_pixels;
				const QRectF plate_rect = plate->sceneRect();

				const bool whole = wholeSheet(m_routing);
				QList<CabinetItem *> parts;
				if (!whole) parts << plate;
				for (QGraphicsItem *item : source->items(Qt::AscendingOrder)) {
					auto *part = qgraphicsitem_cast<CabinetItem *>(item);
					if (part && whole) {
						parts << part;
					} else if (part && part != plate
						&& part->kind() != CabinetItem::Kind::MountingPlate
						&& part->sceneRect().intersects(plate_rect)) {
						parts << part;
					}
				}
				for (CabinetItem *part : std::as_const(parts))
				{
					const QPointF mm = (part->sceneRect().topLeft() - (whole ? QPointF() : plate_rect.topLeft()))
							/ source_pixels;
					QStyleOptionGraphicsItem option;
					option.exposedRect = part->boundingRect();
					option.state = QStyle::State_None;
					painter->save();
					painter->translate(CabinetRouting::toScene(m_routing, mm));
					painter->scale(ratio, ratio);
						//The parts paint from their own top left corner
					painter->translate(-part->rect().topLeft());
					part->paint(painter, &option, nullptr);
					painter->restore();
				}
			}

		private:
			Diagram *m_routing;
			QPointer<Diagram> m_source;
	};

		/// The info box of a selected way: its size on the screen whatever
		/// the zoom
	class RouteInfoItem : public QGraphicsItem
	{
		public:
			RouteInfoItem(QGraphicsItem *parent) :
				QGraphicsItem(parent)
			{
				setFlag(ItemIgnoresTransformations, true);
				setAcceptedMouseButtons(Qt::NoButton);
				m_font.setPixelSize(12);
			}
			void setText(const QString &text)
			{
				prepareGeometryChange();
				m_text = text;
				update();
			}
			QString text() const {return m_text;}
			QRectF boundingRect() const override
			{
				return box().adjusted(-2, -2, 2, 2);
			}
			void paint(QPainter *painter, const QStyleOptionGraphicsItem *,
					   QWidget *) override
			{
				painter->setRenderHint(QPainter::Antialiasing, true);
				painter->setPen(QPen(QColor(40, 48, 60), 1));
				painter->setBrush(QColor(255, 250, 205));
				painter->drawRoundedRect(box(), 3, 3);
				painter->setFont(m_font);
				painter->setPen(QColor(20, 24, 30));
				painter->drawText(box().adjusted(8, 4, -8, -4), Qt::AlignLeft | Qt::AlignVCenter, m_text);
			}
		private:
			QRectF box() const
			{
				const QFontMetricsF metrics(m_font);
				qreal width = 0;
				const QStringList lines = m_text.split(QLatin1Char('\n'));
				for (const QString &line : lines) {
					width = qMax(width, metrics.horizontalAdvance(line));
				}
				return QRectF(12, 12, width + 16, metrics.lineSpacing() * lines.size() + 8);
			}
			QString m_text;
			QFont m_font;
	};

	QList<CableRouteItem *> routeItemsOf(const Diagram *routing)
	{
		QList<CableRouteItem *> list;
		for (QGraphicsItem *item : routing->items(Qt::AscendingOrder)) {
			if (auto *route = qgraphicsitem_cast<CableRouteItem *>(item)) {
				list << route;
			}
		}
		return list;
	}

	QString pointsText(const QVector<QPointF> &points)
	{
		QStringList list;
		for (const QPointF &point : points) {
			list << QStringLiteral("%1,%2").arg(point.x()).arg(point.y());
		}
		return list.join(QLatin1Char(' '));
	}

	QVector<QPointF> pointsFrom(const QString &text)
	{
		QVector<QPointF> points;
		for (const QString &pair : text.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
			const QStringList xy = pair.split(QLatin1Char(','));
			if (xy.size() == 2) {
				points << QPointF(xy.at(0).toDouble(), xy.at(1).toDouble());
			}
		}
		return points;
	}

		/// One plane of a cabinet: a mounting plate with what is on it
	struct Plane
	{
		CabinetItem *plate = nullptr;
			/// The part of the enclosure it stands on, what it is called
		QString node;
		QString name;
		QList<CabinetRouter::Duct> ducts;
		QList<QRectF> devices;
		QHash<QString, QRectF> rects;
		QSizeF size;
			/// From its millimetres (from its top left corner, y down) to
			/// the axes of the cabinet
		QMatrix4x4 world;

		QVector3D at(const QPointF &mm) const
		{return world.map(QVector3D(float(mm.x()), float(mm.y()), 0));}
		const QRectF *find(const QString &label) const
		{
			const QString name = label.trimmed();
			if (name.isEmpty()) return nullptr;
			auto found = rects.constFind(name);
			if (found == rects.constEnd()) {
				const int colon = name.indexOf(QLatin1Char(':'));
				if (colon > 0) found = rects.constFind(name.left(colon));
			}
			return found == rects.constEnd() ? nullptr : &found.value();
		}
	};

	Plane planeOf(CabinetItem *plate)
	{
		Plane plane;
		plane.plate = plate;
		plane.size = plate->sizeMm();
		const qreal pixels = plate->pixelsPerMm();
		const QRectF plate_rect = plate->sceneRect();
		for (QGraphicsItem *item : plate->scene()->items(Qt::AscendingOrder))
		{
			auto *part = qgraphicsitem_cast<CabinetItem *>(item);
			if (!part || part == plate || !part->sceneRect().intersects(plate_rect)) continue;
			const QRectF rect((part->sceneRect().topLeft() - plate_rect.topLeft()) / pixels,
							  part->sceneRect().size() / pixels);
			if (part->kind() == CabinetItem::Kind::WireDuct) {
				plane.ducts << CabinetRouter::Duct{rect, part->properties().orientation};
			} else if (part->kind() == CabinetItem::Kind::Drawing) {
				plane.devices << rect;
				const QString label = part->properties().device_label.trimmed();
				if (!label.isEmpty() && !plane.rects.contains(label)) plane.rects.insert(label, rect);
			}
		}
		return plane;
	}

		/// The planes of the cabinet a plate belongs to, and the devices
		/// placed in 3D on it
	struct Space
	{
		CabinetEnclosure::Enclosure enclosure;
		CabinetStep::Model model;
		QList<Plane> planes;
		struct Mounted {QVector3D at; QString node; QString name;};
		QHash<QString, Mounted> mounted;

		const Plane *plane(const CabinetItem *plate) const
		{
			for (const Plane &each : planes)
				if (each.plate == plate) return &each;
			return nullptr;
		}
		qreal doorMargin(const QString &node_a, const QString &node_b) const
		{
			const QString a = enclosure.doorOf(model, node_a);
			const QString b = enclosure.doorOf(model, node_b);
			if (a == b) return 0;
			return enclosure.door_margin * ((a.isEmpty() ? 0 : 1) + (b.isEmpty() ? 0 : 1));
		}
	};

	Space spaceOf(QETProject *project, CabinetItem *plate)
	{
		Space space;
		const CabinetPlates::Cabinet cabinet = CabinetPlates::cabinetOf(project, plate->uuid());
		if (cabinet.isNull()) return space;
		space.enclosure = cabinet.enclosure;
		space.model = cabinet.enclosure.source == CabinetEnclosure::Enclosure::Source::Manual
				? CabinetEnclosure::manualModel(cabinet.enclosure)
				: CabinetStep::read(CabinetEnclosure::stepOf(cabinet.enclosure));
		CabinetItem *main = CabinetPlates::plateItem(project, cabinet.plate, true);
		if (!main) return space;
			//The plate as it stands on its sheet, y up (Cabinet3d)
		auto solidOf = [](CabinetItem *item) {
			const qreal pixels = item->pixelsPerMm();
			const QRectF rect = item->sceneRect();
			Cabinet3d::Solid solid;
			solid.kind = Cabinet3d::Solid::Kind::Plate;
			solid.min = QVector3D(float(rect.left() / pixels), float(-rect.bottom() / pixels),
								  -Cabinet3d::plate_thickness);
			solid.max = QVector3D(float(rect.right() / pixels), float(-rect.top() / pixels), 0);
			return solid;
		};
		auto localOf = [](const Cabinet3d::Solid &solid) {
			return QMatrix4x4(1, 0, 0, solid.min.x(),
							  0, -1, 0, solid.max.y(),
							  0, 0, 1, solid.max.z(),
							  0, 0, 0, 1);
		};
		const Cabinet3d::Solid main_solid = solidOf(main);
		bool ok = false;
		QMatrix4x4 place;
		if (space.model.ok)
			place = CabinetEnclosure::placement(space.model, space.enclosure, main_solid, &ok);
		Plane first = planeOf(main);
		first.node = space.enclosure.plate;
		first.name = space.enclosure.plate_name;
		first.world = localOf(main_solid);
		space.planes << first;
		for (const CabinetEnclosure::OtherPlate &other : std::as_const(space.enclosure.others))
		{
			CabinetItem *item = ok ? CabinetPlates::plateItem(project, other.item, true) : nullptr;
			if (!item) continue;
			const Cabinet3d::Solid solid = solidOf(item);
			bool placed = false;
			const QMatrix4x4 own = CabinetEnclosure::placement(
						space.model, CabinetEnclosure::asPlate(space.enclosure, other), solid, &placed);
			if (!placed) continue;
			Plane plane = planeOf(item);
			plane.node = other.node;
			plane.name = other.name;
			plane.world = place * own.inverted() * localOf(solid);
			space.planes << plane;
		}
		for (const CabinetEnclosure::Mounted &each : std::as_const(space.enclosure.mounted))
		{
			if (each.label.trimmed().isEmpty() || (!each.node.isEmpty() && !ok)) continue;
			Space::Mounted mounted;
			mounted.at = each.node.isEmpty() ? each.at : place.map(each.at);
			mounted.node = each.node;
			const int node = space.model.node(each.node);
			if (node >= 0) mounted.name = space.model.nodes.at(node).name;
			space.mounted.insert(each.label.trimmed(), mounted);
		}
		return space;
	}

	qreal steps(const QVector3D &a, const QVector3D &b)
	{
		return qAbs(a.x() - b.x()) + qAbs(a.y() - b.y()) + qAbs(a.z() - b.z());
	}

		/// The way of a wire from a device to the side of its plate
	struct Leave
	{
		QVector<QPointF> points;
		bool through_ducts = false;
		qreal length = 0;
	};

		/// The shortest way from the device at @p rect to a side of
		/// @p plane, along the ducts when they lead there; to one of its
		/// cable passages when it has some. Of two as long, the one ending
		/// nearer to where the wire goes (@p rest)
	Leave leave(const Plane &plane, const CabinetRouter &router, const QRectF &rect,
				const std::function<qreal(const QPointF &)> &rest)
	{
		Leave best;
		qreal best_rest = 0;
		auto consider = [&](const QVector<QPointF> &points, bool through_ducts) {
			Leave way;
			way.points = CabinetRouter::simplified(points);
			if (way.points.size() < 2) return;
			way.through_ducts = through_ducts;
			way.length = CabinetRouter::lengthOf(way.points);
			const qreal way_rest = rest ? rest(way.points.last()) : 0;
			if (!best.points.isEmpty()) {
				if (best.through_ducts != way.through_ducts) {
					if (best.through_ducts) return;
				} else if (way.length > best.length + 0.01
						   || (way.length > best.length - 0.01 && way_rest >= best_rest)) {
					return;
				}
			}
			best = way;
			best_rest = way_rest;
		};
		const QPointF centre = rect.center();
		const QVector<QPointF> passages = plane.plate->properties().passages;
		for (const QPointF &passage : passages) {
			const CabinetRouter::Route way = router.route(centre, passage, rect, QRectF());
			consider(way.points, way.through_ducts);
		}
			//A passage that gives no way (it stands on the centre of the
			//device and nothing leads off it): as if there were none
		if (!best.points.isEmpty()) return best;
		const qreal width = plane.size.width();
		const qreal height = plane.size.height();
		for (const CabinetRouter::Duct &duct : plane.ducts)
		{
			const QRectF line = duct.rect.normalized();
			const bool level = duct.orientation == Qt::Horizontal;
			for (const bool first : {true, false})
			{
				QPointF end = level ? QPointF(first ? line.left() : line.right(), line.center().y())
									: QPointF(line.center().x(), first ? line.top() : line.bottom());
				end = QPointF(qBound(0.0, end.x(), width), qBound(0.0, end.y(), height));
				QPointF side = end;
				if (level) side.setX(first ? 0 : width);
				else side.setY(first ? 0 : height);
				const CabinetRouter::Route way = router.route(centre, end, rect, QRectF());
				if (!way.through_ducts) continue;
				QVector<QPointF> points = way.points;
				points << side;
				consider(points, true);
			}
		}
		for (const QPointF &side : {QPointF(0, centre.y()), QPointF(width, centre.y()),
									QPointF(centre.x(), 0), QPointF(centre.x(), height)})
			consider({centre, side}, false);
		return best;
	}

	struct Crossing
	{
		bool found = false;
		QVector<QPointF> points;
		bool through_ducts = false;
		qreal beyond = 0;
		QString text;
		QString arrow;
	};

		/// The way from the device at @p rect on @p plane to the device
		/// @p label on another plane of @p space not on this sheet, or
		/// placed in 3D: to the side of the plate, across in steps along
		/// the three axes, in from the side there; and the wire left for a
		/// door
	Crossing crossing(const Space &space, const Plane &plane, const CabinetRouter &router,
					  const QRectF &rect, const QString &label)
	{
		Crossing result;
		auto take = [&](const Leave &own, qreal beyond, const QString &name) {
			result.found = !own.points.isEmpty();
			result.points = own.points;
			result.through_ducts = own.through_ducts;
			result.beyond = beyond;
			result.text = name.isEmpty() ? label : label + QStringLiteral(" · ") + name;
			result.arrow = name.isEmpty() ? label : name;
		};
		for (const Plane &other : space.planes)
		{
			const QRectF *target = other.plate == plane.plate ? nullptr : other.find(label);
			if (!target) continue;
			const QVector3D there = other.at(target->center());
			const Leave own = leave(plane, router, rect, [&](const QPointF &exit) {
				return steps(plane.at(exit), there);
			});
			if (own.points.isEmpty()) continue;
				//In on the side it comes from
			const QVector3D here = plane.at(own.points.last());
			const Leave in = leave(other, CabinetRouter(other.ducts, other.devices), *target,
								   [&](const QPointF &entry) {return steps(other.at(entry), here);});
			if (in.points.isEmpty()) continue;
			take(own, steps(plane.at(own.points.last()), other.at(in.points.last()))
				 + in.length + space.doorMargin(plane.node, other.node), other.name);
			return result;
		}
		const auto mounted = space.mounted.constFind(label.trimmed());
		if (mounted != space.mounted.constEnd()) {
			const Leave own = leave(plane, router, rect, [&](const QPointF &exit) {
				return steps(plane.at(exit), mounted->at);
			});
			if (!own.points.isEmpty())
				take(own, steps(plane.at(own.points.last()), mounted->at)
					 + space.doorMargin(plane.node, mounted->node), mounted->name);
		}
		return result;
	}
}

qreal CabinetRouting::Route::length() const
{
	return CabinetRouter::lengthOf(points) + beyond;
}

QString CabinetRouting::Route::state() const
{
	if (!beyond_text.isEmpty()) {
		return tr("to another plane: %1").arg(beyond_text);
	}
	if (manual) {
		return tr("changed by hand");
	}
	return through_ducts ? tr("through the ducts") : tr("no duct: straight line");
}

bool CabinetRouting::Route::operator==(const Route &other) const
{
	return key == other.key && number == other.number
			&& from_label == other.from_label && from_terminal == other.from_terminal
			&& to_label == other.to_label && to_terminal == other.to_terminal
			&& section == other.section && color == other.color && cable == other.cable
			&& points == other.points && manual == other.manual
			&& through_ducts == other.through_ducts
			&& qAbs(beyond - other.beyond) < 0.01 && beyond_text == other.beyond_text
			&& arrow == other.arrow && plate == other.plate
			&& QLineF(plate_at, other.plate_at).length() < 0.01;
}

Diagram *CabinetRouting::sourceOf(const Diagram *routing)
{
	if (!routing || !routing->isRoutingFolio() || !routing->project()) {
		return nullptr;
	}
	Diagram *source = routing->project()->diagramByUuid(routing->routingSource());
	return source && source->isCabinetFolio() ? source : nullptr;
}

CabinetItem *CabinetRouting::plateOf(const Diagram *routing)
{
	Diagram *source = sourceOf(routing);
	if (!source || !source->isLoaded()) {
		return nullptr;
	}
	for (QGraphicsItem *item : source->items()) {
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (part && part->kind() == CabinetItem::Kind::MountingPlate
			&& (wholeSheet(routing) || part->uuid() == routing->routingPlate())) {
			return part;
		}
	}
	return nullptr;
}

QList<CabinetItem *> CabinetRouting::platesOf(Diagram *cabinet)
{
	QList<CabinetItem *> plates;
	if (!cabinet) {
		return plates;
	}
	cabinet->ensureLoaded();
	for (QGraphicsItem *item : cabinet->items(Qt::AscendingOrder)) {
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (part && part->kind() == CabinetItem::Kind::MountingPlate) {
			plates << part;
		}
	}
	std::sort(plates.begin(), plates.end(), [](CabinetItem *a, CabinetItem *b) {
		const QPointF pa = a->sceneRect().topLeft();
		const QPointF pb = b->sceneRect().topLeft();
		return pa.y() != pb.y() ? pa.y() < pb.y() : pa.x() < pb.x();
	});
	return plates;
}

QPointF CabinetRouting::toScene(const Diagram *routing, const QPointF &mm)
{
	return originOf(routing) + mm * routing->pixelsPerMm();
}

QPointF CabinetRouting::toMm(const Diagram *routing, const QPointF &scene)
{
	return (scene - originOf(routing)) / routing->pixelsPerMm();
}

QList<CabinetRouter::Duct> CabinetRouting::ductsOf(const Diagram *routing)
{
	QList<CabinetRouter::Duct> ducts;
	Diagram *source = sourceOf(routing);
	CabinetItem *plate = plateOf(routing);
	if (!source || !plate) {
		return ducts;
	}
	const qreal pixels = plate->pixelsPerMm();
	const bool whole = wholeSheet(routing);
	const QRectF plate_rect = plate->sceneRect();
	const QPointF corner = whole ? QPointF() : plate_rect.topLeft();
	for (QGraphicsItem *item : source->items(Qt::AscendingOrder))
	{
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (part && part->kind() == CabinetItem::Kind::WireDuct
			&& (whole || part->sceneRect().intersects(plate_rect))) {
			const QRectF rect = part->sceneRect();
			ducts << CabinetRouter::Duct{
					 QRectF((rect.topLeft() - corner) / pixels, rect.size() / pixels),
					 part->properties().orientation};
		}
	}
	return ducts;
}

QRectF CabinetRouting::plateRect(const Diagram *routing, const QUuid &plate)
{
	Diagram *source = sourceOf(routing);
	if (!source || !source->isLoaded()) return QRectF();
	if (!wholeSheet(routing)) {
		CabinetItem *item = plateOf(routing);
		return item ? QRectF(QPointF(), item->sizeMm()) : QRectF();
	}
	for (QGraphicsItem *item : source->items()) {
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (part && part->uuid() == plate)
			return QRectF(part->sceneRect().topLeft() / part->pixelsPerMm(),
						  part->sceneRect().size() / part->pixelsPerMm());
	}
	return QRectF();
}

void CabinetRouting::arrange(Diagram *routing)
{
	if (!routing) return;
	QHash<QString, QStringList> said;
	for (CableRouteItem *item : routeItemsOf(routing))
	{
		Route route = item->route();
		if (wholeSheet(routing) && !route.plate.isNull()) {
			const QRectF rect = plateRect(routing, route.plate);
			const QPointF moved = rect.topLeft() - route.plate_at;
			if (!rect.isNull() && moved.manhattanLength() > 0.01) {
				for (QPointF &point : route.points) point += moved;
				route.plate_at = rect.topLeft();
				item->setRoute(route);
			}
		}
		if (route.beyond_text.isEmpty() || route.points.isEmpty()) continue;
		const QPointF end = route.points.last();
		QStringList &texts = said[QStringLiteral("%1,%2").arg(qRound(end.x())).arg(qRound(end.y()))];
		if (!texts.contains(route.arrow)) texts << route.arrow;
		item->setArrowLine(int(texts.indexOf(route.arrow)));
	}
}

QList<CabinetRouting::Route> CabinetRouting::routesOf(const Diagram *routing)
{
	QList<Route> routes;
	if (!routing) {
		return routes;
	}
	for (CableRouteItem *item : routeItemsOf(routing)) {
		routes << item->route();
	}
	return routes;
}

/**
	@brief CabinetRouting::setRoutes
	Draw @p routes on @p routing in place of the ways it shows
*/
void CabinetRouting::setRoutes(Diagram *routing, const QList<Route> &routes)
{
	if (!routing) {
		return;
	}
	for (CableRouteItem *item : routeItemsOf(routing)) {
		routing->removeItem(item);
		delete item;
	}
	for (const Route &route : routes) {
		routing->addItem(new CableRouteItem(route));
	}
	arrange(routing);
}

/**
	@brief CabinetRouting::calculate
	@return the way of every wire of the project with an end on a plate of
	@p routing and the other one on it too, on another plate or placed in
	3D. A wire between two plates of the sheet has a way on each. With @p keep_manual, a way of
	@p current changed by hand is kept as it is.
*/
QList<CabinetRouting::Route> CabinetRouting::calculate(Diagram *routing,
													   const QList<Route> &current,
													   bool keep_manual,
													   Summary *summary)
{
	QList<Route> routes;
	Summary count;
	Diagram *source = sourceOf(routing);
	if (source) {
		source->ensureLoaded();
	}
	CabinetItem *plate = plateOf(routing);
	if (!plate || !routing->project()) {
		if (summary) *summary = count;
		return routes;
	}
	QETProject *project = routing->project();
	const bool whole = wholeSheet(routing);

		//The plates of the sheet, each with its cabinet
	struct Here
	{
		Plane plane;
		const Space *space = nullptr;
		CabinetRouter router{{}};
		QPointF at;
	};
	QHash<QUuid, QSharedPointer<Space>> spaces;
	QList<Here> sheet;
	const QList<CabinetItem *> plates = whole ? platesOf(source) : QList<CabinetItem *>{plate};
	for (CabinetItem *item : plates)
	{
		Here here;
		const CabinetPlates::Cabinet cabinet = CabinetPlates::cabinetOf(project, item->uuid());
		if (!cabinet.isNull()) {
			if (!spaces.contains(cabinet.plate))
				spaces.insert(cabinet.plate, QSharedPointer<Space>::create(spaceOf(project, item)));
			here.space = spaces.value(cabinet.plate).data();
		}
		const Plane *known = here.space ? here.space->plane(item) : nullptr;
		if (!known) here.space = nullptr;
		here.plane = known ? *known : planeOf(item);
		for (const CabinetEnclosure::OtherPlate &other : cabinet.enclosure.others)
			if (here.plane.name.isEmpty() && other.item == item->uuid()) here.plane.name = other.name;
		if (here.plane.name.isEmpty()) here.plane.name = item->properties().plate_label;
		if (here.plane.name.isEmpty())
			here.plane.name = tr("Plate %1", "a mounting plate with no name").arg(sheet.size() + 1);
		here.router = CabinetRouter(here.plane.ducts, here.plane.devices);
		if (whole) here.at = plateRect(routing, item->uuid()).topLeft();
		sheet << here;
	}

	QHash<QString, Route> by_hand;
	if (keep_manual) {
		for (const Route &route : current) {
			if (route.manual) {
				by_hand.insert(route.key, route);
			}
		}
	}

	WiringListExport list(project, nullptr);
	const QList<ConductorData> wires = list.wires();
	for (const ConductorData &wire : wires)
	{
			//The plate of each end: the same one when one has both
		int from = -1;
		int to = -1;
		for (int i = 0 ; i < sheet.size() ; ++i)
		{
			const bool has_from = sheet.at(i).plane.find(wire.element1_label);
			const bool has_to = sheet.at(i).plane.find(wire.element2_label);
			if (has_from && has_to) {
				from = to = i;
				break;
			}
			if (has_from && from < 0) from = i;
			if (has_to && to < 0) to = i;
		}
		QString end1 = wire.el1_uuid + QLatin1Char('/') + wire.terminalname1;
		QString end2 = wire.el2_uuid + QLatin1Char('/') + wire.terminalname2;
		if (end2 < end1) {
			std::swap(end1, end2);
		}
		Route base;
		base.key = end1 + QLatin1Char('|') + end2;
		base.number = wire.number;
		base.from_label = wire.element1_label;
		base.from_terminal = wire.terminalname1;
		base.to_label = wire.element2_label;
		base.to_terminal = wire.terminalname2;
		base.section = wire.conductor_section;
		base.color = wire.conductor_color;
		base.cable = wire.cable;

			//A way on one plate, where the plate is; as changed by hand
		auto placed = [&](const Here &here, const QVector<QPointF> &points, bool through_ducts) {
			Route route = base;
			if (whole) {
				route.plate = here.plane.plate->uuid();
				route.plate_at = here.at;
				route.key += QLatin1Char('|') + route.plate.toString();
			}
			route.through_ducts = through_ducts;
			for (const QPointF &point : points) route.points << point + here.at;
			return route;
		};
		auto keep = [&](Route &route) {
			const auto found = by_hand.constFind(route.key);
			if (found == by_hand.constEnd()
					|| found->beyond_text.isEmpty() != route.beyond_text.isEmpty()) {
				if (!route.through_ducts) ++count.straight;
				return;
			}
			route.points = found->points;
			for (QPointF &point : route.points) point += route.plate_at - found->plate_at;
			route.manual = true;
			route.through_ducts = found->through_ducts;
			if (!found->arrow.isEmpty()) route.arrow = found->arrow;
			++count.kept;
		};

		if (from >= 0 && from == to)
		{
				//A wire between two terminals of one device (a PLC's output
				//to its own input) goes out to the ducts and back in
				//(Brandon, 2026-11-28): routed as any other
			const Here &here = sheet.at(from);
			const QRectF from_rect = *here.plane.find(wire.element1_label);
			const QRectF to_rect = *here.plane.find(wire.element2_label);
			const CabinetRouter::Route way = here.router.route(
						from_rect.center(), to_rect.center(), from_rect, to_rect);
			Route route = placed(here, way.points, way.through_ducts);
			keep(route);
			routes << route;
		}
		else if (from >= 0 && to >= 0)
		{
				//A way on each plate, to its side: an arrow there
			const Here &a = sheet.at(from);
			const Here &b = sheet.at(to);
			const QRectF rect_a = *a.plane.find(wire.element1_label);
			const QRectF rect_b = *b.plane.find(wire.element2_label);
			const bool measured = a.space && a.space == b.space;
			const Leave way_a = leave(a.plane, a.router, rect_a, [&](const QPointF &exit) {
				return measured ? steps(a.plane.at(exit), b.plane.at(rect_b.center()))
					: QLineF(exit + a.at, rect_b.center() + b.at).length();
			});
				//Where the way on a ends: its centre when it found none
			const QPointF end_a = way_a.points.isEmpty() ? rect_a.center()
														 : way_a.points.last();
			const Leave way_b = leave(b.plane, b.router, rect_b, [&](const QPointF &exit) {
				return measured ? steps(b.plane.at(exit), a.plane.at(end_a))
					: QLineF(exit + b.at, end_a + a.at).length();
			});
			if (way_a.points.size() < 2 || way_b.points.size() < 2) {
					//No way out of one of the plates: not drawn
				++count.off_plate;
				continue;
			}
			Route one = placed(a, way_a.points, way_a.through_ducts);
			Route two = placed(b, way_b.points, way_b.through_ducts);
			one.arrow = b.plane.name;
			two.arrow = a.plane.name;
			one.beyond_text = wire.element2_label + QStringLiteral(" · ") + b.plane.name;
			two.beyond_text = wire.element1_label + QStringLiteral(" · ") + a.plane.name;
			keep(one);
			keep(two);
				//From side to side, as the ways end now
			const qreal across = measured
					? steps(a.plane.at(one.points.last() - a.at), b.plane.at(two.points.last() - b.at))
					  + a.space->doorMargin(a.plane.node, b.plane.node)
					: 0;
			one.beyond = across + CabinetRouter::lengthOf(two.points);
			two.beyond = across + CabinetRouter::lengthOf(one.points);
			if (!measured) ++count.unmeasured;
			++count.crossing;
			routes << one << two;
		}
		else if (from >= 0 || to >= 0)
		{
				//The other end on another sheet, or placed in 3D
			const Here &here = sheet.at(from >= 0 ? from : to);
			const QString label = from >= 0 ? wire.element2_label : wire.element1_label;
			const QRectF rect = *here.plane.find(from >= 0 ? wire.element1_label : wire.element2_label);
			Crossing across;
			if (here.space) across = crossing(*here.space, here.plane, here.router, rect, label);
			if (!across.found) {
				++count.off_plate;
				continue;
			}
			Route route = placed(here, across.points, across.through_ducts);
			route.beyond = across.beyond;
			route.beyond_text = across.text;
			route.arrow = across.arrow;
			keep(route);
			++count.crossing;
			routes << route;
		}
		else
		{
			++count.off_plate;
			continue;
		}
		++count.routed;
	}
	if (summary) *summary = count;
	return routes;
}

/**
	@brief CabinetRouting::reset
	@return @p route calculated again between the drawings of its two
	devices on the plate, no longer a way changed by hand
*/
CabinetRouting::Route CabinetRouting::reset(Diagram *routing, const Route &route)
{
	CabinetItem *plate = plateOf(routing);
	Diagram *source = sourceOf(routing);
	if (!plate || !source) {
		return route;
	}
	for (const Route &each : calculate(routing, {}, false))
		if (each.key == route.key) return each;
	return route;
}

/**
	@brief CabinetRouting::csv
	@return @p routes as a CSV file for a spreadsheet: one line per wire,
	with its length in millimetres
*/
QString CabinetRouting::csv(const QList<Route> &routes)
{
	auto cell = [](QString text) {
		text.replace(QLatin1Char('"'), QStringLiteral("\"\""));
		if (text.contains(QLatin1Char(';')) || text.contains(QLatin1Char('"'))
			|| text.contains(QLatin1Char('\n'))) {
			text = QLatin1Char('"') + text + QLatin1Char('"');
		}
		return text;
	};
	QString csv;
	QTextStream out(&csv);
	out << tr("Wire", "routing CSV header") << ';'
		<< tr("From", "routing CSV header") << ';'
		<< tr("Terminal", "routing CSV header") << ';'
		<< tr("To", "routing CSV header") << ';'
		<< tr("Terminal", "routing CSV header") << ';'
		<< tr("Section", "routing CSV header") << ';'
		<< tr("Colour", "routing CSV header") << ';'
		<< tr("Cable", "routing CSV header") << ';'
		<< tr("Length (mm)", "routing CSV header") << ';'
		<< tr("Way", "routing CSV header") << '\n';
	QSet<QString> written;
	for (const Route &route : routes) {
			//A wire with a way on two plates: one line
		if (!route.plate.isNull() && written.contains(route.wire())) continue;
		written.insert(route.wire());
		out << cell(route.number) << ';'
			<< cell(route.from_label) << ';'
			<< cell(route.from_terminal) << ';'
			<< cell(route.to_label) << ';'
			<< cell(route.to_terminal) << ';'
			<< cell(route.section) << ';'
			<< cell(route.color) << ';'
			<< cell(route.cable) << ';'
			<< mmText(route.length()) << ';'
			<< cell(route.state()) << '\n';
	}
	return csv;
}

QDomElement CabinetRouting::toXml(const Diagram *routing, QDomDocument &document)
{
	QDomElement list = document.createElement(QStringLiteral("cable_routes"));
	for (const Route &route : routesOf(routing))
	{
		QDomElement xml = document.createElement(QStringLiteral("cable_route"));
		xml.setAttribute(QStringLiteral("key"), route.key);
		xml.setAttribute(QStringLiteral("number"), route.number);
		xml.setAttribute(QStringLiteral("from"), route.from_label);
		xml.setAttribute(QStringLiteral("from_terminal"), route.from_terminal);
		xml.setAttribute(QStringLiteral("to"), route.to_label);
		xml.setAttribute(QStringLiteral("to_terminal"), route.to_terminal);
		xml.setAttribute(QStringLiteral("section"), route.section);
		xml.setAttribute(QStringLiteral("color"), route.color);
		xml.setAttribute(QStringLiteral("cable"), route.cable);
		xml.setAttribute(QStringLiteral("points"), pointsText(route.points));
		if (route.manual) {
			xml.setAttribute(QStringLiteral("manual"), QStringLiteral("true"));
		}
		if (!route.beyond_text.isEmpty()) {
			xml.setAttribute(QStringLiteral("beyond"), QString::number(route.beyond, 'f', 1));
			xml.setAttribute(QStringLiteral("beyond_text"), route.beyond_text);
			xml.setAttribute(QStringLiteral("arrow"), route.arrow);
		}
		if (!route.plate.isNull()) {
			xml.setAttribute(QStringLiteral("plate"), route.plate.toString());
			xml.setAttribute(QStringLiteral("plate_at"), pointsText({route.plate_at}));
		}
		if (!route.through_ducts) {
			xml.setAttribute(QStringLiteral("straight"), QStringLiteral("true"));
		}
		list.appendChild(xml);
	}
	return list;
}

void CabinetRouting::fromXml(Diagram *routing, const QDomElement &diagram_root)
{
	QList<Route> routes;
	const QDomElement list = diagram_root.firstChildElement(QStringLiteral("cable_routes"));
	for (QDomElement xml = list.firstChildElement(QStringLiteral("cable_route"));
		 !xml.isNull(); xml = xml.nextSiblingElement(QStringLiteral("cable_route")))
	{
		Route route;
		route.key = xml.attribute(QStringLiteral("key"));
		route.number = xml.attribute(QStringLiteral("number"));
		route.from_label = xml.attribute(QStringLiteral("from"));
		route.from_terminal = xml.attribute(QStringLiteral("from_terminal"));
		route.to_label = xml.attribute(QStringLiteral("to"));
		route.to_terminal = xml.attribute(QStringLiteral("to_terminal"));
		route.section = xml.attribute(QStringLiteral("section"));
		route.color = xml.attribute(QStringLiteral("color"));
		route.cable = xml.attribute(QStringLiteral("cable"));
		route.points = pointsFrom(xml.attribute(QStringLiteral("points")));
		route.manual = xml.attribute(QStringLiteral("manual")) == QLatin1String("true");
		route.through_ducts = xml.attribute(QStringLiteral("straight")) != QLatin1String("true");
		route.beyond = xml.attribute(QStringLiteral("beyond")).toDouble();
		route.beyond_text = xml.attribute(QStringLiteral("beyond_text"));
		route.arrow = xml.attribute(QStringLiteral("arrow"));
		route.plate = QUuid(xml.attribute(QStringLiteral("plate")));
		const QVector<QPointF> corner = pointsFrom(xml.attribute(QStringLiteral("plate_at")));
		if (!corner.isEmpty()) route.plate_at = corner.first();
		if (route.points.size() >= 2) {
			routes << route;
		}
	}
	setRoutes(routing, routes);
}

void CabinetRouting::attach(Diagram *routing)
{
	if (!routing || !routing->isRoutingFolio()) {
		return;
	}
	for (QGraphicsItem *item : routing->items()) {
		if (item->type() == RoutingBackdrop::Type) {
			return;
		}
	}
		//Not one of the items the folio saves (Diagram::toXml())
	routing->QGraphicsScene::addItem(new RoutingBackdrop(routing));
}

void CabinetRouting::refresh(Diagram *routing)
{
	if (!routing) {
		return;
	}
	for (QGraphicsItem *item : routing->items()) {
		if (item->type() == RoutingBackdrop::Type) {
			static_cast<RoutingBackdrop *>(item)->refresh();
		} else if (auto *route = qgraphicsitem_cast<CableRouteItem *>(item)) {
			route->geometryChanged();
		}
	}
}

/**
	@brief CabinetRouting::addRoutingSheet
	Add, right after @p cabinet, a routing sheet of it: every plate where
	it stands there. With several cabinet sheets the user chooses which.
	@return the new sheet, nullptr if none was added
*/
Diagram *CabinetRouting::addRoutingSheet(QWidget *parent, Diagram *cabinet)
{
	if (!cabinet || !cabinet->isCabinetFolio() || !cabinet->project()) {
		return nullptr;
	}
	QETProject *project = cabinet->project();
	QList<Diagram *> cabinets;
	QStringList names;
	for (Diagram *diagram : project->diagrams())
	{
		if (!diagram->isCabinetFolio()) continue;
		cabinets << diagram;
		const QString title = diagram->title();
		names << tr("Sheet %1", "a cabinet sheet to route").arg(project->folioIndex(diagram) + 1)
				 + (title.isEmpty() ? QString() : QStringLiteral(" · ") + title);
	}
	if (cabinets.size() > 1)
	{
		bool ok = false;
		const QString chosen = QInputDialog::getItem(parent, tr("Routing sheet"),
													 tr("Cabinet sheet to route:"),
													 names, int(cabinets.indexOf(cabinet)), false, &ok);
		if (!ok) {
			return nullptr;
		}
		cabinet = cabinets.at(names.indexOf(chosen));
	}
	if (platesOf(cabinet).isEmpty()) {
		QMessageBox::information(parent, tr("Routing sheet"),
								 tr("Put a mounting plate on this cabinet sheet first: a routing sheet shows the ways of the wires on its plates."));
		return nullptr;
	}
	return project->addNewRoutingDiagram(project->folioIndex(cabinet) + 1, cabinet, QUuid());
}

void CabinetRouting::calculateWithDialog(QWidget *parent, Diagram *routing)
{
	if (!routing || !routing->isRoutingFolio()) {
		return;
	}
	if (Diagram *source = sourceOf(routing)) {
		source->ensureLoaded();
	}
	if (!plateOf(routing)) {
		QMessageBox::warning(parent, tr("Calculate the routing"),
							 tr("The mounting plate of this routing sheet is no longer on its cabinet sheet."));
		return;
	}
	const QList<Route> current = routesOf(routing);
	int by_hand = 0;
	for (const Route &route : current) {
		if (route.manual) ++by_hand;
	}
	bool keep = true;
	if (by_hand)
	{
		const auto answer = QMessageBox::question(
					parent, tr("Calculate the routing"),
					tr("Keep the %n way(s) changed by hand?", "", by_hand),
					QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes);
		if (answer == QMessageBox::Cancel) {
			return;
		}
		keep = answer == QMessageBox::Yes;
	}

		//One step of undo: the plates joined by their size and the ways
	auto *command = new QUndoCommand(tr("Calculate the routing"));
		//The plates drawn without saying of which cabinet they are
	const int taken = CabinetPlates::takeBySize(routing->project(), command);
	Summary summary;
	const QList<Route> routes = calculate(routing, current, keep, &summary);
	if (routes != current) {
		new SetCableRoutesCommand(routing, current, routes, command);
	}
	if (command->childCount()) {
		routing->undoStack().push(command);
	} else {
		delete command;
	}

	QStringList lines;
	lines << tr("%n wire(s) routed.", "", summary.routed);
	if (summary.crossing) {
		lines << tr("%n wire(s) going to another plate: an arrow says which.", "", summary.crossing);
	}
	if (summary.unmeasured) {
		lines << tr("%n wire(s) between plates of no common cabinet: the distance between the plates is not counted.", "", summary.unmeasured);
	}
	if (taken) {
		lines << tr("%n plate(s) joined to their cabinet by their size.", "", taken);
	}
	if (summary.kept) {
		lines << tr("%n way(s) changed by hand kept.", "", summary.kept);
	}
	if (summary.straight) {
		lines << tr("%n wire(s) with no duct between their devices: a straight line, in red.", "", summary.straight);
	}
	if (summary.off_plate) {
		lines << tr("%n wire(s) left out: one of their ends has no drawing on this sheet.", "", summary.off_plate);
	}
	QMessageBox::information(parent, tr("Calculate the routing"), lines.join(QLatin1Char('\n')));
}

void CabinetRouting::exportCsvWithDialog(QWidget *parent, Diagram *routing)
{
	if (!routing || !routing->isRoutingFolio()) {
		return;
	}
	const QList<Route> routes = routesOf(routing);
	if (routes.isEmpty()) {
		QMessageBox::information(parent, tr("Export the routing"),
								 tr("This routing sheet has no way yet: calculate the routing first."));
		return;
	}
	const QString path = QFileDialog::getSaveFileName(
				parent, tr("Export the routing"), QString(), tr("CSV files (*.csv)"));
	if (path.isEmpty()) {
		return;
	}
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		QMessageBox::warning(parent, tr("Export the routing"),
							 tr("Unable to open the file for writing."));
		return;
	}
		//With its byte order mark, a spreadsheet reads the accents and mm²
	file.write("\xEF\xBB\xBF");
	file.write(csv(routes).toUtf8());
	file.close();
}

/* ---------------------------------------------------------------------- */

CableRouteItem::CableRouteItem(const CabinetRouting::Route &route) :
	m_route(route)
{
	setFlag(ItemIsSelectable, true);
	setAcceptHoverEvents(true);
	setZValue(10);
	m_info = new RouteInfoItem(this);
	m_info->hide();
	setToolTip(infoText());
}

void CableRouteItem::setRoute(const CabinetRouting::Route &route)
{
	prepareGeometryChange();
	m_route = route;
	setToolTip(infoText());
	placeInfo();
	update();
}

void CableRouteItem::geometryChanged()
{
	prepareGeometryChange();
	placeInfo();
	update();
}

QString CableRouteItem::infoText() const
{
	auto end = [](const QString &label, const QString &terminal) {
		return terminal.isEmpty() ? label : label + QLatin1Char(':') + terminal;
	};
	QStringList head;
	if (!m_route.number.isEmpty()) {
		head << QCoreApplication::translate("CabinetRouting", "Wire %1").arg(m_route.number);
	}
	head << QStringLiteral("%1 → %2").arg(end(m_route.from_label, m_route.from_terminal),
										  end(m_route.to_label, m_route.to_terminal));
	QStringList tail;
	tail << QCoreApplication::translate("CabinetRouting", "Length: %1 mm")
			.arg(mmText(m_route.length()));
	if (!m_route.section.isEmpty()) {
		tail << m_route.section;
	}
	tail << m_route.state();
	return head.join(QStringLiteral(" · ")) + QLatin1Char('\n') + tail.join(QStringLiteral(" · "));
}

QVector<QPointF> CableRouteItem::scenePoints() const
{
	QVector<QPointF> points;
	auto *routing = qobject_cast<Diagram *>(scene());
	if (!routing) {
		return points;
	}
	for (const QPointF &mm : m_route.points) {
		points << CabinetRouting::toScene(routing, mm);
	}
	return points;
}

QRectF CableRouteItem::boundingRect() const
{
	const QVector<QPointF> points = scenePoints();
	if (points.isEmpty()) {
		return QRectF();
	}
	QPolygonF polygon(points);
	QRectF rect = polygon.boundingRect().adjusted(-12, -12, 12, 12);
	if (!m_route.beyond_text.isEmpty()) rect |= arrowRect(points).adjusted(-2, -2, 2, 2);
	return rect;
}

QPainterPath CableRouteItem::shape() const
{
	QPainterPath path;
	const QVector<QPointF> points = scenePoints();
	if (points.size() < 2) {
		return path;
	}
	path.addPolygon(QPolygonF(points));
	QPainterPathStroker stroker;
	stroker.setWidth(6);
	QPainterPath result = stroker.createStroke(path);
	if (!m_route.beyond_text.isEmpty()) result.addRect(arrowRect(points));
	return result;
}

void CableRouteItem::setArrowLine(int line)
{
	if (line == m_arrow_line) return;
	prepareGeometryChange();
	m_arrow_line = line;
	update();
}

/**
	@brief CableRouteItem::arrowRect
	@return where the text of its arrow is written: past its end, the way it goes
*/
QRectF CableRouteItem::arrowRect(const QVector<QPointF> &points) const
{
	if (points.size() < 2) return QRectF();
	const QFontMetricsF metrics(QETApp::diagramTextsFont(8));
	const QSizeF size(metrics.horizontalAdvance(m_route.arrow) + 4, metrics.height());
	const QPointF end = points.last();
	const QPointF way = end - points.at(points.size() - 2);
	const qreal line = m_arrow_line * size.height();
	if (std::abs(way.x()) >= std::abs(way.y()))
		return QRectF(QPointF(way.x() >= 0 ? end.x() + 12 : end.x() - 12 - size.width(),
							  end.y() - size.height() / 2 + line), size);
	return QRectF(QPointF(end.x() - size.width() / 2,
						  way.y() >= 0 ? end.y() + 12 + line : end.y() - 12 - size.height() - line), size);
}

/**
	@brief CableRouteItem::arrowMoved
	@return the way as it was when the drag started, its arrow now at the
	point of the sides of its plate nearest to @p mm
*/
QVector<QPointF> CableRouteItem::arrowMoved(const QPointF &mm) const
{
	QVector<QPointF> points = m_drag_start.points;
	const QRectF rect = CabinetRouting::plateRect(qobject_cast<Diagram *>(scene()), m_route.plate);
	if (points.size() < 2 || rect.isNull()) return points;
	const QPointF in(qBound(rect.left(), std::round(mm.x()), rect.right()),
					 qBound(rect.top(), std::round(mm.y()), rect.bottom()));
	const qreal to_side = qMin(in.x() - rect.left(), rect.right() - in.x());
	const qreal to_level = qMin(in.y() - rect.top(), rect.bottom() - in.y());
	const bool side = to_side <= to_level;
	const QPointF end = side
			? QPointF(in.x() - rect.left() < rect.right() - in.x() ? rect.left() : rect.right(), in.y())
			: QPointF(in.x(), in.y() - rect.top() < rect.bottom() - in.y() ? rect.top() : rect.bottom());
	const qsizetype last = points.size() - 1;
	const QPointF before = points.at(last - 1);
	const bool was_level = std::abs(before.y() - points.at(last).y()) < 1e-6;
	points[last] = end;
	if (side == was_level && last >= 2) {
			//Its last stretch goes with it
		if (side) points[last - 1].setY(end.y());
		else points[last - 1].setX(end.x());
	} else {
		points.insert(last, side ? QPointF(before.x(), end.y()) : QPointF(end.x(), before.y()));
	}
	return points;
}

void CableRouteItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
						   QWidget *)
{
	const QVector<QPointF> points = scenePoints();
	if (points.size() < 2) {
		return;
	}
		//One colour, moved by hand or not: red only for a way no duct
		//joins, as it was calculated
	QColor color(30, 110, 200);
	if (!m_route.through_ducts && !m_route.manual) {
		color = QColor(210, 30, 30);
	}
	const bool selected = option->state & QStyle::State_Selected;
	QPen pen(color, selected ? 3 : 1.5);
	pen.setCosmetic(true);
	pen.setJoinStyle(Qt::RoundJoin);
	painter->setRenderHint(QPainter::Antialiasing, true);
	painter->setPen(pen);
	painter->setBrush(Qt::NoBrush);
	painter->drawPolyline(QPolygonF(points));

		//Its two ends, and its corners to drag when selected
	const qreal unit = 1.0 / qMax<qreal>(painter->worldTransform().m11(), 0.01);
	painter->setPen(Qt::NoPen);
	painter->setBrush(color);
	painter->drawEllipse(points.first(), 2.5 * unit, 2.5 * unit);
	painter->drawEllipse(points.last(), 2.5 * unit, 2.5 * unit);
		//It goes on to another plane
	if (!m_route.beyond_text.isEmpty()) {
		const QLineF last(points.at(points.size() - 2), points.last());
		const QLineF way = last.length() > 0 ? last.unitVector() : QLineF(0, 0, 1, 0);
		const QPointF along(way.dx(), way.dy());
		const QPointF across(-along.y(), along.x());
		const QPointF tip = points.last() + along * 10;
		painter->drawPolygon(QPolygonF({tip, points.last() + across * 4, points.last() - across * 4}));
		painter->setPen(color);
		painter->setFont(QETApp::diagramTextsFont(8));
		painter->drawText(arrowRect(points), Qt::AlignCenter | Qt::TextSingleLine, m_route.arrow);
	}
	if (selected) {
		painter->setBrush(Qt::white);
		painter->setPen(QPen(color, 1.0 * unit));
		for (int i = 1 ; i < points.size() - 1 ; ++i) {
			painter->drawRect(QRectF(points.at(i) - QPointF(3.5, 3.5) * unit,
									 QSizeF(7, 7) * unit));
		}
	}
}

QVariant CableRouteItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
	if (change == ItemSelectedHasChanged) {
			//Selected, it says its wire and its length
		placeInfo();
		m_info->setVisible(value.toBool());
	} else if (change == ItemSceneHasChanged) {
		placeInfo();
	}
	return QGraphicsObject::itemChange(change, value);
}

void CableRouteItem::placeInfo()
{
	if (!m_info) {
		return;
	}
	static_cast<RouteInfoItem *>(m_info)->setText(infoText());
	const QVector<QPointF> points = scenePoints();
	if (points.size() < 2) {
		return;
	}
		//At the middle of its length
	const qreal half = CabinetRouter::lengthOf(points) / 2.0;
	qreal run = 0;
	QPointF middle = points.first();
	for (int i = 1 ; i < points.size() ; ++i) {
		const QLineF segment(points.at(i - 1), points.at(i));
		if (run + segment.length() >= half) {
			middle = segment.pointAt(segment.length() > 0 ? (half - run) / segment.length() : 0);
			break;
		}
		run += segment.length();
	}
	m_info->setPos(middle);
}

qreal CableRouteItem::tolerance(const QWidget *widget) const
{
	qreal scale = 1.0;
	if (widget) {
		if (auto *view = qobject_cast<const QGraphicsView *>(widget->parentWidget())) {
			scale = view->transform().m11();
		}
	}
	return 6.0 / qMax<qreal>(scale, 0.01);
}

int CableRouteItem::cornerAt(const QPointF &scene_pos, qreal tolerance) const
{
	const QVector<QPointF> points = scenePoints();
		//The arrow of a wire to another plate is dragged too
	const int dragged_to = int(points.size()) - (m_route.beyond_text.isEmpty() ? 1 : 0);
	for (int i = 1 ; i < dragged_to ; ++i) {
		if (QLineF(points.at(i), scene_pos).length() <= tolerance) {
			return i;
		}
	}
	return -1;
}

int CableRouteItem::segmentAt(const QPointF &scene_pos, qreal tolerance) const
{
	const QVector<QPointF> points = scenePoints();
	for (int i = 1 ; i < points.size() ; ++i) {
		QPainterPath path;
		path.moveTo(points.at(i - 1));
		path.lineTo(points.at(i));
		QPainterPathStroker stroker;
		stroker.setWidth(tolerance * 2);
		if (stroker.createStroke(path).contains(scene_pos)) {
			return i - 1;
		}
	}
	return -1;
}

void CableRouteItem::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	auto *routing = qobject_cast<Diagram *>(scene());
	if (event->button() == Qt::LeftButton && routing) {
		const qreal reach = tolerance(event->widget());
		const bool on_text = !m_route.beyond_text.isEmpty()
				&& arrowRect(scenePoints()).contains(event->scenePos());
		const int corner = !isSelected() ? -1
				: on_text ? int(m_route.points.size()) - 1 : cornerAt(event->scenePos(), reach);
		if (corner >= 0) {
			m_dragged = corner;
			m_drag_start = m_route;
			event->accept();
			return;
		}
			//A stretch: selected with the press, dragged across at once
		const int stretch = segmentAt(event->scenePos(), reach);
		QGraphicsObject::mousePressEvent(event);
		if (stretch >= 0) {
			m_stretch = stretch;
			m_drag_start = m_route;
			m_press_mm = CabinetRouting::toMm(routing, event->scenePos());
			m_ducts = CabinetRouting::ductsOf(routing);
			event->accept();
		}
		return;
	}
	QGraphicsObject::mousePressEvent(event);
}

/**
	@brief CableRouteItem::dragStretch
	The stretch pressed follows the mouse across, its ends square to the
	stretches before and after it; near the middle of a duct running the
	same way, it catches on it. A stretch from a device gets a corner: the
	device stays where it is.
*/
void CableRouteItem::dragStretch(const QPointF &scene_pos, qreal reach)
{
	auto *routing = qobject_cast<Diagram *>(scene());
	if (!routing || m_stretch < 0) {
		return;
	}
	QVector<QPointF> points = m_drag_start.points;
	int a = m_stretch;
	int b = m_stretch + 1;
	if (b >= points.size()) {
		return;
	}
	if (a == 0) {
		points.insert(0, points.first());
		++a;
		++b;
	}
	if (b == points.size() - 1 && m_route.beyond_text.isEmpty()) {
		points.insert(points.size() - 1, points.last());
	}

	const QPointF p = points.at(a);
	const QPointF q = points.at(b);
	const QPointF mm = CabinetRouting::toMm(routing, scene_pos);
	const bool arrow = b == points.size() - 1;
	const QRectF plate = arrow ? CabinetRouting::plateRect(routing, m_route.plate) : QRectF();
	const qreal catch_mm = reach * 2.0 / routing->pixelsPerMm();
	const bool horizontal = std::abs(p.y() - q.y()) < 1e-6;
	const bool vertical = std::abs(p.x() - q.x()) < 1e-6;
	if (horizontal || vertical)
	{
		const Qt::Orientation way = horizontal ? Qt::Horizontal : Qt::Vertical;
		qreal across = std::round(horizontal ? mm.y() : mm.x());
		const qreal low = horizontal ? qMin(p.x(), q.x()) : qMin(p.y(), q.y());
		const qreal high = horizontal ? qMax(p.x(), q.x()) : qMax(p.y(), q.y());
			//The middle of the nearest duct running the same way
		qreal best = catch_mm;
		for (const CabinetRouter::Duct &duct : std::as_const(m_ducts)) {
			if (duct.orientation != way) {
				continue;
			}
			const QRectF rect = duct.rect.normalized();
			const qreal level = horizontal ? rect.center().y() : rect.center().x();
			const qreal from = horizontal ? rect.left() : rect.top();
			const qreal to = horizontal ? rect.right() : rect.bottom();
			const qreal wanted = horizontal ? mm.y() : mm.x();
			if (to < low || from > high || std::abs(level - wanted) > best) {
				continue;
			}
			best = std::abs(level - wanted);
			across = level;
		}
		if (arrow && !plate.isNull())
			across = horizontal ? qBound(plate.top(), across, plate.bottom())
								: qBound(plate.left(), across, plate.right());
		if (horizontal) {
			points[a].setY(across);
			points[b].setY(across);
		} else {
			points[a].setX(across);
			points[b].setX(across);
		}
	}
	else
	{
		const QPointF delta = mm - m_press_mm;
		points[a] += delta;
		if (!arrow) points[b] += delta;
	}
	CabinetRouting::Route moved = m_drag_start;
	moved.points = points;
	setRoute(moved);
}

void CableRouteItem::hoverMoveEvent(QGraphicsSceneHoverEvent *event)
{
		//What a press there would drag
	const qreal reach = tolerance(event->widget());
	if (isSelected() && cornerAt(event->scenePos(), reach) >= 0) {
		setCursor(Qt::SizeAllCursor);
	} else {
		const int stretch = segmentAt(event->scenePos(), reach);
		const QVector<QPointF> points = scenePoints();
		if (stretch >= 0 && stretch + 1 < points.size()) {
			const QPointF p = points.at(stretch);
			const QPointF q = points.at(stretch + 1);
			setCursor(std::abs(p.y() - q.y()) < 1e-6 ? Qt::SizeVerCursor
				: std::abs(p.x() - q.x()) < 1e-6 ? Qt::SizeHorCursor : Qt::SizeAllCursor);
		} else {
			unsetCursor();
		}
	}
	QGraphicsObject::hoverMoveEvent(event);
}

/**
	@brief CableRouteItem::contextMenuEvent
	Reset the position of this way -- of every way selected with it --:
	calculated again between its devices, one step of undo
*/
void CableRouteItem::contextMenuEvent(QGraphicsSceneContextMenuEvent *event)
{
	auto *routing = qobject_cast<Diagram *>(scene());
	if (!routing) {
		event->ignore();
		return;
	}
	QList<CableRouteItem *> ways;
	if (isSelected()) {
		for (QGraphicsItem *item : routing->selectedItems()) {
			if (auto *way = qgraphicsitem_cast<CableRouteItem *>(item)) {
				ways << way;
			}
		}
	} else {
		routing->clearSelection();
		setSelected(true);
		ways << this;
	}

	QMenu menu;
	QAction *reset = menu.addAction(QCoreApplication::translate("CabinetRouting", "Reset the position"));
	QAction *rename = nullptr;
	if (ways.size() == 1 && !m_route.beyond_text.isEmpty())
		rename = menu.addAction(QCoreApplication::translate("CabinetRouting", "Change the text of the arrow..."));
	QAction *chosen = menu.exec(event->screenPos());
	if (rename && chosen == rename)
	{
		bool ok = false;
		CabinetRouting::Route after = m_route;
		after.arrow = QInputDialog::getText(nullptr,
				QCoreApplication::translate("CabinetRouting", "Text of the arrow"),
				QCoreApplication::translate("CabinetRouting", "Text:"),
				QLineEdit::Normal, m_route.arrow, &ok).trimmed();
		if (ok && !after.arrow.isEmpty() && after.arrow != m_route.arrow) {
			after.manual = true;
			change(after);
		}
	}
	else if (chosen && chosen == reset)
	{
		auto *undo = new QUndoCommand(QCoreApplication::translate(
										  "CabinetRouting", "Reset the position of %n wire(s)", "",
										  ways.size()));
		for (CableRouteItem *way : std::as_const(ways)) {
			const CabinetRouting::Route after = CabinetRouting::reset(routing, way->route());
			if (after != way->route()) {
				new ChangeCableRouteCommand(routing, way->route(), after, undo);
			}
		}
		if (undo->childCount()) {
			routing->undoStack().push(undo);
		} else {
			delete undo;
		}
	}
	event->accept();
}

void CableRouteItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
	unsetCursor();
	QGraphicsObject::hoverLeaveEvent(event);
}

void CableRouteItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
	auto *routing = qobject_cast<Diagram *>(scene());
	if (m_stretch >= 0 && routing) {
		dragStretch(event->scenePos(), tolerance(event->widget()));
		event->accept();
		return;
	}
	if (m_dragged < 0 || !routing) {
		QGraphicsObject::mouseMoveEvent(event);
		return;
	}
	CabinetRouting::Route moved = m_route;
	QPointF mm = CabinetRouting::toMm(routing, event->scenePos());
		//Whole millimetres
	mm = QPointF(std::round(mm.x()), std::round(mm.y()));
	if (!m_route.beyond_text.isEmpty() && m_dragged == m_drag_start.points.size() - 1)
		moved.points = arrowMoved(mm);
	else
		moved.points[m_dragged] = mm;
	setRoute(moved);
	event->accept();
}

void CableRouteItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	if (m_stretch >= 0) {
		m_stretch = -1;
		m_ducts.clear();
		CabinetRouting::Route after = m_route;
		after.points = CabinetRouter::simplified(after.points);
		setRoute(m_drag_start);
		if (after.points != m_drag_start.points) {
			after.manual = true;
			change(after);
		}
		event->accept();
		return;
	}
	if (m_dragged >= 0) {
		m_dragged = -1;
		CabinetRouting::Route after = m_route;
		if (!after.beyond_text.isEmpty()) after.points = CabinetRouter::simplified(after.points);
		setRoute(m_drag_start);
		if (after.points != m_drag_start.points) {
			after.manual = true;
			change(after);
		}
		event->accept();
		return;
	}
	QGraphicsObject::mouseReleaseEvent(event);
}

void CableRouteItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
	auto *routing = qobject_cast<Diagram *>(scene());
	if (event->button() != Qt::LeftButton || !routing) {
		QGraphicsObject::mouseDoubleClickEvent(event);
		return;
	}
	const qreal reach = tolerance(event->widget());
	CabinetRouting::Route after = m_route;
	const int corner = cornerAt(event->scenePos(), reach);
	if (corner == m_route.points.size() - 1) {
			//The arrow stays
		event->accept();
		return;
	} else if (corner >= 0) {
			//A corner taken away
		after.points.removeAt(corner);
	} else {
		const int segment = segmentAt(event->scenePos(), reach);
		if (segment < 0) {
			QGraphicsObject::mouseDoubleClickEvent(event);
			return;
		}
			//A corner added where the double click was
		QPointF mm = CabinetRouting::toMm(routing, event->scenePos());
		mm = QPointF(std::round(mm.x()), std::round(mm.y()));
		after.points.insert(segment + 1, mm);
	}
	after.manual = true;
	change(after);
	setSelected(true);
	event->accept();
}

void CableRouteItem::change(const CabinetRouting::Route &after)
{
	auto *routing = qobject_cast<Diagram *>(scene());
	if (!routing) {
		return;
	}
	routing->undoStack().push(new ChangeCableRouteCommand(routing, m_route, after));
}

/* ---------------------------------------------------------------------- */

SetCableRoutesCommand::SetCableRoutesCommand(Diagram *routing,
											 const QList<CabinetRouting::Route> &before,
											 const QList<CabinetRouting::Route> &after,
											 QUndoCommand *parent) :
	QUndoCommand(parent),
	m_routing(routing),
	m_before(before),
	m_after(after)
{
	setText(QCoreApplication::translate("CabinetRouting", "Calculate the routing"));
}

void SetCableRoutesCommand::undo()
{
	if (m_routing) {
		m_routing->showMe();
		CabinetRouting::setRoutes(m_routing, m_before);
	}
}

void SetCableRoutesCommand::redo()
{
	if (m_routing) {
		m_routing->showMe();
		CabinetRouting::setRoutes(m_routing, m_after);
	}
}

ChangeCableRouteCommand::ChangeCableRouteCommand(Diagram *routing,
												 const CabinetRouting::Route &before,
												 const CabinetRouting::Route &after,
												 QUndoCommand *parent) :
	QUndoCommand(parent),
	m_routing(routing),
	m_before(before),
	m_after(after)
{
	setText(QCoreApplication::translate("CabinetRouting", "Change the way of a wire"));
}

void ChangeCableRouteCommand::undo()
{
	apply(m_before);
}

void ChangeCableRouteCommand::redo()
{
	apply(m_after);
}

void ChangeCableRouteCommand::apply(const CabinetRouting::Route &route)
{
	if (!m_routing) {
		return;
	}
	for (QGraphicsItem *item : m_routing->items()) {
		auto *way = qgraphicsitem_cast<CableRouteItem *>(item);
		if (!way) continue;
		if (way->route().key == route.key) {
				//The way of the wire on the other plate counts it too
			const qreal longer = CabinetRouter::lengthOf(route.points)
					- CabinetRouter::lengthOf(way->route().points);
			way->setRoute(route);
			for (CableRouteItem *other : routeItemsOf(m_routing)) {
				CabinetRouting::Route half = other->route();
				if (route.plate.isNull() || other == way || half.wire() != route.wire()) continue;
				half.beyond += longer;
				other->setRoute(half);
			}
			CabinetRouting::arrange(m_routing);
			return;
		}
	}
}
