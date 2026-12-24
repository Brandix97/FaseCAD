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
#ifndef SEARCHCOMBOBOX_H
#define SEARCHCOMBOBOX_H

#include <QComboBox>

class QFrame;
class QLineEdit;
class QListWidget;

/**
	@brief The SearchComboBox class is a combo box for long lists: its list
	opens with a field to write in on top, and shows only the items with
	that text (any case, with or without accents). Only an item of the list
	can be chosen (Brandon, 2026-12-24).

	The first item, the one for "all of them", is offered while nothing is
	written.
*/
class SearchComboBox : public QComboBox
{
	Q_OBJECT

	public:
		explicit SearchComboBox(QWidget *parent = nullptr);
			/// What the empty field says
		void setSearchPlaceholder(const QString &text);

		void showPopup() override;
		void hidePopup() override;

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
		void filter(const QString &text);
		void choose();

		QFrame *m_popup = nullptr;
		QLineEdit *m_search = nullptr;
		QListWidget *m_list = nullptr;
};

#endif // SEARCHCOMBOBOX_H
