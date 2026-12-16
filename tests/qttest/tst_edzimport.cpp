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
#include "container/qetzip.h"
#include "partsdb/edz/edzpackage.h"
#include "partsdb/edz/edzreviewdialog.h"
#include "partsdb/partsarchive.h"
#include "partsdb/partsdatabase.h"

#include <QApplication>
#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QComboBox>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTest>

/**
	@brief The EdzImportTest class
	A manufacturer's part package (.edz) imported by the parts manager:
	 - its data, picture and front view DXF (from the 2D macro) are read;
	 - the part goes into a parts database through PartsArchive::store,
	   as a .faspart does;
	 - the review window gives back the part as the user corrected it;
	 - a damaged package is refused with a message.
	The package is made up here: no manufacturer's data.
*/
class EdzImportTest : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;

	QString package()
	{
		const QByteArray manifest =
			"<?xml version=\"1.0\"?><manifest><packages>"
			"<package type=\"part\" key=\"TST-100\" name=\"ACME.TST-100\">"
			"<item type=\"partxml\" name=\"part\" locator=\"part.xml\"/>"
			"<item type=\"partxml\" name=\"manufacturer\" locator=\"acme.xml\"/>"
			"<item type=\"picture\" name=\"pic\" locator=\"tst.png\"/>"
			"<item type=\"macro\" name=\"front\" locator=\"tst.ema\"/>"
			"<item type=\"document\" name=\"sheet\" locator=\"tst.pdf\"/>"
			"</package></packages></manifest>";
		const QByteArray part =
			"<?xml version=\"1.0\"?><partsmanagement length-unit=\"mm\" weight-unit=\"g\">"
			"<part P_ARTICLE_PARTNR=\"TST-100\" P_ARTICLE_ORDERNR=\"TST-100\""
			" P_ARTICLE_TYPENR=\"T100\" P_ARTICLE_NOTE=\"en_US@Test relay;\""
			" P_ARTICLE_DESCR2=\"en_US@Test relay 24 V DC, 1 changeover;\""
			" P_ARTICLE_VOLTAGE=\"24\" P_ARTICLE_VOLTAGETYPE=\"V DC\""
			" P_ARTICLE_IDENTCODE=\"0000000000001\" P_ARTICLE_WIDTH=\"6.2\""
			" P_ARTICLE_HEIGHT=\"80\" P_ARTICLE_DEPTH=\"90\" P_ARTICLE_WEIGHT=\"40\">"
			"<variant/></part></partsmanagement>";
		const QByteArray manufacturer =
			"<?xml version=\"1.0\"?><addresses>"
			"<address P_PART_ADDRESS_LONGNAME=\"ACME\"/></addresses>";
		const QByteArray macro =
			"<?xml version=\"1.0\"?><MacroRoot>"
			"<MacroVariant DocumentType=\"8\">"
			"<S31x5 A531=\"0/0\" A532=\"6.2/0\"/>"
			"<S34x5 A621=\"6.2/0;6.2/80;0/80;0/0\"/>"
			"<S32x5 A555=\"3.1/40\" A556=\"2/0\" A553=\"0\" A554=\"0\"/>"
			"</MacroVariant></MacroRoot>";
		QImage image(8, 8, QImage::Format_RGB32);
		image.fill(Qt::red);
		QByteArray png;
		QBuffer buffer(&png);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");

		const QString path = m_dir.filePath(QStringLiteral("test.edz"));
		QString error;
		const bool written = QetZip::write(path, {
			{QStringLiteral("manifest.xml"), manifest},
			{QStringLiteral("items/partxml/part.xml"), part},
			{QStringLiteral("items/partxml/acme.xml"), manufacturer},
			{QStringLiteral("items/picture/tst.png"), png},
			{QStringLiteral("items/macro/tst.ema"), macro},
			{QStringLiteral("items/document/tst.pdf"), QByteArray("%PDF-1.4")}}, &error);
		return written ? path : QString();
	}

	private slots:
		void initTestCase()
		{
			QVERIFY(m_dir.isValid());
		}

		void aPackageIsRead()
		{
			const QString path = package();
			QVERIFY(!path.isEmpty());
			EdzPackage edz;
			QString error;
			QVERIFY2(edz.open(path, &error), qPrintable(error));
			QCOMPARE(edz.articleNames().size(), 1);

			const EdzPackage::Article article = edz.article(0);
			const Part &part = article.content.part;
			QCOMPARE(part.manufacturer, QStringLiteral("ACME"));
			QCOMPARE(part.order_number, QStringLiteral("TST-100"));
			QCOMPARE(part.designation, QStringLiteral("T100"));
			QCOMPARE(part.description, QStringLiteral("Test relay"));
			QCOMPARE(part.model, QStringLiteral("Test relay 24 V DC, 1 changeover"));
			QCOMPARE(part.voltage, QStringLiteral("24 V DC"));
			QCOMPARE(part.gtin, QStringLiteral("0000000000001"));
			QCOMPARE(part.width.value_or(0), 6.2);
			QCOMPARE(part.weight.value_or(0), 0.04);

			int images = 0, dxfs = 0;
			QByteArray dxf;
			for (const PartsArchive::File &file : article.content.files) {
				if (file.kind == PartFileKind::Image) ++images;
				if (file.kind == PartFileKind::Dxf) {
					++dxfs;
					dxf = file.content;
				}
			}
			QCOMPARE(images, 1);
			QCOMPARE(dxfs, 1);
			QVERIFY(dxf.contains("LINE"));
			QVERIFY(dxf.contains("POLYLINE"));
			QVERIFY(dxf.contains("CIRCLE"));
				//The data sheet is not a file of the part
			QCOMPARE(article.documents.size(), 1);
			QVERIFY(!article.remarks.isEmpty());
		}

		void itIsStoredAsAFaspartIs()
		{
			EdzPackage edz;
			QString error;
			QVERIFY2(edz.open(package(), &error), qPrintable(error));
			const PartsArchive::Content content = edz.article(0).content;

			PartsDatabase database;
			QVERIFY2(database.open(m_dir.filePath(QStringLiteral("edz.sqlite")), &error),
					 qPrintable(error));
			const auto writer = [](const PartsArchive::SymbolFile &, const Part &) {
				return QString();
			};
			const qint64 id = PartsArchive::store(database, content, 0, writer, &error);
			QVERIFY2(id, qPrintable(error));
			QCOMPARE(database.findPart(QStringLiteral("ACME"), QStringLiteral("TST-100")), id);
			const Part stored = *database.part(id);
			QCOMPARE(stored.description, QStringLiteral("Test relay"));
			QCOMPARE(database.files(id).size(), 2);

				//The same part through a .faspart: the import path unchanged
			const QString faspart = m_dir.filePath(QStringLiteral("tst.faspart"));
			QVERIFY2(PartsArchive::write(faspart, content, &error), qPrintable(error));
			const auto read = PartsArchive::read(faspart, &error);
			QVERIFY2(read, qPrintable(error));
			QCOMPARE(PartsDatabase::toJson(read->part), PartsDatabase::toJson(content.part));
			QCOMPARE(PartsArchive::store(database, *read, id, writer, &error), id);
			QCOMPARE(database.files(id).size(), 2);
		}

		void theReviewGivesBackTheCorrections()
		{
			EdzPackage edz;
			QString error;
			QVERIFY2(edz.open(package(), &error), qPrintable(error));
			const EdzPackage::Article article = edz.article(0);
			EdzReviewDialog review(article.content, article.remarks,
								   {{QStringLiteral("Relays"), QStringLiteral("relays")}},
								   QStringLiteral("test.edz"));
			QCOMPARE(review.answer(), EdzReviewDialog::Answer::Skip);
			const QList<QLineEdit *> edits = review.findChildren<QLineEdit *>();
			QLineEdit *description = nullptr;
			for (QLineEdit *edit : edits) {
				if (edit->text() == QLatin1String("Test relay")) description = edit;
			}
			QVERIFY(description);
			description->setText(QStringLiteral("Interface relay"));
			auto *category = review.findChild<QComboBox *>(QStringLiteral("category_cb"));
			QVERIFY(category);
			category->setCurrentIndex(0);

			const PartsArchive::Content corrected = review.content();
			QCOMPARE(corrected.part.description, QStringLiteral("Interface relay"));
			QCOMPARE(corrected.part.category, QStringLiteral("relays"));
			QCOMPARE(corrected.part.order_number, QStringLiteral("TST-100"));
			QCOMPARE(corrected.files.size(), article.content.files.size());
		}

		void aDamagedPackageIsRefused()
		{
			const QString path = m_dir.filePath(QStringLiteral("bad.edz"));
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("not an archive");
			file.close();
			EdzPackage edz;
			QString error;
			QVERIFY(!edz.open(path, &error));
			QVERIFY(!error.isEmpty());
		}
};

QTEST_MAIN(EdzImportTest)
#include "tst_edzimport.moc"
