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

#include "autoNum/assignvariables.h"
#include "TerminalStrip/GraphicsItem/terminalstripdrawer.h"
#include "TerminalStrip/GraphicsItem/terminalstripitem.h"
#include "TerminalStrip/GraphicsItem/trueterminalstrip.h"
#include "TerminalStrip/UndoCommand/showxreffunctioncommand.h"
#include "TerminalStrip/realterminal.h"
#include "TerminalStrip/terminalfunctions.h"
#include "TerminalStrip/terminalstrip.h"
#include "diagram.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/functiontextitem.h"
#include "qetproject.h"
#include "xml/terminalstripitemxml.h"

#include <QDomDocument>
#include <QUndoStack>

/**
	The rows of cross references and functions of a terminal strip
	summary (Brandon, 2026-12-11): saved with the summary, off for one
	saved before them, switched with one step of undo; in the terminal
	diagram style the function text comes first.

	fixtures/every_feature.qet has the strip X1.
*/
class tst_terminalsummaryrows : public QObject
{
	Q_OBJECT

	QETProject *m_project = nullptr;

	TerminalStrip *strip() const
	{
		const auto strips = m_project->terminalStrip();
		return strips.isEmpty() ? nullptr : strips.first();
	}

private slots:
	void init()
	{
		const QString fixture = QFINDTESTDATA("fixtures/every_feature.qet");
		QVERIFY(!fixture.isEmpty());
		m_project = new QETProject(fixture);
		QCOMPARE(m_project->state(), QETProject::Ok);
		QVERIFY(strip());
	}

	void cleanup()
	{
		delete m_project;
		m_project = nullptr;
	}

	void keptInTheProjectAndOffForAnOldOne()
	{
		Diagram *diagram = m_project->diagrams().first();
		auto *item = new TerminalStripItem(strip());
		diagram->addItem(item);
		QVERIFY(!item->showXrefFunction());
		item->setShowXrefFunction(true);

		QDomDocument document;
		QDomElement root = document.createElement(QStringLiteral("diagram"));
		const QDomElement items = TerminalStripItemXml::toXml(
					QVector<TerminalStripItem *>{item}, document);
		root.appendChild(items);
		const QDomElement child = items.firstChildElement();
		const QDomElement saved = root;
		QCOMPARE(child.attribute(QStringLiteral("xref_function")), QStringLiteral("true"));
		const auto read = TerminalStripItemXml::fromXml(diagram, saved);
		QCOMPARE(read.size(), 1);
		QVERIFY(read.first()->showXrefFunction());

			//Saved before the rows: no attribute, no rows
		QDomElement old = saved.cloneNode(true).toElement();
		old.firstChildElement().firstChildElement().removeAttribute(QStringLiteral("xref_function"));
		const auto read_old = TerminalStripItemXml::fromXml(diagram, old);
		QCOMPARE(read_old.size(), 1);
		QVERIFY(!read_old.first()->showXrefFunction());

			//Switched on with one step of undo
		QUndoStack stack;
		stack.push(new ShowXrefFunctionCommand({read_old.first(), item}, true));
		QVERIFY(read_old.first()->showXrefFunction());
		QVERIFY(item->showXrefFunction());
		stack.undo();
		QVERIFY(!read_old.first()->showXrefFunction());
		QVERIFY(item->showXrefFunction());
		stack.redo();
		QVERIFY(read_old.first()->showXrefFunction());
	}

	void theFunctionTextComesFirstAndFollowsItsChanges()
	{
			//A terminal of the strip and its folio
		Element *terminal = nullptr;
		for (const auto &real : strip()->realTerminals())
			if (real && real->isElement()) { terminal = real->element(); break; }
		QVERIFY(terminal && terminal->diagram());
		const QRectF at = terminal->sceneBoundingRect();

		auto columnOf = [&]() {
			TerminalStripDrawer::TrueTerminalStrip drawn(strip());
			for (const auto &physical : drawn.physicalTerminal())
				for (const auto &real : physical->realTerminals())
					if (real->xref() == autonum::AssignVariables::genericXref(terminal))
						return real->diagramColumn();
			return TerminalStripDrawer::DiagramColumn();
		};

			//A function text over it: the terminal diagram style takes it
		auto *text = new FunctionTextItem(QStringLiteral("Motor bomba P1"));
		terminal->diagram()->addItem(text);
		text->setTextWidth(at.width() + 40);
		text->setPos(at.left() - 20, at.top() - 200);
		QCOMPARE(TerminalFunctions::functionOf(terminal), QStringLiteral("Motor bomba P1"));
		QCOMPARE(columnOf().function_of_text, QStringLiteral("Motor bomba P1"));

			//Edited: the new words, not the ones kept from before
		text->setPlainText(QStringLiteral("Motor bomba P2"));
		QCOMPARE(TerminalFunctions::functionOf(terminal), QStringLiteral("Motor bomba P2"));

			//Moved away to its right and under it: not found any more
		text->setPos(at.right() + 5000, at.bottom() + 5000);
		const QString after_move = TerminalFunctions::functionOf(terminal);
		QVERIFY(after_move != QStringLiteral("Motor bomba P2"));

			//Taken off the folio: gone as well
		text->setPos(at.left() - 20, at.top() - 200);
		QCOMPARE(TerminalFunctions::functionOf(terminal), QStringLiteral("Motor bomba P2"));
		terminal->diagram()->removeItem(text);
		QVERIFY(TerminalFunctions::functionOf(terminal) != QStringLiteral("Motor bomba P2"));
		delete text;
	}
};

QET_APP_TEST_MAIN(tst_terminalsummaryrows)
#include "tst_terminalsummaryrows.moc"
