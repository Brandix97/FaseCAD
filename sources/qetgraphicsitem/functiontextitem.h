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
#ifndef FUNCTIONTEXTITEM_H
#define FUNCTIONTEXTITEM_H

#include "independenttextitem.h"

#include <QIcon>

class QUndoCommand;

/**
	@brief The FunctionTextItem class
	A function text (Brandon, 2026-12-06): what is drawn over and under it,
	within its width, has its function (SummarySymbols). Plain text only,
	so it can be translated with the languages of the project: it is drawn
	in the active language, and typed in it too -- with a language other
	than the source one active, what is typed is the translation of that
	language, the source text is left as it is.

	Saved as an independent text with function_text="true", which
	QElectroTech reads as a plain text. It keeps the type of an
	independent text, so copying, deleting, the database and the exports
	treat it as one; Diagram::fromXml() makes one of this class from such
	an <input>.
*/
class FunctionTextItem : public IndependentTextItem
{
	Q_OBJECT

	public:
		FunctionTextItem();
		explicit FunctionTextItem(const QString &text);
		~FunctionTextItem() override;

		void fromXml(const QDomElement &) override;
		QDomElement toXml(QDomDocument &) const override;
		QString sourceText() const override;

			/// The icon of "Add function text"
		static QIcon icon();

			/// The text as drawn: in the active language when it is not
			/// the source one and has words for it
		QString shownText() const;
			/// With a language other than the source one active, the step
			/// of undo giving @p typed as the translation of that language
			/// (child of @p parent if given); nullptr when the source text
			/// is what is typed in, or nothing changes
		QUndoCommand *translationCommand(const QString &typed,
										 QUndoCommand *parent = nullptr) const;
			/// The languages offered for its translations: those of the
			/// project, or with none, those of the parts (PartTranslations)
		QStringList translationLanguages() const;
			/// Its translation in each of translationLanguages()
		QMap<QString, QString> translations() const;
			/// The step of undo giving it @p texts (language -> text, empty:
			/// none); a language the project has not is added to it.
			/// nullptr when nothing changes
		QUndoCommand *translationsCommand(const QMap<QString, QString> &texts) const;

	protected:
		QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;
		void focusInEvent(QFocusEvent *event) override;
		void focusOutEvent(QFocusEvent *event) override;

	private:
		void watchChanges();
		QString activeLanguage() const;

			/// The source text while a translation is typed in
		QString m_source;
		QString m_language;
		QString m_translation;
};

#endif // FUNCTIONTEXTITEM_H
