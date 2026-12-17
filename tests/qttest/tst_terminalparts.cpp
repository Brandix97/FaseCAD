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
#include "qetapptest.h"
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "TerminalStrip/physicalterminal.h"
#include "TerminalStrip/realterminal.h"
#include "TerminalStrip/terminalstrip.h"
#include "cabinet/cabinet3d.h"
#include "cabinet/cabinet3dview.h"
#include "cabinet/cabinetitem.h"
#include "cabinet/cabinetstep.h"
#include "cabinet/cabinetterminalrow.h"
#include "cabinet/dxfreader.h"
#include "cabinet/steppose.h"
#include "diagram.h"
#include "diagramevent/diagrameventaddcabinetitem.h"
#include "factory/elementfactory.h"
#include "partsdb/partcategories.h"
#include "partsdb/partsdatabase.h"
#include "partsdb/partsdefaults.h"
#include "partsdb/partslinks.h"
#include "partsdb/terminalparts.h"
#include "partsdb/terminalpartsdialog.h"
#include "qetgraphicsitem/independenttextitem.h"
#include "qetgraphicsitem/terminalelement.h"
#include "qetproject.h"
#include "terminals/faseterminal.h"

#include <QGraphicsSceneMouseEvent>
#include <QFile>
#include <QImage>
#include <QLineEdit>
#include <QTableWidget>
#include <QLocale>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUndoStack>

/**
	The default terminal blocks (Brandon, 2026-12-14): the parts by
	section and colour, and of 2, 3 and 4 levels; the part a terminal gets
	placed and grouped into levels; the end bracket and the terminals of a
	strip in a row on a cabinet folio.
*/
class tst_terminalparts : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	int m_made = 0;

	TerminalElement *place(Diagram *diagram)
	{
		const QString name = QStringLiteral("terminal%1").arg(++m_made);
		const QString xml = QStringLiteral(
				"<definition type=\"element\" link_type=\"terminal\" "
				"width=\"20\" height=\"40\" hotspot_x=\"10\" hotspot_y=\"20\">"
				"<uuid uuid=\"%1\"/>"
				"<names><name lang=\"en\">Test terminal</name></names>"
				"<kindInformations><kindInformation name=\"type\">generic</kindInformation>"
				"</kindInformations>"
				"<description><circle x=\"-3\" y=\"-3\" diameter=\"6\" antialias=\"true\" "
				"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
				"<terminal x=\"0\" y=\"-20\" orientation=\"n\" uuid=\"%2\"/>"
				"<terminal x=\"0\" y=\"20\" orientation=\"s\" uuid=\"%3\"/>"
				"</description></definition>")
				.arg(QUuid::createUuid().toString(), QUuid::createUuid().toString(),
					 QUuid::createUuid().toString());
		QDomDocument definition;
		if (!definition.setContent(xml)
			|| !diagram->project()->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import"), name, definition.documentElement())) {
			return nullptr;
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
					ElementsLocation(QStringLiteral("embed://import/%1.elmt").arg(name),
									 diagram->project()),
					nullptr, &state);
		auto *terminal = qobject_cast<TerminalElement *>(element);
		if (state || !terminal) {
			delete element;
			return nullptr;
		}
		diagram->addItem(terminal);
		terminal->setPos(100 + 40 * m_made, 200);
		return terminal;
	}

	static QString orderOf(const Element *element)
	{
		const QList<PartsLinks::Link> links = PartsLinks::decode(
					element->elementInformations().value(PartsLinks::infoKey()).toString());
		return links.size() == 1 ? links.first().order_number : QString();
	}

	static void setOrder(Element *element, const QString &order)
	{
		DiagramContext info = element->elementInformations();
		info.addValue(PartsLinks::infoKey(),
					  PartsLinks::encode({{QStringLiteral("Acme"), order, 1}}));
		element->setElementInformations(info);
	}

	static QString spec(const QString &code)
	{
		for (const FaseTerminal::ColorChoice &choice : FaseTerminal::colorChoices())
			if (choice.code == code) return choice.spec;
		return QString();
	}

	static void setTerminal(Element *element, const QString &section, const QString &code)
	{
		DiagramContext info = element->elementInformations();
		info.addValue(RealTerminal::sectionInfoKey(), section);
		info.addValue(RealTerminal::colorInfoKey(), spec(code));
		element->setElementInformations(info);
	}


	private slots:
		void initTestCase()
		{
			QETProject::setBackupEnabled(false);
			const QString path = m_dir.filePath(QStringLiteral("parts.sqlite"));
			{
				PartsDatabase database;
				QString error;
				QVERIFY2(database.open(path, &error), qPrintable(error));
				PartsDefaults::addCategories(database);
				PartsDefaults::addTerminalBlocks(database);
			}
			PartsDatabase::setConfiguredPath(path);
			PartsDatabase::setEnabled(true);
		}

		void theTerminalBlocksComeOnce()
		{
			PartsDatabase database;
			QVERIFY(database.open(m_dir.filePath(QStringLiteral("parts.sqlite"))));
			auto count = [&database]() {
				int found = 0;
				for (const Part &each : database.parts())
					if (each.order_number.startsWith(QLatin1String("EX-TB-"))) ++found;
				return found;
			};
				//5 sections in 6 colours, 3 numbers of levels in grey, and
				//the end bracket
			QCOMPARE(count(), 5 * 6 + 3 + 1);
			const int categories = database.categoryList().size();
			PartsDefaults::addTerminalBlocks(database);
			QCOMPARE(count(), 34);
			for (const QString &colour : {"GY", "BU", "GNYE", "RD", "BK", "BG"})
				QVERIFY2(database.findPart(QStringLiteral("FaseCAD"),
										   QStringLiteral("EX-TB-10-") + colour) > 0, qPrintable(colour));
			const Part beige = *database.part(database.findPart(
						QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-16-BG")));
			QVERIFY(beige.technical_data.contains(qMakePair(QStringLiteral("Colour"),
															QStringLiteral("Beige"))));
			QCOMPARE(database.categoryList().size(), categories);

			const Part four = *database.part(database.findPart(
						QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-4-BU")));
			QCOMPARE(PartCategoryPath::leaf(four.category), QStringLiteral("4 mm²"));
			QVERIFY(PartCategoryIcons::isBusbarCategory(database, four.category) == false);
			const Part levels = *database.part(database.findPart(
						QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-3L-GY")));
			bool icon = false;
			for (const PartCategory &category : database.categoryList())
				if (category.name == levels.category)
					icon = category.icon == PartCategoryIcons::builtinData(QStringLiteral("terminal_block_3l"));
			QVERIFY2(icon, qPrintable(levels.category));
				//Under the 2.5 mm² ones (Brandon, 2026-12-16)
			QCOMPARE(PartCategoryPath::leaf(PartCategoryPath::parent(levels.category)),
					 QLocale().toString(2.5) + QStringLiteral(" mm²"));
			QVERIFY(qAbs(levels.height.value_or(0) - 102.2) < 0.1);
			QCOMPARE(levels.depth.value_or(0), 56.45);
			QVERIFY(levels.technical_data.contains(qMakePair(QStringLiteral("Colour"),
															 QStringLiteral("Grey"))));

				//Each with its picture, its DXF and, when models can be
				//made, its model
			for (const Part &each : database.parts()) {
				if (!each.order_number.startsWith(QLatin1String("EX-TB-"))) continue;
				bool image = false, dxf = false, step = false;
				for (const PartFile &file : database.files(each.id)) {
					if (file.kind == PartFileKind::Image)
						image = !QImage::fromData(database.fileContent(file.id)).isNull();
					if (file.kind == PartFileKind::Dxf)
						dxf = DxfReader::read(database.fileContent(file.id)).ok;
					if (file.kind == PartFileKind::Step) step = true;
				}
				QVERIFY2(image && dxf, qPrintable(each.order_number));
				if (CabinetStep::available()) QVERIFY2(step, qPrintable(each.order_number));
			}

				//The drawn ones: their own drawing and model, named after
				//the part alone
			const qint64 blue = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-4-BU"));
			QByteArray step;
			bool drawn = false;
			for (const PartFile &file : database.files(blue)) {
				if (file.kind == PartFileKind::Step) {
					QCOMPARE(file.file_name, QStringLiteral("tb-4-bu.step"));
					step = database.fileContent(file.id);
				}
				if (file.kind == PartFileKind::Dxf) {
					QCOMPARE(file.file_name, QStringLiteral("tb-4.dxf"));
					drawn = DxfReader::read(database.fileContent(file.id)).ok;
				}
			}
			QVERIFY(drawn);
			QVERIFY(!step.isEmpty());
			const QRegularExpression named(QStringLiteral("PRODUCT\\('([^']*)','([^']*)'"));
			int products = 0;
			for (auto match = named.globalMatch(QString::fromLatin1(step)) ; match.hasNext() ; ++products) {
				const QRegularExpressionMatch one = match.next();
				QCOMPARE(one.captured(1), QStringLiteral("EX-TB-4-BU"));
				QCOMPARE(one.captured(2), QStringLiteral("EX-TB-4-BU"));
			}
			QVERIFY(products > 0);
			QVERIFY(step.contains("FILE_NAME('tb-4-bu.step'"));
			if (CabinetStep::available()) {
				const CabinetStep::Model model = CabinetStep::read(step);
				QVERIFY2(model.ok, qPrintable(model.error));
				QVERIFY(model.max.x() > model.min.x());
			}
				//2.5 mm² grey and the end bracket drawn too; 16 mm² and
				//the levels made of their measures
			auto modelOf = [&database](const QString &order) {
				for (const PartFile &file : database.files(database.findPart(QStringLiteral("FaseCAD"), order)))
					if (file.kind == PartFileKind::Step) return file.file_name;
				return QString();
			};
			QCOMPARE(modelOf(QStringLiteral("EX-TB-2.5-GY")), QStringLiteral("tb-2.5-gy.step"));
			QCOMPARE(modelOf(QStringLiteral("EX-TB-END")), QStringLiteral("tb-end.step"));
			if (CabinetStep::available()) {
				QCOMPARE(modelOf(QStringLiteral("EX-TB-16-BG")), QStringLiteral("example-tb-16-bg.stp"));
				QCOMPARE(modelOf(QStringLiteral("EX-TB-3L-GY")), QStringLiteral("tb-3l-gy.step"));
			}
			const qint64 grey = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2.5-GY"));
			QVERIFY(qAbs(database.part(grey)->width.value_or(0) - 5.2) < 0.3);
		}

			/// A database made before 2026-12-16: the categories of
			/// several levels at the top and blue and green-yellow ones;
			/// the categories go under the 2.5 mm², the parts FaseCAD put
			/// go, one the user changed stays
		void anOldDatabaseGetsTheLevelsUnder25()
		{
			PartsDatabase database;
			QString error;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("levels.sqlite")), &error),
					 qPrintable(error));
			PartsDefaults::addCategories(database);
			PartsDefaults::addTerminalBlocks(database);
				//The old layout: each category of levels at the top
			const QByteArray icon2 = PartCategoryIcons::builtinData(QStringLiteral("terminal_block_2l"));
			QString two;
			for (const PartCategory &category : database.categoryList())
				if (category.icon == icon2) two = category.name;
			QVERIFY(!two.isEmpty());
			QVERIFY(database.renameCategory(two, PartCategoryPath::leaf(two)));
			two = PartCategoryPath::leaf(two);
			//Blue and green-yellow as FaseCAD put them then
		for (const QString &code : {QStringLiteral("BU"), QStringLiteral("GNYE")}) {
			Part old;
			old.manufacturer = QStringLiteral("FaseCAD");
			old.order_number = QStringLiteral("EX-TB-2L-") + code;
			old.description = QStringLiteral("2-level terminal block, %1 mm², %2")
					.arg(QLocale().toString(2.5), code == QLatin1String("BU") ? QStringLiteral("Blue")
																			 : QStringLiteral("Green-yellow"));
			old.model = QStringLiteral("TB 2.5 2L ") + code;
			old.voltage = QStringLiteral("500 V");
			old.current = QStringLiteral("24 A");
			old.code_letter = QStringLiteral("XDA");
			old.section = QStringLiteral("2,5 mm²");
			old.category = two;
			old.width = 5.2;
			old.height = 60;
			old.depth = 50;
			const qint64 id = database.addPart(old);
			QVERIFY(id > 0);
			database.addFile(id, PartFileKind::Dxf, QStringLiteral("example-tb-2l-") + code.toLower()
							 + QStringLiteral(".dxf"), QByteArray("0\nEOF\n"));
		}
			const qint64 changed = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2L-GNYE"));
			Part edited = *database.part(changed);
			edited.voltage = QStringLiteral("400 V");
			QVERIFY(database.updatePart(edited));
			QVERIFY(database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2L-BU")) > 0);

				//The grey one with files made of its measures, as before
			const qint64 grey_id = database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2L-GY"));
			for (const PartFile &file : database.files(grey_id)) database.removeFile(file.id);
			database.addFile(grey_id, PartFileKind::Dxf, QStringLiteral("example-tb-2l-gy.dxf"), QByteArray("0\nEOF\n"));
			database.addFile(grey_id, PartFileKind::Image, QStringLiteral("own.png"), QByteArray("x"));
			PartsDefaults::moveLevelTerminalBlocks(database);
			QVERIFY(database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2L-BU")) <= 0);
				//Its drawn files in place of the made one; the user's stays
			QStringList names;
			for (const PartFile &file : database.files(grey_id)) names << file.file_name;
			QVERIFY2(names.contains(QStringLiteral("tb-2l.dxf")), qPrintable(names.join(',')));
			QVERIFY(names.contains(QStringLiteral("own.png")));
			QVERIFY(!names.contains(QStringLiteral("example-tb-2l-gy.dxf")));
			QVERIFY(qAbs(database.part(grey_id)->height.value_or(0) - 68.15) < 0.1);
			QVERIFY(database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2L-GNYE")) > 0);
			const Part grey = *database.part(database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2L-GY")));
			QCOMPARE(PartCategoryPath::leaf(PartCategoryPath::parent(grey.category)), QLocale().toString(2.5) + QStringLiteral(" mm²"));
			bool icon = false;
			for (const PartCategory &category : database.categoryList())
				if (category.name == grey.category) icon = category.icon == icon2;
			QVERIFY(icon);
				//Once there, nothing moves again
			PartsDefaults::moveLevelTerminalBlocks(database);
			QCOMPARE(database.part(database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-2L-GY")))->category,
					 grey.category);
		}

			/// A database with the parts made of their measures: their
			/// files become the drawn ones, those the user put stay, and
			/// the colours come where their section is
		void anOldDatabaseGetsTheDrawnFiles()
		{
			PartsDatabase database;
			QVERIFY(database.open(m_dir.filePath(QStringLiteral("old.sqlite"))));
			PartsDefaults::addCategories(database);
			QString parent;
			for (const PartCategory &category : database.categoryList())
				if (category.icon == PartCategoryIcons::builtinData(QStringLiteral("terminal_block")))
					parent = category.name;
			QVERIFY(!parent.isEmpty());
			const QString six = PartCategoryPath::join({parent, QStringLiteral("%1 mm²").arg(QLocale().toString(6))});
			QVERIFY(database.addCategory(six));
			Part old;
			old.manufacturer = QStringLiteral("FaseCAD");
			old.order_number = QStringLiteral("EX-TB-6-BU");
			old.category = six;
			old.width = 8.2;
			old.height = 52;
			const qint64 id = database.addPart(old);
			QVERIFY(id > 0);
			QVERIFY(database.addFile(id, PartFileKind::Image, QStringLiteral("example-tb-6-bu.png"), "old") > 0);
			QVERIFY(database.addFile(id, PartFileKind::Dxf, QStringLiteral("example-tb-6-bu.dxf"), "old") > 0);
			QVERIFY(database.addFile(id, PartFileKind::Step, QStringLiteral("my-own.step"), "mine") > 0);

			PartsDefaults::updateTerminalBlocks(database);
			QStringList names;
			for (const PartFile &file : database.files(id)) names << file.file_name;
			names.sort();
			QCOMPARE(names, QStringList({QStringLiteral("my-own.step"), QStringLiteral("tb-6-bu.png"),
										 QStringLiteral("tb-6.dxf")}));
			QFile drawing(QStringLiteral(":/parts-examples/terminals/tb-6.dxf"));
			QVERIFY(drawing.open(QIODevice::ReadOnly));
			const qreal width = DxfReader::read(drawing.readAll()).path.boundingRect().width();
			QVERIFY(qAbs(database.part(id)->width.value_or(0) - width) < 0.001);
			QVERIFY(database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-6-RD")) > 0);
			QVERIFY(database.findPart(QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-10-RD")) <= 0);
		}

			/// Every model of a terminal block stands 5 mm into the plate:
			/// the made ones, and the old ones once, unless set by hand
		void theModelsSitOnTheRail()
		{
			PartsDatabase database;
			QVERIFY(database.open(m_dir.filePath(QStringLiteral("parts.sqlite"))));
			int models = 0;
			for (const Part &each : database.parts()) {
				if (!each.order_number.startsWith(QLatin1String("EX-TB-"))) continue;
				for (const PartFile &file : database.files(each.id)) {
					if (file.kind != PartFileKind::Step) continue;
					++models;
					const StepPose pose = StepPose::fromString(database.stepPose(file.id));
					QVERIFY2(pose.set, qPrintable(each.order_number));
					QCOMPARE(pose.axis(0), 1);
					QCOMPARE(pose.axis(1), 2);
					QCOMPARE(pose.move, QVector3D(0, 0, -5));
				}
			}
			QVERIFY(models >= 34);

			PartsDatabase old;
			QVERIFY(old.open(m_dir.filePath(QStringLiteral("posed.sqlite"))));
			Part part;
			part.manufacturer = QStringLiteral("FaseCAD");
			part.order_number = QStringLiteral("EX-TB-4-GY");
			const qint64 id = old.addPart(part);
			const qint64 unset = old.addFile(id, PartFileKind::Step, QStringLiteral("a.step"), "a");
			const qint64 mine = old.addFile(id, PartFileKind::Step, QStringLiteral("b.step"), "b");
			QVERIFY(unset > 0 && mine > 0);
			QVERIFY(old.setStepPose(mine, QStringLiteral("1 2 0 0 3")));
			Part other;
			other.manufacturer = QStringLiteral("Someone");
			other.order_number = QStringLiteral("EX-TB-4-GY");
			const qint64 theirs = old.addFile(old.addPart(other), PartFileKind::Step,
											  QStringLiteral("c.step"), "c");
			PartsDefaults::poseTerminalBlocks(old);
			QCOMPARE(old.stepPose(unset), PartsDefaults::terminalPose());
			QCOMPARE(old.stepPose(mine), QStringLiteral("1 2 0 0 3"));
			QCOMPARE(old.stepPose(theirs), QString());
		}

		void theDefaultOfASectionAndColour()
		{
			auto order = [](const QString &section, const QString &code, int levels) {
				return TerminalParts::defaultFor(section, spec(code), levels).order_number;
			};
			QCOMPARE(order(QStringLiteral("4"), QStringLiteral("BU"), 1), QStringLiteral("EX-TB-4-BU"));
			QCOMPARE(order(QStringLiteral("2,5"), QStringLiteral("BG"), 1), QStringLiteral("EX-TB-2.5-BG"));
			QCOMPARE(order(QStringLiteral("16"), QStringLiteral("GNYE"), 1), QStringLiteral("EX-TB-16-GNYE"));
				//No section, or one not in the table: 2.5 mm²; no colour: grey
			QCOMPARE(order(QString(), QStringLiteral("RD"), 1), QStringLiteral("EX-TB-2.5-RD"));
			QCOMPARE(order(QStringLiteral("35"), QStringLiteral("BK"), 1), QStringLiteral("EX-TB-2.5-BK"));
			QCOMPARE(order(QStringLiteral("6"), QString(), 1), QStringLiteral("EX-TB-6-GY"));
				//Several levels: 2.5 mm², grey only
			QCOMPARE(order(QStringLiteral("10"), QStringLiteral("BU"), 2), QStringLiteral("EX-TB-2L-GY"));
			QCOMPARE(order(QStringLiteral("2.5"), QStringLiteral("RD"), 3), QStringLiteral("EX-TB-3L-GY"));
			QCOMPARE(order(QString(), QStringLiteral("GNYE"), 4), QStringLiteral("EX-TB-4L-GY"));
		}

		void aPlacedTerminalGetsTheDefault()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			TerminalElement *a = place(folio);
			TerminalElement *b = place(folio);
			TerminalElement *plain = place(folio);
			QVERIFY(a && b && plain);
			setTerminal(a, QStringLiteral("6"), QStringLiteral("BK"));
			setOrder(b, QStringLiteral("BY-HAND"));
			auto *undo = new QUndoCommand();
			TerminalParts::giveDefault(a, undo);
			TerminalParts::giveDefault(b, undo);
			TerminalParts::giveDefault(plain, undo);
			project.undoStack()->push(undo);
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-6-BK"));
			QCOMPARE(orderOf(b), QStringLiteral("BY-HAND"));
			QCOMPARE(orderOf(plain), QStringLiteral("EX-TB-2.5-GY"));
				//The plain one shows 2.5 mm² and grey
			QCOMPARE(plain->elementInformations().value(RealTerminal::sectionInfoKey()).toString(),
					 QStringLiteral("2.5"));
			QCOMPARE(FaseTerminal::colorCode(plain->elementInformations()
					 .value(RealTerminal::colorInfoKey()).toString()), QStringLiteral("GY"));
				//The one chosen by hand gets nothing
			QVERIFY(b->elementInformations().value(RealTerminal::sectionInfoKey()).toString().isEmpty());
			project.undoStack()->undo();
			QCOMPARE(orderOf(a), QString());

				//Another one chosen in the settings
			TerminalParts::setDefaultPart(QStringLiteral("6"), QStringLiteral("BK"),
										  QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-10-BK"));
			undo = new QUndoCommand();
			TerminalParts::giveDefault(a, undo);
			project.undoStack()->push(undo);
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-10-BK"));
			TerminalParts::setDefaultPart(QStringLiteral("6"), QStringLiteral("BK"),
										  QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-6-BK"));
		}

		void aNewColourOrSectionChangesThePart()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			TerminalElement *a = place(folio);
			TerminalElement *b = place(folio);
			QVERIFY(a && b);
			auto *undo = new QUndoCommand();
			TerminalParts::giveDefault(a, undo);
			project.undoStack()->push(undo);
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-2.5-GY"));
			setOrder(b, QStringLiteral("BY-HAND"));

				//Red, 10 mm², from the Terminal tab: one step
			FaseTerminal::Settings settings = FaseTerminal::settingsOf(a);
			settings.strip = QStringLiteral("X5");
			settings.number = QStringLiteral("1");
			settings.color = spec(QStringLiteral("RD"));
			settings.section = QStringLiteral("10");
			project.undoStack()->push(new FaseTerminal::ChangeCommand(a, settings));
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-10-RD"));
			project.undoStack()->undo();
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-2.5-GY"));
			project.undoStack()->redo();
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-10-RD"));

				//The one chosen by hand stays
			settings = FaseTerminal::settingsOf(b);
			settings.strip = QStringLiteral("X5");
			settings.number = QStringLiteral("2");
			settings.color = spec(QStringLiteral("BU"));
			project.undoStack()->push(new FaseTerminal::ChangeCommand(b, settings));
			QCOMPARE(orderOf(b), QStringLiteral("BY-HAND"));

				//The information edited as the strip editor does
			DiagramContext info = a->elementInformations();
			info.addValue(RealTerminal::colorInfoKey(), spec(QStringLiteral("BG")));
			QVERIFY(TerminalParts::updateInfo(info, 1));
			QCOMPARE(PartsLinks::decode(info.value(PartsLinks::infoKey()).toString())
					 .first().order_number, QStringLiteral("EX-TB-10-BG"));
		}

		void theLevelsGetTheirDefault()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			TerminalElement *a = place(folio);
			TerminalElement *b = place(folio);
			TerminalElement *c = place(folio);
			QVERIFY(a && b && c);
			setTerminal(a, QStringLiteral("4"), QStringLiteral("BU"));
			setOrder(c, QStringLiteral("BY-HAND"));
			auto *undo = new QUndoCommand();
			TerminalParts::giveDefault(a, undo);
			project.undoStack()->push(undo);
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-4-BU"));
			TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), QStringLiteral("X1"));
			QVERIFY(strip->addTerminal(a) && strip->addTerminal(b) && strip->addTerminal(c));
			QVERIFY(strip->groupTerminals(a->realTerminal()->physicalTerminal(),
										  {b->realTerminal(), c->realTerminal()}));
			QCOMPARE(TerminalParts::levelsOf(a), 3);

			undo = new QUndoCommand();
			TerminalParts::applyDefaults({a, b, c}, undo);
			project.undoStack()->push(undo);
				//Grey of 3 levels for a blue one and for b without colour, the
				//one chosen by hand stays
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-3L-GY"));
			QCOMPARE(orderOf(b), QStringLiteral("EX-TB-3L-GY"));
			QCOMPARE(orderOf(c), QStringLiteral("BY-HAND"));

			undo = new QUndoCommand();
			TerminalParts::applyDefaults({a, b}, undo, 1);
			project.undoStack()->push(undo);
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-4-BU"));
			project.undoStack()->undo();
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-3L-GY"));
		}

		void theDialogShowsTheTable()
		{
			TerminalPartsDialog dialog;
			QTableWidget *table = dialog.table();
			QCOMPARE(table->rowCount(), 8);
			QCOMPARE(table->columnCount(), 6);
			const int four = int(TerminalParts::rows().indexOf(QStringLiteral("4")));
			const int blue = int(TerminalParts::colours().indexOf(QStringLiteral("BU")));
			const int red = int(TerminalParts::colours().indexOf(QStringLiteral("RD")));
			const int two_levels = int(TerminalParts::rows().indexOf(QStringLiteral("2L")));
			QCOMPARE(table->item(four, blue)->text(), QStringLiteral("EX-TB-4-BU"));
			QVERIFY(table->item(four, red)->flags() & Qt::ItemIsEnabled);
			QCOMPARE(table->item(two_levels, red)->flags(), Qt::NoItemFlags);
			QCOMPARE(table->item(two_levels, blue)->flags(), Qt::NoItemFlags);
			QCOMPARE(table->item(two_levels, 0)->text(), QStringLiteral("EX-TB-2L-GY"));
			auto *bracket = dialog.findChild<QLineEdit *>(QStringLiteral("end_bracket"));
			QVERIFY(bracket && bracket->text().contains(QLatin1String("END")));

			PartsPlacement::Key key;
			key.manufacturer = QStringLiteral("FaseCAD");
			key.order_number = QStringLiteral("EX-TB-6-BU");
			dialog.setPart(QStringLiteral("4"), QStringLiteral("BU"), key);
			QCOMPARE(table->item(four, blue)->text(), QStringLiteral("EX-TB-6-BU"));
			dialog.save();
			QCOMPARE(TerminalParts::defaultPart(QStringLiteral("4"), QStringLiteral("BU")).order_number,
					 QStringLiteral("EX-TB-6-BU"));
			TerminalParts::setDefaultPart(QStringLiteral("4"), QStringLiteral("BU"),
										  QStringLiteral("FaseCAD"), QStringLiteral("EX-TB-4-BU"));
		}

		void aStripGoesInARow()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			TerminalElement *a = place(folio);
			TerminalElement *b = place(folio);
			TerminalElement *c = place(folio);
			QVERIFY(a && b && c);
			TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), QStringLiteral("-X1"));
			QVERIFY(strip->addTerminal(a) && strip->addTerminal(b) && strip->addTerminal(c));
			QVERIFY(strip->groupTerminals(b->realTerminal()->physicalTerminal(), {c->realTerminal()}));

				//The end bracket, then a, then b and c as one block of two
				//levels, side by side, their middles on one line
			const CabinetTerminalRow::Row row = CabinetTerminalRow::of(strip);
			QCOMPARE(row.items.size(), 3);
			QCOMPARE(row.positions.size(), 3);
				//The strip without its dash, on every drawing; the part
				//each is drawn of, the terminals without one listed
			QCOMPARE(row.name, QStringLiteral("X1"));
			for (const CabinetItem::Properties &item : row.items)
				QCOMPARE(item.row, QStringLiteral("X1"));
			QVERIFY(row.items.at(1).parts.contains(QLatin1String("EX-TB-2.5-GY")));
			QVERIFY(row.items.at(2).parts.contains(QLatin1String("EX-TB-2L-GY")));
			QCOMPARE(row.without_part.size(), 3);
			QVERIFY(row.items.at(0).parts.contains(QLatin1String("EX-TB-END")));
			QVERIFY(row.items.at(0).device.isNull());
			QCOMPARE(row.items.at(1).device, a->uuid());
			QVERIFY(row.items.at(2).device == b->uuid() || row.items.at(2).device == c->uuid());
				//The end bracket and a with their drawings, b and c with
				//the 2 levels of 68.15 mm high (drawing)
			const qreal bracket = row.items.at(0).length;
			const qreal single = row.items.at(1).length;
			QFile end(QStringLiteral(":/parts-examples/terminals/tb-end.dxf"));
			QVERIFY(end.open(QIODevice::ReadOnly));
			QVERIFY(qAbs(bracket - DxfReader::read(end.readAll()).path.boundingRect().width()) < 0.01);
			QVERIFY(single > 4.5 && single < 6);
			QVERIFY(qAbs(row.items.at(2).width - 68.15) < 0.1);
			QVERIFY(qAbs(row.positions.at(1).x() - bracket) < 0.01);
			QVERIFY(qAbs(row.positions.at(2).x() - bracket - single) < 0.01);
			const qreal height = qMax(qMax(row.items.at(0).width, row.items.at(1).width), row.items.at(2).width);
			QVERIFY(qAbs(row.positions.at(0).y() - (height - row.items.at(0).width) / 2) < 0.01);
			QVERIFY(qAbs(row.positions.at(1).y() - (height - row.items.at(1).width) / 2) < 0.01);
			QVERIFY(qAbs(row.outline.length - bracket - single - row.items.at(2).length) < 0.01);

				//Put down on a cabinet folio with one click, one step of undo
			Diagram *cabinet = project.addNewCabinetDiagram();
			auto *tool = new DiagramEventAddCabinetItem(cabinet, row.outline);
			QList<Element *> without = row.without_part;
			tool->setRow(row.items, row.positions, QStringLiteral("Insert the terminal strip X1"),
						 row.name, [without](QUndoCommand *undo) {
				TerminalParts::applyDefaults(without, undo);
			});
			QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
			move.setScenePos(QPointF(200, 200));
			tool->mouseMoveEvent(&move);
			QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
			press.setScenePos(QPointF(200, 200));
			press.setButton(Qt::LeftButton);
			press.setButtons(Qt::LeftButton);
			tool->mousePressEvent(&press);
			delete tool;
			auto drawings = [cabinet]() {
				QList<CabinetItem *> found;
				for (QGraphicsItem *item : cabinet->items())
					if (auto *part = qgraphicsitem_cast<CabinetItem *>(item))
						if (part->properties().kind == CabinetItem::Kind::Drawing) found << part;
				std::sort(found.begin(), found.end(), [](CabinetItem *x, CabinetItem *y) {
					return x->pos().x() < y->pos().x();
				});
				return found;
			};
			const QList<CabinetItem *> placed = drawings();
			QCOMPARE(placed.size(), 3);
			const qreal pixels = placed.first()->pixelsPerMm();
			QVERIFY(qAbs(placed.at(1)->pos().x() - placed.at(0)->pos().x() - bracket * pixels) < 0.01);
			QVERIFY(qAbs(placed.at(2)->pos().x() - placed.at(1)->pos().x() - single * pixels) < 0.01);
			QVERIFY(placed.at(0)->properties().parts.contains(QLatin1String("EX-TB-END")));
				//No label of its own on a terminal; the strip once, in
				//the middle of the row
			for (CabinetItem *item : placed)
				QVERIFY(item->deviceLabelRect(QFont()).isNull());
			QCOMPARE(placed.at(1)->properties().device, a->uuid());
			QList<IndependentTextItem *> texts;
			for (QGraphicsItem *item : cabinet->items())
				if (auto *text = dynamic_cast<IndependentTextItem *>(item)) texts << text;
			QCOMPARE(texts.size(), 1);
			QCOMPARE(texts.first()->toPlainText(), QStringLiteral("X1"));
			QRectF whole;
			for (CabinetItem *item : placed) whole |= item->sceneRect();
			QVERIFY((texts.first()->sceneBoundingRect().center() - whole.center()).manhattanLength() < 2);
				//The terminals got their parts in the same step
			QCOMPARE(orderOf(a), QStringLiteral("EX-TB-2.5-GY"));
			QCOMPARE(orderOf(b), QStringLiteral("EX-TB-2L-GY"));
			QCOMPARE(orderOf(c), QStringLiteral("EX-TB-2L-GY"));

				//In 3D: each of its model, the strip written once, the end
				//bracket named by its part
			const QList<Cabinet3d::Solid> solids = Cabinet3d::solidsOf(cabinet, true);
			int devices = 0;
			for (const Cabinet3d::Solid &solid : solids) {
				if (solid.kind != Cabinet3d::Solid::Kind::Device) continue;
				++devices;
				QCOMPARE(solid.row, QStringLiteral("X1"));
				QVERIFY2(solid.name != QLatin1String("tb-end"), qPrintable(solid.name));
				if (CabinetStep::available()) QVERIFY2(!solid.step.isEmpty(), qPrintable(solid.name));
					//5 mm into the plate, over the rail
				QVERIFY(solid.pose.set);
				QCOMPARE(solid.pose.move.z(), -5.0f);
				CabinetStep::Model model;
				model.min = QVector3D(0, 0, 0);
				model.max = QVector3D(solid.max.x() - solid.min.x(),
									  solid.max.y() - solid.min.y(), 35);
				Cabinet3d::Solid automatic = solid;
				automatic.pose = StepPose();
				const float placed = (CabinetStep::placement(model, solid) * model.min).z();
				const float before = (CabinetStep::placement(model, automatic) * model.min).z();
				QVERIFY2(qAbs(before - placed - 5) < 0.001, qPrintable(QString::number(before - placed)));
			}
			QCOMPARE(devices, 3);
			Cabinet3dView view;
			view.setSolids(solids);
			const QList<Cabinet3dView::Label> labels = view.deviceLabels();
			QCOMPARE(labels.size(), 1);
			QCOMPARE(labels.first().text, QStringLiteral("X1"));

			cabinet->undoStack().undo();
			QCOMPARE(drawings().size(), 0);
			QCOMPARE(orderOf(a), QString());
		}
};

QET_APP_TEST_MAIN(tst_terminalparts)
#include "tst_terminalparts.moc"
