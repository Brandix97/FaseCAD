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
#include "cabinet/cabinetenclosure.h"
#include "cabinet/cabinet3dview.h"
#include "cabinet/cabinetitem.h"
#include "cabinet/cabinetstep.h"
#include "cabinet/dxfreader.h"
#include "diagram.h"
#include "partsdb/stepplatedialog.h"
#include "qetproject.h"
#include "partsdb/partcategories.h"
#include "partsdb/partpreview.h"
#include "partsdb/partsdatabase.h"
#include "partsdb/partsdefaults.h"
#include "partsdb/partthumbnails.h"
#include "qetapp.h"
#include "qetapptest.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>

/// What every user has from the start, and how a part is previewed
class tst_partsdefaults : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;

	private slots:
		void theCategoriesComeOnceWithTheirIcons()
		{
			PartsDatabase database;
			QString error;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("a.sqlite")), &error), qPrintable(error));
				//One the user had, with another name and the icon
			QVERIFY(database.addCategory(QStringLiteral("Bornas")));
			QVERIFY(database.setCategoryIcon(QStringLiteral("Bornas"),
					PartCategoryIcons::builtinData(QStringLiteral("terminal_block"))));
			PartsDefaults::addCategories(database);
			QCOMPARE(database.categoryList().size(), 30);
			for (const PartCategory &category : database.categoryList())
				QVERIFY2(!category.icon.isEmpty(), qPrintable(category.name));
			PartsDefaults::addCategories(database);
			QCOMPARE(database.categoryList().size(), 30);
		}

		void thePlcHasItsKinds()
		{
				//CPU, inputs, outputs and others under the PLC (2026-12-18)
			PartsDatabase database;
			QString error;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("plc.sqlite")), &error), qPrintable(error));
			PartsDefaults::addCategories(database);
			const int before = database.categoryList().size();
			PartsDefaults::addPlcKinds(database);
			PartsDefaults::addPlcKinds(database);
			QCOMPARE(database.categoryList().size(), before + 6);
			int under = 0;
			for (const PartCategory &category : database.categoryList())
				if (category.name.startsWith(QStringLiteral("PLC") + PartCategoryPath::separator())) {
					QVERIFY(!category.icon.isEmpty());
					QVERIFY(PartsDefaults::isBuiltinCategory(database, category.name));
					++under;
				}
			QCOMPARE(under, 6);
		}

		void theSensorsHaveTheirKinds()
		{
				//The usual kinds of sensor under the sensors (2026-12-22)
			PartsDatabase database;
			QString error;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("sensors.sqlite")), &error), qPrintable(error));
			PartsDefaults::addCategories(database);
			const int before = database.categoryList().size();
			PartsDefaults::addSensorKinds(database);
			PartsDefaults::addSensorKinds(database);
			QCOMPARE(database.categoryList().size(), before + 11);
			int under = 0;
			for (const PartCategory &category : database.categoryList())
				if (category.name.startsWith(QStringLiteral("Sensors") + PartCategoryPath::separator())) {
					QVERIFY(!category.icon.isEmpty());
					QVERIFY(PartsDefaults::isBuiltinCategory(database, category.name));
					++under;
				}
			QCOMPARE(under, 11);
		}

		void theCategoriesThatComeAreKept()
		{
				//Those of FaseCAD are not removed, the user's are (2026-12-18)
			PartsDatabase database;
			QString error;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("kept.sqlite")), &error), qPrintable(error));
			PartsDefaults::addCategories(database);
			PartsDefaults::addTerminalBlocks(database);
			QVERIFY(database.addCategory(QStringLiteral("Bare")));
			int builtin = 0;
			for (const PartCategory &category : database.categoryList()) {
				if (category.name == QLatin1String("Bare")) {
					QVERIFY(!PartsDefaults::isBuiltinCategory(database, category.name));
					continue;
				}
				builtin += PartsDefaults::isBuiltinCategory(database, category.name) ? 1 : 0;
			}
				//Every one but the user's without an icon
			QCOMPARE(builtin, database.categoryList().size() - 1);
		}

		void theExamplePartsComeOnceInTheirCategories()
		{
			PartsDatabase database;
			QString error;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("examples.sqlite")), &error), qPrintable(error));
			PartsDefaults::addCategories(database);
			PartsDefaults::addSubcategories(database);
			QCOMPARE(database.categoryList().size(), 34);
			PartsDefaults::addSubcategories(database);
			QCOMPARE(database.categoryList().size(), 34);

			PartsDefaults::addExampleParts(database);
			const qint64 breaker = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-MCB-3P-C25"));
			QVERIFY(breaker > 0);
			const Part part = *database.part(breaker);
			QVERIFY2(part.category.endsWith(QStringLiteral("3 Poles")), qPrintable(part.category));
			QCOMPARE(part.code_letter, QStringLiteral("FCB"));
			QCOMPARE(part.symbols.size(), 1);
			QVERIFY(part.width.has_value());
			QVERIFY(!part.technical_data.isEmpty());
				//Every symbol named is in the collection
			const QString elements = QFileInfo(QFINDTESTDATA("../../elements/10_electric/qet_directory")).absolutePath()
					+ QStringLiteral("/05_iec_60617_cuadros/");
			int count = 0;
			for (const Part &each : database.parts()) {
				if (each.manufacturer != QLatin1String("FaseCAD")) continue;
				++count;
				QVERIFY2(!each.category.isEmpty(), qPrintable(each.order_number));
					//With its sizes: a picture and a DXF the cabinet reads,
					//and a box in 3D when models can be made
				if (each.width.value_or(0) > 0 && each.height.value_or(0) > 0) {
					bool image = false, dxf = false, step = false;
					for (const PartFile &file : database.files(each.id)) {
						if (file.kind == PartFileKind::Image)
							image = !QImage::fromData(database.fileContent(file.id)).isNull();
						if (file.kind == PartFileKind::Dxf)
							dxf = DxfReader::read(database.fileContent(file.id)).ok;
						if (file.kind == PartFileKind::Step) step = true;
					}
					QVERIFY2(image, qPrintable(each.order_number));
					QVERIFY2(dxf, qPrintable(each.order_number));
					if (CabinetStep::available() && each.depth.value_or(0) > 0)
						QVERIFY2(step, qPrintable(each.order_number));
				}
				for (const QString &symbol : each.symbols)
					QVERIFY2(QFile::exists(QString(symbol).replace(
							QStringLiteral("common://10_electric/05_iec_60617_cuadros/"), elements)),
							qPrintable(symbol));
			}
			QCOMPARE(count, 59);
				//Again: nothing doubled
			PartsDefaults::addExampleParts(database);
			int again = 0;
			for (const Part &each : database.parts())
				if (each.manufacturer == QLatin1String("FaseCAD")) ++again;
			QCOMPARE(again, count);
		}

		void aCategoryIsShownInTheLanguageOfTheProgram()
		{
			PartsDatabase database;
			QVERIFY(database.open(m_dir.filePath(QStringLiteral("lang.sqlite"))));
			QVERIFY(database.addCategory(QStringLiteral("Relés")));
			QVERIFY(database.addCategory(QStringLiteral("Relés › Interfaz")));
			QVERIFY(database.setCategoryTexts(QStringLiteral("Relés"), {{"de", "Relais"}, {"en", "Relays"}}));
			PartsDatabase::setDisplayLanguage(QStringLiteral("de_DE"));
			QCOMPARE(database.categoryLabel(QStringLiteral("Relés")), QStringLiteral("Relais"));
			QCOMPARE(database.categoryLabel(QStringLiteral("Relés › Interfaz")), QStringLiteral("Relais › Interfaz"));
			PartsDatabase::setDisplayLanguage(QStringLiteral("en"));
			QCOMPARE(database.categoryLabel(QStringLiteral("Relés")), QStringLiteral("Relays"));
			PartsDatabase::setDisplayLanguage(QStringLiteral("fr"));
			QCOMPARE(database.categoryLabel(QStringLiteral("Relés")), QStringLiteral("Relés"));
			{
					//Renamed, its translations go with it
				PartCategoriesDialog dialog(database);
				dialog.renameCategory(QStringLiteral("Relés"), QStringLiteral("Relés nuevos"));
			}
			PartsDatabase::setDisplayLanguage(QStringLiteral("de"));
			QCOMPARE(database.categoryLabel(QStringLiteral("Relés nuevos")), QStringLiteral("Relais"));
			QVERIFY(database.categoryTexts(QStringLiteral("Relés")).isEmpty());

				//Those which come with FaseCAD are translated already
			PartsDefaults::addCategories(database);
			PartsDefaults::addSubcategories(database);
			PartsDefaults::addPlcKinds(database);
			PartsDefaults::addSensorKinds(database);
			PartsDefaults::translateCategories(database, QETApp::languagesPath());
			bool translated = false;
			for (const PartCategory &category : database.categoryList())
				translated = translated || database.categoryTexts(category.name).value(QStringLiteral("en"))
						== QLatin1String("Contactors");
			QVERIFY(translated);
				//The subcategories too (2026-12-24)
			QStringList subcategories;
			for (const PartCategory &category : database.categoryList())
				subcategories << database.categoryTexts(category.name).value(QStringLiteral("en"));
			for (const char *name : {"1 Pole", "CPU", "Limit switches"})
				QVERIFY2(subcategories.contains(QLatin1String(name)), name);
				//Its icon with the line endings of another build
			const QByteArray icon = PartCategoryIcons::builtinData(QStringLiteral("relay"));
			QVERIFY(!icon.contains("\r\n"));
			for (const PartCategory &category : database.categoryList())
				if (category.icon == icon) {
					QVERIFY(database.setCategoryIcon(category.name, QByteArray(icon).replace("\n", "\r\n")));
					QVERIFY(PartsDefaults::isBuiltinCategory(database, category.name));
				}
				//Without the files of the languages, to be done again
			QTemporaryDir empty;
			QVERIFY(!PartsDefaults::translateCategories(database, empty.path()));
			PartsDatabase::setDisplayLanguage(QString());
		}

		void theEnclosureHasItsPlate()
		{
			if (!CabinetStep::available()) QSKIP("without OpenCASCADE");
			CabinetStep::setCacheFolder(m_dir.filePath(QStringLiteral("step")));
			PartsDatabase database;
			QString error;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("b.sqlite")), &error), qPrintable(error));
			PartsDefaults::addCategories(database);
			QVERIFY(PartsDefaults::addEnclosure(database));
			QVERIFY(PartsDefaults::addEnclosure(database));
			const qint64 id = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EXAMPLE-1000x1000x300"));
			QVERIFY(id > 0);
			QVERIFY(!database.part(id)->category.isEmpty());
			const QList<PartFile> files = database.files(id);
			QCOMPARE(files.size(), 1);
			const CabinetStep::Model model = CabinetStep::read(database.fileContent(files.first().id));
			QVERIFY(model.ok);
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::Parts;
			enclosure.plate = database.stepPlate(files.first().id);
			QVERIFY(model.node(enclosure.plate) >= 0);
			const QSizeF plate = CabinetEnclosure::plateSize(model, enclosure, Cabinet3d::Solid());
			QVERIFY2(qAbs(plate.width() - 900) < 1 && qAbs(plate.height() - 900) < 1,
					 qPrintable(QStringLiteral("%1 %2").arg(plate.width()).arg(plate.height())));
			QVERIFY(qAbs(model.max.x() - model.min.x() - 1000) < 1);

				//The face chosen looks at the front, and is kept
			Cabinet3d::Solid sheet;
			sheet.max = QVector3D(900, 900, 2);
			for (const char *face : {"+z", "-z"}) {
				enclosure.plate_face = QString::fromLatin1(face);
				bool ok = false;
				const QMatrix4x4 place = CabinetEnclosure::placement(model, enclosure, sheet, &ok);
				QVERIFY(ok);
				QCOMPARE(CabinetEnclosure::faceName(place.inverted().mapVector(QVector3D(0, 0, 1))),
						 QString::fromLatin1(face));
				QCOMPARE(CabinetEnclosure::Enclosure::fromString(enclosure.toString()).plate_face,
						 enclosure.plate_face);
				CabinetEnclosure::Enclosure kept;
				kept.setPlateText(enclosure.plateText());
				QCOMPARE(kept.plate, enclosure.plate);
				QCOMPARE(kept.plate_face, enclosure.plate_face);
			}
		}

		/// Two plates in one enclosure: what is drawn on the second stands
		/// on it, and the parts in front can be hidden
		void anEnclosureWithTwoPlates()
		{
			if (!CabinetStep::available()) QSKIP("without OpenCASCADE");
			CabinetStep::setCacheFolder(m_dir.filePath(QStringLiteral("step")));
			PartsDatabase database;
			QVERIFY(database.open(m_dir.filePath(QStringLiteral("d.sqlite"))));
			QVERIFY(PartsDefaults::addEnclosure(database));
			const qint64 id = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EXAMPLE-1000x1000x300"));
			const PartFile file = database.files(id).first();
			const QByteArray step = database.fileContent(file.id);
			const CabinetStep::Model model = CabinetStep::read(step);
			QString side;
			for (const CabinetStep::Node &node : model.nodes)
				if (node.name == QLatin1String("Left side")) side = node.id;
			QVERIFY(!side.isEmpty());

			StepPlateDialog dialog(step, database.stepPlate(file.id));
			dialog.addPlate(side, QStringLiteral("+x"));
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::Parts;
			enclosure.setPlateText(dialog.plate());
			QCOMPARE(enclosure.others.size(), 1);
			QCOMPARE(enclosure.others.first().node, side);
			dialog.setHidden(side, true);
			QCOMPARE(dialog.view()->hidden(), QStringList{QStringLiteral("node:") + side});

			Cabinet3d::Solid first, second, device;
			first.kind = second.kind = Cabinet3d::Solid::Kind::Plate;
			first.item = QUuid::createUuid();
			second.item = QUuid::createUuid();
			first.min = QVector3D(0, 0, -2);
			first.max = QVector3D(900, 900, 0);
			second.min = QVector3D(1000, 0, -2);
			second.max = QVector3D(1298, 1000, 0);
			device.min = QVector3D(1100, 400, 0);
			device.max = QVector3D(1150, 500, 70);
			enclosure.others.first().item = second.item;
			const CabinetEnclosure::Enclosure kept =
					CabinetEnclosure::Enclosure::fromString(enclosure.toString());
			QCOMPARE(kept.others.size(), 1);
			QCOMPARE(kept.others.first().item, second.item);
			Cabinet3dView view;
			view.setSolids({first, second, device});
			view.setEnclosure(0, kept, model);
			QVERIFY(!view.isFramed(0));
			QVERIFY(view.isFramed(1) && view.isFramed(2));
			QVERIFY(!view.isShown(1));
			QVector3D min, max;
			view.drawnBox(2, min, max);
				//On the inside of the left side: 70 mm into the enclosure
			const QMatrix4x4 place = view.enclosurePlacement();
			QVector3D wall_min, wall_max;
			view.nodeBox(model.node(side), wall_min, wall_max);
			QVERIFY2(qAbs(min.x() - wall_max.x()) < 1, qPrintable(QStringLiteral("%1 %2").arg(min.x()).arg(wall_max.x())));
			QVERIFY(qAbs(max.x() - min.x() - 70) < 1);
			QVERIFY(qAbs(max.y() - min.y() - 100) < 1);
			Q_UNUSED(place)
			dialog.removePlate(side);
			CabinetEnclosure::Enclosure one;
			one.setPlateText(dialog.plate());
			QVERIFY(one.others.isEmpty() && !one.plate.isEmpty());
		}

		/// The other plates come on the sheet, one step of undo
		void theOtherPlateComesOnTheSheet()
		{
			if (!CabinetStep::available()) QSKIP("without OpenCASCADE");
			const QString path = m_dir.filePath(QStringLiteral("two.stp"));
			Cabinet3d::Solid back, plate, side;
			for (Cabinet3d::Solid *solid : {&back, &plate, &side}) solid->kind = Cabinet3d::Solid::Kind::Device;
			back.name = QStringLiteral("Back");
			back.max = QVector3D(600, 800, 2);
			plate.name = QStringLiteral("Plate");
			plate.min = QVector3D(50, 50, 20);
			plate.max = QVector3D(550, 750, 23);
			side.name = QStringLiteral("Side");
			side.min = QVector3D(0, 100, 30);
			side.max = QVector3D(3, 700, 230);
			QVERIFY(CabinetStep::write({back, plate, side}, path));
			QETProject project;
			Diagram *cabinet = project.addNewCabinetDiagram();
			CabinetItem::Properties properties;
			properties.kind = CabinetItem::Kind::MountingPlate;
			properties.length = 500;
			properties.width = 700;
			auto *item = new CabinetItem(properties);
			cabinet->addItem(item);
			Cabinet3dWindow window(cabinet);
			CabinetEnclosure::Enclosure enclosure;
			enclosure.source = CabinetEnclosure::Enclosure::Source::File;
			enclosure.path = path;
			QVERIFY(window.setEnclosure(enclosure));
			window.waitForModels();
			QString plate_id, side_id;
			for (const CabinetStep::Node &node : window.view()->enclosureModel().nodes) {
				if (node.name == QLatin1String("Plate")) plate_id = node.id;
				if (node.name == QLatin1String("Side")) side_id = node.id;
			}
			QVERIFY(window.usePlate(plate_id, true));
			const int before = cabinet->undoStack().count();
			QVERIFY(window.addOtherPlate(side_id, QStringLiteral("+x"), QUuid()));
			QCOMPARE(cabinet->undoStack().count(), before + 1);
			QList<CabinetItem *> plates;
			for (QGraphicsItem *each : cabinet->items())
				if (auto *part = qgraphicsitem_cast<CabinetItem *>(each)) plates << part;
			QCOMPARE(plates.size(), 2);
			CabinetItem *other = plates.at(0) == item ? plates.at(1) : plates.at(0);
			QVERIFY(qAbs(other->sizeMm().width() - 200) < 1 && qAbs(other->sizeMm().height() - 600) < 1);
			QVERIFY(!other->sceneRect().intersects(item->sceneRect()));
			const auto kept = CabinetEnclosure::Enclosure::fromString(item->properties().enclosure);
			QCOMPARE(kept.others.size(), 1);
			QCOMPARE(kept.others.first().item, other->uuid());
			QVERIFY(window.exportStep(m_dir.filePath(QStringLiteral("out.stp"))));
			cabinet->undoStack().undo();
			QVERIFY(CabinetEnclosure::Enclosure::fromString(item->properties().enclosure).others.isEmpty());
		}

		void aTransparentPictureIsOnWhite()
		{
			QImage image(20, 20, QImage::Format_ARGB32);
			image.fill(Qt::transparent);
			image.setPixelColor(5, 5, Qt::red);
			QByteArray data;
			QBuffer buffer(&data);
			buffer.open(QIODevice::WriteOnly);
			QVERIFY(image.save(&buffer, "PNG"));
			const QImage shown = PartThumbnails::scaled(data, 64);
			QCOMPARE(shown.pixelColor(0, 0), QColor(Qt::white));
			QCOMPARE(shown.pixelColor(5, 5), QColor(Qt::red));

			PartsDatabase database;
			QVERIFY(database.open(m_dir.filePath(QStringLiteral("c.sqlite"))));
			Part part;
			part.manufacturer = QStringLiteral("ACME");
			part.order_number = QStringLiteral("1");
			part.id = database.addPart(part);
			QVERIFY(part.id > 0);
			QVERIFY(database.addFile(part.id, PartFileKind::Image, QStringLiteral("a.png"), data) > 0);
			QVERIFY(database.addFile(part.id, PartFileKind::Dxf, QStringLiteral("a.dxf"),
					"0\nSECTION\n2\nENTITIES\n0\nLINE\n10\n0\n20\n0\n11\n10\n21\n5\n0\nENDSEC\n0\nEOF\n") > 0);
			PartPreview preview;
			preview.setPart(&database, part, nullptr);
			QVERIFY(!preview.picture(PartPreview::Image)->pixmap().isNull());
			QVERIFY(!preview.picture(PartPreview::Dxf)->path().isEmpty());
			QVERIFY(preview.picture(PartPreview::Symbol)->pixmap().isNull());
			preview.resize(600, 160);
			QVERIFY(!preview.grab().isNull());
		}

		/// A reader which falls down does not take the program with it
		void aReaderThatFailsIsSaid()
		{
			if (!CabinetStep::available()) QSKIP("without OpenCASCADE");
			CabinetStep::setCacheFolder(m_dir.filePath(QStringLiteral("step2")));
			CabinetStep::setReader(m_dir.filePath(QStringLiteral("no-such-program.exe")));
			const CabinetStep::Model model = CabinetStep::read("ISO-10303-21; no model");
			CabinetStep::setReader(QString());
			QVERIFY(!model.ok);
		}
};

QET_APP_TEST_MAIN(tst_partsdefaults)
#include "tst_partsdefaults.moc"
