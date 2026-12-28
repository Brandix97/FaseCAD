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
#include "searchcombobox.h"

#include <QFrame>
#include <QIcon>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QScreen>
#include <QVBoxLayout>

namespace {
		///The item of the combo box a row of the list is
	constexpr int index_role = Qt::UserRole;
	constexpr int rows_shown = 12;

		///@p text without case nor accents: "Weidmüller" is "weidmuller"
	QString plain(const QString &text)
	{
		QString result;
		for (const QChar c : text.normalized(QString::NormalizationForm_D))
			if (c.category() != QChar::Mark_NonSpacing) result += c;
		return result.toCaseFolded();
	}
}

SearchComboBox::SearchComboBox(QWidget *parent) :
	QComboBox(parent)
{
	m_popup = new QFrame(this, Qt::Popup);
	m_popup->setObjectName(QStringLiteral("search_popup"));
	m_popup->setFrameShape(QFrame::StyledPanel);
		//A click on the combo box closes the list, and does not open it again
	m_popup->setAttribute(Qt::WA_NoMouseReplay);
	auto *layout = new QVBoxLayout(m_popup);
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(4);

	m_search = new QLineEdit(m_popup);
	m_search->setObjectName(QStringLiteral("search_le"));
	m_search->setClearButtonEnabled(true);
	m_search->addAction(QIcon(QStringLiteral(":/ico/ribbon/find.svg")), QLineEdit::LeadingPosition);
	m_search->installEventFilter(this);
	layout->addWidget(m_search);

	m_list = new QListWidget(m_popup);
	m_list->setObjectName(QStringLiteral("search_list"));
	m_list->setFrameShape(QFrame::NoFrame);
	m_list->setFocusPolicy(Qt::NoFocus);
	m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_list->setMouseTracking(true);
	layout->addWidget(m_list);

	connect(m_search, &QLineEdit::textChanged, this, &SearchComboBox::filter);
	connect(m_list, &QListWidget::itemEntered, m_list,
			[this](QListWidgetItem *item) {m_list->setCurrentItem(item);});
	connect(m_list, &QListWidget::itemClicked, this, &SearchComboBox::choose);
}

void SearchComboBox::setSearchPlaceholder(const QString &text)
{
	m_search->setPlaceholderText(text);
}

void SearchComboBox::showPopup()
{
	m_list->clear();
	for (int i = 0 ; i < count() ; ++i) {
		auto *item = new QListWidgetItem(itemIcon(i), itemText(i), m_list);
		item->setData(index_role, i);
	}
	m_list->setCurrentRow(currentIndex());
	{
		const QSignalBlocker blocker(m_search);
		m_search->clear();
	}

		//Under the combo box, over it when there is no room; its height
		//stays the same while the list gets shorter
	const int row = qMax(m_list->sizeHintForRow(0), fontMetrics().height());
	m_list->setFixedHeight(row * qBound(1, count(), rows_shown) + 4);
	const int width = qMax(this->width(), m_list->sizeHintForColumn(0) + 40);
	m_popup->setFixedWidth(width);
	m_popup->adjustSize();
	QPoint place = mapToGlobal(QPoint(0, height()));
	const QRect room = screen()->availableGeometry();
	if (place.y() + m_popup->height() > room.bottom())
		place = mapToGlobal(QPoint(0, -m_popup->height()));
	place.setX(qBound(room.left(), place.x(), qMax(room.left(), room.right() - width)));
	m_popup->move(place);
	m_popup->show();
	m_search->setFocus(Qt::PopupFocusReason);
	if (QListWidgetItem *item = m_list->currentItem()) m_list->scrollToItem(item);
}

void SearchComboBox::hidePopup()
{
	m_popup->hide();
	QComboBox::hidePopup();
}

/**
	@brief SearchComboBox::filter
	Show only the items with @p text; the first of them is the current one
*/
void SearchComboBox::filter(const QString &text)
{
	const QString wanted = plain(text.trimmed());
	QListWidgetItem *first = nullptr;
	for (int i = 0 ; i < m_list->count() ; ++i) {
		QListWidgetItem *item = m_list->item(i);
		const bool shown = wanted.isEmpty() || (i > 0 && plain(item->text()).contains(wanted));
		item->setHidden(!shown);
		if (shown && !first) first = item;
	}
	m_list->setCurrentItem(first);
}

void SearchComboBox::choose()
{
	const QListWidgetItem *item = m_list->currentItem();
	if (!item || item->isHidden()) return;
		//By its name: the items may have changed with the list open
	const int index = itemText(item->data(index_role).toInt()) == item->text()
			? item->data(index_role).toInt() : findText(item->text());
	hidePopup();
	if (index < 0) return;
	setCurrentIndex(index);
	emit activated(index);
}

/**
	@brief SearchComboBox::eventFilter
	The keys of the list, while the user writes in the field
*/
bool SearchComboBox::eventFilter(QObject *watched, QEvent *event)
{
	if (watched != m_search || event->type() != QEvent::KeyPress)
		return QComboBox::eventFilter(watched, event);
	const int key = static_cast<QKeyEvent *>(event)->key();
	if (key == Qt::Key_Return || key == Qt::Key_Enter) {
		choose();
		return true;
	}
	if (key == Qt::Key_Escape) {
		hidePopup();
		return true;
	}
	if (key == Qt::Key_Down || key == Qt::Key_Up) {
		const int step = key == Qt::Key_Down ? 1 : -1;
		for (int row = m_list->currentRow() + step ; row >= 0 && row < m_list->count() ; row += step)
			if (!m_list->item(row)->isHidden()) {
				m_list->setCurrentRow(row);
				break;
			}
		return true;
	}
	return QComboBox::eventFilter(watched, event);
}
