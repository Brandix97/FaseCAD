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
#include "stepplatedialog.h"

#include "../cabinet/cabinet3dview.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QEvent>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

StepPlateDialog::StepPlateDialog(const QByteArray &step, const QString &plates, QWidget *parent) :
	QDialog(parent),
	m_model(CabinetStep::read(step))
{
	setWindowTitle(tr("Mounting plates of the enclosure"));
	resize(1050, 680);
	m_view = new Cabinet3dView(this);
	m_view->setMinimumSize(420, 380);

	m_tree = new QTreeWidget(this);
	m_tree->setObjectName(QStringLiteral("plate_parts"));
	m_tree->setHeaderLabels({tr("Part (unticked: hidden)")});
	m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
	m_add = new QPushButton(tr("Add as a mounting plate"), this);
	m_hide = new QPushButton(tr("Hide"), this);
	auto *show_all = new QPushButton(tr("Show everything"), this);
	auto *row = new QHBoxLayout();
	row->addWidget(m_add);
	row->addWidget(m_hide);
	row->addWidget(show_all);

	m_table = new QTableWidget(0, 7, this);
	m_table->setObjectName(QStringLiteral("plates"));
	m_table->setHorizontalHeaderLabels({tr("Name (click to change it)"), tr("Type"), tr("Size"), tr("Mounting face"), tr("Offset (mm)"), tr("It opens"), QString()});
		//Every edge is dragged; until the user drags one, what is written
		//in each column fits and the name takes the rest
	m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
	m_table->horizontalHeader()->setMinimumSectionSize(40);
	m_table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_table->setTextElideMode(Qt::ElideRight);
	connect(m_table->horizontalHeader(), &QHeaderView::sectionResized, this, [this]() {
		if (!m_fitting && isVisible()) m_columns_dragged = true;
	});
	m_table->viewport()->installEventFilter(this);
	m_table->verticalHeader()->hide();
	m_table->setEditTriggers(QAbstractItemView::AllEditTriggers);
	m_table->setSelectionMode(QAbstractItemView::NoSelection);
	connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
		if (!m_filling && item->column() == 0)
			setName(item->data(Qt::UserRole).toString(), item->text());
	});
	m_label = new QLabel(tr("Click a part in 3D or in the list. A door in front: hide it. "
							"The face you click is the one the devices stand on."), this);
	m_label->setWordWrap(true);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	auto *side = new QVBoxLayout();
	side->addWidget(m_label);
	side->addWidget(m_tree, 2);
	side->addLayout(row);
	side->addWidget(m_table, 1);
	auto *top = new QHBoxLayout();
	top->addWidget(m_view, 3);
	top->addLayout(side, 2);
	auto *layout = new QVBoxLayout(this);
	layout->addLayout(top, 1);
	layout->addWidget(buttons);

	if (!m_model.ok) {
		m_label->setText(m_model.error.isEmpty() ? tr("This 3D model cannot be read.") : m_model.error);
		for (QWidget *widget : QList<QWidget *>{m_add, m_hide, show_all, buttons->button(QDialogButtonBox::Ok)})
			widget->setEnabled(false);
		return;
	}
	m_filling = true;
	QList<QTreeWidgetItem *> rows;
	for (const CabinetStep::Node &node : std::as_const(m_model.nodes)) {
		auto *each = node.parent >= 0 && node.parent < rows.size()
				? new QTreeWidgetItem(rows.at(node.parent)) : new QTreeWidgetItem(m_tree);
		each->setText(0, node.name);
		each->setData(0, Qt::UserRole, node.id);
		each->setCheckState(0, Qt::Checked);
		rows << each;
	}
	m_tree->expandToDepth(1);
	m_filling = false;

	CabinetEnclosure::Enclosure kept;
	kept.setPlateText(plates);
	m_doors = kept.doors;
	if (!kept.plate.isEmpty()) m_plates << Plate{kept.plate, kept.plate_face, kept.plate_name, false, kept.plate_offset};
	for (const CabinetEnclosure::OtherPlate &other : std::as_const(kept.others))
		m_plates << Plate{other.node, other.face, other.name, other.front, other.offset};

	connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item) {
		if (!m_filling)
			setHidden(item->data(0, Qt::UserRole).toString(), item->checkState(0) != Qt::Checked);
	});
	connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
		const bool some = item;
		m_add->setEnabled(some);
		m_hide->setEnabled(some);
		if (m_filling || !item) return;
		m_clicked_face.clear();
		Cabinet3dView::Pick pick;
		pick.node = m_model.node(item->data(0, Qt::UserRole).toString());
		m_view->select(pick);
	});
	auto partMenu = [this](const QString &id, const QPoint &global) {
		if (id.isEmpty()) return;
		QMenu menu(this);
		addPartActions(&menu, id);
		menu.exec(global);
	};
	connect(m_tree, &QWidget::customContextMenuRequested, this, [this, partMenu](const QPoint &point) {
		if (QTreeWidgetItem *item = m_tree->itemAt(point))
			partMenu(item->data(0, Qt::UserRole).toString(), m_tree->viewport()->mapToGlobal(point));
	});
		//A part clicked in 3D: its row, and the face clicked
	auto clicked = [this](const Cabinet3dView::Pick &picked) {
		if (picked.node < 0 || picked.node >= m_model.nodes.size()) return QString();
		const QString id = m_model.nodes.at(picked.node).id;
		m_filling = true;
		for (QTreeWidgetItemIterator it(m_tree) ; *it ; ++it)
			if ((*it)->data(0, Qt::UserRole).toString() == id) {
				m_tree->setCurrentItem(*it);
				m_tree->scrollToItem(*it);
				break;
			}
		m_filling = false;
		QVector3D at, normal;
		Cabinet3dView::Pick face;
		m_clicked_face = m_view->faceAt(m_view->mapFromGlobal(QCursor::pos()), at, normal, face)
				&& face.node == picked.node
				? CabinetEnclosure::faceName(m_view->enclosurePlacement().inverted().mapVector(normal))
				: QString();
		return id;
	};
	connect(m_view, &Cabinet3dView::picked, this, [clicked](const Cabinet3dView::Pick &picked) {clicked(picked);});
	connect(m_view, &Cabinet3dView::contextMenuRequested, this,
			[clicked, partMenu](const Cabinet3dView::Pick &picked, const QPoint &global) {
		partMenu(clicked(picked), global);
	});
	connect(m_add, &QPushButton::clicked, this, [this]() {addPlate(current(), m_clicked_face);});
	connect(m_hide, &QPushButton::clicked, this, [this]() {
		const QString id = current();
		if (!id.isEmpty()) setHidden(id, !m_hidden.contains(QStringLiteral("node:") + id));
	});
	connect(show_all, &QPushButton::clicked, this, [this]() {
		m_hidden.clear();
		m_filling = true;
		for (QTreeWidgetItemIterator it(m_tree) ; *it ; ++it) (*it)->setCheckState(0, Qt::Checked);
		m_filling = false;
		m_view->setHidden(m_hidden);
	});
	m_add->setEnabled(false);
	m_hide->setEnabled(false);
	fillPlates();
	showEnclosure(true);
}

QString StepPlateDialog::plate() const
{
	CabinetEnclosure::Enclosure enclosure;
	for (int i = 0 ; i < m_plates.size() ; ++i)
	{
		if (i == 0) {
			enclosure.plate = m_plates.at(i).id;
			enclosure.plate_face = m_plates.at(i).face;
			enclosure.plate_name = m_plates.at(i).name;
			enclosure.plate_offset = m_plates.at(i).offset;
			continue;
		}
		CabinetEnclosure::OtherPlate other;
		other.node = m_plates.at(i).id;
		other.face = m_plates.at(i).face;
		other.name = m_plates.at(i).name;
		other.front = m_plates.at(i).front;
		other.offset = m_plates.at(i).offset;
		enclosure.others << other;
	}
	enclosure.doors = m_doors;
	return enclosure.plateText();
}

void StepPlateDialog::setFront(const QString &id, bool front)
{
	for (int i = 1 ; i < m_plates.size() ; ++i)
		if (m_plates.at(i).id == id) m_plates[i].front = front;
	fillPlates();
	showEnclosure(false);
}

QString StepPlateDialog::current() const
{
	const QTreeWidgetItem *item = m_tree->currentItem();
	return item ? item->data(0, Qt::UserRole).toString() : QString();
}

void StepPlateDialog::addPlate(const QString &id, const QString &face)
{
	const int node = m_model.node(id);
	if (node < 0) return;
	if (m_model.nodes.at(node).count <= 0) {
		m_label->setText(tr("%1 holds no shape: it cannot be a mounting plate.")
						 .arg(m_model.nodes.at(node).name.toHtmlEscaped()));
		return;
	}
	bool known = false;
	for (Plate &plate : m_plates) {
		if (plate.id != id) continue;
		plate.face = face;
		known = true;
	}
	if (!known) m_plates << Plate{id, face, QString()};
	fillPlates();
	showEnclosure(false);
}

void StepPlateDialog::removePlate(const QString &id)
{
	m_plates.removeIf([&id](const Plate &plate) {return plate.id == id;});
	if (!m_plates.isEmpty()) m_plates[0].front = false;
	fillPlates();
	showEnclosure(false);
}

void StepPlateDialog::setHidden(const QString &id, bool hidden)
{
	const QString key = QStringLiteral("node:") + id;
	m_hidden.removeAll(key);
	if (hidden) m_hidden << key;
	m_filling = true;
	for (QTreeWidgetItemIterator it(m_tree) ; *it ; ++it)
		if ((*it)->data(0, Qt::UserRole).toString() == id)
			(*it)->setCheckState(0, hidden ? Qt::Unchecked : Qt::Checked);
	m_filling = false;
	m_view->setHidden(m_hidden);
}

void StepPlateDialog::setName(const QString &id, const QString &name)
{
	const int node = m_model.node(id);
	const QString own = node < 0 ? QString() : m_model.nodes.at(node).name;
	for (Plate &plate : m_plates)
		if (plate.id == id) plate.name = name.trimmed() == own ? QString() : name.trimmed();
}

void StepPlateDialog::setOffset(const QString &id, double offset)
{
	for (Plate &plate : m_plates)
		if (plate.id == id) plate.offset = offset;
	showEnclosure(false);
}

void StepPlateDialog::setDoor(const QString &id, bool door)
{
	m_doors.removeAll(id);
	if (door) m_doors << id;
	fillPlates();
	const int node = m_model.node(id);
	if (node >= 0)
		m_label->setText((door ? tr("%1 opens: a door.") : tr("%1 does not open."))
						 .arg(m_model.nodes.at(node).name.toHtmlEscaped()));
}

QSizeF StepPlateDialog::sizeOf(const Plate &plate) const
{
	CabinetEnclosure::Enclosure enclosure;
	enclosure.source = CabinetEnclosure::Enclosure::Source::Parts;
	enclosure.plate = plate.id;
	enclosure.plate_face = plate.face;
	return CabinetEnclosure::plateSize(m_model, enclosure, Cabinet3d::Solid());
}

void StepPlateDialog::fillPlates()
{
	const bool filling = m_filling;
	m_filling = true;
	m_table->setRowCount(0);
	for (int i = 0 ; i < m_plates.size() ; ++i)
	{
		const Plate plate = m_plates.at(i);
		const int node = m_model.node(plate.id);
		const QSizeF size = sizeOf(plate);
		m_table->insertRow(i);
		const QString own = node < 0 ? plate.id : m_model.nodes.at(node).name;
		auto *name = new QTableWidgetItem(plate.name.isEmpty() ? own : plate.name);
		name->setData(Qt::UserRole, plate.id);
		name->setToolTip(own);
		m_table->setItem(i, 0, name);
		auto *type = new QComboBox(m_table);
		type->addItem(tr("Mounting plate"), false);
		type->addItem(tr("Front panel"), true);
		type->setCurrentIndex(plate.front ? 1 : 0);
			//The first plate is always a mounting plate
		type->setEnabled(i > 0);
		type->setToolTip(tr("A front panel: its devices are built in, their front outside"));
		connect(type, &QComboBox::activated, this, [this, type, id = plate.id]() {
			setFront(id, type->currentData().toBool());
		}, Qt::QueuedConnection);
		m_table->setCellWidget(i, 1, type);
		m_table->setItem(i, 2, new QTableWidgetItem(QStringLiteral("%1 × %2 mm").arg(
				QLocale().toString(size.width(), 'f', 0), QLocale().toString(size.height(), 'f', 0))));
		m_table->item(i, 2)->setFlags(Qt::ItemIsEnabled);
		auto *face = new QComboBox(m_table);
		face->addItem(tr("Automatic"), QString());
		for (const char *each : {"+x", "-x", "+y", "-y", "+z", "-z"})
			face->addItem(QString::fromLatin1(each).toUpper(), QString::fromLatin1(each));
		face->setCurrentIndex(qMax(0, face->findData(plate.face)));
		face->setToolTip(tr("The face of the plate the devices stand on"));
		connect(face, &QComboBox::activated, this, [this, face, id = plate.id]() {
			addPlate(id, face->currentData().toString());
		}, Qt::QueuedConnection);
		m_table->setCellWidget(i, 3, face);
		auto *remove = new QPushButton(tr("Remove"), m_table);
		connect(remove, &QPushButton::clicked, this, [this, id = plate.id]() {removePlate(id);},
				Qt::QueuedConnection);
		m_table->setCellWidget(i, 6, remove);
			//How far what is drawn on it stands from the face of the part
			//(Brandon, 2026-12-19)
		auto *offset = new QDoubleSpinBox(m_table);
		offset->setRange(-500, 500);
		offset->setDecimals(1);
		offset->setValue(plate.offset);
		offset->setToolTip(tr("Moves what is mounted on this plate along its face, mm:"
							  " positive towards the devices, negative into the plate"));
		connect(offset, &QDoubleSpinBox::valueChanged, this, [this, id = plate.id](double value) {
			setOffset(id, value);
		});
		m_table->setCellWidget(i, 4, offset);
		auto *opens = new QCheckBox(m_table);
		opens->setChecked(m_doors.contains(plate.id));
		opens->setToolTip(tr("A door: a wire going to it is left longer for it to open"));
		connect(opens, &QCheckBox::toggled, this, [this, id = plate.id](bool on) {setDoor(id, on);}, Qt::QueuedConnection);
		m_table->setCellWidget(i, 5, opens);
	}
	m_filling = filling;
	fitColumns();
}

bool StepPlateDialog::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_table->viewport() && event->type() == QEvent::Resize)
		fitColumns();
	return QDialog::eventFilter(watched, event);
}

void StepPlateDialog::fitColumns()
{
	if (m_columns_dragged || m_fitting) return;
	m_fitting = true;
	QHeaderView *header = m_table->horizontalHeader();
	int rest = 0;
	for (int column = 1 ; column < m_table->columnCount() ; ++column)
	{
		int width = header->sectionSizeHint(column);
		for (int row = 0 ; row < m_table->rowCount() ; ++row) {
			if (QWidget *widget = m_table->cellWidget(row, column))
				width = qMax(width, widget->sizeHint().width());
			else if (QTableWidgetItem *item = m_table->item(row, column))
				width = qMax(width, m_table->fontMetrics().horizontalAdvance(item->text()) + 16);
		}
		m_table->setColumnWidth(column, width);
		rest += width;
	}
	m_table->setColumnWidth(0, qMax(140, m_table->viewport()->width() - rest));
	m_fitting = false;
}

void StepPlateDialog::showEnclosure(bool fit)
{
		//The enclosure around its first plate, orange devices on each
	CabinetEnclosure::Enclosure enclosure;
	enclosure.source = CabinetEnclosure::Enclosure::Source::Parts;
	QList<Cabinet3d::Solid> solids;
	float left = 0;
	for (int i = 0 ; i < qMax(1, int(m_plates.size())) ; ++i)
	{
		Cabinet3d::Solid plate;
		plate.kind = Cabinet3d::Solid::Kind::Plate;
		plate.color = QColor(200, 204, 208);
		plate.item = QUuid::createUuid();
		const QSizeF size = m_plates.isEmpty() ? QSizeF() : sizeOf(m_plates.at(i));
		const float w = float(size.width()), h = float(size.height());
		plate.min = QVector3D(left, 0, -Cabinet3d::plate_thickness);
		plate.max = QVector3D(left + w, h, 0);
		if (!m_plates.isEmpty()) {
			if (i == 0) {
				enclosure.plate = m_plates.at(0).id;
				enclosure.plate_face = m_plates.at(0).face;
				enclosure.plate_offset = m_plates.at(0).offset;
			} else {
				CabinetEnclosure::OtherPlate other;
				other.item = plate.item;
				other.node = m_plates.at(i).id;
				other.face = m_plates.at(i).face;
				other.front = m_plates.at(i).front;
				other.offset = m_plates.at(i).offset;
				enclosure.others << other;
			}
		}
		solids << plate;
		for (int d = 0 ; d < 3 && w > 0 && h > 0 ; ++d) {
			Cabinet3d::Solid device;
			device.kind = Cabinet3d::Solid::Kind::Device;
			device.item = QUuid::createUuid();
			device.color = QColor(255, 170, 40);
			device.min = QVector3D(left + w * (0.2f + 0.22f * d), h * 0.45f, 0);
			device.max = QVector3D(left + w * (0.34f + 0.22f * d), h * 0.6f, qMin(w, h) * 0.12f);
			solids << device;
		}
		left += w + 100;
	}
	m_view->setSolids(solids);
	m_view->setEnclosure(0, enclosure, m_model);
	m_view->setHidden(m_hidden);
	if (fit) m_view->fit();
}

/**
	@brief StepPlateDialog::addPartActions
	What the menu of part @p id offers: a mounting plate, a front panel,
	hide it, a door
*/
void StepPlateDialog::addPartActions(QMenu *menu, const QString &id)
{
	QMenu &m = *menu;
	m.addAction(tr("Add as a mounting plate"), this, [this, id]() {addPlate(id, m_clicked_face);});
	QAction *front = m.addAction(tr("Add as a front panel"), this, [this, id]() {
		addPlate(id, m_clicked_face);
		setFront(id, true);
	});
		//The first plate is always the mounting plate
	if (m_plates.isEmpty() || (m_plates.size() == 1 && m_plates.first().id == id)) {
		front->setEnabled(false);
		front->setToolTip(tr("Add a mounting plate first: the first plate is always the mounting plate"));
		m.setToolTipsVisible(true);
	}
	const bool hidden = m_hidden.contains(QStringLiteral("node:") + id);
	m.addAction(hidden ? tr("Show") : tr("Hide"), this, [this, id, hidden]() {setHidden(id, !hidden);});
	QAction *door = m.addAction(tr("It opens (a door)"));
	door->setCheckable(true);
	door->setChecked(m_doors.contains(id));
	connect(door, &QAction::triggered, this, [this, id](bool on) {setDoor(id, on);});
}
