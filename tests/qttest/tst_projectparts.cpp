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
#include "partsdb/partssyncdialog.h"
#include "partsdb/projectparts.h"
#include "qetgraphicsitem/element.h"
#include "qetproject.h"
#include "qetresult.h"

#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUndoStack>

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
	   step of undo.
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
};

QET_APP_TEST_MAIN(tst_projectparts)

#include "tst_projectparts.moc"
