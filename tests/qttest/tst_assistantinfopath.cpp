// SPDX-License-Identifier: GPL-2.0-or-later
#include <QtTest>

#include "scripting/assistantinfo.h"
#include "scripting/nextfreelabel.h"

// Where qet-assistant.json is written: QET_MCP_INFO_FILE moves it, so a
// test instance of FaseCAD does not overwrite the one of the user's own.
class tst_assistantinfopath : public QObject
{
	Q_OBJECT

private slots:
	void init() { qunsetenv("QET_MCP_INFO_FILE"); }
	void cleanup() { qunsetenv("QET_MCP_INFO_FILE"); }

	void standardFolderWithoutTheVariable()
	{
		QCOMPARE(AssistantInfo::defaultPath(),
			 QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
			 + QStringLiteral("/qet-assistant.json"));
	}

	void variableMovesIt()
	{
		qputenv("QET_MCP_INFO_FILE", "C:/tmp/test/qet-assistant.json");
		QCOMPARE(AssistantInfo::defaultPath(),
			 QStringLiteral("C:/tmp/test/qet-assistant.json"));
	}

	void emptyVariableIsIgnored()
	{
		qputenv("QET_MCP_INFO_FILE", "");
		QVERIFY(AssistantInfo::defaultPath().endsWith(QStringLiteral("/qet-assistant.json")));
		QVERIFY(AssistantInfo::defaultPath() != QStringLiteral("/qet-assistant.json"));
	}

	// NextFreeLabel::labels(), behind qet.nextFreeLabels()
	void nextFreeAfterHighest()
	{
		const QStringList used{"-K1", "-K3", "-k7", "-KA1", "-K", "-K12.1", ""};
		QCOMPARE(NextFreeLabel::labels(used, "-K", 2), (QStringList{"-K13", "-K14"}));
	}

	void nextFreeFillsGaps()
	{
		QCOMPARE(NextFreeLabel::labels({"-K1", "-K3"}, "-K", 2, true),
			 (QStringList{"-K2", "-K4"}));
	}

	void nextFreeWithNoneUsedAndLiteralPrefix()
	{
		QCOMPARE(NextFreeLabel::labels({"-Q1"}, "-K"), QStringList{"-K1"});
		QCOMPARE(NextFreeLabel::labels({"A.1", "AX1"}, "A."), QStringList{"A.2"});
	}
};

QTEST_GUILESS_MAIN(tst_assistantinfopath)
#include "tst_assistantinfopath.moc"
