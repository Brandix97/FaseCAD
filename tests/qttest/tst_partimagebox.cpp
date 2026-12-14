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
#include "editor/graphicspart/partdynamictextfield.h"
#include "factory/elementfactory.h"
#include "partsdb/parttexts.h"
#include "qetapptest.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetproject.h"
#include "QPropertyUndoCommand/qpropertyundocommand.h"

#include <QBuffer>
#include <QDomDocument>
#include <QUuid>

/**
	The image of a part on a folio fills the box the symbol editor shows
	for it (Brandon, 2026-12-14): same place, the image as large as fits,
	in the middle of the box
*/
class tst_partimagebox : public QObject
{
	Q_OBJECT

	/// The image field of the symbol in the bug report, aligned @p h / @p v
	static QString field(const QString &h, const QString &v, const QString &width,
						 const QString &height = QStringLiteral("-1"))
	{
		return QStringLiteral(
			"<dynamic_text Halignment=\"%1\" Valignment=\"%2\" "
			"font=\"Century Gothic,9,-1,0,50,0,0,0,0,0\" frame=\"false\" "
			"keep_visual_rotation=\"false\" rotation=\"0\" rotation_point_center=\"false\" "
			"text_from=\"UserText\" text_width=\"%3\" text_height=\"%4\" uuid=\"%5\" "
			"x=\"-72.8\" y=\"11.8\" z=\"25\"><text/>"
			"<part_info anchored=\"true\" reference=\"&#x9;&#x9;image:\"/></dynamic_text>")
				.arg(h, v, width, height, QUuid::createUuid().toString());
	}

	static Element *device(Diagram *diagram, const QString &name, const QString &texts)
	{
		XmlElementCollection *collection = diagram->project()->embeddedElementCollection();
		QDomDocument definition;
		definition.setContent(QStringLiteral(
			"<definition type=\"element\" link_type=\"simple\" uuid=\"%1\" width=\"40\" height=\"60\" "
			"hotspot_x=\"20\" hotspot_y=\"30\"><names><name lang=\"en\">Coil</name></names>"
			"<description><rect x=\"-15\" y=\"-10\" width=\"30\" height=\"20\"/>"
			"<terminal x=\"0\" y=\"-20\" orientation=\"n\" name=\"A1\" uuid=\"%2\"/>%3"
			"</description></definition>")
			.arg(QUuid::createUuid().toString(), QUuid::createUuid().toString(), texts));
		collection->addElementDefinition(QStringLiteral("import"), name, definition.documentElement());
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
				ElementsLocation(QStringLiteral("embed://import/%1.elmt").arg(name),
								 diagram->project()), nullptr, &state);
		if (!element || state) return nullptr;
		diagram->addItem(element);
		element->setPos(200, 200);
		return element;
	}

	static QByteArray png(int width, int height)
	{
		QImage image(width, height, QImage::Format_RGB32);
		image.fill(Qt::red);
		QByteArray bytes;
		QBuffer buffer(&bytes);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
		return bytes;
	}

	static QString text(const QRectF &r)
	{
		return QStringLiteral("(%1, %2, %3 x %4)").arg(r.x()).arg(r.y())
				.arg(r.width()).arg(r.height());
	}

	private slots:
		void initTestCase() { QETProject::setBackupEnabled(false); }

		void theImageFillsTheEditorBox_data()
		{
			QTest::addColumn<QString>("h");
			QTest::addColumn<QString>("v");
			QTest::addColumn<QString>("width");
			QTest::addColumn<QString>("height");
			QTest::addColumn<int>("w");
			QTest::addColumn<int>("hh");
			const QStringList hs{QStringLiteral("AlignLeft"), QStringLiteral("AlignHCenter"),
								 QStringLiteral("AlignRight")};
			const QStringList vs{QStringLiteral("AlignTop"), QStringLiteral("AlignVCenter"),
								 QStringLiteral("AlignBottom")};
			for (const QString &h : hs)
				for (const QString &v : vs)
					for (const QSize &image : {QSize(60, 40), QSize(40, 60)}) {
						const QString size = QStringLiteral("%1x%2").arg(image.width()).arg(image.height());
						QTest::newRow(qPrintable(h + v + size + "w"))
								<< h << v << QStringLiteral("54.4063") << QStringLiteral("-1")
								<< image.width() << image.height();
						QTest::newRow(qPrintable(h + v + size + "wh"))
								<< h << v << QStringLiteral("50") << QStringLiteral("30")
								<< image.width() << image.height();
						QTest::newRow(qPrintable(h + v + size + "auto"))
								<< h << v << QStringLiteral("-1") << QStringLiteral("-1")
								<< image.width() << image.height();
					}
		}

		void theImageFillsTheEditorBox()
		{
			QFETCH(QString, h);
			QFETCH(QString, v);
			QFETCH(QString, width);
			QFETCH(QString, height);
			QFETCH(int, w);
			QFETCH(int, hh);

			const QString xml = field(h, v, width, height);
			QDomDocument document;
			QVERIFY(document.setContent(xml));
			PartDynamicTextField editor(nullptr);
			editor.fromXml(document.documentElement());
			QVERIFY(editor.showsImage());
			const QRectF box = editor.mapRectToParent(editor.imageRect());

			QETProject project;
			Diagram *diagram = project.addNewDiagram();
			Element *element = device(diagram, QStringLiteral("coil"), xml);
			QVERIFY(element);
			QCOMPARE(element->dynamicTextItems().size(), 1);
			DynamicElementTextItem *item = element->dynamicTextItems().first();
			item->setTextFrom(DynamicElementTextItem::PartInfo);
			item->setPartField(PartTexts::mainPartReference(PartTexts::imageId(QStringLiteral("photo.png"))));
			item->setPartImage(png(w, hh));
			QVERIFY(item->showsImage());

				//The box: the item on the folio takes the editor's
			const QRectF taken = item->mapRectToParent(item->boundingRect());
			QVERIFY2(qAbs(taken.left() - box.left()) < 1 && qAbs(taken.top() - box.top()) < 1
					 && qAbs(taken.width() - box.width()) < 1 && qAbs(taken.height() - box.height()) < 1,
					 qPrintable(text(taken) + " " + text(box)));

				//The image: as large as fits, in the middle of the box
			const QRectF drawn = item->mapRectToParent(item->imageRect());
			QVERIFY2(box.adjusted(-0.5, -0.5, 0.5, 0.5).contains(drawn),
					 qPrintable(text(drawn) + " " + text(box)));
			QVERIFY(qAbs(drawn.width() - box.width()) < 1 || qAbs(drawn.height() - box.height()) < 1);
			QVERIFY(QLineF(drawn.center(), box.center()).length() < 1);
			QVERIFY(qAbs(drawn.width() / drawn.height() - qreal(w) / hh) < 0.02);
		}
		/// The width typed for an image in the editor is the width shown
		/// and the box the item takes (Brandon, 2026-12-14: 51 typed,
		/// 54 shown again, the frame wider than the box)
		void theEditorKeepsTheWidthOfAnImage()
		{
			QDomDocument document;
			QVERIFY(document.setContent(field(QStringLiteral("AlignRight"), QStringLiteral("AlignTop"),
											  QStringLiteral("54.4063"))));
			PartDynamicTextField editor(nullptr);
			editor.fromXml(document.documentElement());
			QVERIFY(editor.showsImage());
			QCOMPARE(qRound(editor.textWidth()), 54);
			const qreal right = editor.mapRectToParent(editor.imageRect()).right();

			QPropertyUndoCommand command(&editor, "textWidth", editor.textWidth(), 51.0);
			command.redo();
			QCOMPARE(editor.textWidth(), 51.0);
			QCOMPARE(editor.property("textWidth").toReal(), 51.0);
			QCOMPARE(editor.imageRect().width(), 51.0);
				//The frame: the box and the size under it, no wider
			QVERIFY2(qAbs(editor.boundingRect().width() - 53) < 0.01,
					 qPrintable(QString::number(editor.boundingRect().width())));
			QVERIFY(editor.boundingRect().contains(editor.imageRect()));
				//Right-aligned: the box keeps its right edge
			QVERIFY(qAbs(editor.mapRectToParent(editor.imageRect()).right() - right) < 0.01);
			QDomDocument saved;
			QCOMPARE(editor.toXml(saved).attribute(QStringLiteral("text_width")), QStringLiteral("51"));

			command.undo();
			QCOMPARE(qRound(editor.textWidth() * 10000), 544063);
			QCOMPARE(qRound(editor.imageRect().width() * 10000), 544063);
			command.redo();
			QCOMPARE(editor.textWidth(), 51.0);
		}
};

QET_APP_TEST_MAIN(tst_partimagebox)
#include "tst_partimagebox.moc"
