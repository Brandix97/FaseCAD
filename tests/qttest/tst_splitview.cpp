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

#include "diagram.h"
#include "diagramview.h"
#include "projectview.h"
#include "qetdiagrameditor.h"
#include "qetgraphicsitem/independenttextitem.h"
#include "qetproject.h"
#include "undocommand/addgraphicsobjectcommand.h"

#include <QAction>
#include <QTabWidget>
#include <QTest>
#include <QToolButton>
#include <QUndoStack>

/**
	Split view: two folios of one project side by side.

	* the action opens a second pane on another folio of the project;
	* the folio the commands work on follows the pane with the focus;
	* a command done in the second pane is undone;
	* removing the folio the second pane shows closes the pane;
	* both panes have the same folio tabs, none moved by dragging;
	* each pane keeps its own folio.
*/
class tst_splitview : public QObject
{
	Q_OBJECT

	static void focus(QWidget *widget)
	{
		widget->setFocus();
		QCoreApplication::processEvents();
			//Without an active window (offscreen) no focus change is
			//told: tell it as Qt would
		if (QApplication::focusWidget() != widget)
			emit qApp->focusChanged(nullptr, widget);
		QCoreApplication::processEvents();
	}

	static QTabWidget *tabsOf(QWidget *widget)
	{
		for (QWidget *w = widget ; w ; w = w->parentWidget())
			if (auto *tabs = qobject_cast<QTabWidget *>(w)) return tabs;
		return nullptr;
	}

	static QList<QIcon> buttons(QWidget *corner)
	{
		QList<QIcon> icons;
		if (!corner) return icons;
		for (QToolButton *b : corner->findChildren<QToolButton *>())
			icons << b->icon();
		return icons;
	}

	QTabWidget *leftTabs() const
	{
		return tabsOf(m_pv->diagram_views().value(0));
	}

	Diagram *leftDiagram() const
	{
		QTabWidget *tabs = leftTabs();
		auto *dv = qobject_cast<DiagramView *>(tabs->currentWidget());
		return dv ? dv->diagram() : nullptr;
	}

		//Tell the focus change even when the widget had the focus already
	static void focusAgain(QWidget *widget)
	{
		focus(widget);
		emit qApp->focusChanged(nullptr, widget);
		QCoreApplication::processEvents();
	}

	ProjectView *m_pv = nullptr;
	Diagram *m_first = nullptr;
	Diagram *m_second = nullptr;

	private slots:
		void initTestCase()
		{
			QVERIFY(QetAppTest::diagram());
			m_pv = QetAppTest::editor()->currentProjectView();
			QVERIFY(m_pv);
			QETProject *project = m_pv->project();
			while (project->diagrams().size() < 3)
				project->addNewDiagram();
			QCoreApplication::processEvents();
			m_first = project->diagrams().at(0);
			m_second = project->diagrams().at(1);
			m_pv->showDiagram(m_first);
			QCoreApplication::processEvents();
		}

		void actionOpensTheSecondPane()
		{
			QAction *split = QetAppTest::action(QStringLiteral("split_view"));
			QVERIFY(split);
			QVERIFY(split->isCheckable());
			QVERIFY(!m_pv->isSplit());
			QVERIFY(split->isEnabled());
			split->trigger();
			QCoreApplication::processEvents();
			QVERIFY(m_pv->isSplit());
			QVERIFY(split->isChecked());
			QVERIFY(m_pv->splitView());
			QCOMPARE(m_pv->splitView()->diagram(), m_second);
			QCOMPARE(m_pv->currentDiagram()->diagram(), m_first);
		}

		void bothPanesHaveTheSameTabs()
		{
			QTabWidget *left = leftTabs();
			QTabWidget *right = tabsOf(m_pv->splitView());
			QVERIFY(left);
			QVERIFY(right);
			QVERIFY(left != right);
			QCOMPARE(right->count(), left->count());
			for (int i = 0 ; i < left->count() ; ++i)
				QCOMPARE(right->tabText(i), left->tabText(i));
			QCOMPARE(right->tabsClosable(), left->tabsClosable());
			QCOMPARE(right->usesScrollButtons(), left->usesScrollButtons());
			const QList<QIcon> lr = buttons(left->cornerWidget(Qt::TopRightCorner));
			const QList<QIcon> rr = buttons(right->cornerWidget(Qt::TopRightCorner));
			const QList<QIcon> ll = buttons(left->cornerWidget(Qt::TopLeftCorner));
			const QList<QIcon> rl = buttons(right->cornerWidget(Qt::TopLeftCorner));
			QCOMPARE(lr.size(), 3);
			QCOMPARE(ll.size(), 2);
			QCOMPARE(rr.size(), lr.size());
			QCOMPARE(rl.size(), ll.size());
			for (int i = 0 ; i < lr.size() ; ++i)
				QCOMPARE(rr.at(i).cacheKey(), lr.at(i).cacheKey());
			for (int i = 0 ; i < ll.size() ; ++i)
				QCOMPARE(rl.at(i).cacheKey(), ll.at(i).cacheKey());
		}

		void tabsAreNotMovedByDragging()
		{
			const QList<Diagram *> order = m_pv->project()->diagrams();
			for (QTabWidget *tabs : {leftTabs(), tabsOf(m_pv->splitView())}) {
				QVERIFY(!tabs->tabBar()->isMovable());
				QTabBar *bar = tabs->tabBar();
				const QPoint from = bar->tabRect(0).center();
				const QPoint to = bar->tabRect(bar->count() - 1).center();
				QTest::mousePress(bar, Qt::LeftButton, {}, from);
				QTest::mouseMove(bar, (from + to) / 2);
				QTest::mouseMove(bar, to);
				QTest::mouseRelease(bar, Qt::LeftButton, {}, to);
				QCoreApplication::processEvents();
				QCOMPARE(m_pv->project()->diagrams(), order);
			}
				//The press may have chosen a tab: back as it was
			m_pv->showDiagram(m_first);
			tabsOf(m_pv->splitView())->setCurrentIndex(1);
			QCoreApplication::processEvents();
			focusAgain(leftTabs()->currentWidget());
			QCOMPARE(m_pv->splitView()->diagram(), m_second);
			QCOMPARE(leftDiagram(), m_first);
		}

		void eachPaneKeepsItsFolio()
		{
			QCOMPARE(leftDiagram(), m_first);
			Diagram *third = m_pv->project()->diagrams().at(2);
				//A tab chosen in the second pane
			QTabWidget *right = tabsOf(m_pv->splitView());
			right->setCurrentIndex(2);
			QCoreApplication::processEvents();
			QCOMPARE(m_pv->splitView()->diagram(), third);
			QCOMPARE(tabsOf(m_pv->splitView()), right);
			QCOMPARE(leftDiagram(), m_first);
			QCOMPARE(m_pv->currentDiagram(), m_pv->splitView());
				//A command of the second pane asks to show its folio
			third->showMe();
			QCoreApplication::processEvents();
			QCOMPARE(leftDiagram(), m_first);
			QCOMPARE(m_pv->splitView()->diagram(), third);
				//The focus in the first pane leaves the second one alone
			focusAgain(leftTabs()->currentWidget());
			QCOMPARE(m_pv->currentDiagram()->diagram(), m_first);
			QCOMPARE(m_pv->splitView()->diagram(), third);
			m_first->showMe();
			QCOMPARE(m_pv->splitView()->diagram(), third);
				//Back to the second folio for the next tests
			right->setCurrentIndex(1);
			QCoreApplication::processEvents();
			QCOMPARE(m_pv->splitView()->diagram(), m_second);
			focusAgain(leftTabs()->currentWidget());
			QCOMPARE(leftDiagram(), m_first);
		}

		void currentFollowsTheFocus()
		{
			DiagramView *tab_view = m_pv->currentDiagram();
			QSignalSpy activated(m_pv, &ProjectView::diagramActivated);
			focus(m_pv->splitView());
			QCOMPARE(m_pv->currentDiagram(), m_pv->splitView());
			QVERIFY(!activated.isEmpty());
			focus(tab_view);
			QCOMPARE(m_pv->currentDiagram(), tab_view);
			focus(m_pv->splitView());
			QCOMPARE(m_pv->currentDiagram()->diagram(), m_second);
		}

		void undoInTheSecondPane()
		{
			Diagram *diagram = m_pv->currentDiagram()->diagram();
			QCOMPARE(diagram, m_second);
			auto *text = new IndependentTextItem(QStringLiteral("pane B"));
			diagram->undoStack().push(
						new AddGraphicsObjectCommand(text, diagram, QPointF(50, 50)));
			QCOMPARE(text->scene(), diagram);
			QAction *undo = QetAppTest::action(QStringLiteral("undo"));
			if (undo && undo->isEnabled())
				undo->trigger();
			else
				diagram->undoStack().undo();
			QCoreApplication::processEvents();
			QVERIFY(!text->scene());
				//The undo in the second pane leaves the first one alone
			QCOMPARE(leftDiagram(), m_first);
			QCOMPARE(m_pv->splitView()->diagram(), m_second);
		}

		void removingTheShownFolioClosesThePane()
		{
			QSignalSpy changed(m_pv, &ProjectView::splitViewChanged);
			m_pv->removeDiagram(m_second, true);
			QCoreApplication::processEvents();
			QVERIFY(!m_pv->isSplit());
			QVERIFY(!changed.isEmpty());
			QVERIFY(m_pv->currentDiagram());
			QCOMPARE(m_pv->currentDiagram()->diagram(), m_first);
			QVERIFY(!QetAppTest::action(QStringLiteral("split_view"))->isChecked());
				//And it opens again on what is left
			m_pv->showInOtherPane(m_first);
			QVERIFY(m_pv->isSplit());
			QCOMPARE(m_pv->splitView()->diagram(), m_first);
			m_pv->setSplitView(false);
			QVERIFY(!m_pv->isSplit());
		}
};

QET_APP_TEST_MAIN(tst_splitview)

#include "tst_splitview.moc"
