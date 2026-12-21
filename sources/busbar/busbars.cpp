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
#include "busbars.h"

#include "../dataBase/projectdatabase.h"
#include "../devicenaming.h"
#include "../partsdb/partsdatabase.h"
#include "../diagram.h"
#include "../diagramcontext.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetinformation.h"
#include "../qetproject.h"
#include "../undocommand/changeelementinformationcommand.h"

#include <QCollator>
#include <QComboBox>
#include <QInputDialog>
#include <QLineEdit>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QMap>
#include <QPointer>
#include <QSet>
#include <QSqlQuery>
#include <QUuid>

QStringList Busbars::phases()
{
	return {QStringLiteral("L1"), QStringLiteral("L2"), QStringLiteral("L3"),
			QStringLiteral("N"), QStringLiteral("PE")};
}

bool Busbars::isTap(const DiagramContext &information)
{
	const QString value = information.value(tapInfo()).toString().trimmed();
	return !value.isEmpty() && value != QLatin1String("0")
			&& value.compare(QLatin1String("false"), Qt::CaseInsensitive) != 0;
}

bool Busbars::isTap(const Element *element)
{
	return element && isTap(element->elementInformations());
}

QString Busbars::key(const DiagramContext &information)
{
	if (!isTap(information)) {
		return QString();
	}
	const QString label = information.value(QETInformation::ELMT_LABEL)
			.toString().trimmed();
	if (label.isEmpty()) {
		return QString();
	}
	return label + QLatin1Char(':')
			+ information.value(phaseInfo()).toString().trimmed().toUpper();
}

QString Busbars::key(const Element *element)
{
	return element ? key(element->elementInformations()) : QString();
}

namespace {
	/// The taps of key @p key on @p diagram, built
QList<Element *> tapsOn(Diagram *diagram, const QString &key,
						const Element *left_out)
{
	QList<Element *> taps;
	for (QGraphicsItem *item : diagram->items()) {
		auto *element = qgraphicsitem_cast<Element *>(item);
		if (element && element != left_out && Busbars::key(element) == key) {
			taps << element;
		}
	}
	return taps;
}

	/// The taps on the folios of @p project not built yet (lazy folios):
	/// one query of the project database for the symbols that are taps,
	/// so the other symbols are never read. Their uuid and folio
struct UnbuiltTap
{
	QUuid uuid;
	QUuid folio;
};
QList<UnbuiltTap> unbuiltTaps(QETProject *project)
{
	QList<UnbuiltTap> taps;
	if (!project || !project->unloadedFolioCount()) {
		return taps;
	}
	QSet<QUuid> unbuilt;
	for (Diagram *diagram : project->folios()) {
		if (!diagram->isLoaded()) {
			unbuilt.insert(diagram->uuid());
		}
	}
	QSqlQuery query = project->dataBase()->newQuery(QStringLiteral(
			"SELECT bt.element_uuid, e.diagram_uuid FROM element_information bt "
			"JOIN element e ON e.uuid = bt.element_uuid "
			"WHERE bt.name = 'busbar_tap' AND bt.value NOT IN ('', '0', 'false')"));
	while (query.next()) {
		const QUuid folio(query.value(1).toString());
		if (unbuilt.contains(folio)) {
			taps << UnbuiltTap{QUuid(query.value(0).toString()), folio};
		}
	}
	return taps;
}
}

QList<Element *> Busbars::sameTaps(const Element *tap, bool all_diagram)
{
	const QString tap_key = key(tap);
	Diagram *own = tap ? tap->diagram() : nullptr;
	if (tap_key.isEmpty() || !own) {
		return {};
	}
	QETProject *project = own->project();
	if (!all_diagram || !project) {
		return tapsOn(own, tap_key, tap);
	}

		//Only the folios not built which hold a tap of this key are
		//built: the database knows the information of their taps
	if (project->unloadedFolioCount()
			&& project->state() != QETProject::ProjectParsingRunning) {
		projectDataBase *database = project->dataBase();
		QSet<QUuid> holding;
		for (const UnbuiltTap &row : unbuiltTaps(project)) {
			if (!holding.contains(row.folio)
					&& key(database->elementInformation(row.uuid)) == tap_key) {
				holding.insert(row.folio);
			}
		}
		QList<Diagram *> to_build;
		for (Diagram *diagram : project->folios()) {
			if (!diagram->isLoaded() && holding.contains(diagram->uuid())) {
				to_build << diagram;
			}
		}
		if (!to_build.isEmpty()) {
			project->buildFolios(to_build);
		}
	}

	QList<Element *> taps;
	for (Diagram *diagram : project->folios()) {
		if (diagram->isLoaded()) {
			taps << tapsOn(diagram, tap_key, tap);
		}
	}
	return taps;
}

QList<Terminal *> Busbars::relatedTerminals(const Terminal *terminal, bool all_diagram)
{
	QList<Terminal *> terminals;
	Element *tap = terminal ? terminal->parentElement() : nullptr;
	if (!tap) {
		return terminals;
	}
	for (Terminal *own : tap->terminals()) {
		if (own != terminal) {
			terminals << own;
		}
	}
	for (Element *other : sameTaps(tap, all_diagram)) {
		terminals << other->terminals();
	}
	return terminals;
}

QStringList Busbars::busbarNames(QETProject *project)
{
	QSet<QString> names;
	if (!project) {
		return {};
	}
	for (Diagram *diagram : project->folios()) {
		if (diagram->isLoaded()) {
			for (QGraphicsItem *item : diagram->items()) {
				auto *element = qgraphicsitem_cast<Element *>(item);
				if (element && isTap(element)) {
					const QString label = element->elementInformations()
							.value(QETInformation::ELMT_LABEL).toString().trimmed();
					if (!label.isEmpty()) {
						names.insert(label);
					}
				}
			}
		}
	}
	projectDataBase *database = project->dataBase();
	for (const UnbuiltTap &row : unbuiltTaps(project)) {
		const QString label = database->elementInformation(row.uuid)
				.value(QETInformation::ELMT_LABEL).toString().trimmed();
		if (!label.isEmpty()) {
			names.insert(label);
		}
	}
	QStringList list(names.begin(), names.end());
	QCollator collator;
	collator.setNumericMode(true);
	std::sort(list.begin(), list.end(), collator);
	return list;
}

namespace {
	bool ask_on_placement = true;
		/// The last busbar and phase chosen, offered again when the
		/// project has that busbar
	QString last_busbar;
	QString last_phase;
}

void Busbars::setAskOnPlacement(bool ask)
{
	ask_on_placement = ask;
}

bool Busbars::chooseTap(const Element *tap, Diagram *diagram, QWidget *parent,
						TapChoice *choice)
{
	if (!isTap(tap) || !diagram || !choice) {
		return true;
	}
	const QStringList busbars = busbarNames(diagram->project());
		//A new busbar: the name of the symbol, the first number free
	QString base = tap->elementInformations().value(QETInformation::ELMT_LABEL)
			.toString().trimmed();
	while (!base.isEmpty() && base.back().isDigit()) {
		base.chop(1);
	}
	if (base.isEmpty() || base == QLatin1String("_")) {
		base = QStringLiteral("-XE");
	}
	const QString new_busbar = DeviceNaming::nextLabel(
				base, QSet<QString>(busbars.begin(), busbars.end()));
	const bool continued = busbars.contains(last_busbar);
	QString busbar = continued ? last_busbar : new_busbar;
		//The phase stays the last one chosen, also on another busbar: a
		//run of PE taps stays PE (Brandon, 2026-12-20)
	QString phase = !last_phase.isEmpty() ? last_phase : phases().first();

	if (ask_on_placement) {
		QDialog dialog(parent);
		dialog.setWindowTitle(QCoreApplication::translate("Busbars", "Busbar tap"));
		auto *layout = new QFormLayout(&dialog);
		auto *busbar_cb = new QComboBox(&dialog);
		busbar_cb->setObjectName(QStringLiteral("busbar_cb"));
		busbar_cb->setEditable(true);
		for (const QString &name : busbars) {
			busbar_cb->addItem(name, name);
		}
		busbar_cb->addItem(QCoreApplication::translate("Busbars", "%1 (new busbar)")
						   .arg(new_busbar), new_busbar);
		busbar_cb->setCurrentIndex(continued ? busbar_cb->findData(busbar)
											 : busbar_cb->count() - 1);
		layout->addRow(QCoreApplication::translate("Busbars", "Busbar"), busbar_cb);
		auto *phase_cb = new QComboBox(&dialog);
		phase_cb->setObjectName(QStringLiteral("phase_cb"));
		phase_cb->setEditable(true);
			//The usual phases, the ones of the user's own already used in
			//the project, and the way to make a new one (Brandon, 2026-12-12)
		QStringList offered = phases();
		for (const TapRow &row : taps(diagram->project())) {
			const QString used = row.phase.trimmed().toUpper();
			if (!used.isEmpty() && !offered.contains(used)) {
				offered << used;
			}
		}
		if (!phase.isEmpty() && !offered.contains(phase)) {
			offered << phase;
		}
		phase_cb->addItems(offered);
		const QString add_own = QStringLiteral("<add>");
		phase_cb->addItem(QCoreApplication::translate("Busbars", "Add your potential..."),
						  add_own);
		phase_cb->setCurrentText(phase);
		QObject::connect(phase_cb, QOverload<int>::of(&QComboBox::activated),
						 &dialog, [phase_cb, add_own, &dialog, &phase](int index) {
			if (phase_cb->itemData(index).toString() != add_own) {
				return;
			}
			bool ok = false;
			const QString own = QInputDialog::getText(
					&dialog, QCoreApplication::translate("Busbars", "Add your potential"),
					QCoreApplication::translate("Busbars", "Name of the potential:"),
					QLineEdit::Normal, QString(), &ok).trimmed().toUpper();
			if (!ok || own.isEmpty()) {
				phase_cb->setCurrentText(phase);
				return;
			}
			int at = phase_cb->findText(own);
			if (at < 0) {
				phase_cb->insertItem(index, own);
				at = index;
			}
			phase_cb->setCurrentIndex(at);
		});
		layout->addRow(QCoreApplication::translate("Busbars", "Phase"), phase_cb);
		auto *hint = new QLabel(QCoreApplication::translate(
				"Busbars", "Every tap of the same busbar and phase is one"
						   " potential, on any folio."), &dialog);
		hint->setWordWrap(true);
		layout->addRow(hint);
		auto *buttons = new QDialogButtonBox(
				QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
		QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
		QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
		layout->addRow(buttons);
		if (dialog.exec() != QDialog::Accepted) {
			return false;
		}
			//An item of the list holds its busbar as data; a text typed
			//is the busbar itself
		const int index = busbar_cb->currentIndex();
		busbar = index >= 0 && busbar_cb->currentText() == busbar_cb->itemText(index)
				? busbar_cb->itemData(index).toString()
				: busbar_cb->currentText().trimmed();
		if (phase_cb->currentData().toString() != QLatin1String("<add>")) {
			phase = phase_cb->currentText().trimmed();
		}
	}
	if (busbar.isEmpty()) {
		busbar = new_busbar;
	}
	phase = phase.toUpper();
	last_busbar = busbar;
	last_phase = phase;
	choice->busbar = busbar;
	choice->phase = phase;
	return true;
}

void Busbars::applyChoice(Element *tap, const TapChoice &choice)
{
	if (!isTap(tap) || choice.busbar.isEmpty()) {
		return;
	}
	DiagramContext information = tap->elementInformations();
	information.addValue(QETInformation::ELMT_LABEL, choice.busbar);
	information.addValue(phaseInfo(), choice.phase.toUpper());
	tap->setElementInformations(information);
}

QString Busbars::tapSymbolPath()
{
	return QStringLiteral("common://10_electric/05_iec_60617_cuadros/11_conexiones/"
						  "derivacion_embarrado.elmt");
}

void Busbars::refreshTapSymbol(QETProject *project)
{
	if (!project) {
		return;
	}
	const QString name = QStringLiteral("derivacion_embarrado.elmt");
	for (const QETProject::OutdatedElement &outdated : project->outdatedElements()) {
		if (outdated.source.collectionPath(false).endsWith(
				QStringLiteral("11_conexiones/") + name)) {
			project->updateElement(outdated);
		}
	}
}

QString Busbars::nextBusbarName(QETProject *project)
{
	const QStringList names = busbarNames(project);
	return DeviceNaming::nextLabel(QStringLiteral("-XE"),
								   QSet<QString>(names.begin(), names.end()));
}

QList<Busbars::TapRow> Busbars::taps(QETProject *project)
{
	QList<TapRow> rows;
	if (!project) {
		return rows;
	}
	const auto row_of = [](const QUuid &uuid, const QUuid &folio,
						   const DiagramContext &information) {
		TapRow row;
		row.uuid = uuid;
		row.folio = folio;
		row.busbar = information.value(QETInformation::ELMT_LABEL).toString().trimmed();
		row.phase = information.value(phaseInfo()).toString().trimmed().toUpper();
		row.part = information.value(partInfo()).toString();
		return row;
	};
	for (Diagram *diagram : project->folios()) {
		if (!diagram->isLoaded()) {
			continue;
		}
		for (QGraphicsItem *item : diagram->items()) {
			auto *element = qgraphicsitem_cast<Element *>(item);
			if (element && isTap(element)) {
				rows << row_of(element->uuid(), diagram->uuid(), element->elementInformations());
			}
		}
	}
	projectDataBase *database = project->dataBase();
	for (const UnbuiltTap &tap : unbuiltTaps(project)) {
		rows << row_of(tap.uuid, tap.folio, database->elementInformation(tap.uuid));
	}
	return rows;
}

QList<Element *> Busbars::busbarTaps(QETProject *project, const QString &busbar)
{
	QList<Element *> elements;
	if (!project || busbar.isEmpty()) {
		return elements;
	}
	QSet<QUuid> holding;
	for (const TapRow &row : taps(project)) {
		if (row.busbar == busbar) {
			holding.insert(row.folio);
		}
	}
	QList<Diagram *> to_build;
	for (Diagram *diagram : project->folios()) {
		if (!diagram->isLoaded() && holding.contains(diagram->uuid())) {
			to_build << diagram;
		}
	}
	if (!to_build.isEmpty()) {
		project->buildFolios(to_build);
	}
	for (Diagram *diagram : project->folios()) {
		if (!diagram->isLoaded() || !holding.contains(diagram->uuid())) {
			continue;
		}
		for (QGraphicsItem *item : diagram->items()) {
			auto *element = qgraphicsitem_cast<Element *>(item);
			if (element && isTap(element)
					&& element->elementInformations().value(QETInformation::ELMT_LABEL)
					.toString().trimmed() == busbar) {
				elements << element;
			}
		}
	}
	return elements;
}

namespace {
	/// One step of undo writing @p value as @p key on every tap of
	/// @p busbar
bool changeTaps(QETProject *project, const QString &busbar, const QString &key,
				const QString &value, const QString &text)
{
	const QList<Element *> elements = Busbars::busbarTaps(project, busbar);
	if (elements.isEmpty()) {
		return false;
	}
	QMap<QPointer<Element>, QPair<DiagramContext, DiagramContext>> changes;
	for (Element *element : elements) {
		const DiagramContext old_information = element->elementInformations();
		DiagramContext information = old_information;
		if (value.isEmpty()) {
			information.remove(key);
		} else {
			information.addValue(key, value);
		}
		if (!(information == old_information)) {
			changes.insert(element, qMakePair(old_information, information));
		}
	}
	if (changes.isEmpty()) {
		return true;
	}
	auto *command = new ChangeElementInformationCommand(changes);
	command->setText(text);
	project->undoStack()->push(command);
	return true;
}
}

bool Busbars::renameBusbar(QETProject *project, const QString &busbar, const QString &name)
{
	const QString new_name = name.trimmed();
	if (!project || new_name.isEmpty() || new_name == busbar
			|| busbarNames(project).contains(new_name)) {
		return false;
	}
	return changeTaps(project, busbar, QETInformation::ELMT_LABEL, new_name,
					  QCoreApplication::translate("Busbars", "Rename busbar %1 to %2")
					  .arg(busbar, new_name));
}

bool Busbars::setBusbarPart(QETProject *project, const QString &busbar,
							const QString &manufacturer, const QString &order_number)
{
	const QString value = order_number.isEmpty()
			? QString() : manufacturer + QLatin1Char('	') + order_number;
	return changeTaps(project, busbar, partInfo(), value,
					  QCoreApplication::translate("Busbars", "Part of busbar %1").arg(busbar));
}

QPair<QString, QString> Busbars::busbarPart(QETProject *project, const QString &busbar)
{
	for (const TapRow &row : taps(project)) {
		if (row.busbar == busbar && !row.part.isEmpty()) {
			const int tab = row.part.indexOf(QLatin1Char('	'));
			return tab < 0 ? qMakePair(QString(), row.part)
						   : qMakePair(row.part.left(tab), row.part.mid(tab + 1));
		}
	}
	return {};
}

Busbars::BarSizes Busbars::barSizes(QETProject *project, const QString &busbar)
{
	BarSizes sizes;
	const QPair<QString, QString> part_of = busbarPart(project, busbar);
	if (part_of.second.isEmpty() || !PartsDatabase::isAvailable()) {
		return sizes;
	}
	PartsDatabase database;
	if (!database.openWithCopies()) {
		return sizes;
	}
	const std::optional<Part> part = database.part(
				database.findPart(part_of.first, part_of.second));
	if (!part) {
		return sizes;
	}
	sizes.width = part->bar_width.value_or(0);
	sizes.thickness = part->bar_thickness.value_or(0);
	sizes.poles = int(part->bar_poles.value_or(0));
	return sizes;
}
