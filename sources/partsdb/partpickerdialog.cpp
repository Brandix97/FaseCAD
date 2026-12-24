/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "partpickerdialog.h"

#include "partcategories.h"
#include "partsmanagerdialog.h"
#include "partthumbnails.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace {

const int id_role = Qt::UserRole;
	///Column of the picture of a part, shown first
const int picture_column = 6;

} // namespace

PartPickerDialog::PartPickerDialog(PartsDatabase *database, QWidget *parent,
								   const QString &purpose) :
	QDialog(parent),
	m_db(database),
	m_settings_key(purpose.isEmpty()
				   ? QStringLiteral("parts-database/picker-category")
				   : QStringLiteral("parts-database/picker-category-") + purpose)
{
	setWindowTitle(tr("Choose a part"));
	resize(900, 520);
	auto *layout = new QVBoxLayout(this);

	auto *filters = new QHBoxLayout();
	m_search = new QLineEdit(this);
	m_search->setPlaceholderText(tr("Search a part"));
	m_search->setClearButtonEnabled(true);
	m_category = new QComboBox(this);
	filters->addWidget(m_search, 1);
	filters->addWidget(new QLabel(tr("Category:"), this));
	filters->addWidget(m_category);
	layout->addLayout(filters);
	m_with_step = new QCheckBox(tr("Only parts with a STEP model"), this);
	m_with_step->setObjectName(QStringLiteral("picker_with_step"));
	m_with_step->setToolTip(tr("The plate of an enclosure is chosen on its 3D model"));
	m_with_step->hide();
	layout->addWidget(m_with_step);

	m_table = new QTableWidget(0, 7, this);
	m_table->setHorizontalHeaderLabels({
		QObject::tr("Manufacturer"), QObject::tr("Order number"),
		QObject::tr("Short description"), QObject::tr("Article number"),
		QObject::tr("Category"), QObject::tr("Internal number"),
		tr("Picture")});
		//The picture of the part first, as in the parts manager (Brandon,
		//2026-11-21)
	m_thumbnails = new PartThumbnails(this);
	m_table->setItemDelegateForColumn(picture_column,
									  new PartPictureDelegate(m_thumbnails, m_table));
	m_table->horizontalHeader()->moveSection(picture_column, 0);
	m_table->verticalHeader()->setDefaultSectionSize(56);
	connect(m_thumbnails, &PartThumbnails::ready,
			m_table->viewport(), qOverload<>(&QWidget::update));
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::SingleSelection);
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->verticalHeader()->hide();
	m_table->horizontalHeader()->setStretchLastSection(true);
	layout->addWidget(m_table, 1);

	auto *bottom = new QHBoxLayout();
	auto *manager = new QPushButton(tr("Device manager..."), this);
	manager->setToolTip(tr("Add or change parts; this window shows them when"
						   " you come back to it."));
	bottom->addWidget(manager);
	bottom->addStretch();
	m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok
									 | QDialogButtonBox::Cancel, this);
	bottom->addWidget(m_buttons);
	layout->addLayout(bottom);

	connect(m_search, &QLineEdit::textChanged, this, &PartPickerDialog::refresh);
	connect(m_category, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &PartPickerDialog::refresh);
	connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
		m_buttons->button(QDialogButtonBox::Ok)->setEnabled(selectedId() != 0);
	});
	connect(m_table, &QTableWidget::cellDoubleClicked, this, &QDialog::accept);
	connect(m_buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
		//A child of this modal window, which would block any other
	connect(manager, &QPushButton::clicked, this, [this]() {
		PartsManagerDialog::showManager(this);
	});

	const QVariant saved = QSettings().value(m_settings_key);
	refresh();
	int index = m_category->findData(saved.toString());
		//An enclosure: the category of the enclosures, the first time
	if (!saved.isValid() && purpose == QLatin1String("enclosure")) {
		static const QRegularExpression enclosures(
					QStringLiteral("envolvente|enclosure|geh.use|armoire|armario|cabinet"),
					QRegularExpression::CaseInsensitiveOption);
		for (int i = 1 ; i < m_category->count() && index <= 0 ; ++i) {
			if (enclosures.match(m_category->itemData(i).toString()).hasMatch())
				index = i;
		}
	}
		//A busbar: a category with the busbar icon, the first time
	if (!saved.isValid() && purpose == QLatin1String("busbar") && database) {
		for (int i = 1 ; i < m_category->count() && index <= 0 ; ++i) {
			if (PartCategoryIcons::isBusbarCategory(*database, m_category->itemData(i).toString()))
				index = i;
		}
	}
	if (index > 0) {
		m_category->setCurrentIndex(index);
	}
	m_search->setFocus();
}

void PartPickerDialog::offerOnlyWithStep()
{
	if (m_step_offered) return;
	m_step_offered = true;
	const QString key = m_settings_key + QStringLiteral("-with-step");
	m_with_step->setChecked(QSettings().value(key, true).toBool());
	m_with_step->show();
	connect(m_with_step, &QCheckBox::toggled, this, [this, key](bool on) {
		QSettings().setValue(key, on);
		refresh();
	});
	refresh();
}

void PartPickerDialog::allowSeveral()
{
	setWindowTitle(tr("Choose parts"));
	m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
}

/**
	@brief PartPickerDialog::changeEvent
	Coming back from the parts manager shows what was added there.
*/
void PartPickerDialog::changeEvent(QEvent *event)
{
	QDialog::changeEvent(event);
	if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
		refresh();
	}
}

/**
	@brief PartPickerDialog::refresh
	Fill the categories and the table again, keeping the choices made.
*/
void PartPickerDialog::refresh()
{
	if (!m_db || !m_db->isOpen()) {
		return;
	}
	const QList<qint64> selected = selectedIds();
	const QString category = m_category->currentData().toString();
	{
		const QSignalBlocker blocker(m_category);
		m_category->clear();
		m_category->addItem(tr("All"), QString());
		for (const PartCategory &each : m_db->categoryList()) {
			if (m_db->partsInCategory(each.name, true) > 0)
				m_category->addItem(PartCategoryIcons::icon(each.icon), m_db->categoryLabel(each.name), each.name);
		}
		const int index = m_category->findData(category);
		m_category->setCurrentIndex(index > 0 ? index : 0);
	}
	QSettings().setValue(m_settings_key, m_category->currentData().toString());

	const QString filter = m_category->currentData().toString();
	m_thumbnails->setDatabase(m_db->fileName());
	const QHash<qint64, qint64> images = m_db->firstImages();
	const bool only_step = m_step_offered && m_with_step->isChecked();
	const QSet<qint64> with_step = only_step ? m_db->partsWithFile(PartFileKind::Step) : QSet<qint64>();
	const QSignalBlocker blocker(m_table);
	m_table->setRowCount(0);
	for (const Part &part : m_db->parts(m_search->text())) {
			//A category holds the parts of its subcategories
		if (!filter.isEmpty() && !PartCategoryPath::isWithin(part.category, filter)) {
			continue;
		}
		if (only_step && !with_step.contains(part.id)) {
			continue;
		}
		const int row = m_table->rowCount();
		m_table->insertRow(row);
		const QStringList cells = {part.manufacturer, part.order_number,
								   part.description, part.designation,
								   m_db->categoryLabel(part.category), part.internal_reference};
		for (int column = 0; column < cells.size(); ++column) {
			auto *item = new QTableWidgetItem(cells.at(column));
			item->setData(id_role, part.id);
			m_table->setItem(row, column, item);
		}
		auto *picture = new QTableWidgetItem();
		picture->setData(id_role, part.id);
		picture->setData(PartPictureDelegate::fileRole(), images.value(part.id));
		m_table->setItem(row, picture_column, picture);
		if (selected.contains(part.id)) {
			m_table->selectionModel()->select(
					m_table->model()->index(row, 0),
					QItemSelectionModel::Select | QItemSelectionModel::Rows);
		}
	}
	m_table->resizeColumnsToContents();
	m_table->setColumnWidth(picture_column, 64);
	m_buttons->button(QDialogButtonBox::Ok)->setEnabled(selectedId() != 0);
}

qint64 PartPickerDialog::selectedId() const
{
	const QList<QTableWidgetItem *> items = m_table->selectedItems();
	return items.isEmpty() ? 0 : items.first()->data(id_role).toLongLong();
}

QList<qint64> PartPickerDialog::selectedIds() const
{
	QList<int> rows;
	for (const QModelIndex &index : m_table->selectionModel()->selectedRows())
		rows << index.row();
	std::sort(rows.begin(), rows.end());
	QList<qint64> ids;
	for (const int row : std::as_const(rows))
		ids << m_table->item(row, 0)->data(id_role).toLongLong();
	return ids;
}

std::optional<Part> PartPickerDialog::selectedPart() const
{
	const qint64 id = selectedId();
	if (!id || !m_db) {
		return std::nullopt;
	}
	return m_db->part(id);
}
