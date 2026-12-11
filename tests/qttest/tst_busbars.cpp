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
#include <QTimer>
#include <QFile>
#include <QTemporaryDir>

/**
	The taps of a busbar (Brandon, 2026-12-06): every tap of one busbar
	and one phase is one potential, on any folio.
*/
class tst_busbars : public QObject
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

	private slots:
		void initTestCase()
		{
			QVERIFY(m_dir.isValid());
			QETProject::setBackupEnabled(false);
			QET::QetMessageBox::setNonInteractive(true);
			Busbars::setAskOnPlacement(false);
		}

		void theSymbolIsATapOfThreeJoinedTerminals()
		{
			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			Element *element = tap(diagram, QStringLiteral("-XE1"), QStringLiteral("L1"));
			QVERIFY(element);
			QVERIFY(Busbars::isTap(element));
			QCOMPARE(element->terminals().size(), 3);
			QVERIFY(down(element));
			QCOMPARE(Busbars::key(element), QStringLiteral("-XE1:L1"));
			QCOMPARE(relatedPotentialTerminal(down(element)).size(), 2);
				//-XE1:L1 on the folio
			QStringList texts;
			for (DynamicElementTextItem *text : element->dynamicTextItems()) {
				texts << text->toPlainText();
			}
			QVERIFY2(texts.contains(QStringLiteral("-XE1:L1")), qPrintable(texts.join('|')));
		}

		void oneBusbarAndPhaseIsOnePotentialOnAnyFolio()
		{
			QETProject project;
			Diagram *first = project.addNewDiagram();
			Diagram *second = project.addNewDiagram();
			Element *a = tap(first, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *b = tap(second, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *c = tap(second, QStringLiteral("-XE1"), QStringLiteral("L2"));
			Element *device1 = place(first, QStringLiteral("borne"));
			Element *device2 = place(second, QStringLiteral("borne"));
			Element *device3 = place(second, QStringLiteral("borne"));
			QVERIFY(a && b && c && device1 && device2 && device3);
			Conductor *w1 = wire(down(a), device1->terminals().first());
			Conductor *w2 = wire(down(b), device2->terminals().first());
			Conductor *w3 = wire(down(c), device3->terminals().first());

			QVERIFY(w1->relatedPotentialConductors().contains(w2));
			QVERIFY(!w1->relatedPotentialConductors().contains(w3));
				//Within its folio only: not the tap of the other folio
			QVERIFY(!w1->relatedPotentialConductors(false).contains(w2));

				//Renamed: apart
			name(b, QStringLiteral("-XE2"), QStringLiteral("L1"));
			QVERIFY(!w1->relatedPotentialConductors().contains(w2));
			QCOMPARE(Busbars::busbarNames(&project),
					 (QStringList{QStringLiteral("-XE1"), QStringLiteral("-XE2")}));
				//Another phase of the same busbar: with that phase
			name(b, QStringLiteral("-XE1"), QStringLiteral("L2"));
			QVERIFY(w3->relatedPotentialConductors().contains(w2));
			QVERIFY(!w1->relatedPotentialConductors().contains(w2));
		}

		void thePhaseIsInCapitals()
		{
				//Reviewer, 2026-12-07: "l1" is "L1"
			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			Element *a = tap(diagram, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *b = tap(diagram, QStringLiteral("-XE1"), QStringLiteral("l1"));
			QVERIFY(a && b);
			QCOMPARE(Busbars::key(b), QStringLiteral("-XE1:L1"));
			QVERIFY(relatedPotentialTerminal(down(a)).contains(down(b)));
			Busbars::applyChoice(b, {QStringLiteral("-XE1"), QStringLiteral("l2")});
			QCOMPARE(b->elementInformations().value(Busbars::phaseInfo()).toString(),
					 QStringLiteral("L2"));
		}

		void theLastBusbarOnlyWhenTheProjectHasIt()
		{
			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			Element *a = tap(diagram, QStringLiteral("-XE1"), QStringLiteral("L1"));
			QVERIFY(a);
			Busbars::TapChoice choice;
				//Nothing chosen yet in this run: a new busbar
			QVERIFY(Busbars::chooseTap(a, diagram, nullptr, &choice));
			QCOMPARE(choice.busbar, QStringLiteral("-XE2"));
			QCOMPARE(choice.phase, QStringLiteral("L1"));
				//-XE2 is in no project yet: offered new again, -XE2
			QVERIFY(Busbars::chooseTap(a, diagram, nullptr, &choice));
			QCOMPARE(choice.busbar, QStringLiteral("-XE2"));
				//Now the project has it, with its phase: offered again
			Element *b = tap(diagram, QStringLiteral("-XE2"), QStringLiteral("L3"));
			QVERIFY(b);
			Busbars::setAskOnPlacement(true);
			QTimer::singleShot(0, []() {
				auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
				if (dialog) {
					auto *phase = dialog->findChild<QComboBox *>(QStringLiteral("phase_cb"));
					phase->setCurrentText(QStringLiteral("l3"));
					dialog->accept();
				}
			});
			QVERIFY(Busbars::chooseTap(a, diagram, nullptr, &choice));
			QCOMPARE(choice.busbar, QStringLiteral("-XE2"));
			QCOMPARE(choice.phase, QStringLiteral("L3"));
				//Cancelled: nothing is placed
			QTimer::singleShot(0, []() {
				if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
					dialog->reject();
			});
			QVERIFY(!Busbars::chooseTap(a, diagram, nullptr, &choice));
			Busbars::setAskOnPlacement(false);
		}

		void onlyTheFoliosHoldingTheTapAreBuilt()
		{
				//Manager, 2026-12-06: with folios not built yet, only those
				//holding a tap of the busbar and phase are built
			const QString path = m_dir.filePath(QStringLiteral("lazy.qet"));
			{
				QETProject project;
				QList<Diagram *> folios;
				for (int i = 0; i < 4; ++i) {
					folios << project.addNewDiagram();
				}
				QVERIFY(tap(folios[0], QStringLiteral("-XE1"), QStringLiteral("L1")));
				QVERIFY(tap(folios[1], QStringLiteral("-XE1"), QStringLiteral("L1")));
				QVERIFY(place(folios[2], QStringLiteral("borne")));
				QVERIFY(tap(folios[3], QStringLiteral("-XE1"), QStringLiteral("L2")));
				QFile file(path);
				QVERIFY(file.open(QIODevice::WriteOnly));
				file.write(project.toXml().toByteArray());
			}
			QETProject reopened(path);
			QCOMPARE(reopened.state(), QETProject::Ok);
			const QList<Diagram *> folios = reopened.folios();
			QCOMPARE(folios.size(), 4);
			reopened.buildFolios({folios[0]});
			QVERIFY(folios[0]->isLoaded());
			QVERIFY2(!folios[1]->isLoaded() && !folios[2]->isLoaded()
					 && !folios[3]->isLoaded(),
					 "the fixture must exercise lazy folios");

			Element *first = nullptr;
			for (QGraphicsItem *item : folios[0]->items()) {
				if (auto *element = qgraphicsitem_cast<Element *>(item)) {
					first = element;
				}
			}
			QVERIFY(first);
			QCOMPARE(relatedPotentialTerminal(down(first)).size(), 2 + 3);
			QVERIFY(folios[1]->isLoaded());
			QVERIFY(!folios[2]->isLoaded());
			QVERIFY(!folios[3]->isLoaded());
				//The busbars are read from the database: nothing built
			QCOMPARE(Busbars::busbarNames(&reopened), QStringList{QStringLiteral("-XE1")});
			QVERIFY(!folios[2]->isLoaded());
			QVERIFY(!folios[3]->isLoaded());
		}
};

QET_APP_TEST_MAIN(tst_busbars)
#include "tst_busbars.moc"
