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
#include "cabinet/cabinetterminalrow.h"
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "TerminalStrip/GraphicsItem/realisticterminalstripdrawer.h"
#include "TerminalStrip/GraphicsItem/properties/terminalstriplayoutpattern.h"
#include "TerminalStrip/GraphicsItem/trueterminalstrip.h"
#include "TerminalStrip/UndoCommand/groupterminalscommand.h"
#include "terminals/faseterminal.h"
#include "TerminalStrip/physicalterminal.h"
#include "TerminalStrip/realterminal.h"
#include "TerminalStrip/terminalstrip.h"
#include "TerminalStrip/terminalstripautoimport.h"
#include "TerminalStrip/ui/terminalstripeditor.h"
#include "TerminalStrip/ui/terminalstripmodel.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "qetgraphicsitem/terminalelement.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "qetresult.h"
#include "properties/elementdata.h"

#include <QImage>
#include <QPainter>
#include <QFontMetricsF>
#include "TerminalStrip/GraphicsItem/terminalstripdrawerhelpers.h"
#include <QSet>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QtTest>

/**
	The level (piso) of terminals (Brandon, 2026-12-22): told by the stepped
	drawing of the strip summary, the tags keep the number alone. A level is
	made in the terminal tab in two ways: (a) the same number in the strip,
	(b) another number set at a level above 1, joining the terminal just
	before it on the plan (same folio).
*/
class tst_stripleveltags : public QObject
{
	Q_OBJECT

	int m_made = 0;

	TerminalElement *place(Diagram *diagram, const QPointF &pos, const QString &label)
	{
		const QString name = QStringLiteral("terminal%1").arg(++m_made);
		const QString xml = QStringLiteral(
				"<definition type=\"element\" link_type=\"terminal\" "
				"width=\"20\" height=\"40\" hotspot_x=\"10\" hotspot_y=\"20\">"
				"<uuid uuid=\"%1\"/>"
				"<names><name lang=\"en\">Test terminal</name></names>"
				"<kindInformations><kindInformation name=\"type\">generic</kindInformation>"
				"</kindInformations>"
				"<description><circle x=\"-3\" y=\"-3\" diameter=\"6\" antialias=\"true\" "
				"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
				"<terminal x=\"0\" y=\"-20\" orientation=\"n\" uuid=\"%2\"/>"
				"<terminal x=\"0\" y=\"20\" orientation=\"s\" uuid=\"%3\"/>"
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
		auto *terminal = qobject_cast<TerminalElement *>(element);
		if (state || !terminal) {
			delete element;
			return nullptr;
		}
		diagram->addItem(terminal);
		terminal->setPos(pos);
		DiagramContext info = terminal->elementInformations();
		info.addValue(QETInformation::ELMT_LABEL, label);
		terminal->setElementInformations(info);
		return terminal;
	}

	static QStringList tags(TerminalStrip *strip)
	{
		QStringList list;
		TerminalStripDrawer::TrueTerminalStrip drawn(strip);
		for (const auto &physical : drawn.physicalTerminal())
			for (const auto &real : physical->realTerminals())
				list << TerminalStripDrawer::Realistic::tagText(real);
		return list;
	}

	static void apply(TerminalElement *element, const QString &number, int level)
	{
		FaseTerminal::Settings settings = FaseTerminal::settingsOf(element);
		settings.strip = QStringLiteral("X1");
		settings.number = number;
		settings.level = level;
		element->diagram()->undoStack().push(new FaseTerminal::ChangeCommand(element, settings));
	}

		/// Each level of each terminal its own column of the realistic
		/// drawing (its xref over it, its function under it), and the
		/// cabinet row one piece by terminal, not by level
	static void columnsAndCabinet(TerminalStrip *strip)
	{
		TerminalStripDrawer::TrueTerminalStrip drawn(strip);
		TerminalStripLayoutPattern pattern;
		QImage image(10, 10, QImage::Format_ARGB32);
		QPainter painter(&image);
		QVector<TerminalStripDrawer::XrefRect> rects;
		TerminalStripDrawer::Realistic::paint(&painter, drawn, pattern,
			TerminalStripLayoutPattern::DrawStyle::RealisticScrew, false, QPointF(), &rects);
		QCOMPARE(rects.size(), strip->realTerminals().size());
		QSet<qreal> lefts;
		for (const auto &rect : rects)
			lefts.insert(rect.rect.left());
		QCOMPARE(lefts.size(), rects.size());
		const CabinetTerminalRow::Row row = CabinetTerminalRow::of(strip);
		QCOMPARE(row.items.size(), 1 + strip->physicalTerminalCount());
	}

	static void draw(TerminalStrip *strip)
	{
		TerminalStripDrawer::TrueTerminalStrip drawn(strip);
		TerminalStripLayoutPattern pattern;
		const QRectF rect = TerminalStripDrawer::Realistic::boundingRect(&drawn, pattern);
		QVERIFY(rect.width() > 0);
		QImage image(rect.size().toSize() + QSize(2, 2), QImage::Format_ARGB32);
		image.fill(Qt::white);
		QPainter painter(&image);
		TerminalStripDrawer::Realistic::paint(&painter, drawn, pattern,
			TerminalStripLayoutPattern::DrawStyle::RealisticScrew);
		TerminalStripDrawer::Realistic::paint(&painter, drawn, pattern,
			TerminalStripLayoutPattern::DrawStyle::RealisticPushIn);
	}

private slots:
	void initTestCase()
	{
		QETProject::setBackupEnabled(false);
	}

		/// (a) X1:1 piso 1 and X1:1 piso 2: one terminal, both tags "1"
	void sameNumberTwoLevels()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *a = place(folio, QPointF(100, 100), "X1:1");
		TerminalElement *b = place(folio, QPointF(300, 100), "X1:1");
		QVERIFY(a && b);
		apply(a, "1", 1);
		apply(b, "1", 2);
		QCOMPARE(a->realTerminal()->physicalTerminal(), b->realTerminal()->physicalTerminal());
		QCOMPARE(a->realTerminal()->level(), 0);
		QCOMPARE(b->realTerminal()->level(), 1);
		TerminalStrip *strip = a->realTerminal()->parentStrip();
		QVERIFY(strip);
		QCOMPARE(strip->physicalTerminalCount(), 1);
		QCOMPARE(tags(strip), (QStringList{"1", "1"}));
		draw(strip);
		columnsAndCabinet(strip);
	}

		/// (b) X1:1 piso 1, X1:2 piso 2 just after it: one terminal by
		/// position, kept by the block key; undo splits them again
	void otherNumberByPosition()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *a = place(folio, QPointF(100, 100), "X1:1");
		TerminalElement *b = place(folio, QPointF(200, 100), "X1:2");
		TerminalElement *c = place(folio, QPointF(300, 100), "X1:3");
		QVERIFY(a && b && c);
		QUndoStack &undo = folio->undoStack();
		apply(a, "1", 1);
		apply(c, "3", 1);
		const int before = undo.index();
		apply(b, "2", 2);
		const auto ra = a->realTerminal(), rb = b->realTerminal(), rc = c->realTerminal();
		QCOMPARE(ra->physicalTerminal(), rb->physicalTerminal());
		QVERIFY(rc->physicalTerminal() != ra->physicalTerminal());
		QCOMPARE(ra->level(), 0);
		QCOMPARE(rb->level(), 1);
		const QString key = a->elementInformations().value(RealTerminal::blockInfoKey()).toString();
		QVERIFY(!key.isEmpty());
		QCOMPARE(b->elementInformations().value(RealTerminal::blockInfoKey()).toString(), key);
		TerminalStrip *strip = ra->parentStrip();
		QCOMPARE(strip->physicalTerminalCount(), 2);
		QCOMPARE(tags(strip), (QStringList{"1", "2", "3"}));
		draw(strip);
		columnsAndCabinet(strip);

			//The level 1 applied again keeps its level 2
		apply(a, "1", 1);
		QCOMPARE(ra->physicalTerminal(), rb->physicalTerminal());

		undo.setIndex(before);
		QVERIFY(ra->physicalTerminal() != rb->physicalTerminal());
		QVERIFY(b->elementInformations().value(RealTerminal::blockInfoKey()).toString().isEmpty());
	}

		/// Brandon's layout: four X1:1 at levels 1 to 4, then X1:2 to X1:5
		/// at levels 1 to 4 one after the other, their levels chosen in any
		/// order: two terminals of four levels, every level part (column,
		/// tag) the same size, the cabinet row the end bracket and two pieces
	void brandonsLayout_data()
	{
		QTest::addColumn<QVector<int>>("order");
		QTest::newRow("in order") << QVector<int>{0, 1, 2, 3};
		QTest::newRow("backwards") << QVector<int>{3, 2, 1, 0};
		QTest::newRow("mixed") << QVector<int>{2, 0, 3, 1};
	}

	void brandonsLayout()
	{
		QFETCH(QVector<int>, order);
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		QVector<TerminalElement *> a, b;
		for (int i = 0; i < 4; ++i) {
			a << place(folio, QPointF(100 + 40 * i, 100), "X1:1");
			QVERIFY(a.last());
		}
		for (int i = 0; i < 4; ++i) {
			b << place(folio, QPointF(300 + 40 * i, 100), QStringLiteral("X1:%1").arg(2 + i));
			QVERIFY(b.last());
		}
		for (int i : order) apply(a.at(i), "1", i + 1);
		for (int i : order) apply(b.at(i), QString::number(2 + i), i + 1);

		TerminalStrip *strip = a.first()->realTerminal()->parentStrip();
		QVERIFY(strip);
		QCOMPARE(strip->physicalTerminalCount(), 2);
		for (int i = 0; i < 4; ++i) {
			QCOMPARE(a.at(i)->realTerminal()->physicalTerminal(), a.first()->realTerminal()->physicalTerminal());
			QCOMPARE(b.at(i)->realTerminal()->physicalTerminal(), b.first()->realTerminal()->physicalTerminal());
			QCOMPARE(b.at(i)->realTerminal()->level(), i);
		}
		QCOMPARE(tags(strip), (QStringList{"1", "1", "1", "1", "2", "3", "4", "5"}));

		TerminalStripDrawer::TrueTerminalStrip drawn(strip);
		TerminalStripLayoutPattern pattern;
		QImage image(10, 10, QImage::Format_ARGB32);
		QPainter painter(&image);
		QVector<TerminalStripDrawer::XrefRect> rects;
		TerminalStripDrawer::Realistic::paint(&painter, drawn, pattern,
			TerminalStripLayoutPattern::DrawStyle::RealisticScrew, false, QPointF(), &rects);
		QCOMPARE(rects.size(), 8);
		for (const auto &rect : std::as_const(rects))
			QVERIFY(qAbs(rect.rect.width() - rects.first().rect.width()) < 0.001);

		const CabinetTerminalRow::Row row = CabinetTerminalRow::of(strip);
		QCOMPARE(row.items.size(), 3);
		for (int i = 0; i < row.items.size(); ++i)
			qDebug() << "cabinet item" << i << "parts" << row.items.at(i).parts
					 << "length" << row.items.at(i).length << "width" << row.items.at(i).width
					 << "at" << row.positions.at(i)
					 << "drawing" << row.items.at(i).drawing.boundingRect();
		qDebug() << "outline" << row.outline.length << row.outline.width;
	}

		/// Names of 4-5 characters on the levels: the tags tall (the text
		/// along them), all the same, the common font fits the longest
		/// name and stays readable
	void longNamesReadable()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		const QStringList names{"juan", "paco", "lucas", "24V"};
		QVector<TerminalElement *> list;
		for (int i = 0; i < names.size(); ++i) {
			list << place(folio, QPointF(100 + 40 * i, 100), "X1:" + names.at(i));
			QVERIFY(list.last());
		}
		for (int i = 0; i < names.size(); ++i) apply(list.at(i), names.at(i), i + 1);
		TerminalStrip *strip = list.first()->realTerminal()->parentStrip();
		QCOMPARE(strip->physicalTerminalCount(), 1);
		QCOMPARE(tags(strip), names);

		TerminalStripDrawer::TrueTerminalStrip drawn(strip);
		TerminalStripLayoutPattern pattern;
		const qreal s = pattern.m_realistic_px_per_mm;
		const qreal length = pattern.m_realistic_length_mm * s;
		const qreal part_w = TerminalStripDrawer::Helpers::referenceTerminalWidthMm() * s;
		QRectF first;
		for (int k = 0; k < 4; ++k) {
			const qreal inset = length * 0.07 * k;
			const QRectF tag = TerminalStripDrawer::Realistic::steppedTagRect(
						QRectF(k * part_w, inset, part_w, length - 2 * inset), length, s);
			QVERIFY(tag.height() > 2 * tag.width());
			if (k == 0) first = tag;
			QVERIFY(qAbs(tag.height() - first.height()) < 0.001);
			QVERIFY(qAbs(tag.width() - first.width()) < 0.001);
			QVERIFY(qAbs(tag.top() - first.top()) < 0.001);
		}
		QImage image(10, 10, QImage::Format_ARGB32);
		QPainter painter(&image);
		painter.setFont(pattern.font());
		const QFont font = TerminalStripDrawer::Realistic::steppedTagFont(&painter, drawn, pattern);
		const QFontMetricsF metrics(font);
		QVERIFY(metrics.horizontalAdvance("lucas") <= first.height());
		QVERIFY(metrics.height() <= first.width() + 0.5);
			//Readable: the text at least half as thick as the tag is wide,
			//or the font of the layout itself
		QVERIFY(metrics.height() >= first.width() * 0.5 || font == pattern.font());
		qDebug() << "tag" << first << "font px" << font.pixelSize() << "pt" << font.pointSizeF()
				 << "text height" << metrics.height() << "lucas" << metrics.horizontalAdvance("lucas");
		draw(strip);
	}

		/// A lone terminal at level 2 (nothing before it) stays alone,
		/// its tag the number alone, drawn as a stepped level 2
	void loneLevelTwo()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *a = place(folio, QPointF(100, 100), "X1:4");
		QVERIFY(a);
		apply(a, "4", 2);
		QCOMPARE(a->realTerminal()->physicalTerminal()->realTerminalCount(), 1);
		QCOMPARE(FaseTerminal::levelOf(a), 2);
		TerminalStripDrawer::TrueTerminalStrip drawn(a->realTerminal()->parentStrip());
		const auto reals = drawn.physicalTerminal().first()->realTerminals();
		QCOMPARE(reals.first()->level(), 2);
		QCOMPARE(tags(a->realTerminal()->parentStrip()), QStringList{"4"});
		draw(a->realTerminal()->parentStrip());
	}
};

QET_APP_TEST_MAIN(tst_stripleveltags)
#include "tst_stripleveltags.moc"
