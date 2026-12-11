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
#include "functiontextitem.h"

#include "../diagram.h"
#include "../properties/projectlanguages.h"
#include "../TerminalStrip/terminalfunctions.h"
#include "../partsdb/partsdatabase.h"
#include "../qetapp.h"
#include "../qeticons.h"
#include "../qetproject.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPointer>
#include <QScopedPointer>
#include <QTextCursor>
#include <QTextDocument>
#include <QUndoCommand>

namespace {

	/// The translations of a project changed, one step of its undo stack
class ChangeLanguagesCommand : public QUndoCommand
{
	public:
		ChangeLanguagesCommand(QETProject *project, const ProjectLanguages &before,
							   const ProjectLanguages &after, QUndoCommand *parent) :
			QUndoCommand(QCoreApplication::translate("FunctionTextItem",
													 "Translate a function text"), parent),
			m_project(project), m_before(before), m_after(after)
		{}
		void undo() override { if (m_project) m_project->setLanguages(m_before); }
		void redo() override { if (m_project) m_project->setLanguages(m_after); }

	private:
		QPointer<QETProject> m_project;
		ProjectLanguages m_before, m_after;
};

}

FunctionTextItem::FunctionTextItem() :
	IndependentTextItem()
{
	setFont(QETApp::diagramTextsFont());
	setFunctionText(true);
	watchChanges();
}

FunctionTextItem::FunctionTextItem(const QString &text) :
	IndependentTextItem(text)
{
	setPlainText(text);
	setFont(QETApp::diagramTextsFont());
	setFunctionText(true);
	watchChanges();
}

/**
	@brief FunctionTextItem::~FunctionTextItem
	The terminal strip summaries forget it
*/
FunctionTextItem::~FunctionTextItem()
{
	TerminalFunctions::notifier()->invalidate();
}

/**
	@brief FunctionTextItem::watchChanges
	Moved, edited or shown or hidden: the functions of the terminals may
	change (TerminalFunctions)
*/
void FunctionTextItem::watchChanges()
{
	TerminalFunctionsNotifier *notifier = TerminalFunctions::notifier();
	connect(this, &QGraphicsObject::xChanged, notifier, &TerminalFunctionsNotifier::invalidate);
	connect(this, &QGraphicsObject::yChanged, notifier, &TerminalFunctionsNotifier::invalidate);
	connect(this, &QGraphicsObject::visibleChanged, notifier, &TerminalFunctionsNotifier::invalidate);
	connect(document(), &QTextDocument::contentsChanged, notifier, &TerminalFunctionsNotifier::invalidate);
}

/**
	@brief FunctionTextItem::itemChange
	Put on or taken off a folio (added, deleted, undone): the functions of
	the terminals may change
*/
QVariant FunctionTextItem::itemChange(GraphicsItemChange change, const QVariant &value)
{
	if (change == ItemSceneHasChanged) {
		TerminalFunctions::notifier()->invalidate();
	}
	return IndependentTextItem::itemChange(change, value);
}

/**
	@brief FunctionTextItem::fromXml
	As an independent text, then its words only: a rich text of an older
	project keeps its plain text, with the font, the colour and the width
	of the item.
*/
void FunctionTextItem::fromXml(const QDomElement &e)
{
	IndependentTextItem::fromXml(e);
	const qreal width = textWidth();
		//Its words only, no formats of their own
	setPlainText(toPlainText());
		//Plain text: always the standard font of the folio texts, also
		//for an older project written with another one
	setFont(QETApp::diagramTextsFont());
	setTextWidth(width);
	setFunctionText(true);
}

/**
	@brief FunctionTextItem::sourceText
	@return the source text, also while a translation is typed in: then
	the item holds the translation, which must never be saved as the
	source (the working copy, the database, a crash)
*/
QString FunctionTextItem::sourceText() const
{
	return m_language.isEmpty() ? toPlainText() : m_source;
}

/**
	@brief FunctionTextItem::toXml
	As an independent text, with the source text while a translation is
	typed in, in the font and the colour of the item.
*/
QDomElement FunctionTextItem::toXml(QDomDocument &document) const
{
	QDomElement result = IndependentTextItem::toXml(document);
	if (!m_language.isEmpty()) {
		QTextCursor first(this->document());
		first.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor);
		const QTextCharFormat format = first.charFormat();
		QScopedPointer<QTextDocument> source(this->document()->clone());
		source->setPlainText(m_source);
		QTextCursor all(source.data());
		all.select(QTextCursor::Document);
		all.mergeCharFormat(format);
		result.setAttribute(QStringLiteral("text"), source->toHtml());
	}
	return result;
}

QIcon FunctionTextItem::icon()
{
		//The text field with a line under it: what is under it takes its
		//function
	QIcon icon;
	for (const int side : {16, 22, 24, 32, 48}) {
		QPixmap pixmap(side, side);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		painter.setRenderHint(QPainter::Antialiasing);
		const QPixmap text = QET::Icons::PartTextField.pixmap(side, side);
		painter.drawPixmap(0, 0, text);
		QPen pen(QColor(0x1e, 0x88, 0xe5));
		pen.setWidthF(qMax(1.5, side / 10.0));
		painter.setPen(pen);
		painter.drawLine(QPointF(side * 0.1, side * 0.92), QPointF(side * 0.9, side * 0.92));
		painter.end();
		icon.addPixmap(pixmap);
	}
	return icon;
}

QString FunctionTextItem::activeLanguage() const
{
	const Diagram *folio = diagram();
	const QETProject *project = folio ? folio->project() : nullptr;
	if (!project) return QString();
	const ProjectLanguages &languages = project->languages();
	const QString active = languages.activeLanguage();
	return active == languages.sourceLanguage() ? QString() : active;
}

/**
	@brief FunctionTextItem::focusInEvent
	With a language other than the source one active, the translation is
	typed in: it is put in the place of the source text while typing.
*/
void FunctionTextItem::focusInEvent(QFocusEvent *event)
{
	m_language = activeLanguage();
	m_source.clear();
	if (!m_language.isEmpty()) {
		const QETProject *project = diagram()->project();
		m_source = toPlainText();
		m_translation = project->languages().translation(m_source, m_language);
		const QString shown = m_translation.isEmpty() ? m_source : m_translation;
		if (shown != m_source) {
			setPlainText(shown);
		}
	}
	IndependentTextItem::focusInEvent(event);
}

/**
	@brief FunctionTextItem::focusOutEvent
	A translation typed in goes into the languages of the project, in one
	step of its undo stack; the source text is put back.
*/
void FunctionTextItem::focusOutEvent(QFocusEvent *event)
{
	if (m_language.isEmpty() || !diagram() || !diagram()->project()) {
		IndependentTextItem::focusOutEvent(event);
		return;
	}
	const QString typed = toPlainText();
	const QString source = m_source;
	const QString language = m_language;
	const QString before = m_translation;
	m_language.clear();
	m_source.clear();
		//The source back, so the item sees no change of its own text
	setPlainText(source);
	m_previous_html_text = toHtml();
	m_previous_text = source;
	IndependentTextItem::focusOutEvent(event);

	Q_UNUSED(language)
	Q_UNUSED(before)
	if (QUndoCommand *command = translationCommand(typed)) {
		diagram()->undoStack().push(command);
	}
}

QString FunctionTextItem::shownText() const
{
	const QString language = activeLanguage();
	const QString source = sourceText();
	if (language.isEmpty()) return source;
	const QString translated = diagram()->project()->languages().translation(source, language);
	return translated.isEmpty() ? source : translated;
}

QUndoCommand *FunctionTextItem::translationCommand(const QString &typed, QUndoCommand *parent) const
{
	const QString language = activeLanguage();
	if (language.isEmpty() || typed == shownText()) {
		return nullptr;
	}
	const QString source = sourceText();
	QETProject *project = diagram()->project();
	const ProjectLanguages old_languages = project->languages();
	ProjectLanguages new_languages = old_languages;
	new_languages.addPhrase(source);
	new_languages.setTranslation(source, language, typed == source ? QString() : typed);
	return new ChangeLanguagesCommand(project, old_languages, new_languages, parent);
}

QStringList FunctionTextItem::translationLanguages() const
{
	const QETProject *project = diagram() ? diagram()->project() : nullptr;
	QStringList result;
	const QString source = project ? project->languages().sourceLanguage() : QString();
		//The project's languages besides its source one
	if (project) result = project->languages().languages();
	result.removeAll(source);
	if (result.isEmpty()) result = PartTranslations::languages();
	result.removeAll(source.isEmpty() ? QStringLiteral("en") : source);
	return result;
}

QMap<QString, QString> FunctionTextItem::translations() const
{
	QMap<QString, QString> result;
	const QETProject *project = diagram() ? diagram()->project() : nullptr;
	for (const QString &language : translationLanguages())
		result.insert(language, project ? project->languages().translation(sourceText(), language)
										: QString());
	return result;
}

QUndoCommand *FunctionTextItem::translationsCommand(const QMap<QString, QString> &texts) const
{
	QETProject *project = diagram() ? diagram()->project() : nullptr;
	const QString source = sourceText();
	if (!project || !ProjectLanguages::isTranslatable(source)) return nullptr;
	const ProjectLanguages old_languages = project->languages();
	ProjectLanguages new_languages = old_languages;
	for (auto it = texts.cbegin() ; it != texts.cend() ; ++it)
	{
		const QString text = it.value().trimmed();
		if (text.isEmpty() && new_languages.translation(source, it.key()).isEmpty()) continue;
		if (!new_languages.languages().contains(it.key())
				&& !new_languages.addLanguage(it.key())) continue;
		new_languages.addPhrase(source);
		new_languages.setTranslation(source, it.key(), text);
	}
	if (new_languages == old_languages) return nullptr;
	return new ChangeLanguagesCommand(project, old_languages, new_languages, nullptr);
}
