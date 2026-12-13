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
#include "conductormultiedit.h"
#include "conductorproperties.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/conductortextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetmessagebox.h"
#include "ui/conductorpropertieswidget.h"

#include <QCheckBox>
#include <QDomDocument>
#include <QGraphicsRectItem>
#include <QGraphicsSimpleTextItem>
#include <QPainterPathStroker>
#include <QSettings>
#include <QTemporaryDir>
#include <QUndoStack>

/**
	"Add a second conductor text" (Brandon, 2026-12-06): the text of a
	conductor drawn twice, next to each terminal; off by default, so a
	project looks as it did.
*/
class tst_conductortextends : public QObject
{
	Q_OBJECT

	Conductor *m_conductor = nullptr;

	static qreal distance(const QRectF &rect, const QPointF &point)
	{
		const qreal dx = qMax(qMax(rect.left() - point.x(), 0.0), point.x() - rect.right());
		const qreal dy = qMax(qMax(rect.top() - point.y(), 0.0), point.y() - rect.bottom());
		return std::hypot(dx, dy);
	}

		//Two wires sharing a terminal: one potential
	struct Pair { Conductor *x; Conductor *y; };
	Pair potentialPair(const QPointF &at)
	{
		Diagram *diagram = QetAppTest::diagram();
		const ElementsLocation location(
			QStringLiteral("common://10_electric/10_allpole/114_connections/corner.elmt"));
		int state = 0;
		auto make = [&](const QPointF &pos) {
			Element *e = ElementFactory::Instance()->createElement(location, nullptr, &state);
			diagram->addItem(e);
			e->setPos(pos);
			return e;
		};
		Element *a = make(at);
		Element *b = make(at + QPointF(300, 0));
		Element *c = make(at + QPointF(600, 100));
		auto *x = new Conductor(a->terminals().first(), b->terminals().first());
		auto *y = new Conductor(b->terminals().first(), c->terminals().first());
		diagram->addItem(x);
		diagram->addItem(y);
		for (Conductor *w : {x, y}) {
			ConductorProperties p = w->properties();
			p.type = ConductorProperties::Multi;
			p.text = QStringLiteral("P1");
			p.m_show_text = true;
			w->setProperties(p);
		}
		return {x, y};
	}

private slots:
	void initTestCase()
	{
		QET::QetMessageBox::setNonInteractive(true);
		Diagram *diagram = QetAppTest::diagram();
		QVERIFY(diagram);
		const ElementsLocation location(
			QStringLiteral("common://10_electric/10_allpole/114_connections/corner.elmt"));
		int state = 0;
		Element *a = ElementFactory::Instance()->createElement(location, nullptr, &state);
		Element *b = ElementFactory::Instance()->createElement(location, nullptr, &state);
		QVERIFY(a && b);
		diagram->addItem(a);
		diagram->addItem(b);
		a->setPos(100, 100);
		b->setPos(500, 300);
		m_conductor = new Conductor(a->terminals().first(), b->terminals().first());
		diagram->addItem(m_conductor);
		QVERIFY(m_conductor->isValid());
		ConductorProperties properties = m_conductor->properties();
		properties.type = ConductorProperties::Multi;
		properties.text = QStringLiteral("W12");
		properties.m_show_text = true;
		m_conductor->setProperties(properties);
	}

	void offByDefaultAndKeptInXml()
	{
		ConductorProperties properties;
		QVERIFY(!properties.m_text_at_both_ends);
		QDomDocument document;
		QDomElement off = document.createElement(QStringLiteral("conductor"));
		properties.toXml(off);
			//Off: nothing new written
		QVERIFY(!off.hasAttribute(QStringLiteral("text_at_both_ends")));
		properties.m_text_at_both_ends = true;
		QDomElement on = document.createElement(QStringLiteral("conductor"));
		properties.toXml(on);
		ConductorProperties read;
		read.fromXml(on);
		QVERIFY(read.m_text_at_both_ends);
		ConductorProperties plain = properties;
		plain.m_text_at_both_ends = false;
		QVERIFY(plain != properties);
		read.fromXml(off);
		QVERIFY(!read.m_text_at_both_ends);

			//The default properties of new conductors
		QTemporaryDir dir;
		QSettings settings(dir.filePath(QStringLiteral("s.ini")), QSettings::IniFormat);
		properties.toSettings(settings, QStringLiteral("conductors"));
		ConductorProperties stored;
		stored.fromSettings(settings, QStringLiteral("conductors"));
		QVERIFY(stored.m_text_at_both_ends);
	}

	void twoTextsNextToTheEnds()
	{
		QVERIFY(!m_conductor->endTextItem());
		ConductorProperties properties = m_conductor->properties();
		properties.m_text_at_both_ends = true;
		m_conductor->setProperties(properties);
		ConductorTextItem *end = m_conductor->endTextItem();
		QVERIFY(end);
		QVERIFY(end->isVisibleTo(m_conductor));
		QCOMPARE(end->toPlainText(), QStringLiteral("W12"));
		ConductorTextItem *start = m_conductor->textItem();
		QCOMPARE(end->font().pointSize(), start->font().pointSize());

		const QPointF first = m_conductor->mapFromScene(m_conductor->terminal1->dockConductor());
		const QPointF last = m_conductor->mapFromScene(m_conductor->terminal2->dockConductor());
		const QRectF start_rect = start->mapRectToParent(start->boundingRect());
		const QRectF end_rect = end->mapRectToParent(end->boundingRect());
		QVERIFY2(distance(start_rect, first) < 15, qPrintable(QString::number(distance(start_rect, first))));
		QVERIFY2(distance(end_rect, last) < 15, qPrintable(QString::number(distance(end_rect, last))));
		QVERIFY(distance(start_rect, last) > 100);

			//The text follows a change
		properties = m_conductor->properties();
		properties.text = QStringLiteral("W13");
		m_conductor->setProperties(properties);
		QCOMPARE(m_conductor->endTextItem()->toPlainText(), QStringLiteral("W13"));

			//Off again: one text
		properties.m_text_at_both_ends = false;
		m_conductor->setProperties(properties);
		QVERIFY(!m_conductor->endTextItem());
	}

	void horizontalKeepsOffTheSymbolAndFollowsTheText()
	{
		Diagram *diagram = QetAppTest::diagram();
		const ElementsLocation location(
			QStringLiteral("common://10_electric/10_allpole/114_connections/corner.elmt"));
		int state = 0;
		Element *a = ElementFactory::Instance()->createElement(location, nullptr, &state);
		Element *b = ElementFactory::Instance()->createElement(location, nullptr, &state);
		QVERIFY(a && b);
		diagram->addItem(a);
		diagram->addItem(b);
		a->setPos(100, 600);
		b->setPos(500, 600);
		Terminal *ta = nullptr, *tb = nullptr;
			//The terminals facing each other: a horizontal wire
		for (Terminal *t : a->terminals())
			if (!ta || t->dockConductor().x() > ta->dockConductor().x()) ta = t;
		for (Terminal *t : b->terminals())
			if (!tb || t->dockConductor().x() < tb->dockConductor().x()) tb = t;
		auto *conductor = new Conductor(ta, tb);
		diagram->addItem(conductor);
		QVERIFY(conductor->isValid());
		ConductorProperties properties = conductor->properties();
		properties.type = ConductorProperties::Multi;
		properties.text = QStringLiteral("X1");
		properties.m_show_text = true;
		properties.m_text_at_both_ends = true;
		properties.text_color = Qt::red;
		conductor->setProperties(properties);
		ConductorTextItem *end = conductor->endTextItem();
		QVERIFY(end);

			//The same colour as the text of the conductor
		QCOMPARE(end->defaultTextColor(), conductor->textItem()->defaultTextColor());

			//A longer text is placed again, still next to its end
		properties.text = QStringLiteral("A MUCH LONGER TEXT");
		conductor->setProperties(properties);
		const QPointF last = conductor->mapFromScene(conductor->terminal2->dockConductor());
		QRectF end_rect = end->mapRectToParent(end->boundingRect());
		QVERIFY2(distance(end_rect, last) < 15, qPrintable(QString::number(distance(end_rect, last))));

			//Something of the symbol where the text would stand: the
			//text moves off it
		auto *block = new QGraphicsRectItem(b);
		block->setRect(b->mapRectFromScene(conductor->mapRectToScene(end_rect)).adjusted(-2, -1, 2, 0));
		properties.text = QStringLiteral("A MUCH LONGER TEXT.");
		conductor->setProperties(properties);
		end_rect = end->mapRectToParent(end->boundingRect());
		QVERIFY(!conductor->mapRectFromScene(block->sceneBoundingRect()).adjusted(0.5, 0.5, -0.5, -0.5).intersects(end_rect));
		QVERIFY(!conductor->mapRectFromScene(b->mapRectToScene(b->drawingRect())).adjusted(0.5, 0.5, -0.5, -0.5).intersects(end_rect));
		delete block;
	}

	void neighboursDoNotOverlapInAnyOrder()
	{
		Diagram *diagram = QetAppTest::diagram();
		const ElementsLocation location(
			QStringLiteral("common://10_electric/10_allpole/114_connections/corner.elmt"));
		int state = 0;
		auto make = [&](const QPointF &pos) {
			Element *e = ElementFactory::Instance()->createElement(location, nullptr, &state);
			diagram->addItem(e);
			e->setPos(pos);
			return e;
		};
			//Two parallel horizontal wires 6 px apart, arriving from the
			//left at two terminals next to each other
		Element *a1 = make(QPointF(100, 1500));
		Element *b1 = make(QPointF(500, 1500));
		Element *a2 = make(QPointF(100, 1506));
		Element *b2 = make(QPointF(500, 1506));
		auto facing = [](Element *e, bool right) {
			Terminal *found = nullptr;
			for (Terminal *t : e->terminals())
				if (!found || (right ? t->dockConductor().x() > found->dockConductor().x()
									 : t->dockConductor().x() < found->dockConductor().x()))
					found = t;
			return found;
		};
		auto *x = new Conductor(facing(a1, true), facing(b1, false));
		auto *y = new Conductor(facing(a2, true), facing(b2, false));
		diagram->addItem(x);
		diagram->addItem(y);
		QVERIFY(x->isValid() && y->isValid());
		auto set = [](Conductor *c, const QString &text, bool both) {
			ConductorProperties p = c->properties();
			p.type = ConductorProperties::Multi;
			p.text = text;
			p.m_show_text = true;
			p.m_text_at_both_ends = both;
			c->setProperties(p);
		};
		auto rects = [](Conductor *c) {
			return QList<QRectF>{c->textItem()->sceneBoundingRect(),
								 c->endTextItem()->sceneBoundingRect()};
		};
		auto overlap = [](const QList<QRectF> &a, const QList<QRectF> &b) {
			for (const QRectF &r : a)
				for (const QRectF &q : b)
					if (r.adjusted(0.5, 0.5, -0.5, -0.5).intersects(q)) return true;
			return false;
		};

			//Each alone, where it would stand without the other: they
			//would overlap
		set(y, QStringLiteral("L1-3"), false);
		set(x, QStringLiteral("L1-1"), true);
		const QList<QRectF> alone_x = rects(x);
		set(x, QStringLiteral("L1-1"), false);
		set(y, QStringLiteral("L1-3"), true);
		const QList<QRectF> alone_y = rects(y);
		QVERIFY2(overlap(alone_x, alone_y), "the case does not make the texts meet");

			//Both: they keep off each other
		set(x, QStringLiteral("L1-1"), true);
		const QList<QRectF> first_x = rects(x), first_y = rects(y);
		QVERIFY(!overlap(first_x, first_y));

			//Placed the other way round: the same places
		set(x, QStringLiteral("L1-1"), false);
		set(y, QStringLiteral("L1-3"), false);
		set(y, QStringLiteral("L1-3"), true);
		set(x, QStringLiteral("L1-1"), true);
		QCOMPARE(rects(x), first_x);
		QCOMPARE(rects(y), first_y);
	}

	void secondTextStaysOnItsWire()
	{
		const Pair pair = potentialPair(QPointF(100, 2500));
		QVERIFY(pair.x->isValid() && pair.y->isValid());
		QVERIFY(pair.x->relatedPotentialConductors().contains(pair.y));

			//Set on one wire of the potential, as the dialog does
		ConductorProperties p = pair.x->properties();
		p.m_text_at_both_ends = true;
		p.color = Qt::blue;
		pair.x->setPropertyToPotential(p);
		QVERIFY(pair.x->properties().m_text_at_both_ends);
		QVERIFY(!pair.y->properties().m_text_at_both_ends);
		QVERIFY(!pair.y->endTextItem());
			//The rest still goes to the potential
		QCOMPARE(pair.y->properties().color, QColor(Qt::blue));

			//The Selection properties panel, "apply to the potential"
		pair.x->setPropertyToPotential(pair.x->properties());
		p = pair.x->properties();
		p.m_text_at_both_ends = false;
		pair.x->setProperties(p);
		const ConductorProperties shown = pair.y->properties();
		ConductorProperties edited = shown;
		edited.m_text_at_both_ends = true;
		const QList<Conductor *> targets{pair.y, pair.x};
		QUndoStack stack;
		stack.push(ConductorMultiEdit::undo(targets, shown, edited,
			QSet<Conductor *>(), QSet<Conductor *>{pair.y}));
		QVERIFY(pair.y->properties().m_text_at_both_ends);
		QVERIFY(!pair.x->properties().m_text_at_both_ends);
	}

	void pasteFormatInOneStep()
	{
		const Pair first = potentialPair(QPointF(100, 3000));
		const Pair second = potentialPair(QPointF(100, 3500));
		ConductorProperties format = first.x->properties();
		format.color = Qt::red;
		format.cond_size = 3;
		format.text_size = 14;
		format.m_text_at_both_ends = true;
		format.text = QStringLiteral("SOURCE");
		first.x->setProperties(format);

		QVERIFY(!Conductor::hasCopiedFormat());
		QVERIFY(!Conductor::pasteFormat({second.x}));
		Conductor::copyFormat(first.x->properties());
		QVERIFY(Conductor::hasCopiedFormat());

		ConductorProperties own = second.y->properties();
		own.text = QStringLiteral("KEEP");
		second.y->setProperties(own);
		const ConductorProperties before_x = second.x->properties();
		const ConductorProperties before_y = second.y->properties();

		Diagram *diagram = QetAppTest::diagram();
		const int count = diagram->undoStack().count();
		QUndoCommand *undo = Conductor::pasteFormat({second.x, second.y});
		QVERIFY(undo);
		diagram->undoStack().push(undo);
		QCOMPARE(diagram->undoStack().count(), count + 1);
		for (Conductor *c : {second.x, second.y}) {
			QCOMPARE(c->properties().color, QColor(Qt::red));
			QCOMPARE(c->properties().cond_size, 3.0);
			QCOMPARE(c->properties().text_size, 14);
			QVERIFY(c->properties().m_text_at_both_ends);
		}
			//Each keeps its own text
		QCOMPARE(second.y->properties().text, QStringLiteral("KEEP"));
		QCOMPARE(second.x->properties().text, QStringLiteral("P1"));

		diagram->undoStack().undo();
		QCOMPARE(second.x->properties(), before_x);
		QCOMPARE(second.y->properties(), before_y);
	}

	void movedSecondTextKeptInXml()
	{
		const Pair pair = potentialPair(QPointF(100, 4000));
		ConductorProperties p = pair.x->properties();
		p.m_text_at_both_ends = true;
		pair.x->setProperties(p);
		ConductorTextItem *end = pair.x->endTextItem();
		QVERIFY(end);
		QVERIFY(end->flags() & QGraphicsItem::ItemIsMovable);
		const QPointF placed = end->pos();

			//Not moved: nothing new written
		QDomDocument document;
		QHash<Terminal *, int> table;
		QDomElement plain = pair.x->toXml(document, table);
		QVERIFY(!plain.hasAttribute(QStringLiteral("end_text_x")));

		const QPointF moved = placed + QPointF(0, 6);
		Diagram *diagram = QetAppTest::diagram();
		pair.x->endTextMovedByUser(placed, moved);
		QCOMPARE(pair.x->endTextItem()->pos(), moved);
		QVERIFY(!pair.y->properties().m_end_text_moved);

		QDomElement saved = pair.x->toXml(document, table);
		QVERIFY(saved.hasAttribute(QStringLiteral("end_text_x")));

			//Read back by a conductor between the same terminals
		auto *copy = new Conductor(pair.x->terminal1, pair.x->terminal2);
		diagram->addItem(copy);
		QVERIFY(copy->fromXml(saved));
		QVERIFY(copy->endTextItem());
		QCOMPARE(copy->endTextItem()->pos(), moved);
		diagram->removeItem(copy);
		delete copy;

			//Undone: back next to its end
		diagram->undoStack().undo();
		QVERIFY(!pair.x->properties().m_end_text_moved);
		QCOMPARE(pair.x->endTextItem()->pos(), placed);
	}

	void movedSecondTextFollowsTheWire()
	{
		const Pair pair = potentialPair(QPointF(100, 4800));
		ConductorProperties p = pair.x->properties();
		p.m_text_at_both_ends = true;
		pair.x->setProperties(p);
		ConductorTextItem *end = pair.x->endTextItem();
		QVERIFY(end);

			//Moved by the user along its wire
		const QPointF placed = end->pos();
		const QPointF moved = pair.x->textBesideWire(placed + QPointF(-60, 0));
		pair.x->endTextMovedByUser(placed, moved);
		QCOMPARE(end->pos(), moved);

			//The wire goes elsewhere: the text goes with it
		Element *first = pair.x->terminal1->parentElement();
		first->setPos(first->pos() + QPointF(0, 240));
		pair.x->updatePath();
		QPainterPathStroker stroker;
		stroker.setWidth(2 * end->boundingRect().height() + 4);
		const QPainterPath near = stroker.createStroke(pair.x->path());
		QVERIFY2(near.contains(end->mapRectToParent(end->boundingRect()).center()),
				 "the second text left its wire");
			//Saved where it is now
		QDomDocument document;
		QHash<Terminal *, int> table;
		const QDomElement saved = pair.x->toXml(document, table);
		QVERIFY(qAbs(saved.attribute(QStringLiteral("end_text_x")).toDouble() - end->pos().x()) < 0.01);
		QVERIFY(qAbs(saved.attribute(QStringLiteral("end_text_y")).toDouble() - end->pos().y()) < 0.01);
	}

	void movedSecondTextTouchesItsWire()
	{
			//Brandon's project: an L wire, the first text upright on the
			//upright segment, the second one lying along the other one
		const Pair pair = potentialPair(QPointF(100, 5600));
		Element *first = pair.x->terminal1->parentElement();
		first->setPos(first->pos() + QPointF(0, 300));
		pair.x->updatePath();
		ConductorProperties p = pair.x->properties();
		p.m_text_at_both_ends = true;
		p.verti_rotate_text = 270;
		p.horiz_rotate_text = 0;
		pair.x->setProperties(p);
		ConductorTextItem *end = pair.x->endTextItem();
		QVERIFY(end);

		auto touches = [&]() {
			QPainterPathStroker stroker;
			stroker.setWidth(4);
			const QPainterPath wire = stroker.createStroke(pair.x->path());
			const QRectF rect = end->mapRectToParent(end->boundingRect());
			return wire.intersects(rect) && !wire.contains(rect.center());
		};
		QVERIFY(touches());

			//Dragged and let go, as the mouse does
		const QPointF placed = end->pos();
		const QPointF moved = pair.x->textBesideWire(placed + QPointF(-40, 30), end);
		end->setPos(moved);
		pair.x->endTextMovedByUser(placed, moved);
		QCOMPARE(end->pos(), moved);
		QVERIFY2(touches(), "the second text is away from its wire");
	}

	void secondTextFromTheEnd()
	{
		const Pair pair = potentialPair(QPointF(100, 4400));
		ConductorProperties p = pair.x->properties();
		p.m_text_at_both_ends = true;
		pair.x->setProperties(p);
		QVERIFY(pair.x->endTextItem());

			//Half way: further from the second end than at 10 %
		const QPointF end = pair.x->terminal2->scenePos();
		auto distance = [&]() {
			return QLineF(end, pair.x->endTextItem()->sceneBoundingRect().center()).length();
		};
		p.m_end_text_at = 0.1;
		pair.x->setProperties(p);
		const qreal near = distance();
		p.m_end_text_at = 0.5;
		pair.x->setProperties(p);
		QVERIFY(distance() > near);

			//Saved, read back, and only on this wire
		QDomDocument document;
		QHash<Terminal *, int> table;
		QDomElement saved = pair.x->toXml(document, table);
		QCOMPARE(saved.attribute(QStringLiteral("end_text_at")).toDouble(), 0.5);
		QCOMPARE(pair.y->properties().m_end_text_at, qreal(-1));
	}

	void theEditorHasTheOption()
	{
		ConductorProperties properties;
		properties.m_text_at_both_ends = true;
		ConductorPropertiesWidget widget(properties);
		auto *box = widget.findChild<QCheckBox *>(QStringLiteral("m_text_at_both_ends_cb"));
		QVERIFY(box);
		QVERIFY(box->isChecked());
		QCOMPARE(box->text(), QStringLiteral("Add a second conductor text"));
		box->setChecked(false);
		QVERIFY(!widget.properties().m_text_at_both_ends);
	}
};

int main(int argc, char **argv)
{
	QStandardPaths::setTestModeEnabled(true);
	QApplication app(argc, argv);
	QCoreApplication::setOrganizationName("FaseCAD");
	QCoreApplication::setApplicationName("FaseCAD");
	QTemporaryDir home;
	if (!home.isValid())
		return 1;
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home.filePath("settings"));
	QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, home.filePath("settings"));
	QETApp::applyDirectoryArguments(QETArguments(QList<QString>{
		"--config-dir=" + home.filePath("config"),
		"--data-dir=" + home.filePath("data"),
		QStringLiteral("--common-elements-dir=" QET_ELEMENTS_DIR "/")}));
	QETApp qetapp;
	QCoreApplication::processEvents();
	tst_conductortextends test;
	return QTest::qExec(&test, argc, argv);
}
#include "tst_conductortextends.moc"
