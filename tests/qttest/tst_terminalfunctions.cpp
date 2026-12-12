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
#include "factory/elementfactory.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/functiontextitem.h"
#include "qetmessagebox.h"
#include "TerminalStrip/terminalfunctions.h"
#include "TerminalStrip/GraphicsItem/terminalstripdrawer.h"
#include "TerminalStrip/GraphicsItem/properties/terminalstriplayoutpattern.h"

#include <QImage>
#include <QPainter>

#include <QSettings>
#include <QTemporaryDir>

namespace {
using namespace TerminalStripDrawer;
struct FakeReal : AbstractRealTerminalInterface {
	QString m_label;
	QString label() const override { return m_label; }
	bool isBridged() const override { return false; }
	AbstractBridgeInterface *bridge() const override { return nullptr; }
	QString xref() const override { return QStringLiteral("12-C3"); }
	QString function() const override { return m_label == QLatin1String("1") ? QStringLiteral("Motor bomba P1") : TerminalFunctions::notFound(); }
};
struct FakePhysical : AbstractPhysicalTerminalInterface {
	QSharedPointer<AbstractRealTerminalInterface> m_real;
	QVector<QSharedPointer<AbstractRealTerminalInterface>> realTerminals() const override { return {m_real}; }
};
struct FakeStrip : AbstractTerminalStripInterface {
	QVector<QSharedPointer<AbstractPhysicalTerminalInterface>> m_terminals;
	QString installation() const override { return QString(); }
	QString location() const override { return QString(); }
	QString name() const override { return QStringLiteral("X1"); }
	QVector<QSharedPointer<AbstractPhysicalTerminalInterface>> physicalTerminal() const override { return m_terminals; }
};
	//Not white in @p rect of @p image
bool inked(const QImage &image, const QRect &rect)
{
	for (int y = qMax(0, rect.top()); y <= qMin(image.height() - 1, rect.bottom()); ++y)
		for (int x = qMax(0, rect.left()); x <= qMin(image.width() - 1, rect.right()); ++x)
			if (image.pixel(x, y) != qRgb(255, 255, 255)) return true;
	return false;
}
}

/**
	The function of a terminal in a terminal strip summary (Brandon,
	2026-12-11)
*/
class tst_terminalfunctions : public QObject
{
	Q_OBJECT

	Element *terminal(const QPointF &pos)
	{
		const ElementsLocation location(QStringLiteral(
			"common://10_electric/10_allpole/130_terminals_terminal_strips/bornedouble.elmt"));
		int state = 0;
		Element *e = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (e) {
			QetAppTest::diagram()->addItem(e);
			e->setPos(pos);
		}
		return e;
	}

	FunctionTextItem *function(const QString &text, const QPointF &pos, qreal width)
	{
		auto *item = new FunctionTextItem(text);
		QetAppTest::diagram()->addItem(item);
		item->setPos(pos);
		item->setTextWidth(width);
		return item;
	}

private slots:
	void initTestCase()
	{
		QET::QetMessageBox::setNonInteractive(true);
		QVERIFY(QetAppTest::diagram());
	}

	void theTextOverTheTerminal()
	{
		Element *t = terminal(QPointF(1000, 400));
		QVERIFY(t);
			//Nothing yet
		QCOMPARE(TerminalFunctions::functionOf(t), TerminalFunctions::notFound());
			//Starting to its left: its function, over or under it
		function(QStringLiteral("Lighting"), QPointF(600, 100), 200);
		QCOMPARE(TerminalFunctions::functionOf(t), QStringLiteral("Lighting"));
			//Starting nearer on its left: that one
		function(QStringLiteral("Pumps"), QPointF(950, 700), 200);
		QCOMPARE(TerminalFunctions::functionOf(t), QStringLiteral("Pumps"));
			//Starting to its right: not its function, even over it
		function(QStringLiteral("Right"), QPointF(1010, 100), 200);
		QCOMPARE(TerminalFunctions::functionOf(t), QStringLiteral("Pumps"));
			//Two starting at the same place: the nearer in height
		function(QStringLiteral("Pump 2"), QPointF(950, 300), 200);
		QCOMPARE(TerminalFunctions::functionOf(t), QStringLiteral("Pump 2"));
	}

		//Brandon's case (2026-12-12): one function text starting left of a
		//strip of five terminals, a little under them, ending before the
		//last one: it is the function of all five
	void aTextAppliesFromWhereItStarts()
	{
		QList<Element *> strip;
		for (int i = 0; i < 5; ++i) {
			strip << terminal(QPointF(3100 + 34 * i, 3000));
			QVERIFY(strip.last());
		}
		function(QStringLiteral("INPUT POWER"), QPointF(3060, 3100), 0);
		for (Element *t : std::as_const(strip)) {
			QCOMPARE(TerminalFunctions::functionOf(t), QStringLiteral("INPUT POWER"));
		}
			//A terminal left of where it starts does not take it
		Element *before = terminal(QPointF(3000, 3000));
		QVERIFY(before);
		QVERIFY(TerminalFunctions::functionOf(before) != QStringLiteral("INPUT POWER"));
	}

	void theRowsAreDrawnInTheBoundingRect()
	{
		auto strip = QSharedPointer<FakeStrip>::create();
		for (const char *label : {"1", "2"}) {
			auto real = QSharedPointer<FakeReal>::create();
			real->m_label = QString::fromLatin1(label);
			auto physical = QSharedPointer<FakePhysical>::create();
			physical->m_real = real;
			strip->m_terminals << physical;
		}
		auto pattern = QSharedPointer<TerminalStripLayoutPattern>::create();
		for (auto style : {TerminalStripLayoutPattern::DrawStyle::Schematic,
						   TerminalStripLayoutPattern::DrawStyle::RealisticScrew}) {
			TerminalStripDrawer::TerminalStripDrawer drawer(strip, pattern);
			drawer.setDrawStyle(style);
			const QRectF off = drawer.boundingRect();
			QVERIFY(!drawer.showXrefFunction());
			drawer.setShowXrefFunction(true);
			const QRectF on = drawer.boundingRect();
			const bool schematic = style == TerminalStripLayoutPattern::DrawStyle::Schematic;
				//A row of about 110 px under the strip; and over it in the
				//realistic style (the schematic one writes its own xrefs),
				//the item still starting at 0
			QVERIFY(on.bottom() >= off.bottom() + 100);
			if (schematic) {
				QCOMPARE(on.top(), off.top());
			} else {
				QCOMPARE(on.top(), 0.0);
				QVERIFY(on.height() >= off.height() + 200);
			}

				//Drawn inside the bounding rect, in the new rows
			QImage image(on.size().toSize() + QSize(2, 2), QImage::Format_RGB32);
			image.fill(Qt::white);
			QPainter painter(&image);
			painter.translate(-on.topLeft());
			drawer.paint(&painter);
			painter.end();
			const QString png = qEnvironmentVariable("QET_SUMMARY_PNG");
			if (!png.isEmpty())
				image.save(png + QString::number(int(style)) + QStringLiteral(".png"));
			const QRect under = QRectF(on.left(), on.bottom() - 100, on.width(), 100)
					.translated(-on.topLeft()).toAlignedRect();
			QVERIFY(inked(image, under));
			if (!schematic) {
				const QRect over = QRectF(on.left(), 0, on.width(), 100)
						.translated(-on.topLeft()).toAlignedRect();
				QVERIFY(inked(image, over));
					//The clickable zones of the terminals moved down with
					//the drawing
				for (const auto &rect : drawer.xrefRects())
					QVERIFY(rect.rect.top() >= 100);
			}
		}
	}

	void theSameAsBeforeIsAnEqualSign()
	{
		QCOMPARE(TerminalFunctions::withRepeats(
					 {QStringLiteral("A"), QStringLiteral("A"), QStringLiteral("B"),
					  QStringLiteral("A"), QStringLiteral("A")}),
				 QStringList({QStringLiteral("A"), QStringLiteral("="), QStringLiteral("B"),
							  QStringLiteral("A"), QStringLiteral("=")}));
		QCOMPARE(TerminalFunctions::withRepeats({}), QStringList());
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
	tst_terminalfunctions test;
	return QTest::qExec(&test, argc, argv);
}
#include "tst_terminalfunctions.moc"
