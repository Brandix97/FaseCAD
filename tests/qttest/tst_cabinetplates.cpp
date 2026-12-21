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
#include "autoNum/elementautonumschemecommand.h"
#include "cabinet/cabinet3d.h"
#include "cabinet/cabinetcutout.h"
#include "cabinet/cabinetenclosure.h"
#include "cabinet/dxfreader.h"
#include "cabinet/cabinet3dview.h"
#include "cabinet/cabinetitem.h"
#include "cabinet/cabinetplates.h"
#include "cabinet/cabinetrouting.h"
#include "cabinet/cabinetstep.h"
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "diagramevent/diagrameventinterface.h"
#include "factory/elementfactory.h"
#include "partsdb/partsbom.h"
#include "partsdb/stepplatedialog.h"
#include "qetapptest.h"
#include <QUndoCommand>
#include <QUndoStack>
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"

#include <QCheckBox>
#include <QComboBox>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QGraphicsSceneMouseEvent>
#include <QStandardPaths>
#include <QTemporaryDir>

/// A cabinet is a device with plates, and its wires are measured from one
/// plane to another
class tst_cabinetplates : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	QString m_step;
	QString m_plate, m_door;

	CabinetItem *add(Diagram *folio, CabinetItem::Kind kind, qreal length, qreal width, const QPointF &mm,
					 const QString &label = QString())
	{
		CabinetItem::Properties properties;
		properties.kind = kind;
		properties.length = length;
		properties.width = width;
		properties.device_label = label;
		if (kind == CabinetItem::Kind::Drawing) properties.drawing.addRect(0, 0, length, width);
		auto *item = new CabinetItem(properties);
		folio->addItem(item);
		item->setPos(item->pos() + mm * folio->pixelsPerMm() - item->sceneRect().topLeft());
		return item;
	}

	Element *device(Diagram *diagram, const QString &label, const QPointF &pos)
	{
		XmlElementCollection *collection = diagram->project()->embeddedElementCollection();
		if (!collection->exist(QStringLiteral("import/d.elmt"))) {
			QDomDocument definition;
			definition.setContent(QStringLiteral(
				"<definition type=\"element\" link_type=\"simple\" uuid=\"%1\" width=\"20\" height=\"40\" "
				"hotspot_x=\"10\" hotspot_y=\"20\"><names><name lang=\"en\">D</name></names><description>"
				"<terminal x=\"0\" y=\"-20\" orientation=\"n\" name=\"1\" uuid=\"%2\"/></description></definition>")
				.arg(QUuid::createUuid().toString(), QUuid::createUuid().toString()));
			collection->addElementDefinition(QStringLiteral("import"), QStringLiteral("d.elmt"), definition.documentElement());
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
				ElementsLocation(QStringLiteral("embed://import/d.elmt"), diagram->project()), nullptr, &state);
		diagram->addItem(element);
		element->setPos(pos);
		DiagramContext info = element->elementInformations();
		info.addValue(QStringLiteral("label"), label);
		element->setElementInformations(info);
		return element;
	}

	private slots:
		void initTestCase()
		{
			QETProject::setBackupEnabled(false);
			if (!CabinetStep::available()) QSKIP("without OpenCASCADE");
			CabinetStep::setCacheFolder(m_dir.filePath(QStringLiteral("step")));
				//A plate at the back, a door 280 mm in front of its face
			m_step = m_dir.filePath(QStringLiteral("cabinet.stp"));
			Cabinet3d::Solid back, plate, door;
			for (Cabinet3d::Solid *solid : {&back, &plate, &door}) solid->kind = Cabinet3d::Solid::Kind::Device;
			back.name = QStringLiteral("Back");
			back.max = QVector3D(1000, 1000, 2);
			plate.name = QStringLiteral("Plate");
			plate.min = QVector3D(50, 50, 17);
			plate.max = QVector3D(950, 950, 20);
			door.name = QStringLiteral("Door");
			door.min = QVector3D(0, 0, 298);
			door.max = QVector3D(1000, 1000, 300);
			QVERIFY(CabinetStep::write({back, plate, door}, m_step));
			QFile file(m_step);
			QVERIFY(file.open(QIODevice::ReadOnly));
			const CabinetStep::Model model = CabinetStep::read(file.readAll());
			for (const CabinetStep::Node &node : model.nodes) {
				if (node.name == QLatin1String("Plate")) m_plate = node.id;
				if (node.name == QLatin1String("Door")) m_door = node.id;
			}
			QVERIFY(!m_plate.isEmpty() && !m_door.isEmpty());
		}

		void aCabinetIsADevice()
		{
			QETProject project;
			Diagram *folio = project.addNewCabinetDiagram();
			QCOMPARE(CabinetPlates::nextLabel(&project), QStringLiteral("-U1"));
			CabinetItem *plate = add(folio, CabinetItem::Kind::MountingPlate, 900, 900, {50, 50});
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::Parts;
			enclosure.manufacturer = QStringLiteral("ACME");
			enclosure.order_number = QStringLiteral("BOX-1");
			enclosure.label = QStringLiteral("-U1");
			enclosure.setPlateText(QStringLiteral("a|+z;b|-x;c;door:c"));
			QCOMPARE(enclosure.others.size(), 2);
			QCOMPARE(enclosure.doors, QStringList{QStringLiteral("c")});
			QCOMPARE(enclosure.plateText(), QStringLiteral("a|+z;b|-x;c;door:c"));
			enclosure.others[0].width = 300;
			enclosure.others[0].height = 400;
			CabinetItem::Properties properties = plate->properties();
			properties.enclosure = enclosure.toString();
			properties.passages << QPointF(10, 20);
			plate->setProperties(properties);
			QCOMPARE(CabinetPlates::cabinets(&project).size(), 1);
			QCOMPARE(CabinetPlates::cabinetOf(&project, plate->uuid()).enclosure.label, QStringLiteral("-U1"));
			QCOMPARE(CabinetPlates::nextLabel(&project), QStringLiteral("-U2"));
			QVERIFY(ElementAutoNumSchemeCommand::labelsHeldBesides(&project, nullptr).contains(QStringLiteral("-U1")));

				//Counted in the bill of materials
			const auto rows = PartsBom::rows(PartsBom::devices(&project), nullptr);
			QCOMPARE(rows.size(), 1);
			QVERIFY(rows.first().values().contains(QStringLiteral("BOX-1")));

				//Saved and read
			QDomDocument document;
			CabinetItem again;
			QVERIFY(again.fromXml(plate->toXml(document)));
			QCOMPARE(again.properties().passages, properties.passages);
			QCOMPARE(CabinetEnclosure::Enclosure::fromString(again.properties().enclosure).others.first().width, 300.0);

				//Its other plate on another sheet
			Diagram *second = project.addNewCabinetDiagram();
			CabinetItem *side = add(second, CabinetItem::Kind::MountingPlate, 300, 400, {20, 20});
			enclosure.others[0].item = side->uuid();
			QVERIFY(CabinetPlates::change(&project, CabinetPlates::cabinetOf(&project, plate->uuid()), enclosure, QStringLiteral("x")));
			QCOMPARE(CabinetPlates::cabinetOf(&project, side->uuid()).plate, plate->uuid());
			int elsewhere = 0;
			for (const Cabinet3d::Solid &solid : Cabinet3d::solidsOf(folio, false)) elsewhere += solid.elsewhere;
			QCOMPARE(elsewhere, 1);
		}

		/// Placed from the list with a click: it is of the cabinet, and
		/// says its name; one drawn before can be taken
		void aPlateIsPlacedFromTheList()
		{
			QETProject project;
			Diagram *folio = project.addNewCabinetDiagram();
			CabinetItem *plate = add(folio, CabinetItem::Kind::MountingPlate, 400, 400, {20, 20});
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::Parts;
			enclosure.order_number = QStringLiteral("BOX-1");
			enclosure.label = QStringLiteral("-U1");
			enclosure.setPlateText(QStringLiteral("a||Back;b|-x|Left%20side;c"));
			QCOMPARE(enclosure.plate_name, QStringLiteral("Back"));
			QCOMPARE(enclosure.others.at(0).name, QStringLiteral("Left side"));
			QCOMPARE(enclosure.plateText(), QStringLiteral("a||Back;b|-x|Left%20side;c"));
			enclosure.others[0].width = 300;
			enclosure.others[0].height = 200;
			CabinetItem::Properties properties = plate->properties();
			properties.enclosure = enclosure.toString();
			plate->setProperties(properties);

			QVERIFY(CabinetPlates::place(CabinetPlates::cabinetOf(&project, plate->uuid()), 0, folio));
			QVERIFY(folio->eventInterface());
			QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
			press.setButton(Qt::LeftButton);
			press.setScenePos(QPointF(600, 300));
			folio->eventInterface()->mousePressEvent(&press);
			QVERIFY(!folio->eventInterface());
			const CabinetPlates::Cabinet cabinet = CabinetPlates::cabinetOf(&project, plate->uuid());
			const QUuid placed = cabinet.enclosure.others.at(0).item;
			QVERIFY(!placed.isNull());
			CabinetItem *item = CabinetPlates::plateItem(&project, placed);
			QVERIFY(item);
			QCOMPARE(item->properties().plate_label, QStringLiteral("-U1 · Left side"));
			QCOMPARE(item->sizeMm(), QSizeF(300, 200));

			CabinetItem *loose = add(folio, CabinetItem::Kind::MountingPlate, 100, 100, {500, 500});
			QVERIFY(CabinetPlates::take(&project, cabinet, 1, loose->uuid()));
			QVERIFY(!CabinetPlates::take(&project, cabinet, 1, placed));
			QCOMPARE(CabinetPlates::cabinetOf(&project, loose->uuid()).plate, plate->uuid());

				//The cabinet renamed, its plates say it
			CabinetEnclosure::Enclosure renamed = CabinetPlates::cabinetOf(&project, plate->uuid()).enclosure;
			renamed.label = QStringLiteral("-U7");
			QVERIFY(CabinetPlates::change(&project, CabinetPlates::cabinetOf(&project, plate->uuid()), renamed, QStringLiteral("x")));
			QCOMPARE(item->properties().plate_label, QStringLiteral("-U7 · Left side"));
			folio->undoStack().undo();
			QCOMPARE(item->properties().plate_label, QStringLiteral("-U1 · Left side"));
		}

		/// Plates joined by their size within one step of undo of the
		/// caller (the routing); a plate left out of the cabinet loses
		/// its name; nothing on a read-only project
		void joinedLeftOutAndReadOnly()
		{
			QETProject project;
			Diagram *folio = project.addNewCabinetDiagram();
			CabinetItem *plate = add(folio, CabinetItem::Kind::MountingPlate, 400, 400, {20, 20});
			CabinetItem *loose = add(folio, CabinetItem::Kind::MountingPlate, 300, 200, {600, 20});
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::Parts;
			enclosure.order_number = QStringLiteral("BOX-1");
			enclosure.label = QStringLiteral("-U1");
			enclosure.setPlateText(QStringLiteral("a||Back;b|-x|Left%20side"));
			enclosure.others[0].width = 300;
			enclosure.others[0].height = 200;
			CabinetItem::Properties properties = plate->properties();
			properties.enclosure = enclosure.toString();
			plate->setProperties(properties);

				//Joined by its size, as children of the caller's step
			auto *parent = new QUndoCommand(QStringLiteral("Calculate"));
			QCOMPARE(CabinetPlates::takeBySize(&project, parent), 1);
			QVERIFY(parent->childCount() > 0);
			QCOMPARE(CabinetPlates::cabinetOf(&project, loose->uuid()).plate, plate->uuid());
			QCOMPARE(loose->properties().plate_label, QStringLiteral("-U1 · Left side"));
				//Pushed as the routing does: done once, one step of undo
			QUndoStack stack;
			stack.push(parent);
			QCOMPARE(loose->properties().plate_label, QStringLiteral("-U1 · Left side"));
			stack.undo();
			QVERIFY(CabinetPlates::cabinetOf(&project, loose->uuid()).plate != plate->uuid());
			QVERIFY(loose->properties().plate_label.isEmpty());
			stack.redo();
			QCOMPARE(loose->properties().plate_label, QStringLiteral("-U1 · Left side"));
			QCOMPARE(CabinetPlates::cabinetOf(&project, loose->uuid()).plate, plate->uuid());

				//Left out of the cabinet: its name goes, one step of undo
			CabinetPlates::Cabinet cabinet = CabinetPlates::cabinetOf(&project, plate->uuid());
			CabinetEnclosure::Enclosure without = cabinet.enclosure;
			without.others[0].item = QUuid();
			QVERIFY(CabinetPlates::change(&project, cabinet, without, QStringLiteral("x")));
			QVERIFY(loose->properties().plate_label.isEmpty());
			folio->undoStack().undo();
			QCOMPARE(loose->properties().plate_label, QStringLiteral("-U1 · Left side"));

				//Read only: nothing changes
			project.setReadOnly(true);
			cabinet = CabinetPlates::cabinetOf(&project, plate->uuid());
			CabinetEnclosure::Enclosure renamed = cabinet.enclosure;
			renamed.label = QStringLiteral("-U9");
			QVERIFY(!CabinetPlates::change(&project, cabinet, renamed, QStringLiteral("x")));
			QCOMPARE(loose->properties().plate_label, QStringLiteral("-U1 · Left side"));
			project.setReadOnly(false);
		}

		/// QET_FASECAD_EXE=<fasecad.exe> QET_STEP_SAMPLE=<file.stp>: a
		/// program that falls down twice reads it the third time; the log
		/// says what happened
		void aFallIsLogged()
		{
			const QString exe = qEnvironmentVariable("QET_FASECAD_EXE");
			QFile sample(qEnvironmentVariable("QET_STEP_SAMPLE"));
			if (exe.isEmpty() || !sample.open(QIODevice::ReadOnly)) QSKIP("not asked");
			const QByteArray step = sample.readAll();
			QTemporaryDir cache;
			CabinetStep::setCacheFolder(cache.path());
			CabinetStep::setReader(exe);
			QFile log(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
					  + QStringLiteral("/step-read.log"));
			qputenv("QET_STEP_FALL", "2");
			QVERIFY(CabinetStep::read(step).ok);
			qputenv("QET_STEP_FALL", "3");
			const CabinetStep::Model none = CabinetStep::read(step + " ");
			qunsetenv("QET_STEP_FALL");
			CabinetStep::setReader(QString());
			CabinetStep::setCacheFolder(QString());
			QVERIFY(!none.ok);
			qDebug().noquote() << none.error;
			QVERIFY(log.open(QIODevice::ReadOnly));
			const QByteArray text = log.readAll();
			qDebug().noquote() << text.left(200000);
			QVERIFY(text.count("FELL DOWN") >= 5);
			QVERIFY(text.contains("backtrace"));
		}

		void aWireGoesToTheDoor()
		{
			QETProject project;
			Diagram *schematic = project.addNewDiagram();
			Element *source = device(schematic, QStringLiteral("-T1"), {100, 200});
			Element *hmi = device(schematic, QStringLiteral("-HMI1"), {300, 200});
			schematic->addItem(new Conductor(source->terminals().first(), hmi->terminals().first()));

			Diagram *folio = project.addNewCabinetDiagram();
			CabinetItem *plate = add(folio, CabinetItem::Kind::MountingPlate, 900, 900, {50, 50});
			add(folio, CabinetItem::Kind::Drawing, 100, 100, {450, 450}, QStringLiteral("-T1"));
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::File;
			enclosure.path = m_step;
			enclosure.label = QStringLiteral("-U1");
			enclosure.plate = m_plate;
			enclosure.plate_face = QStringLiteral("+z");
			CabinetEnclosure::Mounted mounted;
			mounted.symbol = hmi->uuid();
			mounted.label = QStringLiteral("-HMI1");
			mounted.node = m_door;
			mounted.at = QVector3D(500, 500, 300);
			mounted.normal = QVector3D(0, 0, 1);
			mounted.up = QVector3D(0, 1, 0);
			enclosure.mounted << mounted;
			auto setEnclosure = [&]() {
				CabinetItem::Properties properties = plate->properties();
				properties.enclosure = enclosure.toString();
				plate->setProperties(properties);
			};
			setEnclosure();
			Diagram *routing = project.addNewRoutingDiagram(-1, folio, plate->uuid());
			QVERIFY(routing);
			CabinetRouting::Summary summary;
			QList<CabinetRouting::Route> routes = CabinetRouting::calculate(routing, {}, false, &summary);
			QCOMPARE(routes.size(), 1);
			QCOMPARE(summary.crossing, 1);
				//450 mm to the edge of the plate, 450 back and 280 out to
				//the front of the door
			QVERIFY2(qAbs(routes.first().length() - (450 + 450 + 280)) < 2,
					 qPrintable(QString::number(routes.first().length())));
			QVERIFY(routes.first().beyond_text.contains(QStringLiteral("-HMI1")));

				//The door opens: 300 mm more
			enclosure.doors << m_door;
			setEnclosure();
			routes = CabinetRouting::calculate(routing, {}, false);
			QVERIFY(qAbs(routes.first().length() - (450 + 450 + 280 + 300)) < 2);
			enclosure.door_margin = 500;
			setEnclosure();
			routes = CabinetRouting::calculate(routing, {}, false);
			QVERIFY(qAbs(routes.first().length() - (450 + 450 + 280 + 500)) < 2);

				//A passage marked is the one used
			CabinetItem::Properties properties = plate->properties();
			properties.passages << QPointF(450, 650);
			plate->setProperties(properties);
			routes = CabinetRouting::calculate(routing, {}, false);
			QCOMPARE(routes.first().points.last(), QPointF(450, 650));
			QVERIFY(qAbs(routes.first().length() - (200 + 200 + 280 + 500)) < 2);
			QCOMPARE(CabinetRouting::reset(routing, routes.first()).points, routes.first().points);
		}

		void aWireGoesToAnotherPlate()
		{
			QETProject project;
			Diagram *schematic = project.addNewDiagram();
			Element *source = device(schematic, QStringLiteral("-T1"), {100, 200});
			Element *other = device(schematic, QStringLiteral("-P1"), {300, 200});
			schematic->addItem(new Conductor(source->terminals().first(), other->terminals().first()));
			Diagram *folio = project.addNewCabinetDiagram();
			CabinetItem *plate = add(folio, CabinetItem::Kind::MountingPlate, 900, 900, {50, 50});
			add(folio, CabinetItem::Kind::Drawing, 100, 100, {450, 450}, QStringLiteral("-T1"));
				//The inside of the door, drawn on another sheet
			Diagram *second = project.addNewCabinetDiagram();
			CabinetItem *inside = add(second, CabinetItem::Kind::MountingPlate, 1000, 1000, {30, 30});
			add(second, CabinetItem::Kind::Drawing, 100, 100, {480, 480}, QStringLiteral("-P1"));
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::File;
			enclosure.path = m_step;
			enclosure.plate = m_plate;
			enclosure.plate_face = QStringLiteral("+z");
			CabinetEnclosure::OtherPlate door;
			door.item = inside->uuid();
			door.node = m_door;
			door.face = QStringLiteral("-z");
			door.name = QStringLiteral("Door");
			enclosure.others << door;
			CabinetItem::Properties properties = plate->properties();
			properties.enclosure = enclosure.toString();
			plate->setProperties(properties);
			Diagram *routing = project.addNewRoutingDiagram(-1, folio, plate->uuid());
			QVERIFY(routing);
			const QList<CabinetRouting::Route> routes = CabinetRouting::calculate(routing, {}, false);
			QCOMPARE(routes.size(), 1);
				//450 to the edge, 50 + 278 to the edge of the door, 500 in
			QVERIFY2(qAbs(routes.first().length() - (450 + 50 + 278 + 500)) < 3,
					 qPrintable(QString::number(routes.first().length())));
			QVERIFY(routes.first().beyond_text.contains(QStringLiteral("Door")));

				//From the other side: as long
			Diagram *back = project.addNewRoutingDiagram(-1, second, inside->uuid());
			QVERIFY(back);
			const QList<CabinetRouting::Route> same = CabinetRouting::calculate(back, {}, false);
			QCOMPARE(same.size(), 1);
			QVERIFY(qAbs(same.first().length() - routes.first().length()) < 3);
		}
		void aFrontPanelIsKeptInThePlateText()
		{
			CabinetEnclosure::Enclosure enclosure;
			enclosure.setPlateText(QStringLiteral("p1|+z;d1||Door|front;s1|-x|Side"));
			QCOMPARE(enclosure.others.size(), 2);
			QVERIFY(enclosure.others.at(0).front);
			QVERIFY(!enclosure.others.at(1).front);
			QCOMPARE(enclosure.plateText(), QStringLiteral("p1|+z;d1||Door|front;s1|-x|Side"));
				//Without a name: the fourth field still there
			enclosure.others[0].name.clear();
			QCOMPARE(enclosure.plateText(), QStringLiteral("p1|+z;d1|||front;s1|-x|Side"));
				//An older text: mounting plates only, written the same
			for (const QString &old : {QStringLiteral("p1;d1|-z"), QStringLiteral("p1|+z;d1|-z|Door;door:d1")}) {
				CabinetEnclosure::Enclosure read;
				read.setPlateText(old);
				QVERIFY(!read.others.first().front);
				QCOMPARE(read.plateText(), old);
			}
				//An offset: a fifth field, the others written as needed
				//(Brandon, 2026-12-19)
			{
				CabinetEnclosure::Enclosure moved;
				moved.setPlateText(QStringLiteral("p1|+z|||-12.5;d1||||20"));
				QCOMPARE(moved.plate_offset, -12.5);
				QCOMPARE(moved.others.first().offset, 20.0);
				QVERIFY(!moved.others.first().front);
				QCOMPARE(moved.plateText(), QStringLiteral("p1|+z|||-12.5;d1||||20"));
				moved.source = CabinetEnclosure::Enclosure::Source::File;
				const CabinetEnclosure::Enclosure json
						= CabinetEnclosure::Enclosure::fromString(moved.toString());
				QCOMPARE(json.plate_offset, -12.5);
				QCOMPARE(json.others.first().offset, 20.0);
				QCOMPARE(CabinetEnclosure::asPlate(json, json.others.first()).plate_offset, 20.0);
			}
				//Kept as JSON too
			enclosure.source = CabinetEnclosure::Enclosure::Source::File;
			const CabinetEnclosure::Enclosure back
					= CabinetEnclosure::Enclosure::fromString(enclosure.toString());
			QCOMPARE(back.others.size(), 2);
			QVERIFY(back.others.first().front);
			QVERIFY(!back.others.last().front);
			QVERIFY(CabinetEnclosure::asPlate(back, back.others.first()).plate_front);
		}

		void aFrontPanelLooksOutAndHoldsItsPartsInside()
		{
			QFile file(m_step);
			QVERIFY(file.open(QIODevice::ReadOnly));
			const CabinetStep::Model model = CabinetStep::read(file.readAll());
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::File;
			enclosure.path = m_step;
			enclosure.plate = m_plate;
			Cabinet3d::Solid sheet;
			sheet.kind = Cabinet3d::Solid::Kind::Plate;
			sheet.min = QVector3D(0, 0, -2);
			sheet.max = QVector3D(1000, 1000, 0);
				//The automatic face of the door: into the enclosure (-z);
				//of a front panel, out of it (+z)
			CabinetEnclosure::OtherPlate door;
			door.node = m_door;
			bool ok = false;
			QMatrix4x4 place = CabinetEnclosure::placement(model, CabinetEnclosure::asPlate(enclosure, door), sheet, &ok);
			QVERIFY(ok);
			QVERIFY(place.mapVector(QVector3D(0, 0, 1)).z() < -0.9f);
			door.front = true;
			place = CabinetEnclosure::placement(model, CabinetEnclosure::asPlate(enclosure, door), sheet, &ok);
			QVERIFY(place.mapVector(QVector3D(0, 0, 1)).z() > 0.9f);
				//An offset moves what is drawn on it along its normal
			CabinetEnclosure::OtherPlate moved = door;
			moved.offset = 15;
			const QMatrix4x4 shifted = CabinetEnclosure::placement(
						model, CabinetEnclosure::asPlate(enclosure, moved), sheet, &ok);
			const QVector3D face = place.inverted().map(QVector3D(500, 500, 0));
			const QVector3D away = shifted.inverted().map(QVector3D(500, 500, 0));
			QVERIFY2(qAbs((away - face).length() - 15) < 0.01f, qPrintable(QString::number((away - face).length())));

				//In 3D: a device of 40 mm, on the inner face (behind the
				//outer face at z 300), looking into the enclosure
			Cabinet3d::Solid main = sheet;
			main.item = QUuid::createUuid();
			main.max = QVector3D(900, 900, 0);
			Cabinet3d::Solid panel = sheet;
			panel.item = QUuid::createUuid();
			panel.min = QVector3D(2000, 0, -2);
			panel.max = QVector3D(3000, 1000, 0);
			Cabinet3d::Solid device;
			device.kind = Cabinet3d::Solid::Kind::Device;
			device.min = QVector3D(2400, 400, 0);
			device.max = QVector3D(2500, 500, 40);
			door.item = panel.item;
			enclosure.others << door;
			Cabinet3dView view;
			view.setSolids({main, panel, device});
			view.setEnclosure(0, enclosure, model);
			QVERIFY(view.isFramed(2));
			const QMatrix4x4 world = view.enclosurePlacement().inverted();
			const QVector3D outer = (world * view.sheetFrame(1)).map(QVector3D(2450, 450, 0));
			const QVector3D front = (world * view.sheetFrame(2)).map(QVector3D(2450, 450, 40));
			const QVector3D back = (world * view.sheetFrame(2)).map(QVector3D(2450, 450, 0));
			QVERIFY2(qAbs(outer.z() - 300) < 0.5f, qPrintable(QString::number(outer.z())));
			QVERIFY2(qAbs(back.z() - 298) < 0.5f, qPrintable(QString::number(back.z())));
			QVERIFY2(qAbs(front.z() - 258) < 0.5f, qPrintable(QString::number(front.z())));

				//A rail on it: on the inner face, looking in, where it is
				//drawn (Brandon, 2026-12-19)
			Cabinet3d::Solid rail;
			rail.kind = Cabinet3d::Solid::Kind::Rail;
			rail.min = QVector3D(2100, 600, 0);
			rail.max = QVector3D(2300, 635, 7.5f);
			Cabinet3dView inside;
			inside.setSolids({main, panel, device, rail});
			inside.setEnclosure(0, enclosure, model);
			const QMatrix4x4 frame = world * inside.sheetFrame(3);
			QVERIFY(frame.mapVector(QVector3D(0, 0, 1)).z() < -0.9f);
			const QVector3D left = frame.map(QVector3D(2100, 600, 0));
			const QVector3D right = frame.map(QVector3D(2300, 600, 0));
			QVERIFY(left.z() < 300 - 0.5f);
			QVERIFY(qAbs((left.x() + right.x()) / 2
					- ((world * inside.sheetFrame(1)).map(QVector3D(2200, 600, 0))).x()) < 0.5f);

		}

		void theDevicesOfAFrontPanel()
		{
			QETProject project;
			Diagram *folio = project.addNewCabinetDiagram();
			CabinetItem *plate = add(folio, CabinetItem::Kind::MountingPlate, 900, 900, {50, 50});
			Diagram *second = project.addNewCabinetDiagram();
			CabinetItem *panel = add(second, CabinetItem::Kind::MountingPlate, 600, 800, {30, 30});
			CabinetItem *s2 = add(second, CabinetItem::Kind::Drawing, 40, 40, {130, 230}, QStringLiteral("-S2"));
			CabinetItem *s1 = add(second, CabinetItem::Kind::Drawing, 40, 40, {80, 80}, QStringLiteral("-S1"));
			add(second, CabinetItem::Kind::Drawing, 40, 40, {900, 900}, QStringLiteral("-S9"));
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::File;
			enclosure.path = m_step;
			enclosure.plate = m_plate;
			enclosure.label = QStringLiteral("-U1");
			CabinetEnclosure::OtherPlate door;
			door.item = panel->uuid();
			door.node = m_door;
			enclosure.others << door;
			CabinetItem::Properties properties = plate->properties();
			properties.enclosure = enclosure.toString();
			plate->setProperties(properties);
			CabinetPlates::Cabinet cabinet = CabinetPlates::cabinetOf(&project, plate->uuid());
			QVERIFY(!cabinet.isNull());
				//A mounting plate: none
			QVERIFY(CabinetPlates::frontDevices(&project, cabinet, 0).isEmpty());
			cabinet.enclosure.others[0].front = true;
			const QList<CabinetPlates::FrontDevice> devices = CabinetPlates::frontDevices(&project, cabinet, 0);
			QCOMPARE(devices.size(), 2);
			QCOMPARE(devices.at(0).label, QStringLiteral("-S1"));
				//From the top left corner of the panel, in mm
			auto mm = [panel](CabinetItem *item) {
				return (item->sceneRect().center() - panel->sceneRect().topLeft()) / panel->pixelsPerMm();
			};
			QVERIFY((devices.at(0).centre - mm(s1)).manhattanLength() < 0.01);
			QCOMPARE(devices.at(1).label, QStringLiteral("-S2"));
			QVERIFY((devices.at(1).centre - mm(s2)).manhattanLength() < 0.01);
				//Its name on the sheet: "Front panel"
			QVERIFY(CabinetPlates::change(&project, cabinet, cabinet.enclosure, QStringLiteral("Front")));
			QCOMPARE(panel->properties().plate_label, QStringLiteral("-U1 · Front panel"));
		}
		void theDialogMakesAFrontPanel()
		{
			QFile file(m_step);
			QVERIFY(file.open(QIODevice::ReadOnly));
			const QByteArray step = file.readAll();
				//No mounting plate yet: no front panel, and it says why
			{
				StepPlateDialog empty(step, QString());
				QMenu first;
				empty.addPartActions(&first, m_door);
				for (QAction *action : first.actions())
					if (action->text() == QLatin1String("Add as a front panel")) {
						QVERIFY(!action->isEnabled());
						QVERIFY(!action->toolTip().isEmpty());
					}
			}
			StepPlateDialog dialog(step, m_plate);
				//The menu of a part: a front panel
			QMenu menu;
			dialog.addPartActions(&menu, m_door);
			QAction *front = nullptr;
			for (QAction *action : menu.actions())
				if (action->text() == QLatin1String("Add as a front panel")) front = action;
			QVERIFY(front);
			front->trigger();
			CabinetEnclosure::Enclosure enclosure;
			enclosure.setPlateText(dialog.plate());
			QCOMPARE(enclosure.others.size(), 1);
			QVERIFY(enclosure.others.first().front);

				//The columns: Name, Type, Size, Mounting face, Offset, It opens, Remove
			auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("plates"));
			QCOMPARE(table->columnCount(), 7);
			QCOMPARE(table->horizontalHeaderItem(1)->text(), QStringLiteral("Type"));
			QCOMPARE(table->horizontalHeaderItem(3)->text(), QStringLiteral("Mounting face"));
			QCOMPARE(table->horizontalHeaderItem(4)->text(), QStringLiteral("Offset (mm)"));
			QCOMPARE(table->horizontalHeaderItem(5)->text(), QStringLiteral("It opens"));
			auto *first_type = qobject_cast<QComboBox *>(table->cellWidget(0, 1));
			auto *type = qobject_cast<QComboBox *>(table->cellWidget(1, 1));
			QVERIFY(first_type && type);
				//The first plate is always a mounting plate
			QVERIFY(!first_type->isEnabled());
			QVERIFY(!first_type->currentData().toBool());
			QVERIFY(type->isEnabled());
			QVERIFY(type->currentData().toBool());
			QVERIFY(table->item(1, 2)->text().endsWith(QStringLiteral("mm")));
			QVERIFY(qobject_cast<QComboBox *>(table->cellWidget(1, 3)));
			QVERIFY(qobject_cast<QCheckBox *>(table->cellWidget(1, 5)));
			QVERIFY(qobject_cast<QPushButton *>(table->cellWidget(1, 6)));

				//Name, face and door still go where they did; front stays
			table->item(1, 0)->setText(QStringLiteral("Front door"));
			dialog.addPlate(m_door, QStringLiteral("+z"));
			qobject_cast<QCheckBox *>(table->cellWidget(1, 5))->setChecked(true);
			QCoreApplication::processEvents();
			enclosure.setPlateText(dialog.plate());
			QCOMPARE(enclosure.others.first().name, QStringLiteral("Front door"));
			QCOMPARE(enclosure.others.first().face, QStringLiteral("+z"));
			QVERIFY(enclosure.others.first().front);
			QCOMPARE(enclosure.doors, QStringList{m_door});
			QCOMPARE(qobject_cast<QComboBox *>(table->cellWidget(1, 3))->currentData().toString(),
					 QStringLiteral("+z"));

				//Back to a mounting plate
			dialog.setFront(m_door, false);
			enclosure.setPlateText(dialog.plate());
			QVERIFY(!enclosure.others.first().front);
				//Removing the first plate: the next one is a mounting plate
			dialog.setFront(m_door, true);
			dialog.removePlate(m_plate);
			enclosure.setPlateText(dialog.plate());
			QCOMPARE(enclosure.plate, m_door);
			dialog.addPlate(m_plate);
			enclosure.setPlateText(dialog.plate());
			QVERIFY(!enclosure.others.first().front);
		}

			/// A cut-out sheet for each plate, its plate read from the
			/// cabinet sheet, written to DXF at full size (Brandon,
			/// 2026-12-19)
		void theCutoutSheetsOfACabinet()
		{
			QETProject project;
			Diagram *folio = project.addNewCabinetDiagram();
			CabinetItem *first = add(folio, CabinetItem::Kind::MountingPlate, 600, 800, {50, 50});
			CabinetItem *second = add(folio, CabinetItem::Kind::MountingPlate, 300, 400, {1500, 50});
				//No part has a cut-out here: make the sheets one by one
			const int at = project.folioIndex(folio) + 1;
			const QList<Diagram *> sheets {
				project.addNewCutoutDiagram(at, folio, first->uuid()),
				project.addNewCutoutDiagram(at + 1, folio, second->uuid())};
			QVERIFY(sheets.at(0) && sheets.at(1));
			QVERIFY(sheets.at(0)->isCutoutFolio());
			QCOMPARE(project.folioIndex(sheets.at(0)), project.folioIndex(folio) + 1);
			QCOMPARE(CabinetCutout::sourceOf(sheets.at(0)), folio);
			QCOMPARE(CabinetCutout::plateOf(sheets.at(0)), first);
			QCOMPARE(CabinetCutout::plateOf(sheets.at(1)), second);
			QCOMPARE(sheets.at(1)->cabinetScale(), folio->cabinetScale());
				//No part with a cut-out: the outline of the plate alone
			const QRectF outline = CabinetCutout::drawingOf(sheets.at(1)).boundingRect();
			QVERIFY2(qAbs(outline.width() - 300) < 0.01 && qAbs(outline.height() - 400) < 0.01,
					 qPrintable(QStringLiteral("%1 x %2").arg(outline.width()).arg(outline.height())));
			QCOMPARE(CabinetCutout::cutCount(sheets.at(1)), 0);
				//Its kind saved
			QCOMPARE(Diagram::folioKindFromString(Diagram::folioKindToString(Diagram::FolioKind::Cutout)),
					 Diagram::FolioKind::Cutout);
			QVERIFY(sheets.at(0)->toXml().documentElement().attribute(QStringLiteral("folioKind"))
					== QLatin1String("cutout"));

				//To DXF, in millimetres: read back the same size
			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			QPainterPath drawing;
			drawing.addRect(QRectF(0, 0, 100, 50));
			drawing.addEllipse(QPointF(30, 20), 11, 11);
			const QString file = dir.filePath(QStringLiteral("cut.dxf"));
			QString error;
			QVERIFY2(CabinetCutout::writeDxf(file, drawing, &error), qPrintable(error));
			const DxfReader::Result read = DxfReader::readFile(file);
			QVERIFY2(read.ok, qPrintable(read.error));
			const QRectF box = read.path.boundingRect();
			QVERIFY2(qAbs(box.width() - 100) < 0.05 && qAbs(box.height() - 50) < 0.05,
					 qPrintable(QStringLiteral("%1 x %2").arg(box.width()).arg(box.height())));
				//The hole is one CIRCLE, a half circle one ARC, not short
				//lines (2026-12-21)
			QPainterPath half;
			half.moveTo(80, 20);
			half.arcTo(QRectF(60, 10, 20, 20), 0, 180);
			drawing.addPath(half);
			QVERIFY2(CabinetCutout::writeDxf(file, drawing, &error), qPrintable(error));
			QFile written(file);
			QVERIFY(written.open(QIODevice::ReadOnly));
			const QStringList lines = QString::fromLatin1(written.readAll()).remove(QLatin1Char('\r')).split(QLatin1Char('\n'));
			QCOMPARE(lines.count(QStringLiteral("CIRCLE")), 1);
			QCOMPARE(lines.count(QStringLiteral("ARC")), 1);
			QCOMPARE(lines.count(QStringLiteral("LINE")), 4);
			const int circle = int(lines.indexOf(QStringLiteral("CIRCLE")));
			QCOMPARE(lines.at(circle + 10).toDouble(), 11.0);
		}
};

QET_APP_TEST_MAIN(tst_cabinetplates)
#include "tst_cabinetplates.moc"
