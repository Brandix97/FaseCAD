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
#include "busbar/busbarsummary.h"
#include "cabinet/cabinetitem.h"
#include "dataBase/projectdatabase.h"
#include "dataBase/ui/summaryquerywidget.h"
#include "foliocontinuation.h"
#include "partsdb/partsbom.h"
#include "titleblockproperties.h"
#include "qetgraphicsitem/ViewItem/qetgraphicsheaderitem.h"
#include "qetgraphicsitem/ViewItem/projectdbmodel.h"
#include "qetgraphicsitem/ViewItem/qetgraphicstableitem.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "qetapptest.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetmessagebox.h"
#include "qetproject.h"

#include <QAbstractItemModel>
#include <QDomDocument>
#include <QImage>
#include <QPainter>
#include <QSet>
#include <QFile>
#include <QTemporaryDir>

/**
	The busbar summary, style table (Brandon, 2026-12-06): a row per tap,
	more folios when the rows do not fit.
*/
class tst_busbarsummary : public QObject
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

	static int shownRows(QetGraphicsTableItem *head)
	{
		int shown = 0;
		for (QetGraphicsTableItem *table = head ; table ; table = table->nextTable()) {
			shown += table->displayNRow();
		}
		return shown;
	}

	static void label(Element *device, const QString &text)
	{
		DiagramContext information = device->elementInformations();
		information.addValue(QStringLiteral("label"), text);
		device->setElementInformations(information);
	}

	private slots:
		void initTestCase()
		{
			QVERIFY(m_dir.isValid());
			QETProject::setBackupEnabled(false);
			QET::QetMessageBox::setNonInteractive(true);
			Busbars::setAskOnPlacement(false);
		}

		void aRowForEachTap()
		{
			QETProject project;
			Diagram *first = project.addNewDiagram();
			Diagram *second = project.addNewDiagram();
			Element *a = tap(first, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *b = tap(first, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *c = tap(second, QStringLiteral("-XE1"), QStringLiteral("L2"));
			Element *x1 = place(first, QStringLiteral("borne"));
			Element *x2 = place(second, QStringLiteral("borne"));
			QVERIFY(a && b && c && x1 && x2);
			label(x1, QStringLiteral("-X1"));
			label(x2, QStringLiteral("-X2"));
			wire(down(a), x1->terminals().first());
			wire(down(c), x2->terminals().first());
				//The bar from one tap to the next is no tap of a device
			wire(a->terminals().first(), b->terminals().first());

			const int folios = project.folios().size();
			Diagram *summary = BusbarSummary::create(&project);
			QVERIFY(summary);
			QCOMPARE(project.folios().size(), folios + 1);
			QCOMPARE(project.folios().last(), summary);
			QetGraphicsTableItem *head = BusbarSummary::headTable(&project);
			QVERIFY(head);
			QVERIFY(BusbarSummary::isSummary(head));
			project.dataBase()->updateDB();
			QAbstractItemModel *model = head->model();
			QTRY_COMPARE(model->rowCount(), 2);
				//busbar, phase, device, terminal, section, length, folio
			QCOMPARE(model->columnCount(), 7);
			QCOMPARE(model->headerData(5, Qt::Horizontal).toString(), QStringLiteral("Length"));
				//Not drawn on a cabinet folio: no length
			QVERIFY(model->index(0, 5).data().toString().isEmpty());
			QCOMPARE(model->headerData(0, Qt::Horizontal).toString(), QStringLiteral("Busbar"));
			QCOMPARE(model->index(0, 0).data().toString(), QStringLiteral("-XE1"));
			QCOMPARE(model->index(0, 1).data().toString(), QStringLiteral("L1"));
			QCOMPARE(model->index(0, 2).data().toString(), QStringLiteral("-X1"));
				//The terminals of borne.elmt have no name: the column is there
			QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), QStringLiteral("Terminal"));
			QCOMPARE(model->index(1, 1).data().toString(), QStringLiteral("L2"));
			QCOMPARE(model->index(1, 2).data().toString(), QStringLiteral("-X2"));

				//A second click finds it
			QCOMPARE(BusbarSummary::create(&project), summary);
			QCOMPARE(project.folios().size(), folios + 1);

				//Drawn on a cabinet folio: its length
			Diagram *cabinet = project.addNewCabinetDiagram();
			CabinetItem::Properties properties;
			properties.kind = CabinetItem::Kind::Busbar;
			properties.busbar = QStringLiteral("-XE1");
			properties.length = 500;
			cabinet->addItem(new CabinetItem(properties));
			project.dataBase()->updateDB();
			QTRY_COMPARE(model->index(0, 5).data().toString(), QStringLiteral("500 mm"));

				//Another table with a busbar and a length column: its own
			auto *other = new ProjectDBModel(&project, &project);
			other->setQuery(QStringLiteral(
				"SELECT 'x' AS length, ei.label AS busbar FROM element_info ei "
				"WHERE ei.label = '-XE1'"));
			project.dataBase()->updateDB();
			QTRY_VERIFY(other->rowCount() > 0);
			QCOMPARE(other->index(0, 0).data().toString(), QStringLiteral("x"));
		}

			//The bill of materials (Brandon, 2026-12-11): one line per
			//busbar with its part, whatever its taps
		void oneBomLinePerBusbar()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			Element *a = tap(folio, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *b = tap(folio, QStringLiteral("-XE1"), QStringLiteral("L2"));
			Element *c = tap(folio, QStringLiteral("-XE1"), QStringLiteral("L3"));
			Element *d = tap(folio, QStringLiteral("-XE2"), QStringLiteral("L1"));
			QVERIFY(a && b && c && d);
				//An article on a tap counts nothing either
			DiagramContext information = d->elementInformations();
			information.addValue(QStringLiteral("manufacturer_reference"), QStringLiteral("TAP-ART"));
			d->setElementInformations(information);
			project.dataBase()->updateDB();
			QVERIFY(Busbars::setBusbarPart(&project, QStringLiteral("-XE1"),
										   QStringLiteral("ACME"), QStringLiteral("BAR-30x10")));
			project.dataBase()->updateDB();

			const auto rows = PartsBom::rows(PartsBom::devices(&project), nullptr);
			QCOMPARE(rows.size(), 1);
			QCOMPARE(rows.first().value(QStringLiteral("order_number")), QStringLiteral("BAR-30x10"));
			QCOMPARE(rows.first().value(QStringLiteral("manufacturer")), QStringLiteral("ACME"));
			QCOMPARE(rows.first().value(QStringLiteral("quantity")), QStringLiteral("1"));
			QVERIFY(rows.first().value(QStringLiteral("devices")).contains(QStringLiteral("-XE1")));
			QStringList taps;
			PartsBom::devices(&project, &taps);
			QCOMPARE(taps.size(), 1);
		}

			//A summary made before the length column keeps its six
			//columns, and is still a busbar summary
		void anOldSummaryKeepsItsColumns()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			Element *a = tap(folio, QStringLiteral("-XE1"), QStringLiteral("L1"));
			Element *x1 = place(folio, QStringLiteral("borne"));
			QVERIFY(a && x1);
			label(x1, QStringLiteral("-X1"));
			wire(down(a), x1->terminals().first());

			auto *model = new ProjectDBModel(&project, &project);
			model->setQuery(BusbarSummary::legacyQuery());
			model->setIdentifier(SummaryQueryWidget::modelIdentifier());
			auto *table = new QetGraphicsTableItem();
			table->setModel(model);
			folio->addItem(table);
			QVERIFY(BusbarSummary::isSummary(table));
			QCOMPARE(BusbarSummary::headTable(&project), table);
			project.dataBase()->updateDB();
			QTRY_COMPARE(model->rowCount(), 1);
			QCOMPARE(model->columnCount(), 6);
			for (int i = 0 ; i < model->columnCount() ; ++i) {
				QVERIFY(model->headerData(i, Qt::Horizontal).toString() != QStringLiteral("Length"));
			}
		}

		void manyTapsTakeMoreFolios()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			const int taps = 80;
			for (int i = 0 ; i < taps ; ++i) {
				Element *t = tap(folio, QStringLiteral("-XE%1").arg(1 + i / 20),
								 QStringLiteral("L%1").arg(1 + i % 3));
				Element *device = place(folio, QStringLiteral("borne"));
				QVERIFY(t && device);
				label(device, QStringLiteral("-X%1").arg(i + 1));
				wire(down(t), device->terminals().first());
			}
			BusbarSummary::create(&project);
			QetGraphicsTableItem *head = BusbarSummary::headTable(&project);
			QVERIFY(head);
			project.dataBase()->updateDB();
			QTRY_COMPARE(head->model()->rowCount(), taps);
			QTRY_VERIFY(shownRows(head) >= taps);
			QVERIFY(head->nextTable());
				//Each table on a folio of its own, one after the other
			QSet<Diagram *> folios;
			for (QetGraphicsTableItem *table = head ; table ; table = table->nextTable()) {
				QVERIFY(!folios.contains(table->diagram()));
				folios.insert(table->diagram());
			}
			QVERIFY(folios.size() >= 2);
				//Every device once
			QSet<QString> devices;
			for (int row = 0 ; row < head->model()->rowCount() ; ++row) {
				devices.insert(head->model()->index(row, 2).data().toString());
			}
			QCOMPARE(devices.size(), taps);
		}

		void theRealisticStyleGoesOnTheNextFolios()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			const int taps = 40;
			for (int i = 0 ; i < taps ; ++i) {
				Element *t = tap(folio, QStringLiteral("-XE%1").arg(1 + i / 15),
								 i % 5 == 4 ? QStringLiteral("PE") : QStringLiteral("L%1").arg(1 + i % 3));
				Element *device = place(folio, QStringLiteral("borne"));
				QVERIFY(t && device);
				label(device, QStringLiteral("-Q%1").arg(i + 1));
				wire(down(t), device->terminals().first());
			}
			Diagram *summary = BusbarSummary::create(&project, true);
			QVERIFY(summary);
			QetGraphicsTableItem *head = BusbarSummary::headTable(&project);
			QVERIFY(head);
			QVERIFY(head->isRealistic());
			QVERIFY(!head->headerItem()->isVisible());
			project.dataBase()->updateDB();
			QTRY_COMPARE(head->model()->rowCount(), taps);
			QTRY_VERIFY(shownRows(head) >= taps);
			QVERIFY(head->nextTable());
			for (QetGraphicsTableItem *table = head ; table ; table = table->nextTable()) {
				QVERIFY(table->isRealistic());
					//Drawn without falling down
				QImage image(table->boundingRect().size().toSize() + QSize(20, 20),
							 QImage::Format_ARGB32);
				image.fill(Qt::white);
				QPainter painter(&image);
				painter.translate(10, 10);
				table->paint(&painter, nullptr, nullptr);
				painter.end();
					//Copper where the first bar is
				QCOMPARE(image.pixelColor(10 + 40 + 14, 10 + 22 + 5), QColor(0xb8, 0x73, 0x33));
			}
				//The next folio says where it comes from
			QCOMPARE(FolioContinuation::comesFrom(summary),
					 QStringLiteral("Comes from folio %1").arg(FolioContinuation::folioName(summary)));

				//Saved and read: still realistic
			QDomDocument document;
			const QDomElement xml = head->toXml(document);
			QCOMPARE(xml.attribute(QStringLiteral("draw_style")), QStringLiteral("realistic"));
			QetGraphicsTableItem read;
			read.fromXml(xml);
			QVERIFY(read.isRealistic());
		}

		void theNextFolioIsAnEmptyOneOrANewOne()
		{
			QETProject project;
			Diagram *first = project.addNewDiagram();
			TitleBlockProperties properties = first->border_and_titleblock.exportTitleBlock();
			properties.title = QStringLiteral("Busbars");
			first->border_and_titleblock.importTitleBlock(properties);
			Diagram *empty = project.addNewDiagram();
				//The empty folio after it
			QCOMPARE(FolioContinuation::nextFolio(first), empty);
				//Not empty: a new one between, with its title block
			QVERIFY(place(empty, QStringLiteral("borne")));
			Diagram *made = FolioContinuation::nextFolio(first);
			QVERIFY(made && made != empty);
			QCOMPARE(project.folioIndex(made), project.folioIndex(first) + 1);
			QCOMPARE(made->border_and_titleblock.exportTitleBlock().title, QStringLiteral("Busbars"));
		}
};

QET_APP_TEST_MAIN(tst_busbarsummary)
#include "tst_busbarsummary.moc"
