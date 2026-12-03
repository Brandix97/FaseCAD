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
#include "ElementsCollection/elementscatalog.h"
#include "ElementsCollection/elementslocation.h"
#include "qetapptest.h"

#include <QDirIterator>
#include <QElapsedTimer>
#include <QTemporaryDir>

/**
	The catalog of the collections gives what their files do, reads a
	file once, again when it changes, and is never needed.
*/
class tst_elementscatalog : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;

	QString elements() const
	{
		return QFileInfo(QFINDTESTDATA("../../elements/10_electric/qet_directory")).absoluteDir()
				.absoluteFilePath(QStringLiteral(".."));
	}

	static void write(const QString &path, const QByteArray &data)
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(data);
	}

	static QByteArray symbol(const QByteArray &name)
	{
		return "<definition type=\"element\" link_type=\"simple\"><names><name lang=\"en\">" + name
				+ "</name><name lang=\"es\">" + name + "es</name></names><elementInformations>"
				  "<elementInformation name=\"description\" show=\"1\">A description</elementInformation>"
				  "</elementInformations></definition>";
	}

	private slots:
		void aFileIsReadOnceAndAgainWhenItChanges()
		{
			const QString file = m_dir.filePath(QStringLiteral("a.elmt"));
			write(file, symbol("one"));
			const QString path = m_dir.filePath(QStringLiteral("user.catalog"));
			{
				ElementsCatalog catalog;
				QVERIFY(!catalog.load(path));
				const ElementsCatalog::Entry entry = catalog.entry(file);
				QVERIFY(entry.ok);
				QCOMPARE(entry.names[QStringLiteral("es")], QStringLiteral("onees"));
				QCOMPARE(entry.information(QStringLiteral("description")), QStringLiteral("A description"));
				catalog.entry(file);
				QCOMPARE(catalog.readCount(), 1);
				QVERIFY(catalog.save(path));
			}
			ElementsCatalog catalog;
			QVERIFY(catalog.load(path));
			QCOMPARE(catalog.entry(file), ElementsCatalog::read(file));
			QCOMPARE(catalog.readCount(), 0);
			write(file, symbol("another"));
			QCOMPARE(catalog.entry(file).names[QStringLiteral("en")], QStringLiteral("another"));
			QCOMPARE(catalog.readCount(), 1);
		}

		void aDamagedCatalogIsLeftAside()
		{
			const QString file = m_dir.filePath(QStringLiteral("b.elmt"));
			write(file, symbol("one"));
			const QString path = m_dir.filePath(QStringLiteral("damaged.catalog"));
			{
				ElementsCatalog catalog;
				catalog.entry(file);
				QVERIFY(catalog.save(path));
			}
			QFile damaged(path);
			QVERIFY(damaged.open(QIODevice::ReadWrite));
			QVERIFY(damaged.resize(damaged.size() - 10));
			damaged.close();
			ElementsCatalog catalog;
			QVERIFY(!catalog.load(path));
			QVERIFY(catalog.entry(file).ok);
		}

		void thePackagedCatalogGivesWhatTheFilesDo()
		{
			const QString root = QDir::cleanPath(elements());
			QVERIFY(QFileInfo(root).isDir());
			const QString path = m_dir.filePath(QStringLiteral("elements.catalog"));
			int count = 0;
			QVERIFY(ElementsCatalog::writePackaged(root, path, &count));
			QVERIFY(count > 4000);
			ElementsCatalog catalog;
			QElapsedTimer timer;
			timer.start();
			QVERIFY(catalog.loadPackaged(path, root));
			QStringList files;
			QDirIterator it(root, {QStringLiteral("*.elmt"), QStringLiteral("qet_directory")},
							QDir::Files, QDirIterator::Subdirectories);
			while (it.hasNext()) files << it.next();
			for (const QString &file : std::as_const(files)) catalog.entry(file);
			const qint64 with = timer.restart();
			QCOMPARE(catalog.readCount(), 0);
			for (const QString &file : std::as_const(files))
			{
				QVERIFY2(catalog.entry(file) == ElementsCatalog::read(file), qPrintable(file));
			}
			qInfo("%d files: %lld ms with the catalog, %lld ms reading and comparing",
				  int(files.size()), with, timer.elapsed());
				//As the panel got them before
			for (int i = 0 ; i < files.size() ; i += 40)
			{
				if (!files.at(i).endsWith(QLatin1String(".elmt"))) continue;
				ElementsLocation location(files.at(i));
				if (!location.exist()) continue;
				QCOMPARE(catalog.entry(files.at(i)).names.name(location.fileName()), location.name());
				const DiagramContext context = location.elementInformations();
				QStringList values, kept;
				for (const QString &key : context.keys()) values << context.value(key).toString();
				for (const auto &each : catalog.entry(files.at(i)).informations) kept << each.second;
				QCOMPARE(kept, values);
			}
		}
};

QET_APP_TEST_MAIN(tst_elementscatalog)
#include "tst_elementscatalog.moc"
