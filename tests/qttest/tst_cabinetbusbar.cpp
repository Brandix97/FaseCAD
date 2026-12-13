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
#include "busbar/busbars.h"
#include "busbar/busbarsummary.h"
#include "cabinet/cabinet3d.h"
#include "cabinet/cabinetitem.h"
#include "diagram.h"
#include "qetproject.h"

#include <QDomDocument>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>

/**
	A busbar on the cabinet folio and in 3D (phase 4, 2026-12-11): a part
	drawn from end to end like a rail, one copper bar per phase, its
	length in the busbar summary.
*/
class tst_cabinetbusbar : public QObject
{
	Q_OBJECT

	static CabinetItem::Properties busbar(Qt::Orientation orientation = Qt::Horizontal)
	{
		CabinetItem::Properties properties;
		properties.kind = CabinetItem::Kind::Busbar;
		properties.busbar = QStringLiteral("-XE1");
		properties.length = 500;
		properties.poles = 3;
		properties.pitch = 60;
		properties.bar_width = 30;
		properties.bar_thickness = 10;
		properties.depth = 40;
		properties.orientation = orientation;
		properties.width = CabinetItem::busbarWidth(properties.poles, properties.pitch,
													 properties.bar_width);
		return properties;
	}

	static bool near(float a, float b) {return qAbs(a - b) < 0.01f;}

private slots:
	void initTestCase()
	{
		QETProject::setBackupEnabled(false);
	}

	void widthOfTheBars()
	{
		QCOMPARE(CabinetItem::busbarWidth(3, 60, 30), 150.0);
		QCOMPARE(CabinetItem::busbarWidth(1, 60, 30), 30.0);
		QCOMPARE(CabinetItem::busbarPhase(0, 3), QStringLiteral("L1"));
		QCOMPARE(CabinetItem::busbarPhase(3, 5), QStringLiteral("N"));
		QCOMPARE(CabinetItem::busbarPhase(1, 2), QStringLiteral("N"));
	}

	void savedAndReadBack()
	{
		CabinetItem item(busbar(Qt::Vertical));
		QDomDocument document;
		const QDomElement xml = item.toXml(document);
		QCOMPARE(xml.attribute(QStringLiteral("kind")), QStringLiteral("busbar"));
		QCOMPARE(xml.attribute(QStringLiteral("busbar")), QStringLiteral("-XE1"));

		CabinetItem read;
		QVERIFY(read.fromXml(xml));
		QVERIFY(read.properties() == item.properties());
		QVERIFY(read.isLinear());
		QVERIFY(read.description().contains(QStringLiteral("-XE1")));
	}

		//The other parts write what they wrote
	void otherPartsUnchanged()
	{
		CabinetItem::Properties properties;
		properties.kind = CabinetItem::Kind::DinRail;
		CabinetItem rail(properties);
		QDomDocument document;
		const QDomElement xml = rail.toXml(document);
		for (const char *name : {"busbar", "poles", "pitch", "bar_width", "bar_thickness"}) {
			QVERIFY2(!xml.hasAttribute(QString::fromLatin1(name)), name);
		}
	}

	void barsIn3d_data()
	{
		QTest::addColumn<bool>("vertical");
		QTest::newRow("horizontal") << false;
		QTest::newRow("vertical") << true;
	}

	void barsIn3d()
	{
		QFETCH(bool, vertical);
		QETProject project;
		Diagram *cabinet = project.addNewCabinetDiagram();
		auto *item = new CabinetItem(busbar(vertical ? Qt::Vertical : Qt::Horizontal));
		cabinet->addItem(item);
		item->placeAt(QPointF(0, 0));

		const QList<Cabinet3d::Solid> solids = Cabinet3d::solidsOf(cabinet, false);
		QCOMPARE(solids.size(), 1);
		const Cabinet3d::Solid &solid = solids.first();
		QCOMPARE(solid.kind, Cabinet3d::Solid::Kind::Busbar);
			//In front of the plate: 30 to 40 mm off it
		QVERIFY(near(solid.min.z(), 30));
		QVERIFY(near(solid.max.z(), 40));

		const QVector<Cabinet3d::Piece> bars = Cabinet3d::piecesOf(solid, true);
		QCOMPARE(bars.size(), 3);
		for (int i = 0 ; i < bars.size() ; ++i)
		{
			const QVector3D size = bars.at(i).max - bars.at(i).min;
			QVERIFY(near(vertical ? size.x() : size.y(), 30));
			QVERIFY(near(vertical ? size.y() : size.x(), 500));
			QVERIFY(near(size.z(), 10));
			if (i > 0) {
				const float step = vertical
						? bars.at(i - 1).min.x() - bars.at(i).min.x()
						: bars.at(i - 1).min.y() - bars.at(i).min.y();
				QVERIFY(near(step, 60));
			}
		}
	}

	void lengthInTheSummary()
	{
		QETProject project;
		Diagram *cabinet = project.addNewCabinetDiagram();
		auto *item = new CabinetItem(busbar());
		cabinet->addItem(item);
		auto properties = busbar();
		properties.length = 300;
		auto *other = new CabinetItem(properties);
		cabinet->addItem(other);

		const QHash<QString, qreal> lengths = BusbarSummary::cabinetLengths(&project);
		QCOMPARE(lengths.size(), 1);
		QCOMPARE(lengths.value(QStringLiteral("-XE1")), 800.0);
			//The summaries made before still found as summaries
		QVERIFY(BusbarSummary::query() != BusbarSummary::legacyQuery());
		QVERIFY(BusbarSummary::query().contains(QStringLiteral("AS length")));
	}

		//A cabinet folio not built yet (lazy folios) gives its lengths
		//without being built
	void lengthOfAFolioNotBuilt()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		const QString path = dir.filePath(QStringLiteral("cabinet.qet"));
		{
			QETProject project;
			project.addNewDiagram();
			Diagram *cabinet = project.addNewCabinetDiagram();
			cabinet->addItem(new CabinetItem(busbar()));
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(project.toXml().toByteArray());
		}
		QETProject reopened(path);
		QCOMPARE(reopened.state(), QETProject::Ok);
		const QList<Diagram *> folios = reopened.folios();
		QCOMPARE(folios.size(), 2);
		if (folios.at(1)->isLoaded()) {
			QSKIP("The cabinet folio was built on opening");
		}
		const QHash<QString, qreal> lengths = BusbarSummary::cabinetLengths(&reopened);
		QCOMPARE(lengths.value(QStringLiteral("-XE1")), 500.0);
		QVERIFY(!folios.at(1)->isLoaded());
	}

	void noPartNoSizes()
	{
		QETProject project;
		const Busbars::BarSizes sizes = Busbars::barSizes(&project, QStringLiteral("-XE9"));
		QCOMPARE(sizes.width, 0.0);
		QCOMPARE(sizes.poles, 0);
	}
		//Its caption is written over its first bar, outside the bars, and
		//with one bar too
	void captionOutsideTheBars()
	{
		QETProject project;
		Diagram *cabinet = project.addNewCabinetDiagram();
		auto properties = busbar();
		properties.poles = 1;
		auto *item = new CabinetItem(properties);
		cabinet->addItem(item);
		item->setPos(100, 100);
		const QRectF bars = item->sceneRect();
		QVERIFY(item->mapRectToScene(item->boundingRect()).top() < bars.top() - 8);

		const QRectF above(bars.left(), bars.top() - 11, bars.width(), 10);
		const qreal zoom = 4.0;
		QImage image((above.size() * zoom).toSize(), QImage::Format_ARGB32);
		image.fill(Qt::white);
		{
			QPainter painter(&image);
			cabinet->render(&painter, QRectF(QPointF(0, 0), image.size()), above);
		}
		int ink = 0;
		for (int y = 0 ; y < image.height() ; ++y)
			for (int x = 0 ; x < image.width() ; ++x)
				if (qGray(image.pixel(x, y)) < 128) ++ink;
		QVERIFY2(ink > 20, "no caption over the bar");
	}

		//For whoever wants to look at a case: QET_BUSBAR_CASE (a project)
		//and QET_BUSBAR_SHOT (the PNG of its cabinet folios, at 1:1)
	void shotOfACase()
	{
		const QString path = QString::fromLocal8Bit(qgetenv("QET_BUSBAR_CASE"));
		const QString shot = QString::fromLocal8Bit(qgetenv("QET_BUSBAR_SHOT"));
		if (path.isEmpty() || shot.isEmpty()) QSKIP("No case given");
		QETProject project(path);
		QCOMPARE(project.state(), QETProject::Ok);
		int n = 0;
		for (Diagram *folio : project.diagrams())
		{
			if (!folio->isCabinetFolio()) continue;
			const QRectF area = folio->sceneRect();
			for (const qreal zoom : {1.0, 3.0})
			{
				QImage image((area.size() * zoom).toSize(), QImage::Format_ARGB32);
				image.fill(Qt::white);
				{
					QPainter painter(&image);
					painter.setRenderHint(QPainter::Antialiasing);
					folio->render(&painter, QRectF(QPointF(0, 0), image.size()), area);
				}
				QString name = shot;
				name.replace(QStringLiteral(".png"),
							 QStringLiteral("_%1_x%2.png").arg(++n).arg(int(zoom)));
				QVERIFY(image.save(name));
			}
		}
		QVERIFY(n > 0);
	}
};

QET_APP_TEST_MAIN(tst_cabinetbusbar)
#include "tst_cabinetbusbar.moc"
