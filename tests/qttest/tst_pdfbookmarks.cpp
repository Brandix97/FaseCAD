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
#include "../../sources/pdf_links.h"

#include <QFile>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

/**
	A bookmark per page of an exported PDF, named as the folio.
*/
class TestPdfBookmarks : public QObject
{
	Q_OBJECT

	private:
		static QString writePdf(const QTemporaryDir &dir, int pages)
		{
			const QString path = dir.filePath("folios.pdf");
			QPdfWriter writer(path);
			QPainter painter(&writer);
			for (int i = 0; i < pages; ++i) {
				if (i > 0)
					writer.newPage();
				painter.drawText(100, 100, QString::number(i + 1));
			}
			painter.end();
			return path;
		}

		static QByteArray read(const QString &path)
		{
			QFile f(path);
			f.open(QIODevice::ReadOnly);
			return f.readAll();
		}

		static QByteArray utf16Hex(const QString &text)
		{
			QByteArray hex = "<FEFF";
			for (const QChar c : text)
				hex += QByteArray::number(c.unicode(), 16)
						   .rightJustified(4, '0').toUpper();
			return hex + ">";
		}

	private slots:
		void eachPageGetsABookmarkWithItsFolioName()
		{
			QTemporaryDir dir;
			const QString path = writePdf(dir, 3);
			const QStringList titles {"Potencia", "Maniobra", "Señales"};
			PdfLinks::addPageBookmarks(path, titles);
			const QByteArray data = read(path);

			QVERIFY(data.contains("/Type /Outlines"));
			QVERIFY(data.contains("/PageMode /UseOutlines"));
			QVERIFY(data.contains("/Count 3"));
			for (const QString &title : titles)
				QVERIFY2(data.contains("/Title " + utf16Hex(title)),
						 qPrintable(title));
		}

		void theXrefPointsAtEveryObject()
		{
			QTemporaryDir dir;
			const QString path = writePdf(dir, 2);
			PdfLinks::addPageBookmarks(path, {"A", "B"});
			const QByteArray data = read(path);

			const int startxref = data.lastIndexOf("startxref\n");
			QVERIFY(startxref != -1);
			const int xref = data.mid(startxref + 10).split('\n').first().toInt();
			QVERIFY(data.mid(xref).startsWith("xref\n"));
			const QList<QByteArray> lines = data.mid(xref).split('\n');
			const int size = lines.at(1).split(' ').at(1).toInt();
			int checked = 0;
			for (int number = 1; number < size; ++number) {
				const QByteArray entry = lines.at(2 + number);
				if (!entry.contains(" n"))
					continue;
				const int offset = entry.left(10).toInt();
				QVERIFY2(data.mid(offset).startsWith(
							 QByteArray::number(number) + " 0 obj"),
						 qPrintable(QString::number(number)));
				++checked;
			}
			QVERIFY(checked > 0);
			QVERIFY(data.contains(
				"/Size " + QByteArray::number(size)));
		}

		void aWrongNumberOfTitlesChangesNothing()
		{
			QTemporaryDir dir;
			const QString path = writePdf(dir, 2);
			const QByteArray before = read(path);
			PdfLinks::addPageBookmarks(path, {"Only one"});
			QCOMPARE(read(path), before);
		}
};

QTEST_MAIN(TestPdfBookmarks)
#include "tst_pdfbookmarks.moc"
