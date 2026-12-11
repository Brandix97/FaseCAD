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
#include "TerminalStrip/GraphicsItem/terminalstripitem.h"
#include "TerminalStrip/terminalstrip.h"
#include "bordertitleblock.h"
#include "diagram.h"
#include "qetproject.h"
#include "xml/terminalstripitemxml.h"

#include <QDomDocument>
#include <algorithm>
#include <QUndoStack>

/**
	A terminal strip summary wider than its folio goes on on the next
	folios (2026-12-11): fixtures/strip_77_terminals.edrwz has a strip
	of 77 terminals drawn on folio 2, running off the right edge.
*/
class tst_stripcontinuation : public QObject
{
	Q_OBJECT

	static TerminalStripItem *headItem(QETProject &project)
	{
		for (Diagram *folio : project.diagrams()) {
			for (QGraphicsItem *item : folio->items()) {
				auto strip_item = qgraphicsitem_cast<TerminalStripItem *>(item);
				if (strip_item && strip_item->firstTerminal() == 0) {
					return strip_item;
				}
			}
		}
		return nullptr;
	}

		//The items of the strip of @p head, in folio order
	static QList<TerminalStripItem *> chain(QETProject &project,
											TerminalStripItem *head)
	{
		QList<TerminalStripItem *> items;
		for (Diagram *folio : project.diagrams()) {
			for (QGraphicsItem *item : folio->items()) {
				auto strip_item = qgraphicsitem_cast<TerminalStripItem *>(item);
				if (strip_item && strip_item->terminalStrip() == head->terminalStrip()) {
					items << strip_item;
				}
			}
		}
		std::stable_sort(items.begin(), items.end(),
						 [](TerminalStripItem *a, TerminalStripItem *b) {
			return a->firstTerminal() < b->firstTerminal();
		});
		return items;
	}

		//Every terminal once, in order, each item inside its frame
	static void checkChain(const QList<TerminalStripItem *> &items, int total)
	{
		int next = 0;
		for (int i = 0 ; i < items.size() ; ++i)
		{
			TerminalStripItem *item = items.at(i);
			QCOMPARE(item->firstTerminal(), next);
			const bool last = i == items.size() - 1;
			QCOMPARE(item->terminalCount() < 0, last);
			const int count = last ? total - next : item->terminalCount();
			QVERIFY(count >= 1);
			next += count;
			if (count > 1) {
				const qreal right = item->diagram()->border_and_titleblock.insideBorderRect().right();
				QVERIFY2(item->sceneBoundingRect().right() - 5 <= right + 0.5,
						 qPrintable(QStringLiteral("item %1 goes past the frame").arg(i)));
				const qreal bottom = item->diagram()->border_and_titleblock.insideBorderRect().bottom();
				QVERIFY2(item->sceneBoundingRect().bottom() - 5 <= bottom + 0.5,
						 qPrintable(QStringLiteral("item %1 goes under the frame").arg(i)));
			}
		}
		QCOMPARE(next, total);
	}

private slots:
	void oldFileOpensUnchanged()
	{
		QETProject project(QFINDTESTDATA("fixtures/strip_77_terminals.edrwz"));
		QCOMPARE(project.state(), QETProject::Ok);
		const int folios = project.diagrams().size();
		TerminalStripItem *head = headItem(project);
		QVERIFY(head);
		QCOMPARE(head->terminalStrip()->physicalTerminalCount(), 77);
		QCOMPARE(head->terminalCount(), -1);
		QCoreApplication::processEvents();
		QCOMPARE(project.diagrams().size(), folios);
		QCOMPARE(chain(project, head).size(), 1);
	}

	void cutOnFolios_data()
	{
		QTest::addColumn<int>("style");
		QTest::addColumn<bool>("xref_function");
		const QList<QPair<const char *, TerminalStripLayoutPattern::DrawStyle>> styles{
			{"schematic", TerminalStripLayoutPattern::DrawStyle::Schematic},
			{"push in", TerminalStripLayoutPattern::DrawStyle::RealisticPushIn},
			{"screw", TerminalStripLayoutPattern::DrawStyle::RealisticScrew},
			{"diagram", TerminalStripLayoutPattern::DrawStyle::TerminalDiagram}};
		for (const auto &style : styles) {
			QTest::newRow(style.first) << int(style.second) << false;
			QTest::newRow(qPrintable(QStringLiteral("%1, xref and function").arg(style.first)))
					<< int(style.second) << true;
		}
	}

	void cutOnFolios()
	{
		QFETCH(int, style);
		QFETCH(bool, xref_function);
		QETProject project(QFINDTESTDATA("fixtures/strip_77_terminals.edrwz"));
		TerminalStripItem *head = headItem(project);
		QVERIFY(head);
		head->setDrawStyle(static_cast<TerminalStripLayoutPattern::DrawStyle>(style));
		head->setShowXrefFunction(xref_function);
		head->splitOnFolios();

		auto items = chain(project, head);
		QVERIFY2(items.size() >= 2, qPrintable(QString::number(items.size())));
		checkChain(items, 77);
		for (int i = 1 ; i < items.size() ; ++i) {
			QCOMPARE(project.folioIndex(items.at(i)->diagram()),
					 project.folioIndex(items.at(i - 1)->diagram()) + 1);
			QCOMPARE(items.at(i)->drawStyle(), head->drawStyle());
			QCOMPARE(items.at(i)->showXrefFunction(), xref_function);
		}

			//Further right, less fits: more items. Back, the extra
			//items go away
		const int before = items.size();
		const QPointF pos = head->pos();
		head->setPos(head->diagram()->border_and_titleblock.insideBorderRect().right() - 300, pos.y());
		head->splitOnFolios();
		items = chain(project, head);
		QVERIFY(items.size() > before);
		checkChain(items, 77);
		head->setPos(pos);
		head->splitOnFolios();
		items = chain(project, head);
		QCOMPARE(items.size(), before);
		checkChain(items, 77);
	}

		//The cut is one undo step: undo takes its folios and pieces
		//away, redo puts them back
	void cutUndoneAndRedone()
	{
		QETProject project(QFINDTESTDATA("fixtures/strip_77_terminals.edrwz"));
		TerminalStripItem *head = headItem(project);
		QVERIFY(head);
		const int folios = project.diagrams().size();
		head->splitOnFolios();
		const int cut_folios = project.diagrams().size();
		const int pieces = chain(project, head).size();
		QVERIFY(pieces >= 2);
		QVERIFY(cut_folios > folios);

		project.undoStack()->undo();
		QCOMPARE(project.diagrams().size(), folios);
		QCOMPARE(chain(project, head).size(), 1);
		QCOMPARE(head->terminalCount(), -1);
		QCoreApplication::processEvents();
		QCOMPARE(chain(project, head).size(), 1);	//not cut again

		project.undoStack()->redo();
		QCOMPARE(project.diagrams().size(), cut_folios);
		const auto items = chain(project, head);
		QCOMPARE(items.size(), pieces);
		checkChain(items, 77);
	}

		//The pieces are found where the folios were moved to: cut
		//again, no terminal twice
	void foliosMovedThenCutAgain()
	{
		QETProject project(QFINDTESTDATA("fixtures/strip_77_terminals.edrwz"));
		TerminalStripItem *head = headItem(project);
		QVERIFY(head);
		head->splitOnFolios();
		const int pieces = chain(project, head).size();
		QVERIFY(pieces >= 2);
		const int second = project.folioIndex(chain(project, head).at(1)->diagram());
		project.diagramOrderChanged(second, 0);

		head->splitOnFolios();
		const auto items = chain(project, head);
		QCOMPARE(items.size(), pieces);
		checkChain(items, 77);
	}

	void rangeSavedAndReadBack()
	{
		QETProject project(QFINDTESTDATA("fixtures/strip_77_terminals.edrwz"));
		TerminalStripItem *head = headItem(project);
		QVERIFY(head);
		head->splitOnFolios();
		const auto items = chain(project, head);
		QVERIFY(items.size() >= 2);

		QDomDocument document;
		const QDomElement whole = TerminalStripItemXml::toXml(items.last(), document);
		QVERIFY(whole.hasAttribute(QStringLiteral("first_terminal")));
		const QDomElement part = TerminalStripItemXml::toXml(items.first(), document);
		QCOMPARE(part.attribute(QStringLiteral("terminal_count")).toInt(),
				 items.first()->terminalCount());

		TerminalStripItem read;
		QVERIFY(TerminalStripItemXml::fromXml(&read, &project, part));
		QCOMPARE(read.firstTerminal(), 0);
		QCOMPARE(read.terminalCount(), items.first()->terminalCount());

			//A whole strip writes no range, as before
		head->setTerminalRange(0, -1);
		const QDomElement old = TerminalStripItemXml::toXml(head, document);
		QVERIFY(!old.hasAttribute(QStringLiteral("first_terminal")));
		QVERIFY(!old.hasAttribute(QStringLiteral("terminal_count")));
	}
};

QET_APP_TEST_MAIN(tst_stripcontinuation)
#include "tst_stripcontinuation.moc"
