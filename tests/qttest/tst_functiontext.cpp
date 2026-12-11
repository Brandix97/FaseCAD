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
#include "diagram.h"
#include "diagramcontent.h"
#include "properties/projectlanguages.h"
#include "qetgraphicsitem/functiontextitem.h"
#include "qetgraphicsitem/independenttextitem.h"
#include "qetproject.h"
#include "summarysymbols.h"
#include "qetapp.h"
#include "ui/commandtabs.h"
#include "ui/inditextpropertieswidget.h"
#include "undocommand/deleteqgraphicsitemcommand.h"
#include "diagramview.h"
#include "TerminalStrip/terminalstrip.h"
#include "TerminalStrip/GraphicsItem/terminalstripitem.h"

#include <QContextMenuEvent>
#include <QMenu>

#include <QAction>
#include <QCheckBox>
#include <QDialog>
#include <QSpinBox>
#include <QTableWidget>
#include <QDomDocument>
#include <QFocusEvent>
#include <QLineEdit>
#include <QTextDocument>
#include <QSqlQuery>
#include <QUndoStack>

	/// What the folio sees of a function text, open to the test
class OpenFunctionText : public FunctionTextItem
{
	public:
		using FunctionTextItem::FunctionTextItem;
		using FunctionTextItem::translatedDocument;
		void focusIn() { QFocusEvent e(QEvent::FocusIn); focusInEvent(&e); }
		void focusOut() { QFocusEvent e(QEvent::FocusOut); focusOutEvent(&e); }
};

/**
	"Function text" as a kind of text of its own (Brandon, 2026-12-06):
	plain text, translatable, giving its function to what is over and under
	it; an older project's text with function_text="true" opens as one.
*/
class tst_functiontext : public QObject
{
	Q_OBJECT

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;

	static FunctionTextItem *functionText(Diagram *folio)
	{
		for (QGraphicsItem *item : folio->items()) {
			if (auto *text = qgraphicsitem_cast<IndependentTextItem *>(item)) {
				if (auto *function = qobject_cast<FunctionTextItem *>(text)) {
					return function;
				}
			}
		}
		return nullptr;
	}

	static int functionTextCount(Diagram *folio)
	{
		int count = 0;
		for (QGraphicsItem *item : folio->items()) {
			if (auto *text = qgraphicsitem_cast<IndependentTextItem *>(item)) {
				count += qobject_cast<FunctionTextItem *>(text) ? 1 : 0;
			}
		}
		return count;
	}

private slots:
	void init()
	{
		m_project = new QETProject();
		m_folio = m_project->addNewDiagram();
		QVERIFY(m_folio);
	}

	void cleanup()
	{
		delete m_project;
		m_project = nullptr;
		m_folio = nullptr;
	}

	void oldTextOpensAsAFunctionText()
	{
		QDomDocument document;
		QVERIFY(document.setContent(QStringLiteral(
			"<diagram><inputs>"
			"<input x=\"100\" y=\"100\" uuid=\"{3b2f2a3e-1d5c-4f0e-9a3e-0a1b2c3d4e5f}\""
			" function_text=\"true\" text=\"&lt;html&gt;&lt;body&gt;&lt;b&gt;Main&lt;/b&gt; pump&lt;/body&gt;&lt;/html&gt;\"/>"
			"<input x=\"300\" y=\"100\" text=\"Plain\"/>"
			"</inputs></diagram>")));
		QVERIFY(m_folio->fromXml(document, QPointF(), false));
		FunctionTextItem *text = functionText(m_folio);
		QVERIFY(text);
		QVERIFY(text->isFunctionText());
			//Rich text of an older project: its plain text kept
		QVERIFY(!text->isHtml());
		QCOMPARE(text->toPlainText(), QStringLiteral("Main pump"));
		QCOMPARE(functionTextCount(m_folio), 1);

			//What is under it, within its width, has its function
		const QRectF span = text->sceneBoundingRect();
		const QRectF below(span.center().x() - 5, span.bottom() + 40, 10, 10);
		QCOMPARE(SummarySymbols::functionTextAt(m_folio, below), QStringLiteral("Main pump"));
	}

	void xmlRoundTrip()
	{
		auto *text = new FunctionTextItem(QStringLiteral("Lighting"));
		m_folio->addItem(text);
		text->setPos(50, 60);
		QDomDocument saved = m_folio->toXml();
		Diagram *other = m_project->addNewDiagram();
		QVERIFY(other->fromXml(saved, QPointF(), false));
		FunctionTextItem *back = functionText(other);
		QVERIFY(back);
		QCOMPARE(back->toPlainText(), QStringLiteral("Lighting"));
		QVERIFY(saved.toString().contains(QStringLiteral("function_text=\"true\"")));
	}

	void copyAndPasteGiveAFunctionText()
	{
		auto *text = new FunctionTextItem(QStringLiteral("Heating"));
		m_folio->addItem(text);
		m_folio->clearSelection();
		text->setSelected(true);
		QDomDocument copy = m_folio->toXml(false, true);
		DiagramContent content;
		QVERIFY(m_folio->fromXml(copy, QPointF(200, 200), false, &content));
		QCOMPARE(content.m_text_fields.size(), 1);
		IndependentTextItem *pasted = *content.m_text_fields.cbegin();
		QVERIFY(qobject_cast<FunctionTextItem *>(pasted));
		QCOMPARE(functionTextCount(m_folio), 2);
	}

	void deleteAndUndoKeepAFunctionText()
	{
		auto *text = new FunctionTextItem(QStringLiteral("Cooling"));
		m_folio->addItem(text);
		m_folio->clearSelection();
		text->setSelected(true);
		m_folio->undoStack().push(new DeleteQGraphicsItemCommand(m_folio, DiagramContent(m_folio, true)));
		QCOMPARE(functionTextCount(m_folio), 0);
		m_folio->undoStack().undo();
		QCOMPARE(functionTextCount(m_folio), 1);
		QCOMPARE(functionText(m_folio)->toPlainText(), QStringLiteral("Cooling"));
	}

	void listedInTheDatabaseAndTranslatable()
	{
		auto *text = new FunctionTextItem(QStringLiteral("Water treatment"));
		m_folio->addItem(text);
		m_folio->addItem(new IndependentTextItem(QStringLiteral("A note")));
		m_project->dataBase()->updateDB();
		QVERIFY(m_project->translatableTexts().contains(QStringLiteral("Water treatment")));
		QSqlQuery query = m_project->dataBase()->newQuery(QStringLiteral(
				"SELECT text, function FROM independent_text ORDER BY text"));
		QStringList rows;
		while (query.next()) {
			rows << query.value(0).toString() + QLatin1Char('=') + query.value(1).toString();
		}
		QCOMPARE(rows, (QStringList{QStringLiteral("A note=0"), QStringLiteral("Water treatment=1")}));
	}

	void drawnAndTypedInTheActiveLanguage()
	{
		auto *text = new OpenFunctionText(QStringLiteral("Pump"));
		m_folio->addItem(text);
		ProjectLanguages languages;
		QVERIFY(languages.addLanguage(QStringLiteral("es")));
		languages.addPhrase(QStringLiteral("Pump"));
		languages.setTranslation(QStringLiteral("Pump"), QStringLiteral("es"), QStringLiteral("Bomba"));
		languages.setActiveLanguage(QStringLiteral("es"));
		m_project->setLanguages(languages);

		const QTextDocument *shown = text->translatedDocument();
		QVERIFY(shown);
		QCOMPARE(shown->toPlainText(), QStringLiteral("Bomba"));

			//Typed in the language shown: its translation changes, the
			//source text does not
		text->focusIn();
		QCOMPARE(text->toPlainText(), QStringLiteral("Bomba"));
			//Ctrl+Z in the editor has nothing to take back to: the shown
			//translation starts the editing
		QVERIFY(!text->document()->isUndoAvailable());
		text->setPlainText(QStringLiteral("Bomba de agua"));

			//While it is typed, what is saved is still the source text:
			//the working copy, the database (its poll) or a crash never
			//make the translation the source (reviewer, 2026-12-07)
		QCOMPARE(text->sourceText(), QStringLiteral("Pump"));
		QDomDocument xml;
		const QDomElement saved = text->toXml(xml);
		QTextDocument read;
		read.setHtml(saved.attribute(QStringLiteral("text")));
		QCOMPARE(read.toPlainText(), QStringLiteral("Pump"));
		QVERIFY(m_folio->toXml().toString().contains(QStringLiteral("Pump")));
		m_project->dataBase()->updateDB();
		QSqlQuery query = m_project->dataBase()->newQuery(QStringLiteral(
				"SELECT text FROM independent_text WHERE function = 1"));
		QVERIFY(query.next());
		QCOMPARE(query.value(0).toString(), QStringLiteral("Pump"));
		QCOMPARE(SummarySymbols::functionTextAt(m_folio, QRectF(text->sceneBoundingRect().center().x(),
																text->sceneBoundingRect().bottom() + 20, 1, 1)),
				 QStringLiteral("Pump"));

		text->focusOut();
		QCOMPARE(text->toPlainText(), QStringLiteral("Pump"));
		QCOMPARE(m_project->languages().translation(QStringLiteral("Pump"), QStringLiteral("es")),
				 QStringLiteral("Bomba de agua"));
		m_folio->undoStack().undo();
		QCOMPARE(m_project->languages().translation(QStringLiteral("Pump"), QStringLiteral("es")),
				 QStringLiteral("Bomba"));
	}

	void thePropertiesPanelTypesTheTranslation()
	{
		auto *text = new FunctionTextItem(QStringLiteral("Pump"));
		m_folio->addItem(text);
		ProjectLanguages languages;
		QVERIFY(languages.addLanguage(QStringLiteral("es")));
		languages.addPhrase(QStringLiteral("Pump"));
		languages.setTranslation(QStringLiteral("Pump"), QStringLiteral("es"), QStringLiteral("Bomba"));
		languages.setActiveLanguage(QStringLiteral("es"));
		m_project->setLanguages(languages);

		IndiTextPropertiesWidget widget(text);
		auto *line = widget.findChild<QLineEdit *>(QStringLiteral("m_line_edit"));
		QVERIFY(line);
		QCOMPARE(line->text(), QStringLiteral("Bomba"));
		line->setText(QStringLiteral("Bomba de agua"));
		widget.apply();
		QCOMPARE(text->toPlainText(), QStringLiteral("Pump"));
		QCOMPARE(m_project->languages().translation(QStringLiteral("Pump"), QStringLiteral("es")),
				 QStringLiteral("Bomba de agua"));
		m_folio->undoStack().undo();
		QCOMPARE(m_project->languages().translation(QStringLiteral("Pump"), QStringLiteral("es")),
				 QStringLiteral("Bomba"));

			//In the source language: the text itself, as before
		languages = m_project->languages();
		languages.setActiveLanguage(QStringLiteral("en"));
		m_project->setLanguages(languages);
		IndiTextPropertiesWidget source(text);
		line = source.findChild<QLineEdit *>(QStringLiteral("m_line_edit"));
		QCOMPARE(line->text(), QStringLiteral("Pump"));
		line->setText(QStringLiteral("Main pump"));
		source.apply();
		QCOMPARE(text->toPlainText(), QStringLiteral("Main pump"));
	}

	void theTextPropertiesHaveNoFunctionBox()
	{
		auto *text = new IndependentTextItem(QStringLiteral("Note"));
		m_folio->addItem(text);
		IndiTextPropertiesWidget widget(text);
		for (QCheckBox *box : widget.findChildren<QCheckBox *>()) {
			QVERIFY(box->text() != QLatin1String("Function text"));
		}
	}
	void theRibbonInsertsAFunctionText()
	{
			//Home -> Text -> Insert, right after the text field
		QStringList menu;
		for (const CommandTabs::Tab &tab : CommandTabs::layout())
			for (const CommandTabs::Group &group : tab.groups)
				for (const CommandTabs::Command &command : group.commands)
					if (command.id == QLatin1String("menu.text")) menu = command.menu;
		const int text = int(menu.indexOf(QStringLiteral("diagrameditor.add_text")));
		QVERIFY(text >= 0);
		QCOMPARE(menu.value(text + 1), QStringLiteral("diagrameditor.add_function_text"));
	}

	void plainTextInTheStandardFont()
	{
			//An older project's text in another font: drawn in the standard one
		QDomDocument document;
		QVERIFY(document.setContent(QStringLiteral(
			"<diagram><inputs><input x=\"0\" y=\"0\" function_text=\"true\" text=\"Pump\""
			" font=\"Courier New,22,-1,5,50,0,0,0,0,0\"/></inputs></diagram>")));
		QVERIFY(m_folio->fromXml(document, QPointF(), false));
		FunctionTextItem *text = functionText(m_folio);
		QVERIFY(text);
		QCOMPARE(text->font(), QETApp::diagramTextsFont());

			//Its panel: only the text field, with the translations icon
		IndiTextPropertiesWidget widget(text);
		widget.show();
		auto *line = widget.findChild<QLineEdit *>(QStringLiteral("m_line_edit"));
		QVERIFY(line->isVisible());
		auto *width = widget.findChild<QSpinBox *>(QStringLiteral("m_width_sb"));
		QVERIFY(width && width->isVisible());
		for (QWidget *each : widget.findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
			QVERIFY2(each == line || each == width || each->objectName() == QLatin1String("label_5")
					 || !each->isVisible(), qPrintable(each->objectName()));
		QVERIFY(!widget.findChild<QWidget *>(QStringLiteral("m_x_sb"))->isVisible());
			//Its width, one step of undo
		const qreal before = text->textWidth();
		const int steps = m_folio->undoStack().count();
		width->setValue(300);
		widget.apply();
		QCOMPARE(text->textWidth(), 300.0);
		QCOMPARE(m_folio->undoStack().count(), steps + 1);
		m_folio->undoStack().undo();
		QCOMPARE(text->textWidth(), before);
		width->setValue(int(qMax<qreal>(0, before)));
		auto *translate = widget.findChild<QAction *>(QStringLiteral("function_text_translations"));
		QVERIFY(translate && translate->isVisible());
		QCOMPARE(translate->toolTip(), QStringLiteral("Function text in other languages"));

			//An ordinary text keeps all of it
		auto *plain = new IndependentTextItem(QStringLiteral("Note"));
		m_folio->addItem(plain);
		IndiTextPropertiesWidget other(plain);
		other.show();
		QVERIFY(other.findChild<QWidget *>(QStringLiteral("m_font_pb"))->isVisible());
		QVERIFY(other.findChild<QWidget *>(QStringLiteral("m_angle_sb"))->isVisible());
		QVERIFY(!other.findChild<QAction *>(QStringLiteral("function_text_translations"))->isVisible());
	}

	void theTranslationsAreWrittenFromTheText()
	{
		auto *text = new FunctionTextItem(QStringLiteral("Pump"));
		m_folio->addItem(text);
		ProjectLanguages languages;
		QVERIFY(languages.addLanguage(QStringLiteral("es")));
		languages.addPhrase(QStringLiteral("Pump"));
		languages.setTranslation(QStringLiteral("Pump"), QStringLiteral("es"), QStringLiteral("Bomba"));
		m_project->setLanguages(languages);

		IndiTextPropertiesWidget widget(text);
		QDialog *dialog = widget.translationsDialog();
		QVERIFY(dialog);
		auto *table = dialog->findChild<QTableWidget *>();
			//One row per language of the project
		QCOMPARE(table->rowCount(), 1);
		QCOMPARE(table->item(0, 0)->data(Qt::UserRole).toString(), QStringLiteral("es"));
		QCOMPARE(table->item(0, 1)->text(), QStringLiteral("Bomba"));
		table->item(0, 1)->setText(QStringLiteral("Bomba de agua"));
		const int steps = m_folio->undoStack().count();
		dialog->accept();
		QCOMPARE(m_project->languages().translation(QStringLiteral("Pump"), QStringLiteral("es")),
				 QStringLiteral("Bomba de agua"));
		QCOMPARE(m_folio->undoStack().count(), steps + 1);
		m_folio->undoStack().undo();
		QCOMPARE(m_project->languages().translation(QStringLiteral("Pump"), QStringLiteral("es")),
				 QStringLiteral("Bomba"));

			//A project without languages: those of the parts; a language
			//written is added to the project, in one step
		m_project->setLanguages(ProjectLanguages());
		const QMap<QString, QString> offered = text->translations();
		QVERIFY(offered.contains(QStringLiteral("de")));
		QVERIFY(!offered.contains(QStringLiteral("en")));
		QMap<QString, QString> typed = offered;
		typed[QStringLiteral("de")] = QStringLiteral("Pumpe");
		QUndoCommand *command = text->translationsCommand(typed);
		QVERIFY(command);
		m_folio->undoStack().push(command);
		QVERIFY(m_project->languages().languages().contains(QStringLiteral("de")));
		QCOMPARE(m_project->languages().translation(QStringLiteral("Pump"), QStringLiteral("de")),
				 QStringLiteral("Pumpe"));
			//Nothing changed: no step
		QVERIFY(!text->translationsCommand(text->translations()));
		m_folio->undoStack().undo();
		QVERIFY(!m_project->languages().languages().contains(QStringLiteral("de")));
	}
	/// The right-click menu of a terminal strip summary switches its rows
	/// of cross references and functions, one step of undo
	void theSummaryMenuSwitchesTheRows()
	{
		DiagramView *view = QetAppTest::view();
		QVERIFY(view);
		Diagram *diagram = view->diagram();
		QETProject *project = diagram->project();
		auto *strip = new TerminalStrip(QString(), QString(), QStringLiteral("X9"), project);
		QVERIFY(project->addTerminalStrip(strip));
		auto *item = new TerminalStripItem(strip);
		diagram->addItem(item);
		item->setPos(100, 100);
		QVERIFY(!item->showXrefFunction());
		diagram->clearSelection();

			//Right click on it: the menu shows the option, unchecked
		view->centerOn(item);
		const QPoint at = view->mapFromScene(item->sceneBoundingRect().center());
		QContextMenuEvent event(QContextMenuEvent::Mouse, at, view->viewport()->mapToGlobal(at));
		QCoreApplication::sendEvent(view->viewport(), &event);
		QVERIFY(item->isSelected());
		QAction *option = nullptr;
		for (QMenu *menu : view->findChildren<QMenu *>())
			for (QAction *action : menu->actions())
				if (action->text() == QStringLiteral("Show cross references and functions"))
					option = action;
		QVERIFY(option);
		QVERIFY(option->isCheckable());
		QVERIFY(!option->isChecked());

			//Clicked: the rows shown, one step of undo
		const int steps = project->undoStack()->count();
		option->trigger();
		QVERIFY(item->showXrefFunction());
		QCOMPARE(project->undoStack()->count(), steps + 1);
		project->undoStack()->undo();
		QVERIFY(!item->showXrefFunction());
		project->undoStack()->redo();
		QVERIFY(item->showXrefFunction());
		for (QMenu *menu : view->findChildren<QMenu *>())
			menu->close();
	}

};

QET_APP_TEST_MAIN(tst_functiontext)
#include "tst_functiontext.moc"
