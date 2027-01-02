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
#include "diagramcommands.h"
#include "diagramcontent.h"
#include "editor/graphicspart/partdynamictextfield.h"
#include "elementtextpattern.h"
#include "factory/elementfactory.h"
#include "palettegraphicsview.h"
#include "partsdb/parttexts.h"
#include "projectview.h"
#include "qetpalette.h"
#include "qetapptest.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetproject.h"
#include "TerminalStrip/terminalcolor.h"

#include <QBuffer>
#include <QDomDocument>
#include <QUuid>

/// A device pasted takes the next number, its texts stay where they were;
/// a text format gives another symbol the same texts at the same places
class tst_pasteddevices : public QObject
{
	Q_OBJECT

	Element *device(Diagram *diagram, const QString &name, const QString &texts)
	{
		XmlElementCollection *collection = diagram->project()->embeddedElementCollection();
		const QString path = QStringLiteral("import/%1.elmt").arg(name);
		if (!collection->exist(path)) {
			QDomDocument definition;
			definition.setContent(QStringLiteral(
				"<definition type=\"element\" link_type=\"simple\" uuid=\"%1\" width=\"20\" height=\"40\" "
				"hotspot_x=\"10\" hotspot_y=\"20\"><names><name lang=\"en\">Device</name></names>"
				"<description><line x1=\"0\" y1=\"-10\" x2=\"0\" y2=\"10\"/>"
				"<terminal x=\"0\" y=\"-20\" orientation=\"n\" name=\"1\" uuid=\"%2\"/>%3</description></definition>")
				.arg(QUuid::createUuid().toString(), QUuid::createUuid().toString(), texts));
			collection->addElementDefinition(QStringLiteral("import"), name, definition.documentElement());
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
				ElementsLocation(QStringLiteral("embed://") + path, diagram->project()), nullptr, &state);
		if (!element || state) return nullptr;
		diagram->addItem(element);
		element->setPos(200, 200);
		return element;
	}

	static QString text(const QString &alignment, int x, int y, const QString &from, const QString &content)
	{
		return QStringLiteral(
			"<dynamic_text Halignment=\"%1\" Valignment=\"AlignTop\" font=\"Liberation Sans,9,-1,5,50,0,0,0,0,0,Regular\" "
			"frame=\"false\" keep_visual_rotation=\"false\" rotation=\"0\" rotation_point_center=\"false\" "
			"text_from=\"%2\" text_width=\"-1\" uuid=\"%3\" x=\"%4\" y=\"%5\" z=\"1\">%6</dynamic_text>")
				.arg(alignment, from, QUuid::createUuid().toString()).arg(x).arg(y).arg(content);
	}

	static void setLabel(Element *element, const QString &label)
	{
		DiagramContext info = element->elementInformations();
		info.addValue(QStringLiteral("label"), label);
		element->setElementInformations(info);
	}

	private slots:
		void aPastedDeviceTakesTheNextNumber()
		{
			QETProject::setBackupEnabled(false);
			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			const QString texts = text(QStringLiteral("AlignRight"), -20, 0, QStringLiteral("ElementInfo"),
					QStringLiteral("<text></text><info_name>label</info_name>"));
			Element *source = device(diagram, QStringLiteral("a"), texts);
			QVERIFY(source);
			setLabel(source, QStringLiteral("-K9"));
			QCOMPARE(source->dynamicTextItems().size(), 1);
			Element *other = device(diagram, QStringLiteral("a"), texts);
			setLabel(other, QStringLiteral("-K1"));
			const QPointF anchor = source->dynamicTextItems().first()->anchorPos();
			const QPointF right(source->dynamicTextItems().first()->pos()
					+ QPointF(source->dynamicTextItems().first()->boundingRect().width(), 0));

			diagram->clearSelection();
			source->setSelected(true);
			QDomDocument copied = diagram->toXml(false);
			DiagramContent content;
			QVERIFY(diagram->fromXml(copied, QPointF(400, 400), false, &content));
			QCOMPARE(content.m_elements.size(), 1);
			Element *pasted = content.m_elements.first();
			diagram->undoStack().push(new PasteDiagramCommand(diagram, content));
			QCOMPARE(pasted->elementInformations().value(QStringLiteral("label")).toString(), QStringLiteral("-K2"));
			DynamicElementTextItem *item = pasted->dynamicTextItems().first();
			QCOMPARE(item->toPlainText(), QStringLiteral("-K2"));
			const QPointF pasted_right(item->pos() + QPointF(item->boundingRect().width(), 0));
			QVERIFY2(qAbs(pasted_right.x() - right.x()) < 1.5 && qAbs(pasted_right.y() - right.y()) < 1.5,
					 qPrintable(QStringLiteral("%1 %2").arg(pasted_right.x()).arg(right.x())));
			QVERIFY(QLineF(item->anchorPos(), anchor).length() < 1.5);
		}

		/// The data of a part, right-aligned: its right edge is where the
		/// editor has it, for a symbol saved before and one saved now
		void theDataOfAPartStaysOnItsRightEdge()
		{
			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			const QString before = text(QStringLiteral("AlignRight"), -138, 0, QStringLiteral("UserText"),
					QStringLiteral("<text></text><part_info reference=\"&#x9;&#x9;description\"/>"));
			QDomDocument document;
			QVERIFY(document.setContent(before));
			PartDynamicTextField editor(nullptr);
			editor.fromXml(document.documentElement());
			const QPointF edge = editor.anchorPos();

			QDomDocument saved;
			saved.appendChild(editor.toXml(saved));
			PartDynamicTextField again(nullptr);
			again.fromXml(saved.documentElement());
			QVERIFY(QLineF(again.anchorPos(), edge).length() < 0.1);

			int number = 0;
			for (const QString &xml : {before, saved.toString()})
			{
				Element *element = device(diagram, QStringLiteral("part%1").arg(++number), xml);
				QVERIFY(element);
				QCOMPARE(element->dynamicTextItems().size(), 1);
				DynamicElementTextItem *item = element->dynamicTextItems().first();
				item->setPartValue(QStringLiteral("Breaker, 10A, 3p, C, AC"));
				QCOMPARE(item->toPlainText(), QStringLiteral("Breaker, 10A, 3p, C, AC"));
				QVERIFY2(QLineF(item->anchorPos(), edge).length() < 1.5,
						 qPrintable(QStringLiteral("%1 %2").arg(item->anchorPos().x()).arg(edge.x())));
			}
		}

		/// The image of a part keeps its colours in the dark mode, the
		/// drawing around it does not
		void theImageOfAPartKeepsItsColours()
		{
			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			Element *element = device(diagram, QStringLiteral("image"),
					text(QStringLiteral("AlignLeft"), 30, 0, QStringLiteral("UserText"),
						 QStringLiteral("<text></text><part_info reference=\"&#x9;&#x9;image:photo.png\"/>")));
			QVERIFY(element);
			DynamicElementTextItem *item = element->dynamicTextItems().first();
			QImage image(60, 60, QImage::Format_RGB32);
			image.fill(QColor(240, 240, 235));
			QByteArray png;
			QBuffer buffer(&png);
			buffer.open(QIODevice::WriteOnly);
			QVERIFY(image.save(&buffer, "PNG"));
			item->setTextFrom(DynamicElementTextItem::PartInfo);
			item->setPartField(PartTexts::mainPartReference(PartTexts::imageId(QStringLiteral("photo.png"))));
			item->setPartImage(png);
			const QPalette before = QApplication::palette();
			QApplication::setPalette(QET::Palette::fusionDark());
			PaletteGraphicsView::setCustomBackgroundColor(false);
			PaletteGraphicsView view(diagram);
			view.resize(500, 400);
			view.show();
			QVERIFY(QTest::qWaitForWindowExposed(&view));
			QVERIFY(view.invertsLightness());
			const QPointF middle = item->mapToScene(item->boundingRect().center());
			view.centerOn(middle);
			QTest::qWait(50);
			const QImage shown = view.viewport()->grab().toImage();
			if (!qEnvironmentVariable("QET_DARK_PNG").isEmpty()) shown.save(qEnvironmentVariable("QET_DARK_PNG"));
			const QPoint at = view.mapFromScene(middle) * shown.devicePixelRatio();
			const QColor seen = shown.pixelColor(at);
			const QColor sheet = shown.pixelColor(view.mapFromScene(middle + QPointF(4, 124)) * shown.devicePixelRatio());
			QApplication::setPalette(before);
			QVERIFY2(qAbs(seen.red() - 240) < 4 && qAbs(seen.blue() - 235) < 4, qPrintable(seen.name()));
			QVERIFY2(sheet.lightness() < 100, qPrintable(sheet.name()));
		}

		void aFormatGivesTheSameTexts()
		{
			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			Element *source = device(diagram, QStringLiteral("a"),
					text(QStringLiteral("AlignLeft"), 30, -15, QStringLiteral("ElementInfo"), QStringLiteral("<text></text><info_name>label</info_name>"))
					+ text(QStringLiteral("AlignLeft"), 30, 15, QStringLiteral("UserText"), QStringLiteral("<text>hi</text>")));
			Element *target = device(diagram, QStringLiteral("b"),
					text(QStringLiteral("AlignLeft"), -80, 5, QStringLiteral("ElementInfo"), QStringLiteral("<text></text><info_name>label</info_name>")));
			QVERIFY(source && target);
			setLabel(source, QStringLiteral("-K1"));
			setLabel(target, QStringLiteral("-Q12"));
			QCOMPARE(source->dynamicTextItems().size(), 2);
			source->dynamicTextItems().first()->setColor(Qt::red);

			diagram->undoStack().push(new ApplyElementTextFormatCommand(
					target, ElementTextFormatPattern::fromElement(source)));
			QCOMPARE(target->dynamicTextItems().size(), 2);
			for (DynamicElementTextItem *wanted : source->dynamicTextItems())
			{
				bool found = false;
				for (DynamicElementTextItem *given : target->dynamicTextItems())
					found = found || (given->textFrom() == wanted->textFrom()
							&& QLineF(given->anchorPos(), wanted->anchorPos()).length() < 1
							&& given->color() == wanted->color());
				QVERIFY(found);
			}
			diagram->undoStack().undo();
			QCOMPARE(target->dynamicTextItems().size(), 1);

				//Turned: around the target as seen around the source
			target->setRotation(90);
			diagram->undoStack().push(new ApplyElementTextFormatCommand(
					target, ElementTextFormatPattern::fromElement(source)));
			DynamicElementTextItem *label = nullptr, *wanted = nullptr;
			for (DynamicElementTextItem *t : target->dynamicTextItems())
				if (t->textFrom() == DynamicElementTextItem::ElementInfo) label = t;
			for (DynamicElementTextItem *t : source->dynamicTextItems())
				if (t->textFrom() == DynamicElementTextItem::ElementInfo) wanted = t;
			QVERIFY(label && wanted);
			const QPointF seen = target->mapToScene(label->anchorPos()) - target->scenePos();
			const QPointF asked = source->mapToScene(wanted->anchorPos()) - source->scenePos();
			QVERIFY2(QLineF(seen, asked).length() < 1.5,
					 qPrintable(QStringLiteral("%1,%2 %3,%4").arg(seen.x()).arg(seen.y()).arg(asked.x()).arg(asked.y())));
		}

		void theBeigeKeptByOlderProjectsIsTheNewOne()
		{
			QColor main, stripe;
			QVERIFY(TerminalColor::parse(QStringLiteral("#e6d5ac"), &main, &stripe));
			QCOMPARE(main.name(), QStringLiteral("#d4b690"));
			QVERIFY(TerminalColor::parse(QStringLiteral("Beige"), &main, &stripe));
			QCOMPARE(main.name(), QStringLiteral("#d4b690"));
		}

		void aSheetIsPutAwayAndTakenOut()
		{
			QETProject project;
			Diagram *first = project.addNewDiagram();
			Diagram *second = project.addNewDiagram();
			ProjectView view(&project, QetAppTest::editor());
				//Not the tabs of the second pane, empty until the view is split
			QTabWidget *tabs = nullptr;
			for (QTabWidget *pane : view.findChildren<QTabWidget *>())
				if (pane->count()) tabs = pane;
			QVERIFY(tabs);
			QCOMPARE(tabs->count(), 2);
			view.putAwayTab(1);
			QVERIFY(!tabs->isTabVisible(1));
			view.putAwayTab(0);
			QVERIFY(tabs->isTabVisible(0));
			view.showDiagram(second);
			QVERIFY(tabs->isTabVisible(1));
			QCOMPARE(tabs->currentIndex(), 1);
			QCOMPARE(project.folios().size(), 2);
			Q_UNUSED(first)
		}
};

QET_APP_TEST_MAIN(tst_pasteddevices)
#include "tst_pasteddevices.moc"
