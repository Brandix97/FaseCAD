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
#include "../diagram.h"
#include "../diagramcontext.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetinformation.h"
#include "../qetproject.h"

#include <QCollator>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QSet>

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
			+ information.value(phaseInfo()).toString().trimmed();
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
		//built: the database knows the information of their symbols
	if (project->unloadedFolioCount()
			&& project->state() != QETProject::ProjectParsingRunning) {
		QList<QUuid> unbuilt;
		QHash<QUuid, Diagram *> by_uuid;
		for (Diagram *diagram : project->folios()) {
			if (!diagram->isLoaded()) {
				unbuilt << diagram->uuid();
				by_uuid.insert(diagram->uuid(), diagram);
			}
		}
		projectDataBase *database = project->dataBase();
		QSet<QUuid> holding;
		for (const projectDataBase::FolioSymbol &row :
			 database->symbolsOnFolios(unbuilt)) {
			if (!holding.contains(row.folio)
					&& key(database->elementInformation(row.uuid)) == tap_key) {
				holding.insert(row.folio);
			}
		}
		QList<Diagram *> to_build;
		for (const QUuid &uuid : unbuilt) {
			if (holding.contains(uuid)) {
				to_build << by_uuid.value(uuid);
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
	if (project->unloadedFolioCount()) {
		QList<QUuid> unbuilt;
		for (Diagram *diagram : project->folios()) {
			if (!diagram->isLoaded()) {
				unbuilt << diagram->uuid();
			}
		}
		projectDataBase *database = project->dataBase();
		for (const projectDataBase::FolioSymbol &row : database->symbolsOnFolios(unbuilt)) {
			const DiagramContext information = database->elementInformation(row.uuid);
			if (isTap(information)) {
				const QString label = information.value(QETInformation::ELMT_LABEL)
						.toString().trimmed();
				if (!label.isEmpty()) {
					names.insert(label);
				}
			}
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
	QString last_busbar;
	QString last_phase;
}

void Busbars::setAskOnPlacement(bool ask)
{
	ask_on_placement = ask;
}

void Busbars::askNewTap(Element *tap, QWidget *parent)
{
	if (!isTap(tap) || !tap->diagram()) {
		return;
	}
	DiagramContext information = tap->elementInformations();
		//The label DeviceNaming gave it: a new busbar
	const QString new_busbar = information.value(QETInformation::ELMT_LABEL)
			.toString().trimmed();
	QStringList busbars = busbarNames(tap->diagram()->project());
	busbars.removeAll(new_busbar);
	QString busbar = busbars.contains(last_busbar) ? last_busbar : new_busbar;
	QString phase = last_phase.isEmpty()
			? information.value(phaseInfo()).toString().trimmed()
			: last_phase;
	if (phase.isEmpty()) {
		phase = phases().first();
	}

	if (ask_on_placement) {
		QDialog dialog(parent);
		dialog.setWindowTitle(QCoreApplication::translate("Busbars", "Busbar tap"));
		auto *layout = new QFormLayout(&dialog);
		auto *busbar_cb = new QComboBox(&dialog);
		busbar_cb->setObjectName(QStringLiteral("busbar_cb"));
		busbar_cb->setEditable(true);
		busbar_cb->addItems(busbars);
		if (!new_busbar.isEmpty()) {
			busbar_cb->addItem(QCoreApplication::translate("Busbars", "%1 (new busbar)")
							   .arg(new_busbar), new_busbar);
		}
		const int index = busbar == new_busbar ? busbar_cb->count() - 1
											   : busbar_cb->findText(busbar);
		busbar_cb->setCurrentIndex(index);
		layout->addRow(QCoreApplication::translate("Busbars", "Busbar"), busbar_cb);
		auto *phase_cb = new QComboBox(&dialog);
		phase_cb->setObjectName(QStringLiteral("phase_cb"));
		phase_cb->setEditable(true);
		phase_cb->addItems(phases());
		phase_cb->setCurrentText(phase);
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
		if (dialog.exec() == QDialog::Accepted) {
				//The item "-XE2 (new busbar)" holds the label as data
			const QString data = busbar_cb->currentData().toString();
			busbar = busbar_cb->currentIndex() >= 0
					&& busbar_cb->currentText() == busbar_cb->itemText(busbar_cb->currentIndex())
					&& !data.isEmpty()
					? data : busbar_cb->currentText().trimmed();
			phase = phase_cb->currentText().trimmed();
		}
	}
	if (busbar.isEmpty()) {
		busbar = new_busbar;
	}
	last_busbar = busbar;
	last_phase = phase;
	information.addValue(QETInformation::ELMT_LABEL, busbar);
	information.addValue(phaseInfo(), phase);
	tap->setElementInformations(information);
}
