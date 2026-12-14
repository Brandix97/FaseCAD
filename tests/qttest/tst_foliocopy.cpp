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
#include "diagram.h"
#include "factory/elementfactory.h"
#include "foliocopy.h"
#include "qetapptest.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "qetresult.h"

#include <QDomDocument>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QUuid>

/// Whole folios copied and pasted (Brandon, 2026-12-11): partners pasted
/// together are linked to each other and never to the folios they came
/// from, a device keeps its name unless the project has it already, the
/// paste is one step of undo, and folios not built stay so
class tst_foliocopy : public QObject
{
	Q_OBJECT

	static Element *place(Diagram *diagram, const QString &name, const QString &link_type,
						  const QString &kinds, const QPointF &at)
	{
		XmlElementCollection *collection = diagram->project()->embeddedElementCollection();
		const QString path = QStringLiteral("import/%1.elmt").arg(name);
		if (!collection->exist(path)) {
			QDomDocument definition;
			definition.setContent(QStringLiteral(
				"<definition type=\"element\" link_type=\"%1\" width=\"20\" height=\"40\" "
				"hotspot_x=\"10\" hotspot_y=\"20\"><uuid uuid=\"%2\"/>"
				"<names><name lang=\"en\">Test</name></names>"
				"<kindInformations>%3</kindInformations>"
				"<description><rect x=\"-5\" y=\"-10\" width=\"10\" height=\"20\" "
				"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
				"<terminal x=\"0\" y=\"-20\" orientation=\"n\" name=\"1\" uuid=\"%4\"/>"
				"<terminal x=\"0\" y=\"20\" orientation=\"s\" name=\"2\" uuid=\"%5\"/>"
				"</description></definition>")
				.arg(link_type, QUuid::createUuid().toString(), kinds,
					 QUuid::createUuid().toString(), QUuid::createUuid().toString()));
			if (!collection->addElementDefinition(QStringLiteral("import"), name,
												  definition.documentElement()))
				return nullptr;
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
				ElementsLocation(QStringLiteral("embed://") + path, diagram->project()),
				nullptr, &state);
		if (!element || state) {
			delete element;
			return nullptr;
		}
		diagram->addItem(element);
		element->setPos(at);
		return element;
	}

	static void setLabel(Element *element, const QString &label)
	{
		DiagramContext info = element->elementInformations();
		info.addValue(QETInformation::ELMT_LABEL, label);
		element->setElementInformations(info);
	}

	static QString label(const Element *element)
	{
		return element->elementInformations().value(QETInformation::ELMT_LABEL).toString();
	}

	static Element *ofType(Diagram *diagram, Element::kind kind)
	{
		for (Element *element : diagram->elements())
			if (element->linkType() & kind) return element;
		return nullptr;
	}

	/// A relay -K1 and its contact on the first folio, a pair of folio
	/// references from the first folio to the second, and a wire
	static QList<Diagram *> relayProject(QETProject &project)
	{
		Diagram *first = project.addNewDiagram();
		Diagram *second = project.addNewDiagram();
		Element *coil = place(first, QStringLiteral("coil"), QStringLiteral("master"),
				QStringLiteral("<kindInformation name=\"type\">coil</kindInformation>"), QPointF(100, 100));
		Element *contact = place(first, QStringLiteral("contact"), QStringLiteral("slave"),
				QStringLiteral("<kindInformation name=\"type\">simple</kindInformation>"
							   "<kindInformation name=\"state\">NO</kindInformation>"
							   "<kindInformation name=\"number\">1</kindInformation>"), QPointF(300, 100));
		Element *going = place(first, QStringLiteral("next"), QStringLiteral("next_report"),
				QString(), QPointF(500, 100));
		Element *coming = place(second, QStringLiteral("previous"), QStringLiteral("previous_report"),
				QString(), QPointF(100, 100));
		if (!coil || !contact || !going || !coming) return {};
		setLabel(coil, QStringLiteral("-K1"));
		coil->linkToElement(contact);
		going->linkToElement(coming);
		auto *wire = new Conductor(coil->terminals().at(1), contact->terminals().at(1));
		first->addItem(wire);
		return {first, second};
	}

	/// Every partner of a symbol of @p pasted is on @p pasted too
	static bool linksStayAmong(const QList<Diagram *> &pasted)
	{
		for (Diagram *folio : pasted)
			for (Element *element : folio->elements())
				for (Element *partner : element->linkedElements())
					if (!pasted.contains(partner->diagram())) return false;
		return true;
	}

	private slots:
		void initTestCase()
		{
			QETProject::setBackupEnabled(false);
		}

		/// In its own project: the copies are linked to each other, the
		/// relay takes the next name, one undo takes the folios away
		void foliosPastedInTheirProject()
		{
			QETProject project;
			const QList<Diagram *> source = relayProject(project);
			QCOMPARE(source.size(), 2);

			const QList<Diagram *> pasted = FolioCopy::paste(&project, FolioCopy::copy(source), 1);
			QCOMPARE(pasted.size(), 2);
			QCOMPARE(project.folios().size(), 4);
			QCOMPARE(project.folioIndex(pasted.first()), 1);
			QCOMPARE(project.folioIndex(pasted.last()), 2);
			QCOMPARE(pasted.first()->elements().size(), 3);
			QCOMPARE(pasted.first()->conductors().size(), 1);

			Element *coil = ofType(pasted.first(), Element::Master);
			Element *contact = ofType(pasted.first(), Element::Slave);
			Element *going = ofType(pasted.first(), Element::AllReport);
			Element *coming = ofType(pasted.last(), Element::AllReport);
			QVERIFY(coil && contact && going && coming);
			QCOMPARE(label(coil), QStringLiteral("-K2"));
			QCOMPARE(label(ofType(source.first(), Element::Master)), QStringLiteral("-K1"));
			QCOMPARE(contact->linkedElements(), QList<Element *>{coil});
			QCOMPARE(going->linkedElements(), QList<Element *>{coming});
			QVERIFY(linksStayAmong(pasted));
				//The originals keep their own partners only
			QCOMPARE(ofType(source.first(), Element::Master)->linkedElements().size(), 1);
			QCOMPARE(ofType(source.first(), Element::AllReport)->linkedElements(),
					 QList<Element *>{ofType(source.last(), Element::AllReport)});
			QVERIFY(coil->uuid() != ofType(source.first(), Element::Master)->uuid());

			project.undoStack()->undo();
			QCOMPARE(project.folios().size(), 2);
			project.undoStack()->redo();
			QCOMPARE(project.folios().size(), 4);
		}

		/// Alone, a folio reference and a contact lose the partner they
		/// had on a folio not copied
		void aFolioPastedAloneLinksNothingBack()
		{
			QETProject project;
			QList<Diagram *> source = relayProject(project);
			Element *contact = ofType(source.first(), Element::Slave);
			Element *coil = ofType(source.first(), Element::Master);
				//The contact's relay on the other folio
			coil->unlinkAllElements();
			Element *other = place(source.last(), QStringLiteral("coil"), QStringLiteral("master"),
					QString(), QPointF(300, 300));
			setLabel(other, QStringLiteral("-K5"));
			other->linkToElement(contact);
			ofType(source.first(), Element::AllReport)->linkToElement(
					ofType(source.last(), Element::AllReport));

			const QList<Diagram *> pasted = FolioCopy::paste(&project, FolioCopy::copy({source.first()}));
			QCOMPARE(pasted.size(), 1);
			QCOMPARE(project.folioIndex(pasted.first()), 2);
			QVERIFY(ofType(pasted.first(), Element::Slave)->isFree());
			QVERIFY(ofType(pasted.first(), Element::AllReport)->isFree());
			QVERIFY(linksStayAmong(pasted));
			QCOMPARE(contact->linkedElements(), QList<Element *>{other});
		}

		/// In another project, where -K1 is free: it stays -K1, and the
		/// symbols come with the folios
		void foliosPastedInAnotherProject()
		{
			QETProject source_project;
			const QList<Diagram *> source = relayProject(source_project);
			const QByteArray copied = FolioCopy::copy(source);

			QETProject project;
			project.addNewDiagram();
			const QList<Diagram *> pasted = FolioCopy::paste(&project, copied, 1);
			QCOMPARE(pasted.size(), 2);
			QVERIFY(project.embeddedElementCollection()->exist(QStringLiteral("import/coil.elmt")));
			QVERIFY(project.embeddedElementCollection()->exist(QStringLiteral("import/previous.elmt")));
			Element *coil = ofType(pasted.first(), Element::Master);
			QVERIFY(coil);
			QCOMPARE(label(coil), QStringLiteral("-K1"));
			QCOMPARE(ofType(pasted.first(), Element::Slave)->linkedElements(), QList<Element *>{coil});
			QCOMPARE(ofType(pasted.first(), Element::AllReport)->linkedElements(),
					 QList<Element *>{ofType(pasted.last(), Element::AllReport)});
			QVERIFY(linksStayAmong(pasted));

				//Pasted once more there, it is the next one
			const QList<Diagram *> again = FolioCopy::paste(&project, copied);
			QCOMPARE(label(ofType(again.first(), Element::Master)), QStringLiteral("-K2"));
			project.undoStack()->undo();
			QCOMPARE(project.folios().size(), 3);
		}

		/// A project opened with lazy folios: copying and pasting builds
		/// the folios copied, no other
		void foliosNotBuiltStaySo()
		{
			if (!QETProject::lazyFolios())
				QSKIP("QET_EAGER_FOLIOS=1");
			QTemporaryDir directory;
			QVERIFY(directory.isValid());
			const QString path = directory.filePath(QStringLiteral("lazy.qet"));
			{
				QETProject project;
				relayProject(project);
				for (int i = 0 ; i < 4 ; ++i) {
					Diagram *folio = project.addNewDiagram();
					Element *device = place(folio, QStringLiteral("coil"), QStringLiteral("master"),
							QString(), QPointF(100, 100));
					setLabel(device, QStringLiteral("-K%1").arg(i + 2));
				}
				project.setFilePath(path);
				QVERIFY(project.write().isOk());
			}
			QETProject project(path);
			QCOMPARE(project.state(), QETProject::Ok);
			const int unbuilt = project.unloadedFolioCount();
			if (unbuilt < 3)
				QSKIP("the project opened with its folios built");
			Diagram *last = project.folios().last();
			const bool last_built = last->isLoaded();

			const QList<Diagram *> pasted = FolioCopy::paste(&project, FolioCopy::copy({last}), 0);
			QCOMPARE(pasted.size(), 1);
			QCOMPARE(project.unloadedFolioCount(), unbuilt - (last_built ? 0 : 1));
				//-K1 to -K5 are held, most on folios not built: the copy
				//of -K5 is -K6
			QCOMPARE(label(ofType(pasted.first(), Element::Master)), QStringLiteral("-K6"));
		}
};

QET_APP_TEST_MAIN(tst_foliocopy)
#include "tst_foliocopy.moc"
