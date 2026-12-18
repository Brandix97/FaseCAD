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
#include "../partsdb/partsdatabase.h"
#include "cabinetthermal.h"

#include "cabinetenclosure.h"
#include "cabinetitem.h"
#include "cabinetparts.h"
#include "cabinetplates.h"
#include "cabinetstep.h"
#include "cabinet3d.h"
#include "../diagram.h"
#include "../dataBase/projectdatabase.h"
#include "../qetgraphicsitem/element.h"
#include "../qetinformation.h"
#include "../qetproject.h"
#include "../undocommand/changeelementinformationcommand.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QLabel>
#include <QLinearGradient>
#include <QLineF>
#include <QRadialGradient>
#include <QLocale>
#include <QMatrix4x4>
#include <QSet>
#include <QSettings>
#include <QSpinBox>
#include <QTreeWidget>
#include <QUndoStack>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

QString CabinetThermal::placementName(Placement placement)
{
	switch (placement) {
		case Placement::FreeStanding:
			return QCoreApplication::translate("CabinetThermal", "Free-standing, every side free");
		case Placement::AgainstWall:
			return QCoreApplication::translate("CabinetThermal", "Against a wall");
		case Placement::EndOfRow:
			return QCoreApplication::translate("CabinetThermal", "At the end of a row");
		case Placement::EndOfRowAgainstWall:
			return QCoreApplication::translate("CabinetThermal", "At the end of a row, against a wall");
		case Placement::MiddleOfRow:
			return QCoreApplication::translate("CabinetThermal", "In the middle of a row");
		case Placement::MiddleOfRowAgainstWall:
			return QCoreApplication::translate("CabinetThermal", "In the middle of a row, against a wall");
		case Placement::MiddleOfRowAgainstWallTopCovered:
			return QCoreApplication::translate("CabinetThermal",
											   "In the middle of a row, against a wall, its top covered");
	}
	return QString();
}

QString CabinetThermal::materialName(Material material)
{
	switch (material) {
		case Material::PaintedSteel:
			return QCoreApplication::translate("CabinetThermal", "Painted sheet steel (5.5 W/m²K)");
		case Material::StainlessSteel:
			return QCoreApplication::translate("CabinetThermal", "Stainless steel (4.5 W/m²K)");
		case Material::Aluminium:
			return QCoreApplication::translate("CabinetThermal", "Aluminium (12 W/m²K)");
		case Material::Plastic:
			return QCoreApplication::translate("CabinetThermal", "Plastic (3.5 W/m²K)");
	}
	return QString();
}

double CabinetThermal::transferCoefficient(Material material)
{
	switch (material) {
		case Material::PaintedSteel:   return 5.5;
		case Material::StainlessSteel: return 4.5;
		case Material::Aluminium:      return 12.0;
		case Material::Plastic:        return 3.5;
	}
	return 5.5;
}

double CabinetThermal::effectiveSurface(double width, double height, double depth, Placement placement)
{
		//m; a wall free gives out 1.8 its surface, the top 1.4, a wall
		//against another cabinet or the building nothing more than it is
	const double w = width / 1000.0, h = height / 1000.0, d = depth / 1000.0;
	switch (placement) {
		case Placement::FreeStanding:
			return 1.8 * h * (w + d) + 1.4 * w * d;
		case Placement::AgainstWall:
			return 1.4 * w * (h + d) + 1.8 * d * h;
		case Placement::EndOfRow:
			return 1.4 * d * (h + w) + 1.8 * w * h;
		case Placement::EndOfRowAgainstWall:
			return 1.4 * h * (w + d) + 1.4 * w * d;
		case Placement::MiddleOfRow:
			return 1.8 * w * h + 1.4 * w * d + d * h;
		case Placement::MiddleOfRowAgainstWall:
			return 1.4 * w * (h + d) + d * h;
		case Placement::MiddleOfRowAgainstWallTopCovered:
			return 1.4 * w * h + 0.7 * w * d + d * h;
	}
	return 0;
}

double CabinetThermal::factorOf(const QString &info)
{
	QString text = info.trimmed();
	text.remove(QLatin1Char('%'));
	text.replace(QLatin1Char(','), QLatin1Char('.'));
	bool ok = false;
	const double percent = text.trimmed().toDouble(&ok);
	return ok ? std::clamp(percent, 0.0, 100.0) / 100.0 : 1.0;
}

QString CabinetThermal::climateText(const Device &device)
{
	QStringList said;
	if (device.cooling > 0)
		said << QCoreApplication::translate("CabinetThermal", "-%1 W").arg(QLocale().toString(device.cooling, 'f', 0));
	if (device.airflow > 0)
		said << QCoreApplication::translate("CabinetThermal", "%1 m³/h").arg(QLocale().toString(device.airflow, 'f', 0));
	if (said.isEmpty() && device.kind == QLatin1String("outlet"))
		said << QCoreApplication::translate("CabinetThermal", "Air outlet");
	return said.join(QStringLiteral(", "));
}

CabinetThermal::Result CabinetThermal::compute(const Inputs &inputs, const QList<Device> &devices)
{
	Result result;
	for (const Device &device : devices) {
		if (device.climate) {
			result.cooling_given += device.cooling;
			result.airflow_given += device.airflow;
			continue;
		}
		result.losses += device.watts * device.factor;
		if (!device.known) result.missing << device.label;
	}
	result.surface = effectiveSurface(inputs.width, inputs.height, inputs.depth, inputs.placement);
	const double k = transferCoefficient(inputs.material);
		//W per K out: through the walls, and with the outside air the fans
		//blow through (3.1 m³ K per Wh: air at sea level)
	const double gives_out = k * result.surface + result.airflow_given / 3.1;
	double inside = gives_out > 0 ? inputs.ambient + result.losses / gives_out : inputs.ambient;
		//A cooling unit works when it is too hot, its thermostat at the
		//highest temperature
	if (result.cooling_given > 0 && inside > inputs.maximum && gives_out > 0)
		inside = qMax(inputs.maximum, inputs.ambient + (result.losses - result.cooling_given) / gives_out);
	result.inside = inside;
	result.rise = inside - inputs.ambient;
	if (result.inside > inputs.maximum + 1e-9) {
			//What is still to take out at the maximum
		result.cooling = result.losses - result.cooling_given
				- gives_out * (inputs.maximum - inputs.ambient);
		const double margin = inputs.maximum - inputs.ambient;
		result.airflow = margin > 0 ? 3.1 * result.cooling / margin : 0;
	}
	return result;
}

QList<CabinetItem *> CabinetThermal::platesOf(Diagram *folio)
{
	QList<CabinetItem *> plates;
	if (!folio) return plates;
	for (QGraphicsItem *item : folio->items(Qt::AscendingOrder)) {
		auto *plate = qgraphicsitem_cast<CabinetItem *>(item);
		if (plate && plate->properties().kind == CabinetItem::Kind::MountingPlate
				&& plate->isVisible())
			plates << plate;
	}
		//Left to right, then top to bottom, as they are seen
	std::stable_sort(plates.begin(), plates.end(), [](CabinetItem *a, CabinetItem *b) {
		const QPointF pa = a->scenePos(), pb = b->scenePos();
		return qFuzzyCompare(pa.x(), pb.x()) ? pa.y() < pb.y() : pa.x() < pb.x();
	});
	return plates;
}

QString CabinetThermal::plateName(const CabinetItem *plate, int index)
{
	QString text;
	if (plate) {
		const CabinetItem::Properties properties = plate->properties();
		text = properties.plate_label.trimmed();
		if (text.isEmpty() && !properties.enclosure.isEmpty())
			text = CabinetEnclosure::Enclosure::fromString(properties.enclosure).plateText().trimmed();
		const QString size = QCoreApplication::translate("CabinetThermal", "%1 × %2 mm")
				.arg(QLocale().toString(properties.length, 'f', 0),
					 QLocale().toString(properties.width, 'f', 0));
		text = text.isEmpty() ? size : text + QStringLiteral(" (") + size + QLatin1Char(')');
	}
	return QCoreApplication::translate("CabinetThermal", "Plate %1: %2").arg(index + 1).arg(text);
}

namespace {
		/// The plates of one enclosure seen from the front of its main
		/// plate (Brandon, 2026-12-18): they share its air
	struct Front
	{
		CabinetItem *main = nullptr;
		qreal per_mm = 1;
			/// Each other plate, and how a point of it (mm from the top
			/// left of its rectangle) stands in the world
		QList<QPair<CabinetItem *, QMatrix4x4>> others;
			/// The devices placed in 3D only, points of the main plate's
			/// folio, by their label
		QHash<QString, QPointF> mounted;

		bool holds(const CabinetItem *plate) const
		{
			if (plate == main) return true;
			for (const auto &other : others)
				if (other.first == plate) return true;
			return false;
		}
			/// A world point (mm, y up) on the folio of the main plate,
			/// kept within it
		QPointF onMain(const QVector3D &world) const
		{
			const QRectF rect = main->sceneRect();
			return QPointF(qBound(rect.left(), qreal(world.x()) * per_mm, rect.right()),
						   qBound(rect.top(), qreal(-world.y()) * per_mm, rect.bottom()));
		}
			/// @p area of the folio on the other plate @p plate, seen on
			/// the main plate; null when it is not on one
		QRectF onMain(const CabinetItem *plate, const QRectF &area) const
		{
			for (const auto &other : others) {
				if (other.first != plate) continue;
				const QRectF rect = plate->sceneRect();
				const qreal pixels = plate->pixelsPerMm();
				QRectF seen;
				for (const QPointF &corner : {area.topLeft(), area.bottomRight()}) {
					const QVector3D local(float((corner.x() - rect.left()) / pixels),
										  float((corner.y() - rect.top()) / pixels), 0);
					const QPointF at = onMain(other.second.map(local));
					seen = seen.isNull() ? QRectF(at, QSizeF(0, 0)) : seen.united(QRectF(at, QSizeF(0, 0)));
				}
					//Seen edgewise (a side wall): a strip, not a line
				const qreal least = 40 * per_mm;
				if (seen.width() < least) seen.adjust(-(least - seen.width()) / 2, 0, (least - seen.width()) / 2, 0);
				if (seen.height() < least) seen.adjust(0, -(least - seen.height()) / 2, 0, (least - seen.height()) / 2);
				return seen;
			}
			return QRectF();
		}
	};

	Cabinet3d::Solid solidOf(const CabinetItem *item)
	{
		const qreal pixels = item->pixelsPerMm();
		const QRectF rect = item->sceneRect();
		Cabinet3d::Solid solid;
		solid.kind = Cabinet3d::Solid::Kind::Plate;
		solid.min = QVector3D(float(rect.left() / pixels), float(-rect.bottom() / pixels),
							  -Cabinet3d::plate_thickness);
		solid.max = QVector3D(float(rect.right() / pixels), float(-rect.top() / pixels), 0);
		return solid;
	}

		/// The enclosure @p plate is a plate of, as Front; no main plate
		/// when it has none
	Front frontOf(QETProject *project, const CabinetItem *plate)
	{
		Front front;
		if (!project || !plate) return front;
		const CabinetPlates::Cabinet cabinet = CabinetPlates::cabinetOf(project, plate->uuid());
		if (cabinet.isNull()) return front;
		front.main = CabinetPlates::plateItem(project, cabinet.plate, true);
		if (!front.main) return front;
		front.per_mm = front.main->pixelsPerMm();
		const CabinetStep::Model model =
				cabinet.enclosure.source == CabinetEnclosure::Enclosure::Source::Manual
				? CabinetEnclosure::manualModel(cabinet.enclosure)
				: CabinetStep::read(CabinetEnclosure::stepOf(cabinet.enclosure));
		bool placed = false;
		QMatrix4x4 place;
		if (model.ok)
			place = CabinetEnclosure::placement(model, cabinet.enclosure, solidOf(front.main), &placed);
		if (placed) {
			for (const CabinetEnclosure::OtherPlate &other : cabinet.enclosure.others) {
				CabinetItem *item = CabinetPlates::plateItem(project, other.item, true);
				if (!item) continue;
				const Cabinet3d::Solid solid = solidOf(item);
				bool ok = false;
				const QMatrix4x4 own = CabinetEnclosure::placement(
							model, CabinetEnclosure::asPlate(cabinet.enclosure, other), solid, &ok);
				if (!ok) continue;
					//mm from its top left, y down: the world of its sheet
				const QMatrix4x4 local(1, 0, 0, solid.min.x(),
									   0, -1, 0, solid.max.y(),
									   0, 0, 1, solid.max.z(),
									   0, 0, 0, 1);
				front.others.append({item, place * own.inverted() * local});
			}
		}
		for (const CabinetEnclosure::Mounted &each : cabinet.enclosure.mounted) {
			if (each.label.trimmed().isEmpty() || (!each.node.isEmpty() && !placed)) continue;
			front.mounted.insert(each.label.trimmed(),
								 front.onMain(each.node.isEmpty() ? each.at : place.map(each.at)));
		}
		return front;
	}
}

QList<CabinetThermal::Device> CabinetThermal::devicesOf(Diagram *folio, const CabinetItem *plate)
{
	QList<Device> devices;
	if (!folio) return devices;
	struct Placed { QUuid symbol; QString label; QList<PartsLinks::Link> links; bool own_links = false; QRectF area; };
	QList<Placed> placed;
	QSet<QUuid> symbols;
	QStringList seen;
	auto add = [&placed, &symbols, &seen](const QUuid &symbol, const QString &label,
										   const QList<PartsLinks::Link> &links, const QRectF &area) {
		const QString key = symbol.isNull() ? QStringLiteral("label:") + label.trimmed()
											: symbol.toString();
		if (label.trimmed().isEmpty() && symbol.isNull()) return;
		if (seen.contains(key)) return;
		seen << key;
		placed.append({symbol, label.trimmed(), links, !links.isEmpty(), area});
		if (!symbol.isNull()) symbols.insert(symbol);
	};
		//The plate looked at: the one chosen, else the first one
	const CabinetItem *view = plate;
	QList<CabinetItem *> plates;
	for (QGraphicsItem *item : folio->items()) {
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (part && part->isVisible() && part->properties().kind == CabinetItem::Kind::MountingPlate)
			plates << part;
	}
	if (!view && !plates.isEmpty()) view = plates.first();
		//Every plate of its enclosure counts: they share its air
	const Front front = frontOf(folio->project(), view);
	auto counted = [&](const CabinetItem *each) {
		return !plate || each == plate || (front.main && front.holds(each));
	};
	auto plateUnder = [&](const QPointF &point) -> CabinetItem * {
		for (CabinetItem *each : std::as_const(plates))
			if (each->mapRectToScene(each->rect()).contains(point)) return each;
		return nullptr;
	};
	for (QGraphicsItem *item : folio->items()) {
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (!part || !part->isVisible()) continue;
		const CabinetItem::Properties properties = part->properties();
		if (properties.kind == CabinetItem::Kind::MountingPlate && !counted(part)) continue;
		if (properties.kind == CabinetItem::Kind::Drawing) {
			const QRectF area = part->mapRectToScene(part->rect());
			CabinetItem *under = plateUnder(area.center());
			if (plate && !(under && counted(under))) continue;
				//Drawn where it is seen from the plate looked at
			QRectF shown;
			if (!under || under == view) shown = area;
			else if (view == front.main) shown = front.onMain(under, area);
			add(properties.device, properties.device_label, {}, shown);
		} else if (properties.kind == CabinetItem::Kind::MountingPlate && !properties.enclosure.isEmpty()) {
				//The devices placed in 3D only: on the door, a side, the roof
			const CabinetEnclosure::Enclosure enclosure =
					CabinetEnclosure::Enclosure::fromString(properties.enclosure);
			const qreal side = 60 * front.per_mm;
			for (const CabinetEnclosure::Mounted &mounted : enclosure.mounted) {
				QList<PartsLinks::Link> links;
				if (!mounted.order_number.isEmpty())
					links.append({mounted.manufacturer, mounted.order_number, 1});
				const auto point = front.mounted.constFind(mounted.label.trimmed());
				add(mounted.symbol, mounted.label, links,
					point == front.mounted.constEnd() || view != front.main ? QRectF()
					: QRectF(point.value() - QPointF(side / 2, side / 2), QSizeF(side, side)));
			}
		}
	}

	const CabinetParts parts(folio, symbols);
	for (const Placed &each : std::as_const(placed)) {
		Device device;
		device.symbol = each.symbol;
		device.label = each.label.isEmpty() ? QStringLiteral("?") : each.label;
		const QList<PartsLinks::Link> links = each.own_links
				? each.links : parts.linksOf(each.symbol, each.label);
		QStringList names;
		bool every_known = !links.isEmpty();
		for (const PartsLinks::Link &link : links) {
			names << QStringLiteral("%1 %2").arg(link.manufacturer, PartsDatabase::shownOrder(link.order_number)).trimmed();
			const std::optional<Part> part = parts.part(link);
			if (part && (!part->climate_kind.isEmpty() || part->cooling_power || part->airflow)) {
				device.climate = true;
				if (device.kind.isEmpty())
					device.kind = !part->climate_kind.isEmpty() ? part->climate_kind
								: part->cooling_power ? QStringLiteral("cooler") : QStringLiteral("fan");
				device.cooling += part->cooling_power.value_or(0) * std::max(1.0, link.units);
				device.airflow += part->airflow.value_or(0) * std::max(1.0, link.units);
			} else if (part && part->power_loss) {
				device.watts += *part->power_loss * std::max(1.0, link.units);
			} else {
				every_known = false;
			}
		}
		device.parts = names.join(QStringLiteral(", "));
		device.known = every_known || device.climate;
		if (!each.symbol.isNull() && folio->project() && folio->project()->dataBase())
			device.factor = factorOf(folio->project()->dataBase()->elementInformation(each.symbol)
									 .value(QETInformation::ELMT_SIMULTANEITY).toString());
		device.area = each.area;
		devices << device;
	}
	std::sort(devices.begin(), devices.end(), [](const Device &a, const Device &b) {
		return QString::localeAwareCompare(a.label, b.label) < 0;
	});
	return devices;
}

bool CabinetThermal::enclosureSize(Diagram *folio, double *width, double *height, double *depth,
								   const CabinetItem *chosen)
{
	if (!folio) return false;
	QList<QGraphicsItem *> items = folio->items();
	if (chosen) items.prepend(const_cast<CabinetItem *>(chosen));
	for (QGraphicsItem *item : items) {
		auto *plate = qgraphicsitem_cast<CabinetItem *>(item);
		if (!plate || plate->properties().kind != CabinetItem::Kind::MountingPlate) continue;
		const QString text = plate->properties().enclosure;
		if (text.isEmpty()) continue;
		const CabinetEnclosure::Enclosure enclosure = CabinetEnclosure::Enclosure::fromString(text);
		if (enclosure.source == CabinetEnclosure::Enclosure::Source::Manual) {
			*width = enclosure.width;
			*height = enclosure.height;
			*depth = enclosure.depth;
			return true;
		}
		if (enclosure.source == CabinetEnclosure::Enclosure::Source::Parts) {
			const CabinetParts parts(folio);
			const std::optional<Part> part = parts.part(enclosure.manufacturer, enclosure.order_number);
			if (part && part->width && part->height && part->depth) {
				*width = *part->width;
				*height = *part->height;
				*depth = *part->depth;
				return true;
			}
		}
	}
	return false;
}

QIcon CabinetThermalDialog::icon(const QColor &color)
{
	QPixmap pixmap(32, 32);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing);
	QPen pen(color, 2.2);
	painter.setPen(pen);
	painter.setBrush(Qt::NoBrush);
		//The tube and its bulb
	QPainterPath tube;
	tube.addRoundedRect(QRectF(12, 3, 8, 19), 4, 4);
	QPainterPath bulb;
	bulb.addEllipse(QPointF(16, 24), 5.5, 5.5);
	painter.drawPath(tube.united(bulb));
	painter.setPen(Qt::NoPen);
	painter.setBrush(QColor(220, 40, 30));
	painter.drawEllipse(QPointF(16, 24), 3.3, 3.3);
	painter.drawRect(QRectF(14.6, 11, 2.8, 12));
		//The marks of the scale
	painter.setPen(QPen(color, 1.4));
	for (int y : {7, 11, 15}) painter.drawLine(QLineF(22, y, 26, y));
	painter.end();
	return QIcon(pixmap);
}

bool CabinetThermal::plateOf(Diagram *folio, QRectF *area, qreal *per_mm,
							 const CabinetItem *chosen)
{
	if (!folio) return false;
	if (chosen) {
		*area = chosen->mapRectToScene(chosen->rect());
		*per_mm = chosen->pixelsPerMm() > 0 ? chosen->pixelsPerMm() : 1;
		return true;
	}
	for (QGraphicsItem *item : folio->items()) {
		auto *plate = qgraphicsitem_cast<CabinetItem *>(item);
		if (!plate || plate->properties().kind != CabinetItem::Kind::MountingPlate || !plate->isVisible())
			continue;
		*area = plate->mapRectToScene(plate->rect());
		*per_mm = plate->pixelsPerMm() > 0 ? plate->pixelsPerMm() : 1;
		return true;
	}
	return false;
}

double CabinetThermal::temperatureAt(const QPointF &point, const QRectF &plate, qreal per_mm,
									 const Inputs &inputs, const Result &result,
									 const QList<Device> &devices)
{
		//The air: warmer at the top, 0.7 of the mean rise at the bottom
		//to 1.3 at the top
		//Only the air by its height, as IEC TR 60890 draws it: no heat
		//around a device is made up (Brandon, 2026-12-18)
	const double height = plate.height() > 0 ? (plate.bottom() - point.y()) / plate.height() : 0.5;
	double t = inputs.ambient + result.rise * (0.7 + 0.6 * qBound(0.0, height, 1.0));
		//Outside air blown in by a fan: about the outside temperature where
		//it comes in, warming as it goes on (Brandon, 2026-12-18)
	for (const Device &device : devices) {
		if (device.kind != QLatin1String("fan") || device.area.isNull() || device.airflow <= 0)
			continue;
		const QPointF d = (point - device.area.center()) / qMax<qreal>(per_mm, 1e-6);
		const double sigma = qBound(80.0, 120.0 * std::sqrt(device.airflow / 100.0), 300.0);
		const double near = std::exp(-(d.x() * d.x() + d.y() * d.y()) / (2.0 * sigma * sigma));
		t -= (t - inputs.ambient) * 0.85 * near;
	}
	return t;
}

namespace {
		/// Blue, cyan, green, yellow, red for 0 to 1
	QColor heatColor(double f)
	{
		f = qBound(0.0, f, 1.0);
		static const QColor stops[] = {QColor(40, 80, 220), QColor(0, 190, 220), QColor(40, 200, 80),
									   QColor(250, 220, 40), QColor(230, 40, 30)};
		const double scaled = f * 4.0;
		const int i = qMin(3, int(scaled));
		const double r = scaled - i;
		const QColor &a = stops[i], &b = stops[i + 1];
		return QColor(int(a.red() + (b.red() - a.red()) * r), int(a.green() + (b.green() - a.green()) * r),
					  int(a.blue() + (b.blue() - a.blue()) * r));
	}
}

CabinetHeatMap::CabinetHeatMap(QWidget *parent) :
	QWidget(parent)
{
	setObjectName(QStringLiteral("thermal_map"));
	setMinimumHeight(220);
}

void CabinetHeatMap::setData(const QRectF &plate, qreal per_mm, const CabinetThermal::Inputs &inputs,
							 const CabinetThermal::Result &result, const QList<CabinetThermal::Device> &devices)
{
	m_plate = plate;
	m_per_mm = per_mm;
	m_inputs = inputs;
	m_result = result;
	m_devices = devices;
	rebuild();
	update();
}

void CabinetHeatMap::rebuild()
{
	m_image = QImage();
	m_hottest = m_inputs.ambient;
	if (m_plate.isEmpty()) return;
	const int columns = 160;
	const int rows = qMax(20, int(columns * m_plate.height() / m_plate.width()));
	QVector<double> values(columns * rows);
	for (int y = 0 ; y < rows ; ++y) {
		for (int x = 0 ; x < columns ; ++x) {
			const QPointF point(m_plate.left() + (x + 0.5) * m_plate.width() / columns,
								m_plate.top() + (y + 0.5) * m_plate.height() / rows);
			const double t = CabinetThermal::temperatureAt(point, m_plate, m_per_mm, m_inputs, m_result, m_devices);
			values[y * columns + x] = t;
			m_hottest = qMax(m_hottest, t);
		}
	}
	const double top = qMax(m_inputs.maximum + 5.0, m_hottest);
	m_image = QImage(columns, rows, QImage::Format_RGB32);
	for (int y = 0 ; y < rows ; ++y)
		for (int x = 0 ; x < columns ; ++x)
			m_image.setPixelColor(x, y, heatColor((values[y * columns + x] - m_inputs.ambient)
												  / qMax(1.0, top - m_inputs.ambient)));
}

void CabinetHeatMap::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.fillRect(rect(), palette().base());
	if (m_image.isNull()) {
		painter.setPen(palette().color(QPalette::PlaceholderText));
		painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap,
						 QCoreApplication::translate("CabinetThermal", "Draw the mounting plate on the sheet to see where the heat is."));
		return;
	}
		//The plate, as large as it goes, the legend on its right
	const int legend = 70;
	const QRectF room = QRectF(rect()).adjusted(8, 8, -8 - legend, -8);
	const double scale = qMin(room.width() / m_plate.width(), room.height() / m_plate.height());
	const QRectF drawn(room.left(), room.top(), m_plate.width() * scale, m_plate.height() * scale);
	painter.drawImage(drawn, m_image.scaled(int(drawn.width()), int(drawn.height()),
											Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
	painter.setPen(QPen(palette().color(QPalette::WindowText), 1));
	painter.setBrush(Qt::NoBrush);
	painter.drawRect(drawn);
	QFont small = font();
	small.setPointSizeF(qMax(6.5, small.pointSizeF() - 1.5));
	painter.setFont(small);
		//A red glow around each device giving off heat, stronger the more
		//of it (Brandon, 2026-12-18): to see where the heat comes from, no
		//temperature of the scale
	auto toView = [&](const QPointF &scene) {
		return QPointF((scene.x() - m_plate.left()) * scale + drawn.left(),
					   (scene.y() - m_plate.top()) * scale + drawn.top());
	};
		//The air the fans move, from each fan to the outlet nearest it; at
		//the top on the other side when there is none (Brandon, 2026-12-18)
	QList<QPointF> fans, outlets;
	for (const CabinetThermal::Device &device : std::as_const(m_devices)) {
		if (device.area.isNull()) continue;
		if (device.kind == QLatin1String("fan") && device.airflow > 0) fans << toView(device.area.center());
		if (device.kind == QLatin1String("outlet")) outlets << toView(device.area.center());
	}
	QPointF flow;	///< where the air goes, for the heat it takes along
	painter.save();
	painter.setClipRect(drawn);
	for (const QPointF &fan : std::as_const(fans)) {
		QPointF out(fan.x() < drawn.center().x() ? drawn.right() - drawn.width() * 0.1
												 : drawn.left() + drawn.width() * 0.1,
					drawn.top() + drawn.height() * 0.06);
		qreal best = -1;
		for (const QPointF &outlet : std::as_const(outlets)) {
			const qreal far = QLineF(fan, outlet).length();
			if (best < 0 || far < best) {best = far; out = outlet;}
		}
		flow += out - fan;
			//A blue breath where the outside air comes in
		const qreal radius = qMax(drawn.width(), drawn.height()) * 0.18;
		QRadialGradient breath(fan, radius);
		breath.setColorAt(0.0, QColor(40, 110, 230, 170));
		breath.setColorAt(1.0, QColor(40, 110, 230, 0));
		painter.setPen(Qt::NoPen);
		painter.setBrush(breath);
		painter.drawEllipse(fan, radius, radius);
	}
	painter.restore();
	{
		const qreal length = std::hypot(flow.x(), flow.y());
		if (length > 0) flow /= length;
	}

	painter.save();
	painter.setClipRect(drawn);
	painter.setPen(Qt::NoPen);
	for (const CabinetThermal::Device &device : std::as_const(m_devices)) {
		if (device.area.isNull() || device.climate || m_result.losses <= 0) continue;
		const double share = device.watts * device.factor / m_result.losses;
		if (share <= 0) continue;
		const QRectF box((device.area.left() - m_plate.left()) * scale + drawn.left(),
						 (device.area.top() - m_plate.top()) * scale + drawn.top(),
						 device.area.width() * scale, device.area.height() * scale);
		const double radius = qMax(box.width(), box.height()) * 0.9 + 12.0;
			//Rising, as the hot air does
		QPointF centre = box.center() - QPointF(0, box.height() * 0.15);
			//Taken along by the air the fans move
		centre += flow * box.height() * 0.3;
		QRadialGradient glow(centre, radius);
		glow.setColorAt(0.0, QColor(230, 30, 20, int(90 + 140 * share)));
		glow.setColorAt(0.45, QColor(230, 40, 20, int(50 + 90 * share)));
		glow.setColorAt(1.0, QColor(230, 40, 20, 0));
		painter.setBrush(glow);
		painter.drawEllipse(centre, radius, radius);
	}
	painter.restore();
	for (const CabinetThermal::Device &device : std::as_const(m_devices)) {
		if (device.area.isNull()) continue;
		const QRectF box((device.area.left() - m_plate.left()) * scale + drawn.left(),
						 (device.area.top() - m_plate.top()) * scale + drawn.top(),
						 device.area.width() * scale, device.area.height() * scale);
			//Its outline by the share of the heat it gives off
		const double share = m_result.losses > 0 ? device.watts * device.factor / m_result.losses : 0;
		painter.setPen(QPen(device.climate ? QColor(40, 110, 220) : heatColor(0.5 + share / 2),
							device.climate ? 2.0 : 1.0 + 3.0 * share));
		painter.setBrush(QColor(255, 255, 255, device.known ? 60 : 30));
		painter.drawRect(box);
		painter.setPen(Qt::black);
		QString text;
		if (device.climate)
			text = QStringLiteral("%1\n%2").arg(device.label, CabinetThermal::climateText(device));
		else if (device.known)
			text = QStringLiteral("%1\n%2 W").arg(device.label, QLocale().toString(device.watts * device.factor, 'f', 1));
		else
			text = device.label + QStringLiteral("\n? W");
		painter.drawText(box.adjusted(-20, -2, 20, 2), Qt::AlignCenter, text);
	}
		//The legend: outside to the top of the scale
	const double top = qMax(m_inputs.maximum + 5.0, m_hottest);
	const QRectF bar(width() - legend + 6, room.top(), 14, room.height());
	QLinearGradient gradient(bar.bottomLeft(), bar.topLeft());
	for (int i = 0 ; i <= 4 ; ++i) gradient.setColorAt(i / 4.0, heatColor(i / 4.0));
	painter.setPen(Qt::NoPen);
	painter.setBrush(gradient);
	painter.drawRect(bar);
	painter.setPen(palette().color(QPalette::WindowText));
	auto mark = [&](double t) {
		const double y = bar.bottom() - (t - m_inputs.ambient) / qMax(1.0, top - m_inputs.ambient) * bar.height();
		painter.drawLine(QPointF(bar.right(), y), QPointF(bar.right() + 4, y));
		painter.drawText(QPointF(bar.right() + 6, y + 4), QStringLiteral("%1 °C").arg(QLocale().toString(t, 'f', 0)));
	};
	mark(m_inputs.ambient);
	mark(m_inputs.maximum);
	mark(top);
}

namespace {
	QDoubleSpinBox *spin(QWidget *parent, double from, double to, const QString &suffix,
						 const QString &name, int decimals = 0)
	{
		auto *box = new QDoubleSpinBox(parent);
		box->setRange(from, to);
		box->setDecimals(decimals);
		box->setSuffix(suffix);
		box->setObjectName(name);
		return box;
	}
}

CabinetThermalDialog::CabinetThermalDialog(Diagram *folio, QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Thermal analysis of the cabinet"));
	m_folio = folio;
	m_plates = CabinetThermal::platesOf(folio);
		//With several plates (a plate and a front...), the one to work
		//out, alone with its devices (Brandon, 2026-12-13)
	const CabinetItem *plate = m_plates.size() > 1 ? m_plates.first() : nullptr;
	m_devices = CabinetThermal::devicesOf(folio, plate);

	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout();
	if (m_plates.size() > 1) {
		m_plate_choice = new QComboBox(this);
		m_plate_choice->setObjectName(QStringLiteral("thermal_plate"));
		for (int i = 0 ; i < m_plates.size() ; ++i)
			m_plate_choice->addItem(CabinetThermal::plateName(m_plates.at(i), i));
		form->addRow(tr("Mounting plate:"), m_plate_choice);
	}
	auto *size = new QHBoxLayout();
	m_width = spin(this, 50, 10000, tr(" mm"), QStringLiteral("thermal_width"));
	m_height = spin(this, 50, 10000, tr(" mm"), QStringLiteral("thermal_height"));
	m_depth = spin(this, 20, 5000, tr(" mm"), QStringLiteral("thermal_depth"));
	size->addWidget(m_width);
	size->addWidget(new QLabel(QStringLiteral("×"), this));
	size->addWidget(m_height);
	size->addWidget(new QLabel(QStringLiteral("×"), this));
	size->addWidget(m_depth);
	form->addRow(tr("Enclosure (width × height × depth):"), size);
	m_placement = new QComboBox(this);
	m_placement->setObjectName(QStringLiteral("thermal_placement"));
	for (int i = 0 ; i <= int(CabinetThermal::Placement::MiddleOfRowAgainstWallTopCovered) ; ++i)
		m_placement->addItem(CabinetThermal::placementName(CabinetThermal::Placement(i)), i);
	form->addRow(tr("Where it stands:"), m_placement);
	m_material = new QComboBox(this);
	m_material->setObjectName(QStringLiteral("thermal_material"));
	for (int i = 0 ; i <= int(CabinetThermal::Material::Plastic) ; ++i)
		m_material->addItem(CabinetThermal::materialName(CabinetThermal::Material(i)), i);
	form->addRow(tr("Enclosure made of:"), m_material);
	m_ambient = spin(this, -40, 70, tr(" °C"), QStringLiteral("thermal_ambient"), 1);
	form->addRow(tr("Temperature outside:"), m_ambient);
	m_maximum = spin(this, -20, 90, tr(" °C"), QStringLiteral("thermal_maximum"), 1);
	m_maximum->setToolTip(tr("The highest the devices may have inside, often 35 to 40 °C"));
	form->addRow(tr("Highest temperature inside:"), m_maximum);
	layout->addLayout(form);

	m_result_label = new QLabel(this);
	m_result_label->setObjectName(QStringLiteral("thermal_result"));
	m_result_label->setWordWrap(true);
	m_result_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_result_label);
	m_warning = new QLabel(this);
	m_warning->setObjectName(QStringLiteral("thermal_warning"));
	m_warning->setWordWrap(true);
	m_warning->setStyleSheet(QStringLiteral("QLabel {background: #fff3cd; color: #664d03; "
											"border: 1px solid #ffda6a; padding: 6px;}"));
	layout->addWidget(m_warning);

		//Where the heat is (Brandon, 2026-11-26)
	CabinetThermal::plateOf(folio, &m_plate, &m_per_mm, plate);
	m_map = new CabinetHeatMap(this);
	layout->addWidget(m_map, 2);
	auto *map_note = new QLabel(tr("The air by its height: cooler at the bottom, warmest at the top, "
								   "where the hot air goes. The red around a device shows where the "
								   "heat comes from, stronger the more it gives off: it is not a "
								   "temperature of the scale. The blue is where a fan blows "
								   "the outside air in."), this);
	map_note->setWordWrap(true);
	map_note->setStyleSheet(QStringLiteral("color: gray;"));
	layout->addWidget(map_note);

		//What this is worth (Brandon, 2026-12-18)
	auto *estimate = new QLabel(tr("This calculation is an estimate. For a verified temperature rise, "
								   "calculate it as IEC TR 60890:2022 says."), this);
	estimate->setObjectName(QStringLiteral("thermal_estimate"));
	estimate->setWordWrap(true);
	estimate->setStyleSheet(QStringLiteral("color: #b54708;"));
	layout->addWidget(estimate);

	m_list = new QTreeWidget(this);
	m_list->setObjectName(QStringLiteral("thermal_devices"));
	m_list->setRootIsDecorated(false);
	m_list->setHeaderLabels({tr("Device"), tr("Part"), tr("Power loss"), tr("Simultaneity")});
	m_list->headerItem()->setToolTip(3, tr("The share of the time the device works: its heat "
										   "counts as its power loss × this. Kept in the device."));
	m_list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	fillList();
	layout->addWidget(m_list, 1);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

		//Last time's surroundings, the enclosure of this cabinet
	QSettings settings;
	CabinetThermal::Inputs inputs;
	inputs.placement = CabinetThermal::Placement(settings.value(QStringLiteral("cabinet-thermal/placement"),
																int(inputs.placement)).toInt());
	inputs.material = CabinetThermal::Material(settings.value(QStringLiteral("cabinet-thermal/material"),
															  int(inputs.material)).toInt());
	inputs.ambient = settings.value(QStringLiteral("cabinet-thermal/ambient"), inputs.ambient).toDouble();
	inputs.maximum = settings.value(QStringLiteral("cabinet-thermal/maximum"), inputs.maximum).toDouble();
	CabinetThermal::enclosureSize(folio, &inputs.width, &inputs.height, &inputs.depth, plate);
	setInputs(inputs);

	for (QDoubleSpinBox *box : {m_width, m_height, m_depth, m_ambient, m_maximum})
		connect(box, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &CabinetThermalDialog::update);
	for (QComboBox *box : {m_placement, m_material})
		connect(box, qOverload<int>(&QComboBox::currentIndexChanged), this, &CabinetThermalDialog::update);
	if (m_plate_choice)
		connect(m_plate_choice, qOverload<int>(&QComboBox::currentIndexChanged),
				this, &CabinetThermalDialog::choosePlate);
	connect(this, &QDialog::finished, this, [this]() {
		QSettings settings;
		const CabinetThermal::Inputs now = this->inputs();
		settings.setValue(QStringLiteral("cabinet-thermal/placement"), int(now.placement));
		settings.setValue(QStringLiteral("cabinet-thermal/material"), int(now.material));
		settings.setValue(QStringLiteral("cabinet-thermal/ambient"), now.ambient);
		settings.setValue(QStringLiteral("cabinet-thermal/maximum"), now.maximum);
	});
	resize(720, 820);
}

CabinetThermal::Inputs CabinetThermalDialog::inputs() const
{
	CabinetThermal::Inputs inputs;
	inputs.width = m_width->value();
	inputs.height = m_height->value();
	inputs.depth = m_depth->value();
	inputs.placement = CabinetThermal::Placement(m_placement->currentData().toInt());
	inputs.material = CabinetThermal::Material(m_material->currentData().toInt());
	inputs.ambient = m_ambient->value();
	inputs.maximum = m_maximum->value();
	return inputs;
}

void CabinetThermalDialog::setInputs(const CabinetThermal::Inputs &inputs)
{
	const QSignalBlocker blockers[] = {QSignalBlocker(m_width), QSignalBlocker(m_height),
									   QSignalBlocker(m_depth), QSignalBlocker(m_ambient),
									   QSignalBlocker(m_maximum), QSignalBlocker(m_placement),
									   QSignalBlocker(m_material)};
	m_width->setValue(inputs.width);
	m_height->setValue(inputs.height);
	m_depth->setValue(inputs.depth);
	m_ambient->setValue(inputs.ambient);
	m_maximum->setValue(inputs.maximum);
	m_placement->setCurrentIndex(std::max(0, m_placement->findData(int(inputs.placement))));
	m_material->setCurrentIndex(std::max(0, m_material->findData(int(inputs.material))));
	update();
}

QString CabinetThermalDialog::resultText() const
{
	return m_result_label->text();
}

QString CabinetThermalDialog::warningText() const
{
	return m_warning->isHidden() ? QString() : m_warning->text();
}

void CabinetThermalDialog::fillList()
{
	m_list->clear();
	for (const CabinetThermal::Device &device : std::as_const(m_devices)) {
		auto *row = new QTreeWidgetItem(m_list);
		row->setText(0, device.label);
		row->setText(1, device.parts.isEmpty() ? tr("(no part)") : device.parts);
		row->setText(2, device.climate ? CabinetThermal::climateText(device)
						: device.known ? tr("%1 W").arg(QLocale().toString(device.watts, 'f', 1))
									   : tr("not given"));
		row->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
		if (!device.known) {
			for (int column = 0 ; column < 3 ; ++column)
				row->setForeground(column, QColor(180, 90, 0));
		}
			//Of a device of the schematic, kept in it (Brandon, 2026-12-18)
		if (device.climate) continue;
		if (device.symbol.isNull()) {
			row->setText(3, QStringLiteral("100 %"));
			row->setToolTip(3, tr("Placed in 3D only: no device to keep it in"));
			continue;
		}
		auto *percent = new QSpinBox(m_list);
		percent->setRange(0, 100);
		percent->setSingleStep(10);
		percent->setSuffix(QStringLiteral(" %"));
		percent->setValue(qRound(device.factor * 100));
		m_list->setItemWidget(row, 3, percent);
		const int index = m_list->indexOfTopLevelItem(row);
		connect(percent, &QSpinBox::editingFinished, this, [this, index, percent]() {
			setFactor(index, percent->value());
		});
	}
}

void CabinetThermalDialog::setFactor(int row, int percent)
{
	if (row < 0 || row >= m_devices.size() || !m_folio || !m_folio->project()) return;
	CabinetThermal::Device &device = m_devices[row];
	if (qRound(device.factor * 100) == percent) return;
	device.factor = percent / 100.0;
	QETProject *project = m_folio->project();
	project->buildFoliosHoldingSymbols({device.symbol});
	for (Diagram *folio : project->builtFolios()) {
		for (Element *element : folio->elements()) {
			if (element->uuid() != device.symbol) continue;
			const DiagramContext before = element->elementInformations();
			DiagramContext after = before;
				//100 % is what an empty one means: nothing kept
			after.addValue(QETInformation::ELMT_SIMULTANEITY,
						   percent == 100 ? QString() : QString::number(percent));
			if (after != before)
				project->undoStack()->push(new ChangeElementInformationCommand(element, before, after));
			update();
			return;
		}
	}
	update();
}

void CabinetThermalDialog::choosePlate()
{
	const int index = m_plate_choice ? m_plate_choice->currentIndex() : -1;
	if (index < 0 || index >= m_plates.size()) return;
	const CabinetItem *plate = m_plates.at(index);
	m_devices = CabinetThermal::devicesOf(m_folio, plate);
	CabinetThermal::plateOf(m_folio, &m_plate, &m_per_mm, plate);
	CabinetThermal::Inputs now = inputs();
	CabinetThermal::enclosureSize(m_folio, &now.width, &now.height, &now.depth, plate);
	fillList();
	setInputs(now);
	update();
}

void CabinetThermalDialog::update()
{
	m_result = CabinetThermal::compute(inputs(), m_devices);
	if (m_map) m_map->setData(m_plate, m_per_mm, inputs(), m_result, m_devices);
	const QLocale locale;
	auto number = [&locale](double value, int decimals = 0) {
		return locale.toString(value, 'f', decimals);
	};
	QString text = tr("Heat given off: <b>%1 W</b> by %n device(s).", "", int(m_devices.size()))
			.arg(number(m_result.losses, 1));
	text += QStringLiteral("<br>") + tr("Surface giving it out: %1 m².").arg(number(m_result.surface, 2));
	if (m_result.cooling_given > 0 || m_result.airflow_given > 0)
		text += QStringLiteral("<br>") + tr("Climate control counted: %1 W of cooling, %2 m³/h of outside air.")
				.arg(number(m_result.cooling_given), number(m_result.airflow_given));
	text += QStringLiteral("<br>") + tr("Temperature inside: <b>%1 °C</b>, %2 K above the outside.")
			.arg(number(m_result.inside, 1), number(m_result.rise, 1));
	if (!m_result.needsCooling()) {
		text += QStringLiteral("<br><span style=\"color:#1a7f37\">")
				+ tr("Below the highest temperature: the enclosure needs no cooling.")
				+ QStringLiteral("</span>");
	} else {
			//With climate control already: what is still missing
		const bool more = m_result.cooling_given > 0 || m_result.airflow_given > 0;
		QString said;
		if (m_result.airflow > 0)
			said = more ? tr("Too hot: %1 W more to take out, with filter fans of at least %2 m³/h "
							 "more, or a cooling unit of at least %1 W more.")
						: tr("Too hot: %1 W to take out, with a filter fan of at least %2 m³/h, "
							 "or a cooling unit of at least %1 W.");
		else
			said = more ? tr("Too hot: a cooling unit of at least %1 W more. A fan cannot help: "
							 "the outside is not cooler than the highest temperature.")
						: tr("Too hot: a cooling unit of at least %1 W. A fan cannot help: "
							 "the outside is not cooler than the highest temperature.");
		said = m_result.airflow > 0 ? said.arg(number(m_result.cooling), number(m_result.airflow))
									: said.arg(number(m_result.cooling));
		text += QStringLiteral("<br><span style=\"color:#b42318\">") + said
				+ QStringLiteral("</span>");
	}
	m_result_label->setText(text);

	if (m_result.missing.isEmpty()) {
		m_warning->hide();
	} else {
		m_warning->setText(tr("Warning: %n device(s) have no power loss in the parts database and "
							  "count as 0 W, so the cabinet is hotter than shown: %1",
							  "", int(m_result.missing.size()))
						   .arg(m_result.missing.join(QStringLiteral(", "))));
		m_warning->show();
	}
}
