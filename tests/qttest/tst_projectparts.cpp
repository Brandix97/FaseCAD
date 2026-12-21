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

#include "devicenaming.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "partsdb/partsbom.h"
#include "partsdb/partsdatabase.h"
#include "partsdb/partsdbsymbols.h"
#include "partsdb/partssyncdialog.h"
#include "partsdb/partssymbolfiles.h"
#include "partsdb/projectparts.h"
#include "qetgraphicsitem/element.h"
#include "qetproject.h"
#include "qetresult.h"
#include "qetapp.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QUuid>

/**
	The parts a project uses, kept in the project (Brandon, 2026-12-14):

	 - a save copies them from the parts database, accessories with them,
	   in each format (.edrw, .edrwz, .edrwdb);
	 - opened against an empty parts database, the project still reads
	   them: data, files, 3D model and its pose, accessories, the bill of
	   materials, the code letter of its devices;
	 - the parts database wins over a copy when it has the part;
	 - a project using no part of the database saves as it did, and
	   saving twice writes the same file;
	 - the sync copies parts either way, the copy into the project one
	   step of undo;
	 - the symbols of a part travel with its copy, into a database whose
	   computer has not them, and "copy all" either way.
	Only temporary parts databases: never the user's.
*/
class tst_projectparts : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	int m_count = 0;

	QString newPath(const QString &name)
	{
		return m_dir.filePath(QStringLiteral("%1-%2").arg(++m_count).arg(name));
	}

		/// A parts database at @p path with a contactor, its file, its
		/// 3D model and its accessory; made the parts database in use
	static void makeDatabase(const QString &path, const QString &description)
	{
		PartsDatabase database;
		QString error;
		QVERIFY2(database.open(path, &error), qPrintable(error));
		Part accessory;
		accessory.manufacturer = QStringLiteral("ACME");
		accessory.order_number = QStringLiteral("ACC-1");
		accessory.description = QStringLiteral("Auxiliary contact");
		const qint64 accessory_id = database.addPart(accessory, &error);
		QVERIFY2(accessory_id > 0, qPrintable(error));
		Part part;
		part.manufacturer = QStringLiteral("ACME");
		part.order_number = QStringLiteral("K-100");
		part.description = description;
		part.code_letter = QStringLiteral("Q");
		part.accessories = {{accessory_id, 2}};
		const qint64 id = database.addPart(part, &error);
		QVERIFY2(id > 0, qPrintable(error));
		QVERIFY2(database.addFile(id, PartFileKind::Dxf, QStringLiteral("k100.dxf"),
								  QByteArrayLiteral("0\nSECTION\n0\nEOF\n"), &error) > 0,
				 qPrintable(error));
		const qint64 step = database.addFile(id, PartFileKind::Step, QStringLiteral("k100.step"),
											 QByteArrayLiteral("ISO-10303-21;\nEND-ISO-10303-21;\n"),
											 &error);
		QVERIFY2(step > 0, qPrintable(error));
		QVERIFY2(database.setStepPose(step, QStringLiteral("x+z"), &error), qPrintable(error));
	}

	static void useDatabase(const QString &path)
	{
		PartsDatabase::setUseServer(false);
		PartsDatabase::setConfiguredPath(path);
		PartsDatabase::setEnabled(true);
	}

	Element *place(Diagram *diagram, const QString &name)
	{
		auto *collection = diagram->project()->embeddedElementCollection();
		if (!collection->exist("import/" + name + ".elmt")) {
			const QString path = QFileInfo(QStringLiteral(__FILE__)).absolutePath()
					+ QStringLiteral("/../../elements/10_electric/"
									 "05_iec_60617_cuadros/11_conexiones/%1.elmt").arg(name);
			QFile file(path);
			QDomDocument definition;
			if (!file.open(QIODevice::ReadOnly) || !definition.setContent(&file)) return nullptr;
			if (!collection->addElementDefinition("import", name, definition.documentElement()))
				return nullptr;
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
				ElementsLocation("embed://import/" + name + ".elmt", diagram->project()),
				nullptr, &state);
		if (state || !element) return nullptr;
		diagram->addItem(element);
		return element;
	}

		/// A project at @p path with a device of the contactor, saved
	bool saveProject(const QString &path)
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		Element *device = place(folio, QStringLiteral("borne"));
		if (!device) return false;
		DiagramContext information = device->elementInformations();
		information.addValue(QStringLiteral("label"), QStringLiteral("-Q1"));
		information.addValue(QStringLiteral("manufacturer"), QStringLiteral("ACME"));
		information.addValue(QStringLiteral("manufacturer_reference"), QStringLiteral("K-100"));
		device->setElementInformations(information);
		project.dataBase()->updateDB();
		project.setFilePath(path);
		const QETResult result = project.write();
		if (!result.isOk()) qWarning() << result.errorMessage();
		return result.isOk() && project.parts().copies().size() == 2;
	}

		/// A symbol definition named @p name
	static QByteArray symbolDefinition(const QString &name)
	{
		return QStringLiteral(
				"<definition type=\"element\" link_type=\"simple\" width=\"20\" height=\"40\" "
				"hotspot_x=\"10\" hotspot_y=\"20\"><uuid uuid=\"%1\"/>"
				"<names><name lang=\"en\">%2</name></names>"
				"<description><rect x=\"-5\" y=\"-10\" width=\"10\" height=\"20\" "
				"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
				"</description></definition>")
				.arg(QUuid::createUuid().toString(), name).toUtf8();
	}

		/// A project at @p path with a device of the part @p manufacturer
		/// @p reference, saved
	bool saveProjectWith(const QString &path, const QString &manufacturer,
						 const QString &reference)
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		Element *device = place(folio, QStringLiteral("borne"));
		if (!device) return false;
		DiagramContext information = device->elementInformations();
		information.addValue(QStringLiteral("label"), QStringLiteral("-S1"));
		information.addValue(QStringLiteral("manufacturer"), manufacturer);
		information.addValue(QStringLiteral("manufacturer_reference"), reference);
		device->setElementInformations(information);
		project.dataBase()->updateDB();
		project.setFilePath(path);
		return project.write().isOk();
	}

		/// A part with no order number, its files added in @p files order
	static qint64 addUnnumbered(PartsDatabase &database, const QStringList &files)
	{
		Part part;
		part.manufacturer = QStringLiteral("ACME");
		part.description = QStringLiteral("Selector 1 NO");
		const qint64 id = database.addPart(part);
		for (const QString &name : files) {
			const PartFileKind kind = name.endsWith(QLatin1String(".dxf")) ? PartFileKind::Dxf
					: name.endsWith(QLatin1String(".step")) ? PartFileKind::Step
															  : PartFileKind::Image;
			database.addFile(id, kind, name, name.toUtf8() + QByteArrayLiteral(" content"));
		}
		return id;
	}

private slots:
	void initTestCase()
	{
		QVERIFY(m_dir.isValid());
	}

	void cleanup()
	{
		PartsDatabase::setEnabled(false);
	}

	void openedAgainstAnEmptyDatabase_data()
	{
		QTest::addColumn<QString>("suffix");
		QTest::newRow("edrw") << QStringLiteral(".edrw");
		QTest::newRow("edrwz") << QStringLiteral(".edrwz");
		QTest::newRow("edrwdb") << QStringLiteral(".edrwdb");
	}

	void openedAgainstAnEmptyDatabase()
	{
		QFETCH(QString, suffix);
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Contactor 9 A"));
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project") + suffix);
		QVERIFY(saveProject(path));

			//Another computer: its parts database has none of them
		const QString empty = newPath(QStringLiteral("empty.sqlite"));
		{
			PartsDatabase database;
			QVERIFY(database.open(empty));
		}
		useDatabase(empty);
		QETProject project(path);
		QCOMPARE(project.state(), QETProject::Ok);
		QCOMPARE(project.parts().copies().size(), 2);

		PartsDatabase database;
		QVERIFY(database.openWithCopies());
		const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
		QVERIFY(PartsDatabase::isCopyId(id));
		const std::optional<Part> part = database.part(id);
		QVERIFY(part);
		QCOMPARE(part->description, QStringLiteral("Contactor 9 A"));
		QCOMPARE(part->accessories.size(), 1);
		const std::optional<Part> accessory = database.part(part->accessories.first().accessory_id);
		QVERIFY(accessory);
		QCOMPARE(accessory->order_number, QStringLiteral("ACC-1"));

		const QList<PartFile> files = database.files(id);
		QCOMPARE(files.size(), 2);
		bool step_seen = false;
		for (const PartFile &file : files) {
			QCOMPARE(database.fileOf(file.id).file_name, file.file_name);
			if (file.kind != PartFileKind::Step) continue;
			step_seen = true;
			QCOMPARE(database.fileContent(file.id),
					 QByteArrayLiteral("ISO-10303-21;\nEND-ISO-10303-21;\n"));
			QCOMPARE(database.stepPose(file.id), QStringLiteral("x+z"));
		}
		QVERIFY(step_seen);

			//What reads the parts of the devices
		QCOMPARE(DeviceNaming::partLetter(QStringLiteral("ACME"), QStringLiteral("K-100")),
				 QStringLiteral("Q"));
		const auto rows = PartsBom::rows(PartsBom::devices(&project), &database);
		QVERIFY(!rows.isEmpty());
		QCOMPARE(rows.first().value("order_number"), QStringLiteral("K-100"));
		QCOMPARE(rows.first().value("description"), QStringLiteral("Contactor 9 A"));

			//The project's own database is empty still
		PartsDatabase own;
		QVERIFY(own.open(empty));
		QCOMPARE(own.findPart(QStringLiteral("ACME"), QStringLiteral("K-100")), qint64(0));
	}

	void theDatabaseWins()
	{
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Contactor 9 A"));
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project.edrw"));
		QVERIFY(saveProject(path));

		const QString other = newPath(QStringLiteral("other.sqlite"));
		makeDatabase(other, QStringLiteral("Contactor 12 A"));
		useDatabase(other);
		QETProject project(path);
		PartsDatabase database;
		QVERIFY(database.openWithCopies());
		const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
		QVERIFY(id > 0 && !PartsDatabase::isCopyId(id));
		QCOMPARE(database.part(id)->description, QStringLiteral("Contactor 12 A"));
		QVERIFY(project.parts().takenFromCopies(&project, database).isEmpty());
	}

	void aProjectWithoutPartsSavesAsBefore()
	{
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Contactor 9 A"));
		useDatabase(first);
		const QString path = newPath(QStringLiteral("plain.edrw"));
		{
			QETProject project;
			project.addNewDiagram();
			project.setFilePath(path);
			QVERIFY(project.write().isOk());
			QVERIFY(project.parts().isEmpty());
		}
		QFile file(path);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QByteArray plain = file.readAll();
		file.close();
		QVERIFY(!plain.contains("<parts"));
			//Opened and saved again, with the parts database in use: the
			//same bytes
		{
			QETProject project(path);
			QCOMPARE(project.state(), QETProject::Ok);
			QVERIFY(project.write(true).isOk());
			QVERIFY(project.parts().isEmpty());
		}
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll(), plain);
		file.close();

			//With parts: saved again unchanged, the same file
		const QString with = newPath(QStringLiteral("with.edrw"));
		QVERIFY(saveProject(with));
		QFile saved(with);
		QVERIFY(saved.open(QIODevice::ReadOnly));
		const QByteArray once = saved.readAll();
		saved.close();
		QVERIFY(once.contains("<parts>"));
		{
			QETProject project(with);
			project.dataBase()->updateDB();
			project.setFilePath(with);
			QVERIFY(project.write(true).isOk());
		}
		QVERIFY(saved.open(QIODevice::ReadOnly));
		const QByteArray twice = saved.readAll();
		const int at = int(once.indexOf("<parts>"));
		QCOMPARE(twice.mid(twice.indexOf("<parts>"), 2000), once.mid(at, 2000));
	}

	void syncBothWays()
	{
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Contactor 9 A"));
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project.edrwz"));
		QVERIFY(saveProject(path));

		const QString empty = newPath(QStringLiteral("empty.sqlite"));
		useDatabase(empty);
		QETProject project(path);
		PartsDatabase database;
		QVERIFY(database.open(empty));
		QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 2);
		for (const PartsSync::Row &row : rows)
			QCOMPARE(int(row.state), int(PartsSync::State::NotInDatabase));
		QCOMPARE(project.parts().takenFromCopies(&project, database).size(), 2);

			//From the project into the database
		QVERIFY(PartsSync::apply(&project, database, rows,
								 {PartsSync::Direction::ToDatabase, PartsSync::Direction::ToDatabase}));
		const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
		QVERIFY(id > 0);
		QCOMPARE(database.files(id).size(), 2);
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
		QCOMPARE(project.undoStack()->count(), 0);

			//Changed in the database: from the database into the project
		Part part = *database.part(id);
		part.description = QStringLiteral("Contactor 9 A, 24 V coil");
		QVERIFY(database.updatePart(part));
		rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 1);
		QCOMPARE(int(rows.first().state), int(PartsSync::State::Different));
		QCOMPARE(rows.first().project_description, QStringLiteral("Contactor 9 A"));
		QCOMPARE(rows.first().database_description, QStringLiteral("Contactor 9 A, 24 V coil"));
		QVERIFY(PartsSync::apply(&project, database, rows, {PartsSync::Direction::ToProject}));
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
		QCOMPARE(project.undoStack()->count(), 1);

		project.undoStack()->undo();
		rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 1);
		QCOMPARE(rows.first().project_description, QStringLiteral("Contactor 9 A"));
		project.undoStack()->redo();
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
	}

	void aCategoryInAnotherLanguageIsInSync()
	{
			//The project's copy says "Disconnectors"; the database calls
			//it "Seccionadores" (Brandon, 2026-12-21)
		const QString first = newPath(QStringLiteral("lang-first.sqlite"));
		makeDatabase(first, QStringLiteral("Contactor 9 A"));
		{
			PartsDatabase source;
			QVERIFY(source.open(first));
			Part part = *source.part(source.findPart(QStringLiteral("ACME"),
													 QStringLiteral("K-100")));
			part.category = QStringLiteral("Disconnectors");
			QVERIFY(source.updatePart(part));
		}
		useDatabase(first);
		const QString path = newPath(QStringLiteral("lang.edrwz"));
		QVERIFY(saveProject(path));

		const QString mine = newPath(QStringLiteral("lang-mine.sqlite"));
		useDatabase(mine);
		QETProject project(path);
		PartsDatabase database;
		QString error;
		QVERIFY(database.open(mine));
		QVERIFY(database.addCategory(QStringLiteral("Seccionadores"), &error));
		QVERIFY(database.setCategoryTexts(QStringLiteral("Seccionadores"),
			{{QStringLiteral("en"), QStringLiteral("Disconnectors")}}, &error));
		const QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 2);
		QVERIFY(PartsSync::apply(&project, database, rows,
								 PartsSync::allTo(rows, PartsSync::Direction::ToDatabase)));
		const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
		QCOMPARE(database.part(id)->category, QStringLiteral("Seccionadores"));
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
	}

	void symbolsTravelWithTheCopies()
	{
			//A part with 3 symbols of the user's collection
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Contactor 9 A"));
		QMap<QString, QByteArray> symbols;
		{
			PartsDatabase database;
			QVERIFY(database.open(first));
			const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
			Part part = *database.part(id);
			for (const QString &name : {QStringLiteral("coil"), QStringLiteral("no"),
										QStringLiteral("nc")}) {
				const PartsArchive::SymbolFile symbol{name + QStringLiteral(".elmt"),
													  symbolDefinition(name)};
				const QString location = PartsSymbolFiles::write(symbol, part);
				QVERIFY(!location.isEmpty());
				part.symbols << location;
				symbols.insert(symbol.name, symbol.definition);
			}
			QVERIFY(database.updatePart(part));
		}
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project.edrwz"));
		QVERIFY(saveProject(path));

			//Another computer: its collection has not these symbols
		const QString imported = QETApp::customElementsDirN() + QLatin1Char('/')
				+ PartsSymbolFiles::importFolderName();
		QVERIFY(QDir(imported).removeRecursively());
		const QString empty = newPath(QStringLiteral("empty.sqlite"));
		useDatabase(empty);
		QETProject project(path);
		const auto copy = project.parts().copy(QStringLiteral("ACME"), QStringLiteral("K-100"));
		QVERIFY(copy);
		QCOMPARE(ProjectParts::contentOf(*copy)->symbols.size(), 3);

			//Copy all to the database: the symbols in its collection
		PartsDatabase database;
		QVERIFY(database.open(empty));
		QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 2);
		QList<PartsSync::Direction> all = PartsSync::allTo(rows, PartsSync::Direction::ToDatabase);
		QCOMPARE(PartsSync::overwritten(rows, all), 0);
		QStringList unread;
		QVERIFY(PartsSync::apply(&project, database, rows, all, nullptr, &unread));
		QVERIFY(unread.isEmpty());
		const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
		QVERIFY(id > 0);
		const QStringList locations = database.part(id)->symbols;
		QCOMPARE(locations.size(), 3);
			//The same definitions; a name taken there gets another one
		const auto normal = [](const QByteArray &definition) {
			QDomDocument document;
			document.setContent(definition);
			return document.toString();
		};
		QStringList expected, got;
		for (const QByteArray &definition : std::as_const(symbols)) expected << normal(definition);
		for (const QString &location : locations)
			got << normal(PartsSymbolFiles::read(location).definition);
		expected.sort();
		got.sort();
		QCOMPARE(got, expected);
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
		QCOMPARE(project.undoStack()->count(), 0);

			//Changed in the database: copy all to the project, one step
		Part part = *database.part(id);
		part.description = QStringLiteral("Contactor 9 A, 24 V coil");
		QVERIFY(database.updatePart(part));
		rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 1);
		all = PartsSync::allTo(rows, PartsSync::Direction::ToProject);
		QCOMPARE(PartsSync::overwritten(rows, all), 1);
		QVERIFY(PartsSync::apply(&project, database, rows, all, nullptr, &unread));
		QVERIFY(unread.isEmpty());
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
		QCOMPARE(project.undoStack()->count(), 1);
		auto content = ProjectParts::contentOf(
				*project.parts().copy(QStringLiteral("ACME"), QStringLiteral("K-100")));
		QCOMPARE(content->part.description, QStringLiteral("Contactor 9 A, 24 V coil"));
		QCOMPARE(content->symbols.size(), 3);

		project.undoStack()->undo();
		content = ProjectParts::contentOf(
				*project.parts().copy(QStringLiteral("ACME"), QStringLiteral("K-100")));
		QCOMPARE(content->part.description, QStringLiteral("Contactor 9 A"));
		QCOMPARE(content->symbols.size(), 3);
		QCOMPARE(PartsSync::rows(&project, database).size(), 1);
	}

	void aPartWithNoOrderNumberSyncs()
	{
			//A part with no order number: the project names it "#<id>"
		const QString first = newPath(QStringLiteral("first.sqlite"));
		qint64 id = 0;
		{
			PartsDatabase database;
			QVERIFY(database.open(first));
			id = addUnnumbered(database, {QStringLiteral("a.png"), QStringLiteral("b.step"),
										  QStringLiteral("c.dxf")});
			QVERIFY(id > 0);
		}
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project.edrwz"));
		const QString reference = PartsDatabase::orderKey(id, QString());
		QVERIFY(saveProjectWith(path, QStringLiteral("ACME"), reference));

			//The same computer: nothing to sync
		{
			QETProject project(path);
			QVERIFY(project.parts().copy(QStringLiteral("ACME"), reference));
			PartsDatabase database;
			QVERIFY(database.open(first));
			QVERIFY(PartsSync::rows(&project, database).isEmpty());
		}

			//Another computer, whose database has another part at that id
			//and lists the files otherwise
		const QString other = newPath(QStringLiteral("other.sqlite"));
		useDatabase(other);
		PartsDatabase database;
		QVERIFY(database.open(other));
		for (qint64 i = 0 ; i < id ; ++i) {
			Part filler;
			filler.manufacturer = QStringLiteral("ACME");
			filler.description = QStringLiteral("Something else %1").arg(i);
			QVERIFY(database.addPart(filler) > 0);
		}
		QETProject project(path);

			//Copy all to the database, twice: one part, nothing left
		for (int pass = 0 ; pass < 2 ; ++pass) {
			const QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
			QVERIFY(PartsSync::apply(&project, database, rows,
									 PartsSync::allTo(rows, PartsSync::Direction::ToDatabase)));
			QVERIFY2(PartsSync::rows(&project, database).isEmpty(), qPrintable(QString::number(pass)));
		}
		int selectors = 0;
		for (const qint64 part : database.unnumberedParts(QStringLiteral("ACME")))
			if (database.part(part)->description == QStringLiteral("Selector 1 NO")) ++selectors;
		QCOMPARE(selectors, 1);
			//Found in the database: no longer taken from the copy
		QVERIFY(project.parts().takenFromCopies(&project, database).isEmpty());

			//Changed there: copy all to the project, nothing left
		qint64 there = 0;
		for (const qint64 part : database.unnumberedParts(QStringLiteral("ACME")))
			if (database.part(part)->description == QStringLiteral("Selector 1 NO")) there = part;
		Part changed = *database.part(there);
		changed.notes = QStringLiteral("Changed");
		QVERIFY(database.updatePart(changed));
		const QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 1);
		QCOMPARE(int(rows.first().state), int(PartsSync::State::Different));
		QVERIFY(PartsSync::apply(&project, database, rows,
								 PartsSync::allTo(rows, PartsSync::Direction::ToProject)));
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
		QVERIFY(project.parts().copy(QStringLiteral("ACME"), reference));

			//Read from the copy as the project names it
		PartsDatabase empty;
		QVERIFY(empty.open(newPath(QStringLiteral("empty.sqlite"))));
		PartsDatabase::setEnabled(true);
		const auto copies = project.parts().database();
		QVERIFY(copies);
		QVERIFY(copies->findPart(QStringLiteral("ACME"), reference) > 0);
	}

	void twoSymbolsTheSameSync()
	{
			//A part naming two files with the same definition: one file
			//once put in another collection
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Inverter"));
		{
			PartsDatabase database;
			QVERIFY(database.open(first));
			const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
			Part part = *database.part(id);
			const QByteArray definition = symbolDefinition(QStringLiteral("drive"));
			for (const QString &name : {QStringLiteral("drive.elmt"), QStringLiteral("drive-copy.elmt")}) {
				const QString location = PartsSymbolFiles::write({name, definition}, part);
				QVERIFY(!location.isEmpty());
				part.symbols << location;
			}
			QCOMPARE(part.symbols.size(), 2);
			QVERIFY(database.updatePart(part));
		}
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project.edrwz"));
		QVERIFY(saveProject(path));
		QVERIFY(QDir(QETApp::customElementsDirN() + QLatin1Char('/')
					 + PartsSymbolFiles::importFolderName()).removeRecursively());

		const QString empty = newPath(QStringLiteral("empty.sqlite"));
		useDatabase(empty);
		QETProject project(path);
		PartsDatabase database;
		QVERIFY(database.open(empty));
		const QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
		QVERIFY(PartsSync::apply(&project, database, rows,
								 PartsSync::allTo(rows, PartsSync::Direction::ToDatabase)));
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
		QVERIFY(project.parts().takenFromCopies(&project, database).isEmpty());
	}


	void aSymbolOfTheDatabaseSyncs()
	{
			//A symbol kept in the parts database travels as it was written;
			//once in a collection it is read back through the DOM, written
			//otherwise: the same symbol (Brandon, 2026-12-15)
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Power supply"));
		{
			PartsDatabase database;
			QVERIFY(database.open(first));
			const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
			const QString name = QStringLiteral("supply.elmt");
			QVERIFY(database.addFile(id, PartFileKind::Symbol, name,
									 symbolDefinition(QStringLiteral("supply"))) > 0);
			Part part = *database.part(id);
			part.symbols << PartsDbSymbols::location(id, name);
			QVERIFY(database.updatePart(part));
		}
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project.edrwz"));
		QVERIFY(saveProject(path));

		const QString empty = newPath(QStringLiteral("empty.sqlite"));
		useDatabase(empty);
		QETProject project(path);
		QCOMPARE(ProjectParts::contentOf(*project.parts().copy(QStringLiteral("ACME"),
															   QStringLiteral("K-100")))->symbols.size(), 1);
		PartsDatabase database;
		QVERIFY(database.open(empty));
		const QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
		QVERIFY(PartsSync::apply(&project, database, rows,
								 PartsSync::allTo(rows, PartsSync::Direction::ToDatabase)));
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
	}

	void aPartWithNoSymbolReplacesOneWith()
	{
			//The project's part has no symbol; that of another database,
			//of the examples it got at its first start, has one: copied
			//into it, it has none (Brandon, 2026-12-15)
		const QString first = newPath(QStringLiteral("first.sqlite"));
		makeDatabase(first, QStringLiteral("Push button"));
		useDatabase(first);
		const QString path = newPath(QStringLiteral("project.edrwz"));
		QVERIFY(saveProject(path));

		const QString other = newPath(QStringLiteral("other.sqlite"));
		makeDatabase(other, QStringLiteral("Push button"));
		{
			PartsDatabase database;
			QVERIFY(database.open(other));
			const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
			Part part = *database.part(id);
			part.symbols << PartsSymbolFiles::write({QStringLiteral("button.elmt"),
													 symbolDefinition(QStringLiteral("button"))}, part);
			QVERIFY(database.updatePart(part));
		}
		useDatabase(other);
		QETProject project(path);
		PartsDatabase database;
		QVERIFY(database.open(other));
		QList<PartsSync::Row> rows = PartsSync::rows(&project, database);
		QCOMPARE(rows.size(), 1);
		QVERIFY(PartsSync::apply(&project, database, rows,
								 PartsSync::allTo(rows, PartsSync::Direction::ToDatabase)));
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
		const qint64 id = database.findPart(QStringLiteral("ACME"), QStringLiteral("K-100"));
		QVERIFY(database.part(id)->symbols.isEmpty());

			//A copy made before 1.7.9, without its symbols: compared and
			//copied without them, the part keeps its own
		Part part = *database.part(id);
		part.symbols << PartsSymbolFiles::write({QStringLiteral("button.elmt"),
												 symbolDefinition(QStringLiteral("button"))}, part);
		QVERIFY(database.updatePart(part));
		QList<ProjectParts::Copy> copies = project.parts().copies();
		for (ProjectParts::Copy &copy : copies) copy.with_symbols = false;
		project.parts().setCopies(copies);
		QVERIFY(PartsSync::rows(&project, database).isEmpty());
	}
};

QET_APP_TEST_MAIN(tst_projectparts)

#include "tst_projectparts.moc"
