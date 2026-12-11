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
#include "busbarsummary.h"
#include "../cabinet/cabinetitem.h"

#include <QDomElement>
#include <QDomNodeList>

#include "busbarrealistic.h"
#include "../dataBase/ui/summaryquerywidget.h"
#include "../foliocontinuation.h"
#include "../diagram.h"
#include "../qetapp.h"
#include "../qetgraphicsitem/ViewItem/projectdbmodel.h"
#include "../qetgraphicsitem/ViewItem/qetgraphicstableitem.h"
#include "../qetproject.h"
#include "../titleblockproperties.h"
#include "../utils/qetutils.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QPointer>
#include <QTimer>

namespace {
QString tr(const char *text)
{
	return QCoreApplication::translate("BusbarSummary", text);
}

	/// The folios of the summary are titled "Busbar summary"
void setSummaryTitle(Diagram *folio)
{
	TitleBlockProperties properties = folio->border_and_titleblock.exportTitleBlock();
	properties.title = tr("Busbar summary");
	folio->border_and_titleblock.importTitleBlock(properties);
}

	/// Set while grow() adds folios
bool s_growing = false;
}

/**
	@brief BusbarSummary::query
	@return the query of the summary: each wire from a busbar tap to a
	symbol which is no tap, with the busbar (label of the tap), its phase,
	the device and its terminal at the other end, the section of the wire
	and the folio. The whole SELECT is the query of the table: the project
	database keeps no view of its own for it, so a .qetdb file stays one
	that older versions open.
*/
QString BusbarSummary::query()
{
	return QStringLiteral(
		"SELECT eit.label AS busbar, "
		"(SELECT ph.value FROM element_information ph WHERE ph.element_uuid = s.tap_uuid "
		"AND ph.name = 'busbar_phase') AS phase, "
		"eio.label AS device, t.name AS terminal, "
		"(SELECT p.value FROM conductor_properties p WHERE p.conductor_uuid = s.wire_uuid "
		"AND p.name = 'conductor_section') AS section, "
		"'' AS length, di.folio AS folio "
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
		"ORDER BY busbar, phase, device, terminal");
}

/**
	@return the query of the summaries made before the column of the
	length (2026-12-11): they stay as they were
*/
QString BusbarSummary::legacyQuery()
{
	return QStringLiteral(
		"SELECT eit.label AS busbar, "
		"(SELECT ph.value FROM element_information ph WHERE ph.element_uuid = s.tap_uuid "
		"AND ph.name = 'busbar_phase') AS phase, "
		"eio.label AS device, t.name AS terminal, "
		"(SELECT p.value FROM conductor_properties p WHERE p.conductor_uuid = s.wire_uuid "
		"AND p.name = 'conductor_section') AS section, "
		"di.folio AS folio "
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
		"ORDER BY busbar, phase, device, terminal");
}

bool BusbarSummary::isSummary(const QetGraphicsTableItem *table)
{
	if (!table) {
		return false;
	}
	const auto *model = qobject_cast<const ProjectDBModel *>(table->model());
	return model
			&& model->identifier() == SummaryQueryWidget::modelIdentifier()
			&& (model->queryString() == query()
				|| model->queryString() == legacyQuery());
}

QetGraphicsTableItem *BusbarSummary::headTable(QETProject *project)
{
	if (!project) {
		return nullptr;
	}
	for (Diagram *folio : project->folios()) {
		if (!folio || !folio->isLoaded()) {
			continue;
		}
		for (QGraphicsItem *item : folio->items()) {
			auto *table = qgraphicsitem_cast<QetGraphicsTableItem *>(item);
			if (table && !table->previousTable() && isSummary(table)) {
				return table;
			}
		}
	}
	return nullptr;
}

/**
	@brief BusbarSummary::create
	Make the busbar summary of @p project: a folio at its end with the
	table, and as many folios more as its rows need. A project which has
	one already keeps it.
	@return the first folio of the summary
*/
Diagram *BusbarSummary::create(QETProject *project, bool realistic)
{
	if (!project) {
		return nullptr;
	}
	if (QetGraphicsTableItem *head = headTable(project)) {
		return head->diagram();
	}
	Diagram *folio = project->addNewDiagram();
	if (!folio) {
		return nullptr;
	}
	setSummaryTitle(folio);
	auto *model = new ProjectDBModel(project, project);
	model->setIdentifier(SummaryQueryWidget::modelIdentifier());
	model->setQuery(query());
	const QString margins = QETUtils::marginsToString(QMargins(5, 5, 10, 5));
	model->setData(model->index(0, 0), int(Qt::AlignLeft), Qt::TextAlignmentRole);
	model->setData(model->index(0, 0), QETApp::diagramTextsFont(), Qt::FontRole);
	model->setData(model->index(0, 0), margins, Qt::UserRole + 1);
	model->setHeaderData(0, Qt::Horizontal, int(Qt::AlignLeft), Qt::TextAlignmentRole);
	model->setHeaderData(0, Qt::Horizontal, QETApp::diagramTextsFont(), Qt::FontRole);
	model->setHeaderData(0, Qt::Horizontal, margins, Qt::UserRole + 1);
	auto *table = new QetGraphicsTableItem();
	table->setTableName(tr("Busbar summary"));
	table->setRealistic(realistic);
	table->setModel(model);
	folio->addItem(table);
	table->setPos(50, 50);
	QetGraphicsTableItem::adjustTableToFolio(table);
	grow(table);
	return folio;
}

/**
	@brief BusbarSummary::grow
	Add summary folios after the last table of the summary whose first
	table is @p head, each with a table continuing the one before, until
	every tap has its row.
*/
void BusbarSummary::grow(QetGraphicsTableItem *head)
{
	if (s_growing || !head || !head->model() || !head->diagram()
		|| !head->diagram()->project()) {
		return;
	}
	s_growing = true;
	int shown = 0;
	int count = 0;
	QetGraphicsTableItem *last = head;
	for (QetGraphicsTableItem *table = head ; table ; table = table->nextTable()) {
		if (table->displayNRow() <= 0) {
			s_growing = false;
			return;
		}
		shown += table->displayNRow();
		last = table;
		++count;
	}
	while (shown < head->model()->rowCount() && last->diagram())
	{
			//The next folio if empty, else a new one (FolioContinuation)
		Diagram *folio = FolioContinuation::nextFolio(last->diagram());
		if (!folio) {
			break;
		}
		setSummaryTitle(folio);
		auto *table = new QetGraphicsTableItem();
		table->setTableName(tr("Busbar summary %1").arg(++count));
		table->setRealistic(head->isRealistic());
		table->setPreviousTable(last);
		folio->addItem(table);
		table->setPos(50, 50);
		QetGraphicsTableItem::adjustTableToFolio(table);
		if (table->displayNRow() <= 0) {
			break;
		}
		shown += table->displayNRow();
		last = table;
	}
	s_growing = false;
}

void BusbarSummary::scheduleGrow(QetGraphicsTableItem *head)
{
		//The parts of the busbars are read again
	BusbarRealistic::forget();
	if (s_growing) {
		return;
	}
	QPointer<QetGraphicsTableItem> table(head);
	QTimer::singleShot(0, [table]() {
		if (table) {
			grow(table);
		}
	});
}

Diagram *BusbarSummary::createAsked(QETProject *project, QWidget *parent)
{
	if (!project) {
		return nullptr;
	}
	if (QetGraphicsTableItem *head = headTable(project)) {
		return head->diagram();
	}
		//The style, as a terminal strip summary is asked its style
	QDialog dialog(parent);
	dialog.setWindowTitle(tr("Busbar summary"));
	auto *layout = new QFormLayout(&dialog);
	auto *style = new QComboBox(&dialog);
	style->setObjectName(QStringLiteral("m_draw_style_cb"));
	style->addItem(tr("Table"));
	style->addItem(tr("Realistic"));
	layout->addRow(tr("Style"), style);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	layout->addRow(buttons);
	if (dialog.exec() != QDialog::Accepted) {
		return nullptr;
	}
	return create(project, style->currentIndex() == 1);
}

/**
	@brief BusbarSummary::cabinetLengths
	@return the length of each busbar drawn on the cabinet folios of
	@p project, mm, by name ("-XE1"); several parts of one
	busbar are added up
*/
QHash<QString, qreal> BusbarSummary::cabinetLengths(QETProject *project)
{
	QHash<QString, qreal> lengths;
	if (!project) {
		return lengths;
	}
	for (Diagram *folio : project->folios()) {
		if (!folio || !folio->isCabinetFolio()) {
			continue;
		}
			//Not built yet (lazy folios): read from the XML it keeps,
			//as building it would
		if (!folio->isLoaded())
		{
			const QDomNodeList parts = folio->deferredXml()
					.elementsByTagName(QStringLiteral("cabinet_item"));
			for (int i = 0 ; i < parts.size() ; ++i)
			{
				const QDomElement part = parts.at(i).toElement();
				const QString name = part.attribute(QStringLiteral("busbar"));
				if (part.attribute(QStringLiteral("kind")) == QLatin1String("busbar")
						&& !name.isEmpty()) {
					lengths[name] += qMax(0.0, part.attribute(QStringLiteral("length")).toDouble());
				}
			}
			continue;
		}
		for (QGraphicsItem *item : folio->items()) {
			auto *part = qgraphicsitem_cast<CabinetItem *>(item);
			if (part && part->kind() == CabinetItem::Kind::Busbar
					&& !part->properties().busbar.isEmpty()) {
				lengths[part->properties().busbar] += part->properties().length;
			}
		}
	}
	return lengths;
}
