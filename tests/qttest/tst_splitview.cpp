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
#include <QUndoStack>

/**
	Split view: two folios of one project side by side.

	* the action opens a second pane on another folio of the project;
	* the folio the commands work on follows the pane with the focus;
	* a command done in the second pane is undone;
	* removing the folio the second pane shows closes the pane.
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
			while (project->diagrams().size() < 2)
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
