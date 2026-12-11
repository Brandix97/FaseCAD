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
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "busbar/busbars.h"
#include "busbar/busbarnavigator.h"
#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "qetapptest.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetmessagebox.h"
#include "qetproject.h"

#include <QApplication>
#include <QDialog>
#include <QComboBox>
#include <QDomDocument>
#include <QTreeWidget>
#include <QUndoStack>
#include <QTimer>
#include <QFile>
#include <QTemporaryDir>

/**
	The busbar navigator (Brandon, 2026-12-08): the busbars, phases and
	taps of a project; rename and part on every tap, one step of undo.
*/
class tst_busbarnavigator : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	int m_position = 0;

	Element *place(Diagram *diagram, const QString &name)
	{
		auto *collection = diagram->project()->embeddedElementCollection();
		if (!collection->exist("import/" + name + ".elmt")) {
			const QString path = QStringLiteral(QET_ELEMENTS_DIR "/10_electric/"
												"05_iec_60617_cuadros/11_conexiones/%1.elmt").arg(name);
			QFile file(path);
			QDomDocument definition;
			if (!file.open(QIODevice::ReadOnly) || !definition.setContent(&file)) {
				return nullptr;
			}
			if (!collection->addElementDefinition("import", name,
												  definition.documentElement())) {
				return nullptr;
			}
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
				ElementsLocation("embed://import/" + name + ".elmt", diagram->project()),
				nullptr, &state);
		if (state || !element) {
			return nullptr;
		}
		diagram->addItem(element);
		element->setPos(100 + 100 * (m_position % 6), 150 + 100 * (m_position / 6));
		++m_position;
		return element;
	}

	Element *tap(Diagram *diagram, const QString &busbar, const QString &phase)
	{
		Element *element = place(diagram, QStringLiteral("derivacion_embarrado"));
		if (element) {
			name(element, busbar, phase);
		}
		return element;
	}

	static void name(Element *tap, const QString &busbar, const QString &phase)
	{
		DiagramContext information = tap->elementInformations();
		information.addValue(QStringLiteral("label"), busbar);
		information.addValue(Busbars::phaseInfo(), phase);
		tap->setElementInformations(information);
	}

	static Conductor *wire(Terminal *a, Terminal *b)
	{
		auto *conductor = new Conductor(a, b);
		a->diagram()->addItem(conductor);
		return conductor;
	}

		/// The terminal of the tap going down
	static Terminal *down(Element *tap)
	{
		for (Terminal *terminal : tap->terminals()) {
			if (terminal->name() == QLatin1String("3")) {
				return terminal;
			}
		}
		return nullptr;
	}

	static void label(Element *device, const QString &text)
	{
		DiagramContext information = device->elementInformations();
		information.addValue(QStringLiteral("label"), text);
		device->setElementInformations(information);
	}

	static QString labelOf(Element *element)
	{
		return element->elementInformations().value(QStringLiteral("label")).toString();
	}

	private slots:
		void initTestCase()
		{
			QVERIFY(m_dir.isValid());
			QETProject::setBackupEnabled(false);
			QET::QetMessageBox::setNonInteractive(true);
			Busbars::setAskOnPlacement(false);
		}

		void theTreeRenameAndPart()
		{
			QETProject project;
			Diagram *first = project.addNewDiagram();
			Diagram *second = project.addNewDiagram();
			Element *a = tap(first, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *b = tap(second, QStringLiteral("-XE1"), QStringLiteral("L2"));
			Element *c = tap(second, QStringLiteral("-XE2"), QStringLiteral("L1"));
			Element *q1 = place(first, QStringLiteral("borne"));
			QVERIFY(a && b && c && q1);
			label(q1, QStringLiteral("-Q1"));
			wire(down(a), q1->terminals().first());
			project.dataBase()->updateDB();

			BusbarNavigator navigator(&project, nullptr);
			auto *tree = navigator.findChild<QTreeWidget *>(QStringLiteral("busbar_tree"));
			QVERIFY(tree);
			QCOMPARE(tree->topLevelItemCount(), 2);
			QTreeWidgetItem *xe1 = tree->topLevelItem(0);
			QCOMPARE(xe1->text(0), QStringLiteral("-XE1"));
			QCOMPARE(xe1->childCount(), 2);
			QCOMPARE(xe1->child(0)->text(0), QStringLiteral("L1"));
			QCOMPARE(xe1->child(0)->childCount(), 1);
			QCOMPARE(xe1->child(0)->child(0)->text(1), QStringLiteral("-Q1"));
			QCOMPARE(xe1->child(1)->text(0), QStringLiteral("L2"));

				//Renamed: every tap, one step of undo
			navigator.selectBusbar(QStringLiteral("-XE1"));
			const int steps = project.undoStack()->count();
			QVERIFY(!navigator.renameProblem(QStringLiteral("-XE2")).isEmpty());
			QVERIFY(!navigator.renameProblem(QStringLiteral("  ")).isEmpty());
			QVERIFY(navigator.renameProblem(QStringLiteral("-XE7")).isEmpty());
			QVERIFY(!navigator.rename(QStringLiteral("-XE2")));	//taken
			QVERIFY(navigator.rename(QStringLiteral("-XE7")));
			QCOMPARE(project.undoStack()->count(), steps + 1);
			QCOMPARE(labelOf(a), QStringLiteral("-XE7"));
			QCOMPARE(labelOf(b), QStringLiteral("-XE7"));
			QCOMPARE(labelOf(c), QStringLiteral("-XE2"));
			QCOMPARE(navigator.currentBusbar(), QStringLiteral("-XE7"));
			project.undoStack()->undo();
			QCOMPARE(labelOf(a), QStringLiteral("-XE1"));
			QCOMPARE(labelOf(b), QStringLiteral("-XE1"));

				//The part: on every tap, one step
			QVERIFY(Busbars::setBusbarPart(&project, QStringLiteral("-XE1"),
										   QStringLiteral("Acme"), QStringLiteral("CU-30x10")));
			QCOMPARE(project.undoStack()->count(), steps + 1);
			QCOMPARE(Busbars::busbarPart(&project, QStringLiteral("-XE1")),
					 qMakePair(QStringLiteral("Acme"), QStringLiteral("CU-30x10")));
			QCOMPARE(b->elementInformations().value(Busbars::partInfo()).toString(),
					 QStringLiteral("Acme	CU-30x10"));
			QVERIFY(c->elementInformations().value(Busbars::partInfo()).toString().isEmpty());
			QCOMPARE(Busbars::nextBusbarName(&project), QStringLiteral("-XE3"));
		}

		void renamingBuildsOnlyTheFoliosOfTheBusbar()
		{
			const QString path = m_dir.filePath(QStringLiteral("lazy.qet"));
			{
				QETProject project;
				QList<Diagram *> folios;
				for (int i = 0; i < 3; ++i) {
					folios << project.addNewDiagram();
				}
				QVERIFY(tap(folios[0], QStringLiteral("-XE1"), QStringLiteral("L1")));
				QVERIFY(tap(folios[1], QStringLiteral("-XE1"), QStringLiteral("L2")));
				QVERIFY(tap(folios[2], QStringLiteral("-XE2"), QStringLiteral("L1")));
				QFile file(path);
				QVERIFY(file.open(QIODevice::WriteOnly));
				file.write(project.toXml().toByteArray());
			}
			QETProject reopened(path);
			const QList<Diagram *> folios = reopened.folios();
			QVERIFY2(!folios[0]->isLoaded() && !folios[1]->isLoaded() && !folios[2]->isLoaded(),
					 "the fixture must exercise lazy folios");
				//Read without building anything
			QCOMPARE(Busbars::taps(&reopened).size(), 3);
			QCOMPARE(Busbars::busbarNames(&reopened),
					 (QStringList{QStringLiteral("-XE1"), QStringLiteral("-XE2")}));
			QVERIFY(!folios[0]->isLoaded());
			QVERIFY(Busbars::renameBusbar(&reopened, QStringLiteral("-XE1"), QStringLiteral("-XE9")));
			QVERIFY(folios[0]->isLoaded());
			QVERIFY(folios[1]->isLoaded());
			QVERIFY(!folios[2]->isLoaded());
			QCOMPARE(Busbars::busbarTaps(&reopened, QStringLiteral("-XE9")).size(), 2);
		}
};

QET_APP_TEST_MAIN(tst_busbarnavigator)
#include "tst_busbarnavigator.moc"
