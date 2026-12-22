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
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "TerminalStrip/UndoCommand/changeterminallevel.h"
#include "TerminalStrip/UndoCommand/groupterminalscommand.h"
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

#include <QSpinBox>
#include <QTableView>
#include <QTemporaryDir>
#include <QUndoStack>
#include <QtTest>

/**
	Multi-level terminals (Brandon, 2026-12-22): grouped, the levels take
	the order of the plan (the first on the schematic is level 0); a level
	moves by changing place with the one there; the levels of a strip can
	be put back in the order of the plan; symbols of different names
	grouped by hand stay grouped through the auto import (their block key);
	a project opens with the levels it was saved with.
*/
class tst_terminallevels : public QObject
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

	static QVector<Element *> levels(const QSharedPointer<PhysicalTerminal> &physical)
	{
		QVector<Element *> list;
		for (const auto &real : physical->realTerminals())
			list << real->element();
		return list;
	}

private slots:
	void initTestCase()
	{
		QETProject::setBackupEnabled(false);
	}

		/// Placed bottom up, grouped: the top one is level 0
	void groupingGivesLevelsByPosition()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *bottom = place(folio, QPointF(100, 300), "X1:1");
		TerminalElement *middle = place(folio, QPointF(100, 200), "X1:2");
		TerminalElement *top = place(folio, QPointF(100, 100), "X1:3");
		QVERIFY(bottom && middle && top);
		TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), "X1");
		QVERIFY(strip->addTerminal(bottom) && strip->addTerminal(middle) && strip->addTerminal(top));
		const auto receiver = bottom->realTerminal()->physicalTerminal();
		project.undoStack()->push(new GroupTerminalsCommand(
			strip, receiver, {middle->realTerminal(), top->realTerminal()}));
		QCOMPARE(levels(receiver), (QVector<Element *>{top, middle, bottom}));
		QCOMPARE(top->realTerminal()->level(), 0);
		project.undoStack()->undo();
		QCOMPARE(strip->physicalTerminalCount(), 3);
		QCOMPARE(levels(receiver), (QVector<Element *>{bottom}));
		project.undoStack()->redo();
		QCOMPARE(levels(receiver), (QVector<Element *>{top, middle, bottom}));
	}

		/// On two folios: the folio first, then the place; a spare last
	void acrossFoliosByFolio()
	{
		QETProject project;
		Diagram *first = project.addNewDiagram();
		Diagram *second = project.addNewDiagram();
		TerminalElement *on_second = place(second, QPointF(0, 0), "X1:1");
		TerminalElement *on_first = place(first, QPointF(500, 500), "X1:2");
		QVERIFY(on_second && on_first);
		TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), "X1");
		QVERIFY(strip->addTerminal(on_second) && strip->addTerminal(on_first));
		const auto spares = strip->insertSpareTerminals(2, {RealTerminal::createSpare(ElementData())});
		QCOMPARE(spares.size(), 1);
		const auto spare = spares.first()->realTerminals().first();
		const auto receiver = on_second->realTerminal()->physicalTerminal();
		project.undoStack()->push(new GroupTerminalsCommand(
			strip, receiver, {spare, on_first->realTerminal()}));
		QCOMPARE(receiver->realTerminals(),
				 (QVector<QSharedPointer<RealTerminal>>{on_first->realTerminal(),
														on_second->realTerminal(), spare}));
	}

		/// A level moved changes place with the one there
	void levelChangeSwaps()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *a = place(folio, QPointF(100, 100), "X1:1");
		TerminalElement *b = place(folio, QPointF(100, 200), "X1:2");
		TerminalElement *c = place(folio, QPointF(100, 300), "X1:3");
		QVERIFY(a && b && c);
		TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), "X1");
		QVERIFY(strip->addTerminal(a) && strip->addTerminal(b) && strip->addTerminal(c));
		const auto receiver = a->realTerminal()->physicalTerminal();
		project.undoStack()->push(new GroupTerminalsCommand(
			strip, receiver, {b->realTerminal(), c->realTerminal()}));
		QCOMPARE(levels(receiver), (QVector<Element *>{a, b, c}));
		project.undoStack()->push(new ChangeTerminalLevel(strip, a->realTerminal(), 2));
		QCOMPARE(levels(receiver), (QVector<Element *>{c, b, a}));
		QCOMPARE(receiver->levelCount(), 3);
		project.undoStack()->undo();
		QCOMPARE(levels(receiver), (QVector<Element *>{a, b, c}));
	}

	void reorderLevelsCommand()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *a = place(folio, QPointF(100, 100), "X1:1");
		TerminalElement *b = place(folio, QPointF(100, 200), "X1:2");
		QVERIFY(a && b);
		TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), "X1");
		QVERIFY(strip->addTerminal(a) && strip->addTerminal(b));
		const auto receiver = b->realTerminal()->physicalTerminal();
			//Grouped as an old project has them: against the plan
		QVERIFY(strip->groupTerminals(receiver, {a->realTerminal()}));
		QCOMPARE(levels(receiver), (QVector<Element *>{b, a}));
		auto *reorder = new ReorderLevelsCommand(strip, strip->physicalTerminal());
		QCOMPARE(reorder->count(), 1);
		project.undoStack()->push(reorder);
		QCOMPARE(levels(receiver), (QVector<Element *>{a, b}));
		project.undoStack()->undo();
		QCOMPARE(levels(receiver), (QVector<Element *>{b, a}));
		project.undoStack()->redo();
		QCOMPARE(levels(receiver), (QVector<Element *>{a, b}));
	}

		/// Different names with one block key: one terminal after the import
	void keyGroupsDifferentLabels()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *a = place(folio, QPointF(100, 200), "X1:1");
		TerminalElement *b = place(folio, QPointF(100, 100), "X1:L");
		TerminalElement *c = place(folio, QPointF(300, 100), "X1:2");
		QVERIFY(a && b && c);
		for (TerminalElement *t : {a, b}) {
			DiagramContext info = t->elementInformations();
			info.addValue(RealTerminal::blockInfoKey(), QStringLiteral("block-1"));
			t->setElementInformations(info);
		}
		const auto result = TerminalStripAutoImport::importFreeTerminals(&project);
		QCOMPARE(result.terminals, 3);
		TerminalStrip *strip = a->realTerminal()->parentStrip();
		QVERIFY(strip);
		QCOMPARE(strip->physicalTerminalCount(), 2);
		const auto physical = a->realTerminal()->physicalTerminal();
		QCOMPARE(levels(physical), (QVector<Element *>{b, a}));
		QCOMPARE(c->realTerminal()->physicalTerminal()->levelCount(), 1);
	}

		/// Saved with levels against the plan: opened with the same
	void oldProjectKeepsItsLevels()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath("levels.qet");
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			TerminalElement *a = place(folio, QPointF(100, 100), "X1:1");
			TerminalElement *b = place(folio, QPointF(100, 200), "X1:2");
			QVERIFY(a && b);
			TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), "X1");
			QVERIFY(strip->addTerminal(a) && strip->addTerminal(b));
			QVERIFY(strip->groupTerminals(b->realTerminal()->physicalTerminal(), {a->realTerminal()}));
			project.setFilePath(path);
			QVERIFY(project.write().isOk());
		}
		QETProject reopened(path);
		QCOMPARE(reopened.state(), QETProject::Ok);
		reopened.loadFolios();
		QCOMPARE(reopened.terminalStrip().size(), 1);
		TerminalStrip *strip = reopened.terminalStrip().first();
		QCOMPARE(strip->physicalTerminalCount(), 1);
		const auto reals = strip->physicalTerminal(0)->realTerminals();
		QCOMPARE(reals.size(), 2);
		QCOMPARE(reals.at(0)->label(), QStringLiteral("X1:2"));
		QCOMPARE(reals.at(1)->label(), QStringLiteral("X1:1"));
	}

		/// Brandon's case: level typed in the Stage cell, focus elsewhere,
		/// Apply -- the level stays and is applied
	void levelTypedInTheCellStays()
	{
		QETProject project;
		Diagram *folio = project.addNewDiagram();
		TerminalElement *a = place(folio, QPointF(100, 100), "X1:1");
		TerminalElement *b = place(folio, QPointF(100, 200), "X1:2");
		TerminalElement *c = place(folio, QPointF(300, 100), "X1:3");
		QVERIFY(a && b && c);
		TerminalStrip *strip = project.newTerminalStrip(QString(), QString(), "X1");
		QVERIFY(strip->addTerminal(a) && strip->addTerminal(b) && strip->addTerminal(c));
		project.undoStack()->push(new GroupTerminalsCommand(
			strip, a->realTerminal()->physicalTerminal(), {b->realTerminal()}));
		QCOMPARE(a->realTerminal()->level(), 0);

		TerminalStripEditor editor(&project);
		editor.setCurrentStrip(strip);
		auto *view = editor.findChild<QTableView *>("m_table_widget");
		QVERIFY(view && view->model());
		QAbstractItemModel *model = view->model();
		QCOMPARE(model->rowCount(), 3);
		int row_a = -1, row_c = -1;
		for (int row = 0 ; row < model->rowCount() ; ++row) {
			const QString label = model->index(row, TerminalStripModel::Label).data().toString();
			if (label == "X1:1") row_a = row;
			if (label == "X1:3") row_c = row;
		}
		QVERIFY(row_a >= 0 && row_c >= 0);
		const QModelIndex cell = model->index(row_a, TerminalStripModel::Level);
		QVERIFY(model->flags(cell) & Qt::ItemIsEditable);
			//The editor of the cell: a spin box of the levels it has, which
			//commits its value as the focus leaves it
		auto *spin = qobject_cast<QSpinBox *>(view->itemDelegate()->createEditor(
			view->viewport(), QStyleOptionViewItem(), cell));
		QVERIFY(spin);
		QCOMPARE(spin->maximum(), 1);
		spin->setValue(1);
		view->itemDelegate()->setModelData(spin, model, cell);
		delete spin;
		QCOMPARE(model->data(cell).toInt(), 1);
			//A level the terminal does not have is refused, never kept
		QVERIFY(!model->setData(cell, 2, Qt::EditRole));
		QCOMPARE(model->data(cell).toInt(), 1);
			//One level only: not editable, and the tip says why
		const QModelIndex single = model->index(row_c, TerminalStripModel::Level);
		QVERIFY(!(model->flags(single) & Qt::ItemIsEditable));
		QVERIFY(!model->data(single, Qt::ToolTipRole).toString().isEmpty());

		editor.apply();
		QCOMPARE(a->realTerminal()->level(), 1);
		QCOMPARE(b->realTerminal()->level(), 0);
		project.undoStack()->undo();
		QCOMPARE(a->realTerminal()->level(), 0);
	}
};

QET_APP_TEST_MAIN(tst_terminallevels)
#include "tst_terminallevels.moc"
