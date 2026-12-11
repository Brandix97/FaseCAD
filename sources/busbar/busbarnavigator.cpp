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
#include "busbarnavigator.h"

#include "busbars.h"
#include "../diagram.h"
#include "../diagramview.h"
#include "../partsdb/partpickerdialog.h"
#include "../partsdb/partsdatabase.h"
#include "../projectview.h"
#include "../qetgraphicsitem/element.h"
#include "../dataBase/projectdatabase.h"
#include "../qetproject.h"

#include <QCheckBox>
#include <QCollator>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QLocale>
#include <QPushButton>
#include <QSplitter>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
	/// The role of a tap item holding its uuid
const int tap_role = Qt::UserRole + 1;

QHash<QETProject *, QPointer<BusbarNavigator>> s_navigators;

QString partSizes(const QString &manufacturer, const QString &order_number)
{
	if (order_number.isEmpty()) {
		return BusbarNavigator::tr("No part");
	}
	QString text = manufacturer.isEmpty() ? order_number
										  : manufacturer + QStringLiteral(" ") + order_number;
	if (!PartsDatabase::isEnabled()) {
		return text;
	}
	PartsDatabase database;
	if (!database.open(PartsDatabase::path())) {
		return text;
	}
	const std::optional<Part> part = database.part(database.findPart(manufacturer, order_number));
	if (!part) {
		return text;
	}
	const QLocale locale;
	QStringList sizes;
	if (part->bar_width && part->bar_thickness) {
		sizes << BusbarNavigator::tr("%1×%2 mm").arg(locale.toString(*part->bar_width),
													 locale.toString(*part->bar_thickness));
	}
	if (part->bar_length) {
		sizes << BusbarNavigator::tr("length %1 mm").arg(locale.toString(*part->bar_length));
	}
	if (!part->current.trimmed().isEmpty()) {
		sizes << BusbarNavigator::tr("%1 A").arg(part->current.trimmed());
	}
	if (part->bar_poles) {
		sizes << BusbarNavigator::tr("%n pole(s)", nullptr, int(*part->bar_poles));
	}
	if (!sizes.isEmpty()) {
		text += QStringLiteral("\n") + sizes.join(QStringLiteral(" · "));
	}
	return text;
}

	/// A part of the busbar category: "manufacturer<TAB>order number"
QString pickPart(QWidget *parent)
{
	PartsDatabase database;
	if (!PartsDatabase::isEnabled() || !database.open(PartsDatabase::path())) {
		return QString();
	}
	PartPickerDialog picker(&database, parent, QStringLiteral("busbar"));
	if (picker.exec() != QDialog::Accepted) {
		return QString();
	}
	const std::optional<Part> part = picker.selectedPart();
	return part ? part->manufacturer + QLatin1Char('\t') + part->order_number : QString();
}

}

BusbarNavigator *BusbarNavigator::instance(QETProject *project, QWidget *parent,
										   std::function<DiagramView *()> current_view)
{
	QPointer<BusbarNavigator> &navigator = s_navigators[project];
	if (!navigator) {
		navigator = new BusbarNavigator(project, parent, std::move(current_view));
		navigator->setAttribute(Qt::WA_DeleteOnClose);
			//A closed project takes its navigator with it, so a new
			//project at the same address never gets an old dialog
		QPointer<BusbarNavigator> created = navigator;
		QObject::connect(project, &QObject::destroyed, created, [project, created]() {
			s_navigators.remove(project);
			if (created) {
				created->deleteLater();
			}
		});
	}
	navigator->refresh();
	return navigator;
}

BusbarNavigator::BusbarNavigator(QETProject *project, QWidget *parent,
								 std::function<DiagramView *()> current_view) :
	QDialog(parent),
	m_project(project),
	m_current_view(std::move(current_view))
{
	setWindowTitle(tr("Busbar navigator"));
	setObjectName(QStringLiteral("busbar_navigator"));
	resize(820, 480);
	auto *layout = new QHBoxLayout(this);
	auto *splitter = new QSplitter(this);
	layout->addWidget(splitter);

	m_tree = new QTreeWidget(splitter);
	m_tree->setObjectName(QStringLiteral("busbar_tree"));
	m_tree->setHeaderLabels({tr("Busbar"), tr("Device"), tr("Terminal"),
							 tr("Section"), tr("Folio")});
	m_tree->setAlternatingRowColors(true);

	auto *panel = new QWidget(splitter);
	auto *form = new QFormLayout(panel);
	m_name = new QLineEdit(panel);
	m_name->setObjectName(QStringLiteral("busbar_name_le"));
	m_rename = new QPushButton(tr("Rename"), panel);
	m_rename->setObjectName(QStringLiteral("busbar_rename_pb"));
	auto *name_row = new QHBoxLayout();
	name_row->addWidget(m_name, 1);
	name_row->addWidget(m_rename);
	form->addRow(tr("Name"), name_row);
	m_part = new QLabel(panel);
	m_part->setObjectName(QStringLiteral("busbar_part_label"));
	m_part->setWordWrap(true);
	m_choose_part = new QPushButton(tr("Choose part…"), panel);
	m_choose_part->setObjectName(QStringLiteral("busbar_part_pb"));
	form->addRow(tr("Part"), m_part);
	form->addRow(QString(), m_choose_part);
	m_phases = new QListWidget(panel);
	m_phases->setObjectName(QStringLiteral("busbar_phases"));
	m_phases->setMaximumHeight(110);
	form->addRow(tr("Phases"), m_phases);
	m_add_phase = new QPushButton(tr("Add a phase…"), panel);
	m_add_phase->setObjectName(QStringLiteral("busbar_add_phase_pb"));
	m_add_phase->setToolTip(tr("Places a tap of the new phase on the current folio"));
	form->addRow(QString(), m_add_phase);
	splitter->setStretchFactor(0, 3);
	splitter->setStretchFactor(1, 2);

	connect(m_tree, &QTreeWidget::currentItemChanged, this, &BusbarNavigator::updatePanel);
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
		showTap(item);
	});
	connect(m_rename, &QPushButton::clicked, this, [this]() {
		const QString problem = renameProblem(m_name->text());
		if (!problem.isEmpty()) {
			QMessageBox::warning(this, tr("Rename busbar"), problem);
			return;
		}
		rename(m_name->text());
	});
	connect(m_choose_part, &QPushButton::clicked, this, &BusbarNavigator::choosePart);
	connect(m_add_phase, &QPushButton::clicked, this, &BusbarNavigator::addPhase);
	if (m_project) {
		connect(m_project->dataBase(), &projectDataBase::dataBaseUpdated,
				this, &BusbarNavigator::refresh);
	}
	refresh();
}

/**
	@brief BusbarNavigator::refresh
	The tree read again: every tap from Busbars::taps(), the devices of
	the wires from the query of the busbar summary
*/
void BusbarNavigator::refresh()
{
	if (!m_project) {
		return;
	}
	const QString kept = currentBusbar();
	m_tree->clear();

		//Busbar > phase, every tap counted, wired or not
	QMap<QString, QMap<QString, int>> phases;
	for (const Busbars::TapRow &row : Busbars::taps(m_project)) {
		if (!row.busbar.isEmpty()) {
			phases[row.busbar][row.phase] += 1;
		}
	}
		//The wired taps, with their device, terminal, section and folio
	struct Wired {QString device, terminal, section, folio; QUuid tap;};
	QHash<QString, QList<Wired>> wired;
	QSqlQuery query = m_project->dataBase()->newQuery(
				QStringLiteral(
					"SELECT eit.label, "
					"(SELECT ph.value FROM element_information ph WHERE ph.element_uuid = s.tap_uuid "
					"AND ph.name = 'busbar_phase'), eio.label, t.name, "
					"(SELECT p.value FROM conductor_properties p WHERE p.conductor_uuid = s.wire_uuid "
					"AND p.name = 'conductor_section'), di.folio, s.tap_uuid "
					"FROM (SELECT c.uuid AS wire_uuid, c.diagram_uuid AS folio_uuid, "
					"c.terminal1_element_uuid AS tap_uuid, c.terminal2_uuid AS other_terminal, "
					"c.terminal2_element_uuid AS other_element FROM conductor c "
					"UNION ALL SELECT c.uuid, c.diagram_uuid, c.terminal2_element_uuid, "
					"c.terminal1_uuid, c.terminal1_element_uuid FROM conductor c) s "
					"JOIN element_information bt ON bt.element_uuid = s.tap_uuid "
					"AND bt.name = 'busbar_tap' AND bt.value NOT IN ('', '0', 'false') "
					"LEFT JOIN element_info eit ON eit.element_uuid = s.tap_uuid "
					"LEFT JOIN element_info eio ON eio.element_uuid = s.other_element "
					"LEFT JOIN terminal t ON t.uuid = s.other_terminal AND t.element_uuid = s.other_element "
					"LEFT JOIN diagram_info di ON di.diagram_uuid = s.folio_uuid "
					"WHERE NOT EXISTS (SELECT 1 FROM element_information o "
					"WHERE o.element_uuid = s.other_element AND o.name = 'busbar_tap' "
					"AND o.value NOT IN ('', '0', 'false')) "
					"ORDER BY 3, 4"));
	while (query.next()) {
		const QString key = query.value(0).toString().trimmed() + QLatin1Char(':')
				+ query.value(1).toString().trimmed().toUpper();
		wired[key] << Wired{query.value(2).toString(), query.value(3).toString(),
							query.value(4).toString(), query.value(5).toString(),
							QUuid(query.value(6).toString())};
	}

	QStringList busbars = phases.keys();
	QCollator collator;
	collator.setNumericMode(true);
	std::sort(busbars.begin(), busbars.end(), collator);
	QTreeWidgetItem *select = nullptr;
	for (const QString &busbar : std::as_const(busbars)) {
		auto *busbar_item = new QTreeWidgetItem(m_tree, {busbar});
		busbar_item->setData(0, Qt::UserRole, busbar);
		busbar_item->setIcon(0, QIcon(QStringLiteral(":/ico/busbar.svg")));
		QFont bold = busbar_item->font(0);
		bold.setBold(true);
		busbar_item->setFont(0, bold);
		QStringList busbar_phases = phases.value(busbar).keys();
		std::sort(busbar_phases.begin(), busbar_phases.end(), [](const QString &a, const QString &b) {
			const QStringList order = Busbars::phases();
			const int ia = order.contains(a) ? order.indexOf(a) : 99;
			const int ib = order.contains(b) ? order.indexOf(b) : 99;
			return ia != ib ? ia < ib : a < b;
		});
		for (const QString &phase : std::as_const(busbar_phases)) {
			auto *phase_item = new QTreeWidgetItem(busbar_item, {phase});
			phase_item->setData(0, Qt::UserRole, busbar);
			for (const Wired &tap : wired.value(busbar + QLatin1Char(':') + phase)) {
				auto *tap_item = new QTreeWidgetItem(phase_item, {QString(), tap.device, tap.terminal,
																   tap.section, tap.folio});
				tap_item->setData(0, Qt::UserRole, busbar);
				tap_item->setData(0, tap_role, tap.tap.toString());
			}
		}
		busbar_item->setExpanded(true);
		if (busbar == kept) {
			select = busbar_item;
		}
	}
	m_tree->header()->resizeSections(QHeaderView::ResizeToContents);
	if (!select && m_tree->topLevelItemCount()) {
		select = m_tree->topLevelItem(0);
	}
	m_tree->setCurrentItem(select);
	updatePanel();
}

QString BusbarNavigator::currentBusbar() const
{
	QTreeWidgetItem *item = m_tree ? m_tree->currentItem() : nullptr;
	return item ? item->data(0, Qt::UserRole).toString() : QString();
}

void BusbarNavigator::selectBusbar(const QString &busbar)
{
	for (int i = 0 ; i < m_tree->topLevelItemCount() ; ++i) {
		if (m_tree->topLevelItem(i)->data(0, Qt::UserRole).toString() == busbar) {
			m_tree->setCurrentItem(m_tree->topLevelItem(i));
			return;
		}
	}
}

void BusbarNavigator::updatePanel()
{
	const QString busbar = currentBusbar();
	const bool chosen = !busbar.isEmpty() && m_project;
	const bool editable = chosen && !m_project->isReadOnly();
	m_name->setText(busbar);
	m_name->setEnabled(editable);
	m_rename->setEnabled(editable);
	m_choose_part->setEnabled(editable && PartsDatabase::isEnabled());
	m_add_phase->setEnabled(editable);
	m_phases->clear();
	m_part->clear();
	if (!chosen) {
		return;
	}
	const QPair<QString, QString> part = Busbars::busbarPart(m_project, busbar);
	m_part->setText(partSizes(part.first, part.second));
	QMap<QString, int> counts;
	for (const Busbars::TapRow &row : Busbars::taps(m_project)) {
		if (row.busbar == busbar) {
			counts[row.phase] += 1;
		}
	}
	for (auto it = counts.constBegin() ; it != counts.constEnd() ; ++it) {
		m_phases->addItem(tr("%1: %n tap(s)", nullptr, it.value()).arg(it.key()));
	}
}

/**
	@return why the chosen busbar cannot be renamed @p name, empty when
	it can (or when the name does not change)
*/
QString BusbarNavigator::renameProblem(const QString &name) const
{
	const QString new_name = name.trimmed();
	if (new_name.isEmpty()) {
		return tr("The name of a busbar cannot be empty.");
	}
	if (new_name != currentBusbar()
			&& Busbars::busbarNames(m_project).contains(new_name)) {
		return tr("A busbar named %1 already exists.").arg(new_name);
	}
	return QString();
}

bool BusbarNavigator::rename(const QString &name)
{
	const QString busbar = currentBusbar();
	if (!Busbars::renameBusbar(m_project, busbar, name)) {
		return false;
	}
	refresh();
	selectBusbar(name.trimmed());
	return true;
}

void BusbarNavigator::choosePart()
{
	const QString busbar = currentBusbar();
	const QString part = pickPart(this);
	if (busbar.isEmpty() || part.isEmpty()) {
		return;
	}
	const int tab = part.indexOf(QLatin1Char('\t'));
	Busbars::setBusbarPart(m_project, busbar, part.left(tab), part.mid(tab + 1));
	refresh();
}

void BusbarNavigator::addPhase()
{
	const QString busbar = currentBusbar();
	DiagramView *view = m_current_view ? m_current_view() : nullptr;
	if (view && (!view->diagram() || view->diagram()->project() != m_project)) {
		view = nullptr;
	}
	if (busbar.isEmpty() || !view) {
		return;
	}
	QStringList offered = Busbars::phases();
	for (const Busbars::TapRow &row : Busbars::taps(m_project)) {
		if (row.busbar == busbar) {
			offered.removeAll(row.phase);
		}
	}
	bool ok = false;
	const QString phase = QInputDialog::getItem(
				this, tr("Add a phase"), tr("Phase of busbar %1").arg(busbar),
				offered.isEmpty() ? Busbars::phases() : offered, 0, true, &ok).trimmed().toUpper();
	if (!ok || phase.isEmpty()) {
		return;
	}
	const QPair<QString, QString> part = Busbars::busbarPart(m_project, busbar);
	view->placeBusbarTaps(busbar, {phase}, part.second.isEmpty()
						  ? QString() : part.first + QLatin1Char('\t') + part.second);
	view->setFocus();
}

/**
	@brief BusbarNavigator::showTap
	The folio of the tap of @p item shown, the tap selected in its middle
*/
void BusbarNavigator::showTap(QTreeWidgetItem *item)
{
	const QUuid uuid(item ? item->data(0, tap_role).toString() : QString());
	if (uuid.isNull() || !m_project) {
		return;
	}
	for (const Busbars::TapRow &row : Busbars::taps(m_project)) {
		if (row.uuid != uuid) {
			continue;
		}
		for (Diagram *diagram : m_project->folios()) {
			if (diagram->uuid() != row.folio) {
				continue;
			}
			if (!diagram->isLoaded()) {
				m_project->buildFolios({diagram});
			}
			for (QGraphicsItem *graphics : diagram->items()) {
				auto *element = qgraphicsitem_cast<Element *>(graphics);
				if (element && element->uuid() == uuid) {
					diagram->showMe();
					diagram->clearSelection();
					element->setSelected(true);
					for (QGraphicsView *view : diagram->views()) {
						view->centerOn(element);
					}
					return;
				}
			}
		}
	}
}

void BusbarCreation::newBusbar(DiagramView *view, QWidget *parent)
{
	QETProject *project = view && view->diagram() ? view->diagram()->project() : nullptr;
	if (!project || project->isReadOnly()) {
		return;
	}
	QDialog dialog(parent);
	dialog.setWindowTitle(BusbarNavigator::tr("New busbar"));
	auto *form = new QFormLayout(&dialog);
	auto *name = new QLineEdit(Busbars::nextBusbarName(project), &dialog);
	name->setObjectName(QStringLiteral("busbar_name_le"));
	form->addRow(BusbarNavigator::tr("Name"), name);
	auto *phases_row = new QHBoxLayout();
	QList<QCheckBox *> boxes;
	for (const QString &phase : Busbars::phases()) {
		auto *box = new QCheckBox(phase, &dialog);
		box->setChecked(true);
		phases_row->addWidget(box);
		boxes << box;
	}
	form->addRow(BusbarNavigator::tr("Phases"), phases_row);
	QString part;
	auto *part_label = new QLabel(BusbarNavigator::tr("No part"), &dialog);
	part_label->setWordWrap(true);
	auto *part_button = new QPushButton(BusbarNavigator::tr("Choose part…"), &dialog);
	part_button->setEnabled(PartsDatabase::isEnabled());
	form->addRow(BusbarNavigator::tr("Part"), part_label);
	form->addRow(QString(), part_button);
	QObject::connect(part_button, &QPushButton::clicked, &dialog, [&]() {
		const QString picked = pickPart(&dialog);
		if (picked.isEmpty()) {
			return;
		}
		part = picked;
		const int tab = part.indexOf(QLatin1Char('\t'));
		part_label->setText(partSizes(part.left(tab), part.mid(tab + 1)));
			//As many phases as the part has poles
		PartsDatabase database;
		if (database.open(PartsDatabase::path())) {
			const std::optional<Part> chosen = database.part(
						database.findPart(part.left(tab), part.mid(tab + 1)));
			if (chosen && chosen->bar_poles) {
				for (int i = 0 ; i < boxes.size() ; ++i) {
					boxes.at(i)->setChecked(i < int(*chosen->bar_poles));
				}
			}
		}
	});
	auto *hint = new QLabel(BusbarNavigator::tr("Then a click on the folio places a tap of"
												" each phase, one under the other."), &dialog);
	hint->setWordWrap(true);
	form->addRow(hint);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	form->addRow(buttons);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	QStringList phases;
	for (QCheckBox *box : std::as_const(boxes)) {
		if (box->isChecked()) {
			phases << box->text();
		}
	}
	const QString busbar = name->text().trimmed();
	if (busbar.isEmpty() || phases.isEmpty()) {
		return;
	}
		//Taps added to an existing busbar only when the user says so
	if (Busbars::busbarNames(project).contains(busbar)
			&& QMessageBox::question(parent, BusbarNavigator::tr("New busbar"),
									 BusbarNavigator::tr("A busbar named %1 already exists."
														 " Add taps to that busbar?").arg(busbar))
			!= QMessageBox::Yes) {
		return;
	}
	view->placeBusbarTaps(busbar, phases, part);
}
