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
#include "cabinetcutout.h"

#include "cabinetenclosure.h"
#include "cabinetitem.h"
#include "cabinetparts.h"
#include "cabinetplates.h"
#include "cabinetrouting.h"
#include "dxfreader.h"
#include "../diagram.h"
#include "../qetproject.h"

#include <QFile>
#include <QFileDialog>
#include <QGraphicsObject>
#include <QGraphicsScene>
#include <QHash>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>

namespace
{
	QString tr(const char *text, const char *comment = nullptr, int n = -1)
	{
		return QCoreApplication::translate("CabinetCutout", text, comment, n);
	}

		/// Where the top left corner of the plate stands on its sheet
	QPointF originOf(const Diagram *cutout)
	{
		const QRectF inside = cutout->border_and_titleblock.insideBorderRect();
		return inside.isValid() ? inside.topLeft() + QPointF(20, 20) : QPointF(50, 50);
	}

		/// What is written on @p plate
	QString plateName(const CabinetItem *plate)
	{
		const CabinetItem::Properties properties = plate->properties();
		if (!properties.enclosure.isEmpty()) {
			const CabinetEnclosure::Enclosure enclosure =
					CabinetEnclosure::Enclosure::fromString(properties.enclosure);
			return CabinetPlates::plateText(enclosure, enclosure.plate_name);
		}
		return properties.plate_label;
	}

		/// The cut-out of the parts @p links, centred on 0, mm, y down:
		/// the first part that has one
	QPainterPath cutoutOfParts(const CabinetParts &parts, const QList<PartsLinks::Link> &links,
							   const QSizeF &device_mm)
	{
		PartsDatabase *database = parts.database();
		if (!database) return QPainterPath();
		for (const PartsLinks::Link &link : links)
		{
			const qint64 id = database->findPart(link.manufacturer, link.order_number);
			if (id <= 0) continue;
			for (const PartFile &file : database->files(id))
			{
				if (file.kind != PartFileKind::Cutout) continue;
				const DxfReader::Result read = DxfReader::read(database->fileContent(file.id));
				if (!read.ok || read.path.isEmpty()) continue;
				QPainterPath path = read.path;
					//Many files say inches but are drawn in millimetres:
					//a cut-out far bigger than its device is read in units
				const QSizeF size = path.boundingRect().size();
				if (read.unit > 1.0 && device_mm.isValid()
						&& size.width() > 2 * device_mm.width()
						&& size.height() > 2 * device_mm.height())
					path = QTransform::fromScale(1 / read.unit, 1 / read.unit).map(path);
				const QPointF middle = path.boundingRect().center();
				return QTransform::fromTranslate(-middle.x(), -middle.y()).map(path);
			}
		}
		return QPainterPath();
	}

		/// The cut-outs of the devices on the plate of @p cutout, mm from
		/// the top left corner of the plate, y down
	QList<QPainterPath> cutsOn(Diagram *source, CabinetItem *plate)
	{
		QList<QPainterPath> cuts;
		if (!plate || !source) return cuts;
		const QRectF plate_rect = plate->sceneRect();
		const qreal pixels = plate->pixelsPerMm();
		QList<CabinetItem *> devices;
		for (QGraphicsItem *item : source->items(Qt::AscendingOrder)) {
			auto *part = qgraphicsitem_cast<CabinetItem *>(item);
			if (part && part->kind() == CabinetItem::Kind::Drawing
					&& plate_rect.contains(part->sceneRect().center()))
				devices << part;
		}
		if (devices.isEmpty()) return cuts;
		const CabinetParts parts(source);
		if (!parts.isOpen()) return cuts;
		for (CabinetItem *device : std::as_const(devices))
		{
			const CabinetItem::Properties properties = device->properties();
			const QList<PartsLinks::Link> links = !properties.parts.isEmpty()
					? PartsLinks::decode(properties.parts)
					: parts.linksOf(properties.device, properties.device_label);
			const QPainterPath cut = cutoutOfParts(parts, links,
					device->sceneRect().size() / pixels);
			if (cut.isEmpty()) continue;
				//Its middle on the middle of the device, turned as it is
			const QPointF middle = (device->sceneRect().center() - plate_rect.topLeft()) / pixels;
			QTransform place;
			place.translate(middle.x(), middle.y());
			place.rotate(90.0 * properties.turn);
			cuts << place.map(cut);
		}
		return cuts;
	}

	QList<QPainterPath> cutsOf(const Diagram *cutout)
	{
		return cutsOn(CabinetCutout::sourceOf(cutout), CabinetCutout::plateOf(cutout));
	}

	/**
		@brief The plate of a cut-out sheet and its cut-outs: read from its
		cabinet sheet each time it is drawn, never saved with the sheet.
	*/
	class CutoutBackdrop : public QGraphicsObject
	{
		public:
			enum { Type = QGraphicsItem::UserType + 1031 };
			int type() const override {return Type;}

			explicit CutoutBackdrop(Diagram *cutout) :
				m_cutout(cutout)
			{
				setZValue(-1000);
				setAcceptedMouseButtons(Qt::NoButton);
				setFlag(ItemIsSelectable, false);
				watchSource();
			}

			void refresh()
			{
				m_drawn = false;
				prepareGeometryChange();
				update();
			}

			void watchSource()
			{
				Diagram *source = CabinetCutout::sourceOf(m_cutout);
				if (source == m_source) return;
				if (m_source) disconnect(m_source, nullptr, this, nullptr);
				m_source = source;
					//What moves on the cabinet sheet moves here
				if (m_source)
					connect(m_source, &QGraphicsScene::changed, this, [this]() {refresh();});
			}

			QRectF boundingRect() const override
			{
				const QPointF origin = originOf(m_cutout);
				CabinetItem *plate = CabinetCutout::plateOf(m_cutout);
				if (!plate) return QRectF(origin, QSizeF(400, 60));
				const qreal pixels = m_cutout->pixelsPerMm();
				QRectF all = QRectF(QPointF(), plate->sizeMm());
				for (const QPainterPath &cut : cuts()) all |= cut.boundingRect();
				return QRectF(origin + all.topLeft() * pixels, all.size() * pixels)
						.adjusted(-10, -10, 10, 30);
			}

			void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
			{
				Diagram *source = CabinetCutout::sourceOf(m_cutout);
				if (source && !source->isLoaded()) {
						//Its cabinet sheet built once, the first time the
						//plate is drawn (an export to a picture too)
					static bool building = false;
					if (building) return;
					building = true;
					source->ensureLoaded();
					building = false;
					watchSource();
				}
				const QPointF origin = originOf(m_cutout);
				CabinetItem *plate = CabinetCutout::plateOf(m_cutout);
				if (!plate) {
					painter->setPen(QColor(200, 30, 30));
					painter->drawText(QRectF(origin, QSizeF(400, 60)), Qt::AlignLeft | Qt::AlignTop,
									  tr("The mounting plate of this cut-out sheet is no longer on its cabinet sheet."));
					return;
				}
				const qreal pixels = m_cutout->pixelsPerMm();
				painter->save();
				painter->translate(origin);
				painter->scale(pixels, pixels);
				QPen pen(Qt::black, 0);
				pen.setCosmetic(true);
				painter->setPen(pen);
				painter->setBrush(Qt::NoBrush);
				painter->drawRect(QRectF(QPointF(), plate->sizeMm()));
				for (const QPainterPath &cut : cuts()) painter->drawPath(cut);
				painter->restore();
					//What it is and its size, under it
				const QSizeF size = plate->sizeMm();
				QString text = tr("%1 × %2 mm").arg(QLocale().toString(size.width(), 'g', 6),
													QLocale().toString(size.height(), 'g', 6));
				const QString name = plateName(plate);
				if (!name.isEmpty()) text = name + QStringLiteral(" · ") + text;
				painter->setPen(QColor(30, 40, 60));
				painter->drawText(QRectF(origin + QPointF(0, size.height() * pixels + 4),
										 QSizeF(size.width() * pixels, 20)),
								  Qt::AlignLeft | Qt::AlignTop | Qt::TextSingleLine, text);
			}

		private:
				/// Read again only when the cabinet sheet changed
			QList<QPainterPath> cuts() const
			{
				if (!m_drawn) {
					m_cuts = cutsOf(m_cutout);
					m_drawn = true;
				}
				return m_cuts;
			}

			Diagram *m_cutout;
			QPointer<Diagram> m_source;
			mutable QList<QPainterPath> m_cuts;
			mutable bool m_drawn = false;
	};

		/// A number in a DXF file
	QString number(qreal value)
	{
		return QString::number(qAbs(value) < 1e-9 ? 0.0 : value, 'f', 4);
	}
}

Diagram *CabinetCutout::sourceOf(const Diagram *cutout)
{
	if (!cutout || !cutout->isCutoutFolio() || !cutout->project()) return nullptr;
	Diagram *source = cutout->project()->diagramByUuid(cutout->routingSource());
	return source && source->isCabinetFolio() ? source : nullptr;
}

CabinetItem *CabinetCutout::plateOf(const Diagram *cutout)
{
	Diagram *source = sourceOf(cutout);
	if (!source || !source->isLoaded()) return nullptr;
	for (QGraphicsItem *item : source->items()) {
		auto *part = qgraphicsitem_cast<CabinetItem *>(item);
		if (part && part->kind() == CabinetItem::Kind::MountingPlate
				&& part->uuid() == cutout->routingPlate())
			return part;
	}
	return nullptr;
}

QPainterPath CabinetCutout::drawingOf(const Diagram *cutout)
{
	QPainterPath drawing;
	CabinetItem *plate = plateOf(cutout);
	if (!plate) return drawing;
	drawing.addRect(QRectF(QPointF(), plate->sizeMm()));
	for (const QPainterPath &cut : cutsOf(cutout)) drawing.addPath(cut);
	return drawing;
}

int CabinetCutout::cutCount(const Diagram *cutout)
{
	return int(cutsOf(cutout).size());
}

void CabinetCutout::attach(Diagram *cutout)
{
	if (!cutout || !cutout->isCutoutFolio()) return;
	for (QGraphicsItem *item : cutout->items())
		if (item->type() == CutoutBackdrop::Type) return;
		//Not one of the items the folio saves (Diagram::toXml())
	cutout->QGraphicsScene::addItem(new CutoutBackdrop(cutout));
}

void CabinetCutout::refresh(Diagram *cutout)
{
	if (!cutout) return;
	for (QGraphicsItem *item : cutout->items())
		if (item->type() == CutoutBackdrop::Type) static_cast<CutoutBackdrop *>(item)->refresh();
}

/**
	@brief CabinetCutout::addCutoutSheets
	Add, right after @p cabinet, a cut-out sheet for each of its plates.
	@return the new sheets, none if there is no plate
*/
QList<Diagram *> CabinetCutout::addCutoutSheets(QWidget *parent, Diagram *cabinet)
{
	QList<Diagram *> added;
	if (!cabinet || !cabinet->isCabinetFolio() || !cabinet->project()) return added;
	const QList<CabinetItem *> plates = CabinetRouting::platesOf(cabinet);
	if (plates.isEmpty()) {
		QMessageBox::information(parent, tr("Cut-out sheets"),
								 tr("Put a mounting plate on this cabinet sheet first: a cut-out sheet shows the cut-outs of a plate."));
		return added;
	}
	QList<CabinetItem *> cut_plates;
	for (CabinetItem *plate : plates)
		if (!cutsOn(cabinet, plate).isEmpty()) cut_plates << plate;
	if (cut_plates.isEmpty()) {
		QMessageBox::information(parent, tr("Cut-out sheets"),
								 tr("No device on the plates of this cabinet sheet has a cut-out drawing: add one to its part in the parts manager."));
		return added;
	}
	QETProject *project = cabinet->project();
	int pos = project->folioIndex(cabinet) + 1;
	for (CabinetItem *plate : std::as_const(cut_plates))
		if (Diagram *sheet = project->addNewCutoutDiagram(pos, cabinet, plate->uuid())) {
			added << sheet;
			++pos;
		}
	return added;
}

/**
	@brief CabinetCutout::writeDxf
	Write @p path, in millimetres with y down, as lines of a DXF file
	(R12, millimetres) with y up, at full size: curves are cut in short
	lines.
*/
bool CabinetCutout::writeDxf(const QString &file_name, const QPainterPath &path, QString *error)
{
	QSaveFile file(file_name);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		if (error) *error = file.errorString();
		return false;
	}
	QTextStream out(&file);
	const qreal top = path.boundingRect().bottom();
	auto pair = [&out](int code, const QString &value) {out << code << '\n' << value << '\n';};
	pair(0, QStringLiteral("SECTION"));
	pair(2, QStringLiteral("HEADER"));
	pair(9, QStringLiteral("$ACADVER"));
	pair(1, QStringLiteral("AC1009"));
	pair(9, QStringLiteral("$INSUNITS"));
	pair(70, QStringLiteral("4"));
	pair(0, QStringLiteral("ENDSEC"));
	pair(0, QStringLiteral("SECTION"));
	pair(2, QStringLiteral("ENTITIES"));
		//Cut fine: a hundredth of a millimetre at most off the curve
	const QTransform fine = QTransform::fromScale(100, 100);
	for (const QPolygonF &polygon : path.toSubpathPolygons(fine))
	{
		for (int i = 1 ; i < polygon.size() ; ++i)
		{
			const QPointF a = polygon.at(i - 1) / 100.0;
			const QPointF b = polygon.at(i) / 100.0;
			if (QLineF(a, b).length() < 1e-6) continue;
			pair(0, QStringLiteral("LINE"));
			pair(8, QStringLiteral("0"));
			pair(10, number(a.x()));
			pair(20, number(top - a.y()));
			pair(30, number(0));
			pair(11, number(b.x()));
			pair(21, number(top - b.y()));
			pair(31, number(0));
		}
	}
	pair(0, QStringLiteral("ENDSEC"));
	pair(0, QStringLiteral("EOF"));
	out.flush();
	if (!file.commit()) {
		if (error) *error = file.errorString();
		return false;
	}
	return true;
}

void CabinetCutout::exportDxfWithDialog(QWidget *parent, Diagram *cutout)
{
	if (!cutout || !cutout->isCutoutFolio()) return;
	if (Diagram *source = sourceOf(cutout)) source->ensureLoaded();
	CabinetItem *plate = plateOf(cutout);
	if (!plate) {
		QMessageBox::warning(parent, tr("Export the cut-out to DXF"),
							 tr("The mounting plate of this cut-out sheet is no longer on its cabinet sheet."));
		return;
	}
	QString name = plateName(plate);
	name.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
	if (name.trimmed().isEmpty()) name = tr("cut-out", "file name of an exported cut-out");
	const QString file_name = QFileDialog::getSaveFileName(
				parent, tr("Export the cut-out to DXF"), name + QStringLiteral(".dxf"),
				tr("DXF drawings (*.dxf)"));
	if (file_name.isEmpty()) return;
	QString error;
	if (!writeDxf(file_name, drawingOf(cutout), &error))
		QMessageBox::warning(parent, tr("Export the cut-out to DXF"),
							 tr("The file could not be written.\n\n%1").arg(error));
}
