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
#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "elementprovider.h"
#include "factory/elementfactory.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/qetshapeitem.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "qetresult.h"
#include "structureboxes.h"
#include "undocommand/linkelementcommand.h"

#include <QDomDocument>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QtTest>

/**
	Cross references by structure (Brandon, 2026-12-22): a symbol in a
	structure (plant and location) links only to the symbols of the same
	structure and to those in none; a link between two structures is
	removed when the project opens and when a symbol is put in another
	structure box.
*/
class tst_xrefstructure : public QObject
{
	Q_OBJECT

		/// A symbol of kind @p kind ("master" or "slave") and type @p type
	static Element *symbol(Diagram *folio, const QString &kind, const QString &type,
						   const QString &label, const QString &plant,
						   const QString &location, const QPointF &pos = QPointF())
	{
		const QString name = kind + type;
		QDomDocument definition;
		definition.setContent(QStringLiteral(
			R"(<definition type="element" link_type="%1" width="20" height="20" hotspot_x="10" hotspot_y="10">
<names><name lang="en">%2</name></names>
<kindInformations><kindInformation name="type">%3</kindInformation>%4</kindInformations>
<description><line x1="-5" y1="0" x2="5" y2="0"/></description></definition>)")
			.arg(kind, name, type,
				 kind == QLatin1String("slave")
					 ? QStringLiteral(R"(<kindInformation name="state">NO</kindInformation><kindInformation name="number">1</kindInformation>)")
					 : QString()));
		auto *collection = folio->project()->embeddedElementCollection();
		collection->addElementDefinition(QStringLiteral("import"), name,
										 definition.documentElement());
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
			ElementsLocation(QStringLiteral("embed://import/%1.elmt").arg(name),
							 folio->project()),
			nullptr, &state);
		if (state || !element) {
			return nullptr;
		}
		folio->addItem(element);
		element->setPos(pos);
		DiagramContext information = element->elementInformations();
		information.addValue(QETInformation::ELMT_LABEL, label);
		if (!plant.isEmpty())
			information.addValue(QETInformation::ELMT_PLANT, plant);
		if (!location.isEmpty())
			information.addValue(QETInformation::ELMT_LOCATION, location);
		element->setElementInformations(information);
		return element;
	}

		/// A structure box on @p folio
	static QetShapeItem *box(Diagram *folio, const QRectF &rect,
							 const QString &plant, const QString &location)
	{
		auto *item = new QetShapeItem(rect.topLeft(), rect.bottomRight(),
									  QetShapeItem::Rectangle);
		item->setStructureBox(true);
		item->setStructurePlant(plant);
		item->setStructureLocation(location);
		folio->addItem(item);
		return item;
	}

private slots:
	void initTestCase()
	{
		QETProject::setBackupEnabled(false);
	}

	void candidatesAreTheSameStructureAndNone()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		Element *coil = symbol(folio, "master", "coil", "K1", "A1", "S1");
		Element *same = symbol(folio, "slave", "simple", "K1", " a1 ", "s1");
		Element *other = symbol(folio, "slave", "simple", "K1", "A1", "S2");
		Element *none = symbol(folio, "slave", "simple", "K1", "", "");
		QVERIFY(coil && same && other && none);
		QVERIFY(StructureBoxes::sameStructure(coil, same));
		QVERIFY(!StructureBoxes::sameStructure(coil, other));
		QVERIFY(!StructureBoxes::sameStructure(coil, none));
		QVERIFY(!StructureBoxes::sameStructure(other, none));
		QVERIFY(LinkElementCommand::isLinkable(coil, same));
		QVERIFY(!LinkElementCommand::isLinkable(coil, other));
		QVERIFY(!LinkElementCommand::isLinkable(other, coil));
		QVERIFY(!LinkElementCommand::isLinkable(coil, none));

			//Linking through the command keeps only what may be linked
		LinkElementCommand link(coil);
		link.setLink(QList<Element *>{same, other, none});
		link.redo();
		QCOMPARE(coil->linkedElements().size(), 1);
		QVERIFY(coil->linkedElements().contains(same));
	}

	void plcFilterStillWorks()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		Element *plc = symbol(folio, "master", "plc", "KF1", "A1", "S1");
		Element *plc_io = symbol(folio, "slave", "plc", "KF1", "A1", "S1");
		Element *contact = symbol(folio, "slave", "simple", "KF1", "A1", "S1");
		QVERIFY(plc && plc_io && contact);
		QCOMPARE(plc->elementData().m_master_type, ElementData::PLC);
		QVERIFY(LinkElementCommand::isLinkable(plc, plc_io));
		QVERIFY(!LinkElementCommand::isLinkable(plc, contact));
		Element *far_io = symbol(folio, "slave", "plc", "KF1", "A1", "S2");
		QVERIFY(!LinkElementCommand::isLinkable(plc, far_io));
	}

		/// A K1 coil and a K1 contact in the box S1 are one device; a K1
		/// contact in S2 is another one
	void aContactTakesTheMasterOfItsBox()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		box(folio, QRectF(0, 0, 200, 200), "A1", "S1");
		box(folio, QRectF(300, 0, 200, 200), "A1", "S2");
		Element *coil = symbol(folio, "master", "coil", "K1", "", "", QPointF(50, 50));
		Element *in_s1 = symbol(folio, "slave", "simple", "K1", "", "", QPointF(100, 100));
		Element *in_s2 = symbol(folio, "slave", "simple", "K1", "", "", QPointF(400, 100));
		QVERIFY(coil && in_s1 && in_s2);
		auto *given = new QUndoCommand();
		StructureBoxes::apply(folio, given);
		folio->undoStack().push(given);
		QVERIFY(LinkElementCommand::isLinkable(coil, in_s1));
		QVERIFY(!LinkElementCommand::isLinkable(coil, in_s2));
		QVERIFY(StructureBoxes::sameStructure(
			StructureBoxes::structureOf(in_s1), coil->elementInformations()));
		QVERIFY(!StructureBoxes::sameStructure(
			StructureBoxes::structureOf(in_s2), coil->elementInformations()));
	}

		/// Put in another box, a contact loses its link, in one step of undo
	void applyUnlinksAcrossStructures()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		box(folio, QRectF(300, 0, 200, 200), "A1", "S2");
		Element *coil = symbol(folio, "master", "coil", "K1", "A1", "S1");
		Element *contact = symbol(folio, "slave", "simple", "K1", "A1", "S1", QPointF(400, 100));
		QVERIFY(coil && contact);
		coil->linkToElement(contact);
		QVERIFY(coil->linkedElements().contains(contact));
		auto *given = new QUndoCommand();
		StructureBoxes::apply(folio, given, {contact});
		folio->undoStack().push(given);
		QCOMPARE(contact->elementInformations()
				 .value(QETInformation::ELMT_LOCATION).toString(), QStringLiteral("S2"));
		QVERIFY(coil->linkedElements().isEmpty());
		folio->undoStack().undo();
		QVERIFY(coil->linkedElements().contains(contact));
		QCOMPARE(contact->elementInformations()
				 .value(QETInformation::ELMT_LOCATION).toString(), QStringLiteral("S1"));
		folio->undoStack().redo();
		QVERIFY(coil->linkedElements().isEmpty());
	}

		/// Taken out of a box, a symbol loses what the box gave it
		/// (Brandon, 2026-12-22): it is outside any structure again
	void takenOutOfABoxLosesItsStructure()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		box(folio, QRectF(300, 0, 200, 200), "", "S1");
		Element *out = symbol(folio, "simple", "simple", "PJA1", "", "S1", QPointF(0, 300));
		Element *typed = symbol(folio, "simple", "simple", "PJA2", "", "S9", QPointF(0, 400));
		QVERIFY(out && typed);
		auto *taken = new QUndoCommand();
		StructureBoxes::apply(folio, taken);
		folio->undoStack().push(taken);
		QVERIFY(out->elementInformations().value(QETInformation::ELMT_LOCATION).toString().isEmpty());
			//A location no box of the folio gives is the user's: kept
		QCOMPARE(typed->elementInformations().value(QETInformation::ELMT_LOCATION).toString(),
				 QStringLiteral("S9"));
		folio->undoStack().undo();
		QCOMPARE(out->elementInformations().value(QETInformation::ELMT_LOCATION).toString(),
				 QStringLiteral("S1"));
	}

	void openingRemovesLinksAcrossStructures()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		QString path;
		{
			QETProject project;
			Diagram *first = project.addNewDiagram();
			Diagram *second = project.addNewDiagram();
			Element *coil = symbol(first, "master", "coil", "K1", "A1", "S1");
			Element *same = symbol(second, "slave", "simple", "K1", "A1", "S1");
			Element *other = symbol(second, "slave", "simple", "K1", "A1", "S2", QPointF(100, 0));
			Element *none = symbol(second, "slave", "simple", "K1", "", "", QPointF(200, 0));
			QVERIFY(coil && same && other && none);
			coil->linkToElement(same);
			coil->linkToElement(other);
			coil->linkToElement(none);
			QCOMPARE(coil->linkedElements().size(), 3);
			path = dir.filePath(QStringLiteral("xref.qet"));
			project.setFilePath(path);
			QVERIFY(project.write().isOk());
		}
		QETProject reopened(path);
		QCOMPARE(reopened.state(), QETProject::Ok);
		QCOMPARE(reopened.linksRemovedAcrossStructures(), 2);
		QVERIFY(reopened.projectWasModified());
		reopened.loadFolios();
		Element *coil = nullptr;
		for (Element *element : reopened.folios().first()->elements())
			if (element->linkType() == Element::Master)
				coil = element;
		QVERIFY(coil);
		QCOMPARE(coil->linkedElements().size(), 1);
		for (Element *slave : coil->linkedElements())
			QVERIFY(slave->elementInformations()
					.value(QETInformation::ELMT_LOCATION).toString() != QLatin1String("S2"));
	}
};

QET_APP_TEST_MAIN(tst_xrefstructure)
#include "tst_xrefstructure.moc"
