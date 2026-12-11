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
#include "diagram.h"
#include "factory/elementfactory.h"
#include "projectversions.h"
#include "properties/projectlanguages.h"
#include "qetapp.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/independenttextitem.h"
#include "qetgraphicsitem/terminal.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "titleblockproperties.h"

#include <QDateTime>
#include <QDomDocument>
#include <QFile>
#include <QRegularExpression>
#include <QTranslator>

/**
	Set version (Brandon, 2026-11-27): the first version is where the
	changes start; the next ones add a sheet with the devices added,
	removed or rewired, never the ones only moved.
*/
class tst_projectversions : public QObject
{
	Q_OBJECT

	int m_made = 0;

	Element *place(Diagram *diagram, const QString &label, const QPointF &pos)
	{
		const QString name = QStringLiteral("device%1").arg(++m_made);
		const QString xml = QStringLiteral(
				"<definition type=\"element\" link_type=\"simple\" "
				"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
				"<uuid uuid=\"%1\"/>"
				"<names><name lang=\"en\">Test</name></names>"
				"<description><rect x=\"-10\" y=\"-10\" width=\"20\" height=\"20\" "
				"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
				"<terminal x=\"-10\" y=\"-20\" orientation=\"n\" name=\"1\" uuid=\"%2\"/>"
				"<terminal x=\"-10\" y=\"20\" orientation=\"s\" name=\"2\" uuid=\"%3\"/>"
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
		if (state || !element) {
			delete element;
			return nullptr;
		}
		diagram->addItem(element);
		element->setPos(pos);
		DiagramContext information = element->elementInformations();
		information.addValue(QETInformation::ELMT_LABEL, label);
		information.addValue(QETInformation::ELMT_DESCRIPTION, label == QLatin1String("-K1")
							 ? QStringLiteral("Contactor") : QString());
		element->setElementInformations(information);
		return element;
	}

	static Terminal *terminal(Element *element, const QString &name)
	{
		for (Terminal *terminal : element->terminals()) {
			if (terminal->name() == name) return terminal;
		}
		return nullptr;
	}

		/// The texts of @p sheet, one a line, from the top
	static QStringList sheetLines(Diagram *sheet)
	{
		QMultiMap<qreal, QString> lines;
		for (QGraphicsItem *item : sheet->items()) {
			if (auto *independent = dynamic_cast<IndependentTextItem *>(item))
				lines.insert(independent->pos().y(), independent->toPlainText());
		}
		return lines.values();
	}

	static QString sheetText(Diagram *sheet)
	{
		return sheetLines(sheet).join(QLatin1Char('\n'));
	}

private slots:
	void initTestCase()
	{
		QETProject::setBackupEnabled(false);
	}

	void theChangesOfEachVersion()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		Element *supply = place(folio, QStringLiteral("-X1"), {200, 60});
		Element *contactor = place(folio, QStringLiteral("-K1"), {200, 200});
		Element *motor = place(folio, QStringLiteral("-M1"), {200, 400});
		QVERIFY(supply && contactor && motor);
		folio->addItem(new Conductor(terminal(supply, QStringLiteral("2")), terminal(contactor, QStringLiteral("1"))));
		folio->addItem(new Conductor(terminal(contactor, QStringLiteral("2")), terminal(motor, QStringLiteral("1"))));
		const int folios = project.diagrams().size();

			//Version 1: no sheet
		QVERIFY(ProjectVersions::setVersion(&project).isEmpty());
		QCOMPARE(project.versionHistory().current(), 1);
		QCOMPARE(project.diagrams().size(), folios);
		QCOMPARE(project.projectProperties().value(QStringLiteral("project_version")).toString(),
				 QStringLiteral("1"));
		QVERIFY(project.versionHistory().last.value(QStringLiteral("-K1")).wiring
				.contains(QStringLiteral("1 → -X1:2")));

			//Nothing but a move: version 2 says so
		contactor->setPos(400, 200);
		motor->setPos(400, 400);
		QList<Diagram *> sheets = ProjectVersions::setVersion(&project);
		QCOMPARE(sheets.size(), 1);
		QCOMPARE(sheets.first()->title(), QStringLiteral("Changes of version 2"));
		QString text = sheetText(sheets.first());
		QVERIFY2(text.contains(QStringLiteral("No device was added, removed or rewired.")), qPrintable(text));

			//-M1 rewired to the supply, -H1 added, the contactor gone
		Element *lamp = place(folio, QStringLiteral("-H1"), {600, 200});
		QVERIFY(lamp);
		folio->addItem(new Conductor(terminal(supply, QStringLiteral("1")), terminal(lamp, QStringLiteral("1"))));
		for (Conductor *wire : contactor->conductors()) delete wire;
		delete contactor;
		folio->addItem(new Conductor(terminal(supply, QStringLiteral("2")), terminal(motor, QStringLiteral("1"))));
		sheets = ProjectVersions::setVersion(&project);
		QCOMPARE(sheets.size(), 1);
		text = sheetText(sheets.first());
		QVERIFY2(text.contains(QStringLiteral("Changes from version 2 to version 3")), qPrintable(text));
		QVERIFY2(text.contains(QStringLiteral("Devices added (1)\n  -H1")), qPrintable(text));
		QVERIFY2(text.contains(QStringLiteral("Devices removed (1)\n  -K1   Contactor")), qPrintable(text));
		QVERIFY2(text.contains(QStringLiteral("Wiring changed")), qPrintable(text));
		QVERIFY2(text.contains(QStringLiteral("− 1 → -K1:2")), qPrintable(text));
		QVERIFY2(text.contains(QStringLiteral("+ 1 → -X1:2")), qPrintable(text));
		QCOMPARE(project.versionHistory().current(), 3);

			//The revision index of the title block is the version: a number
			//typed in goes on from it, on every folio
		TitleBlockProperties defaults = project.defaultTitleBlockProperties();
		QCOMPARE(defaults.indexrev, QStringLiteral("3"));
		QCOMPARE(folio->border_and_titleblock.exportTitleBlock().indexrev, QStringLiteral("3"));
		defaults.indexrev = QStringLiteral("7");
		project.setDefaultTitleBlockProperties(defaults);
		sheets = ProjectVersions::setVersion(&project);
		QCOMPARE(sheets.size(), 1);
		QCOMPARE(sheets.first()->title(), QStringLiteral("Changes of version 8"));
		QCOMPARE(project.versionHistory().current(), 8);
		QCOMPARE(project.defaultTitleBlockProperties().indexrev, QStringLiteral("8"));
		QCOMPARE(sheets.first()->border_and_titleblock.exportTitleBlock().indexrev, QStringLiteral("8"));
			//No number there: 1
		defaults = project.defaultTitleBlockProperties();
		defaults.indexrev = QStringLiteral("A");
		project.setDefaultTitleBlockProperties(defaults);
		ProjectVersions::setVersion(&project);
		QCOMPARE(project.defaultTitleBlockProperties().indexrev, QStringLiteral("1"));

			//Kept with the project
		QDomDocument document;
		const QDomElement saved = ProjectVersions::toXml(project.versionHistory(), document);
		const ProjectVersions::History read = ProjectVersions::fromXml(saved);
		QVERIFY(read == project.versionHistory());
		QCOMPARE(read.versions.size(), 5);
	}
	void theSheetsAreTranslated()
	{
		QTranslator spanish;
			//The .qm files of the build, next to the program
		const QString built = QCoreApplication::applicationDirPath() + QStringLiteral("/../../lang");
		if (!QFile::exists(QETApp::languagesPath() + QStringLiteral("/qet_es.qm"))
				&& QFile::exists(built + QStringLiteral("/qet_es.qm")))
			QETApp::overrideLangDir(built);
		if (!spanish.load(QStringLiteral("qet_es"), QETApp::languagesPath()))
			QSKIP("no qet_es.qm next to the tests");
		auto es = [&spanish](const char *key, int n = -1) {
			QString text = spanish.translate("ProjectVersions", key, nullptr, n);
			if (n >= 0) text.replace(QStringLiteral("%n"), QString::number(n));
			return text;
		};
		if (es("Devices added (%n)", 2).isEmpty() || es("Changes of version %1").isEmpty())
			QSKIP("qet_es.qm without the words of the versions yet");

		QETProject project;
		Diagram *folio = project.addNewDiagram();
		Element *supply = place(folio, QStringLiteral("-X1"), {200, 60});
		QVERIFY(supply);
		ProjectLanguages languages;
		QVERIFY(languages.addLanguage(QStringLiteral("es")));
			//A translation the user wrote stays
		languages.addPhrase(QStringLiteral("No device was added, removed or rewired."));
		languages.setTranslation(QStringLiteral("No device was added, removed or rewired."),
								 QStringLiteral("es"), QStringLiteral("Nada cambió"));
		project.setLanguages(languages);

		QVERIFY(ProjectVersions::setVersion(&project).isEmpty());
		QList<Diagram *> sheets = ProjectVersions::setVersion(&project);
		QCOMPARE(sheets.size(), 1);
		QStringList lines = sheetLines(sheets.first());
			//In the source language, a text a line, the date without words
		QCOMPARE(lines.value(0), QStringLiteral("Changes from version 1 to version 2"));
		QVERIFY2(QDateTime::fromString(lines.value(1), QStringLiteral("yyyy-MM-dd HH:mm")).isValid(), qPrintable(lines.value(1)));
		QCOMPARE(lines.value(2), QStringLiteral("No device was added, removed or rewired."));
		QCOMPARE(project.languages().translation(lines.value(2), QStringLiteral("es")),
				 QStringLiteral("Nada cambió"));

			//Shown in Spanish: phrases with their numbers, and the title
		languages = project.languages();
		languages.setActiveLanguage(QStringLiteral("es"));
		project.setLanguages(languages);
		QString expected = spanish.translate("ProjectVersions", "Changes from version %1 to version %2");
		QCOMPARE(project.languages().translate(lines.value(0)), expected.arg(1).arg(2));
		QCOMPARE(project.languages().translate(sheets.first()->border_and_titleblock.exportTitleBlock().title),
				 es("Changes of version %1").arg(2));

			//Two devices added: the plural
		place(folio, QStringLiteral("-H1"), {400, 200});
		place(folio, QStringLiteral("-H2"), {500, 200});
		sheets = ProjectVersions::setVersion(&project);
		QCOMPARE(sheets.size(), 1);
		lines = sheetLines(sheets.first());
		QVERIFY2(lines.contains(QStringLiteral("Devices added (2)")), qPrintable(lines.join(QLatin1Char('|'))));
		QCOMPARE(project.languages().translate(QStringLiteral("Devices added (2)")),
				 es("Devices added (%n)", 2));

			//A language added later: Collect texts fills it in
		languages = project.languages();
		QVERIFY(languages.addLanguage(QStringLiteral("de")));
		QTranslator german;
		const bool has_german = german.load(QStringLiteral("qet_de"), QETApp::languagesPath())
				&& !german.translate("ProjectVersions", "Devices added (%n)", nullptr, 2).isEmpty();
		const int filled = ProjectVersions::fillTranslations(languages);
		if (has_german) {
			QVERIFY(filled > 0);
			QCOMPARE(languages.translation(QStringLiteral("Devices added (2)"), QStringLiteral("de")),
					 german.translate("ProjectVersions", "Devices added (%n)", nullptr, 2)
					 .replace(QStringLiteral("%n"), QStringLiteral("2")));
		}
			//The user's words, again, kept
		QCOMPARE(languages.translation(QStringLiteral("No device was added, removed or rewired."),
									   QStringLiteral("es")), QStringLiteral("Nada cambió"));
	}

	void aWireLineKeepsItsText()
	{
		ProjectLanguages languages;
		QVERIFY(languages.addLanguage(QStringLiteral("es")));
		const QString line = QStringLiteral("      + 1 → -X1:2");
		languages.addPhrase(line);
		if (!languages.phrases().contains(line)) QSKIP("a wire line is no phrase");
		ProjectVersions::fillTranslations(languages);
		QCOMPARE(languages.translation(line, QStringLiteral("es")), line);
	}

	void withoutLanguagesAsBefore()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		QVERIFY(place(folio, QStringLiteral("-X1"), {200, 60}));
		ProjectVersions::setVersion(&project);
		const QList<Diagram *> sheets = ProjectVersions::setVersion(&project);
		QCOMPARE(sheets.size(), 1);
		QCOMPARE(sheetLines(sheets.first()).value(2),
				 QCoreApplication::translate("ProjectVersions", "No device was added, removed or rewired."));
		QCOMPARE(project.languages().phrases(), QStringList());
	}
};

QET_APP_TEST_MAIN(tst_projectversions)
#include "tst_projectversions.moc"
