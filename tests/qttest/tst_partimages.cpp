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

#include "dataBase/projectdatabase.h"
#include "dataBase/ui/elementquerywidget.h"
#include "diagramcontext.h"
#include "partsdb/partimages.h"
#include "partsdb/partsbom.h"
#include "partsdb/partsdatabase.h"
#include "partsdb/partslinks.h"
#include "qetgraphicsitem/ViewItem/projectdbmodel.h"
#include "qetgraphicsitem/ViewItem/qetgraphicstableitem.h"
#include "qetproject.h"

#include <QBuffer>
#include <QImage>
#include <QListWidget>
#include <QStandardItemModel>
#include <QTemporaryDir>
#include <QUuid>

/**
	The image of a part in the reports (Brandon, 2026-12-14):

	 - the bill of materials and the device list offer an Image column,
	   not shown by default;
	 - the image is the first image file of the main part, read from the
	   parts database; the row says its file name;
	 - a table row showing an image is as high as the image.
*/
class tst_partimages : public QObject
{
	Q_OBJECT

	static QByteArray png(const QSize &size)
	{
		QImage image(size, QImage::Format_ARGB32);
		image.fill(Qt::red);
		QByteArray data;
		QBuffer buffer(&data);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
		return data;
	}

private slots:
	void theColumnIsOfferedButNotShown()
	{
		QVERIFY(!PartsBom::labelOf(PartImages::bomKey()).isEmpty());
		QVERIFY(!PartsBom::defaultKeys().contains(PartImages::bomKey()));
	}

	void theMainPartIsTheFirstOfTheParts()
	{
		DiagramContext information;
		information.addValue(QStringLiteral("manufacturer"), QStringLiteral("ABB"));
		information.addValue(QStringLiteral("manufacturer_reference"), QStringLiteral("S201"));
		QString manufacturer, order;
		QVERIFY(PartImages::mainPart(information, &manufacturer, &order));
		QCOMPARE(order, QStringLiteral("S201"));

		information.addValue(PartsLinks::infoKey(), PartsLinks::encode(
			{{QStringLiteral("Test"), QStringLiteral("T-1"), 1},
			 {QStringLiteral("Test"), QStringLiteral("T-2"), 1}}));
		QVERIFY(PartImages::mainPart(information, &manufacturer, &order));
		QCOMPARE(manufacturer, QStringLiteral("Test"));
		QCOMPARE(order, QStringLiteral("T-1"));

		QVERIFY(!PartImages::mainPart(DiagramContext(), &manufacturer, &order));
	}

	void theImageComesFromTheDatabase()
	{
		QTemporaryDir dir;
		QVERIFY(dir.isValid());
		PartsDatabase database;
		QString error;
		QVERIFY2(database.open(dir.filePath("parts.sqlite"), &error), qPrintable(error));
		Part part;
		part.manufacturer = QStringLiteral("ABB");
		part.order_number = QStringLiteral("S201-C10");
		const qint64 id = database.addPart(part, &error);
		QVERIFY2(id > 0, qPrintable(error));
		QVERIFY(database.addFile(id, PartFileKind::Dxf, QStringLiteral("a.dxf"),
								 QByteArray("0\nEOF\n"), &error) > 0);
		QVERIFY(database.addFile(id, PartFileKind::Image, QStringLiteral("s201.png"),
								 png(QSize(600, 300)), &error) > 0);

		QCOMPARE(PartImages::fileName(&database, QStringLiteral("ABB"),
									  QStringLiteral("S201-C10")),
				 QStringLiteral("s201.png"));
		const QImage image = PartImages::image(&database, QStringLiteral("ABB"),
											   QStringLiteral("S201-C10"), 100);
		QVERIFY(!image.isNull());
		QCOMPARE(image.size(), QSize(100, 50));
		QVERIFY(PartImages::image(&database, QStringLiteral("ABB"),
								  QStringLiteral("unknown")).isNull());
		QVERIFY(PartImages::fileName(nullptr, QStringLiteral("ABB"),
									 QStringLiteral("S201-C10")).isEmpty());

			//The bill of materials says the file name
		PartsBom::Device device;
		device.label = QStringLiteral("-Q1");
		device.information.addValue(PartsLinks::infoKey(), PartsLinks::encode(
			{{QStringLiteral("ABB"), QStringLiteral("S201-C10"), 1}}));
		const auto rows = PartsBom::rows({device}, &database);
		QCOMPARE(rows.size(), 1);
		QCOMPARE(rows.at(0).value(PartImages::bomKey()), QStringLiteral("s201.png"));
	}

	void theDeviceListOffersTheImage()
	{
		const QString fixture = QFINDTESTDATA("fixtures/every_feature.qet");
		QVERIFY(!fixture.isEmpty());
		QETProject project(fixture);
		QCOMPARE(project.state(), QETProject::Ok);
		project.dataBase()->updateDB();

		ProjectDBModel model(&project);
		model.setQuery(QStringLiteral("SELECT label, part_image FROM element_nomenclature_view"));
		QVERIFY(model.rowCount() > 0);
		QCOMPARE(model.columnCount(), 2);
		QCOMPARE(model.headerData(1, Qt::Horizontal).toString(), QStringLiteral("Image"));
			//The row says the file name of the image, never the device
		for (int row = 0 ; row < model.rowCount() ; ++row) {
			const QString value = model.index(row, 1).data().toString();
			QVERIFY2(QUuid(value).isNull(), qPrintable(value));
		}
	}

	void aRowWithAnImageIsAsHighAsTheImage()
	{
		auto *model = new QStandardItemModel(2, 2);
		model->setData(model->index(0, 0), QStringLiteral("-Q1"));
		model->setData(model->index(1, 0), QStringLiteral("-Q2"));
		QetGraphicsTableItem table;
		table.setModel(model);
		QVERIFY(table.minimumRowHeight() < PartImages::cellSide());

		auto *with_image = new QStandardItemModel(2, 2);
		with_image->setData(with_image->index(0, 0), QStringLiteral("-Q1"));
		QImage image(QSize(80, 40), QImage::Format_ARGB32);
		image.fill(Qt::blue);
		with_image->setData(with_image->index(1, 1), image, Qt::DecorationRole);
		QetGraphicsTableItem table_with_image;
		table_with_image.setModel(with_image);
		QVERIFY(table_with_image.minimumRowHeight() >= PartImages::cellSide());
	}

		/// The columns of the device list (Brandon, 2026-12-14): the
		/// cross reference and the auxiliary blocks no part fills are not
		/// offered any more; the size of the part is
	void theDeadColumnsAreNotOffered()
	{
		ElementQueryWidget widget;
		auto *offered = widget.findChild<QListWidget *>(QStringLiteral("m_var_list"));
		QVERIFY(offered);
		QStringList shown;
		for (int row = 0 ; row < offered->count() ; ++row) {
			if (!offered->item(row)->isHidden()) {
				shown << offered->item(row)->data(Qt::UserRole).toString();
			}
		}
		for (const QString &gone : {QStringLiteral("xref"), QStringLiteral("auxiliary1"),
									QStringLiteral("auxiliary2"),
									QStringLiteral("manufacturer_auxiliary2"),
									QStringLiteral("description_auxiliary4")}) {
			QVERIFY2(!shown.contains(gone), qPrintable(gone));
		}
		for (const QString &kept : {QStringLiteral("manufacturer_auxiliary1"),
									QStringLiteral("model"), QStringLiteral("width"),
									QStringLiteral("height"), QStringLiteral("depth"),
									QStringLiteral("plc_address"),
									PartImages::deviceListKey()}) {
			QVERIFY2(shown.contains(kept), qPrintable(kept));
		}
	}

		/// A table of an old project using a column no longer offered
		/// still opens, shows it and keeps it when edited
	void anOldTableKeepsItsDeadColumn()
	{
		const QString query = QStringLiteral(
			"SELECT label, manufacturer_auxiliary2, auxiliary1 FROM element_nomenclature_view");
		ElementQueryWidget widget;
		widget.setQuery(query);
		auto *chosen = widget.findChild<QListWidget *>(QStringLiteral("m_choosen_list"));
		QVERIFY(chosen);
		QCOMPARE(chosen->count(), 3);
		for (int row = 0 ; row < chosen->count() ; ++row) {
			QVERIFY(!chosen->item(row)->isHidden());
		}
		QVERIFY(widget.queryStr().contains(QStringLiteral("manufacturer_auxiliary2")));

		const QString fixture = QFINDTESTDATA("fixtures/every_feature.qet");
		QVERIFY(!fixture.isEmpty());
		QETProject project(fixture);
		QCOMPARE(project.state(), QETProject::Ok);
		project.dataBase()->updateDB();
		ProjectDBModel model(&project);
		model.setQuery(query);
		QVERIFY(model.rowCount() > 0);
		QCOMPARE(model.columnCount(), 3);

			//The size of the part is a column of the view
		ProjectDBModel size(&project);
		size.setQuery(QStringLiteral(
			"SELECT label, width, height, depth FROM element_nomenclature_view"));
		QVERIFY(size.rowCount() > 0);
		QCOMPARE(size.columnCount(), 4);
	}
};

QET_APP_TEST_MAIN(tst_partimages)
#include "tst_partimages.moc"
