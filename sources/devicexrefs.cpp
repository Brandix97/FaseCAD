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
#include "devicexrefs.h"

#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "partsdb/partslinks.h"
#include "qetapp.h"
#include "qetgraphicsitem/element.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "summarysymbols.h"

#include <QRegularExpression>
#include <QSqlQuery>
#include <QTimer>
#include <QUndoStack>

#include <algorithm>

namespace {

	/// What follows a project for its references: one for each project
class Follower : public QObject
{
	public:
		explicit Follower(QETProject *project) :
			QObject(project),
			m_project(project)
		{
			setObjectName(QStringLiteral("device_xrefs"));
			m_timer.setSingleShot(true);
			m_timer.setInterval(150);
			connect(&m_timer, &QTimer::timeout, this, [this]() {
				DeviceXRefs::refresh(m_project);
			});
			connect(project->dataBase(), &projectDataBase::dataBaseUpdated,
					this, [this]() {schedule();});
			connect(project, &QETProject::XRefPropertiesChanged, this, [this]() {schedule();});
			connect(project, &QETProject::projectDiagramsOrderChanged, this, [this]() {schedule();});
			connect(project, &QETProject::diagramRemoved, this, [this]() {schedule();});
				//A move or an edit that leaves the database as it was (a
				//free text moved): the function texts may have changed
			if (project->undoStack()) {
				connect(project->undoStack(), &QUndoStack::indexChanged, this, [this]() {schedule();});
			}
		}

		void schedule() {m_timer.start();}

	private:
		QPointer<QETProject> m_project;
		QTimer m_timer;
};

Follower *followerOf(QETProject *project)
{
		//Only this file makes an object of that name
	return project ? static_cast<Follower *>(project->findChild<QObject *>(
												 QStringLiteral("device_xrefs"),
												 Qt::FindDirectChildrenOnly))
				   : nullptr;
}

QString formulaOf(QETProject *project)
{
	const QString formula = project->defaultXRefProperties(QStringLiteral("coil")).masterLabel();
	return formula.isEmpty() ? QStringLiteral("%f-%l%c") : formula;
}

}

QString DeviceXRefs::deviceKey(const QString &label, const QString &plant, const QString &location)
{
	const QString plant_ = plant.trimmed().toLower();
	const QString location_ = location.trimmed().toLower();
	if (plant_.isEmpty() && location_.isEmpty()) {
		return label.trimmed();
	}
	return label.trimmed() + QChar(0x1f) + QLatin1Char('=') + plant_ + QLatin1Char('+') + location_;
}

QHash<QString, QList<DeviceXRefs::Part>> DeviceXRefs::devices(QETProject *project)
{
	QHash<QString, QList<Part>> result;
	if (!project || !project->dataBase()) {
		return result;
	}
	QSqlQuery query = project->dataBase()->newQuery(QStringLiteral(
		"SELECT e.uuid, e.diagram_uuid, d.pos, di.folio, e.pos, ei.label, ei.plant, ei.location "
		"FROM element e "
		"JOIN diagram d ON d.uuid = e.diagram_uuid "
		"LEFT JOIN diagram_info di ON di.diagram_uuid = d.uuid "
		"LEFT JOIN element_info ei ON ei.element_uuid = e.uuid "
			//A contact is shown by its coil's own cross reference
		"WHERE e.type IN ('simple', 'master')"));
	if (!query.exec()) {
		return result;
	}
	while (query.next()) {
		const QString label = query.value(5).toString().trimmed();
		if (label.isEmpty()) {
			continue;
		}
		Part part;
		part.element = QUuid(query.value(0).toString());
		part.folio = QUuid(query.value(1).toString());
		part.folio_index = query.value(2).toInt() - 1;
		part.folio_label = query.value(3).toString().trimmed();
		part.cell = query.value(4).toString().trimmed();
		result[deviceKey(label, query.value(6).toString(), query.value(7).toString())] << part;
	}
	for (auto it = result.begin() ; it != result.end() ; ) {
		if (it.value().size() < 2) {
			it = result.erase(it);
			continue;
		}
		for (Part &part : it.value()) {
			part.has_parts = !project->dataBase()->elementInformation(part.element)
					.value(PartsLinks::infoKey()).toString().trimmed().isEmpty();
		}
		std::stable_sort(it.value().begin(), it.value().end(), [](const Part &a, const Part &b) {
			if (a.folio_index != b.folio_index) return a.folio_index < b.folio_index;
				//Column first, as the folio is read from left to right
			static const QRegularExpression digits(QStringLiteral("(\\d+)"));
			const int ca = digits.match(a.cell).captured(1).toInt();
			const int cb = digits.match(b.cell).captured(1).toInt();
			if (ca != cb) return ca < cb;
			return a.cell < b.cell;
		});
		++it;
	}
	return result;
}

int DeviceXRefs::mainOf(const QList<Part> &parts)
{
	for (int i = 0 ; i < parts.size() ; ++i) {
		if (parts.at(i).has_parts) {
			return i;
		}
	}
	return 0;
}

QString DeviceXRefs::placeText(const QString &formula, const Part &part)
{
	static const QRegularExpression letters(QStringLiteral("^([A-Za-z]*)(\\d*)$"));
	const QRegularExpressionMatch match = letters.match(part.cell);
	const QString row = match.hasMatch() ? match.captured(1) : QString();
	const QString column = match.hasMatch() ? match.captured(2) : part.cell;
	const QString number = QString::number(part.folio_index + 1);
	QString text = formula;
	text.replace(QStringLiteral("%id"), number);
	text.replace(QStringLiteral("%F"), part.folio_label.isEmpty() ? number : part.folio_label);
		//%f the folio number alone, as everywhere else: the title block
		//text ("%id/%total") is %F
	text.replace(QStringLiteral("%f"), number);
	text.replace(QStringLiteral("%l"), row);
	text.replace(QStringLiteral("%c"), column);
	return text;
}

QStringList DeviceXRefs::placesFor(const QUuid &element, const QHash<QString, QList<Part>> &devices,
								   const QString &label, const QString &formula,
								   QList<QUuid> *targets)
{
	QStringList places;
	const auto found = devices.constFind(label);
	if (found == devices.constEnd()) {
		return places;
	}
	const QList<Part> &parts = found.value();
	int self = -1;
	bool any_parts = false;
	for (int i = 0 ; i < parts.size() ; ++i) {
		if (parts.at(i).element == element) self = i;
		any_parts = any_parts || parts.at(i).has_parts;
	}
	if (self < 0) {
		return places;
	}
		//One with an article shows every other one; one without shows
		//those with an article, or every other one when none has any
		//(Brandon, 2026-12-18)
	const bool all = parts.at(self).has_parts || !any_parts;
	for (int i = 0 ; i < parts.size() ; ++i) {
		if (i == self || !(all || parts.at(i).has_parts)) continue;
		places << placeText(formula, parts.at(i));
		if (targets) *targets << parts.at(i).element;
	}
	return places;
}

void DeviceXRefs::follow(QETProject *project)
{
	if (project && !followerOf(project)) {
		new Follower(project);
	}
}

void DeviceXRefs::scheduleRefresh(QETProject *project)
{
	if (Follower *follower = followerOf(project)) {
		follower->schedule();
	}
}

void DeviceXRefs::refresh(QETProject *project)
{
	if (!project) {
		return;
	}
	const QHash<QString, QList<Part>> parts = devices(project);
	const QString formula = formulaOf(project);
	QHash<Element *, QString> texts;
	for (Diagram *folio : project->builtFolios()) {
		for (Element *element : folio->elements()) {
			if (!(element->linkType() & (Element::Simple | Element::Master))) {
				continue;
			}
			const QString label = element->elementInformations()
					.value(QETInformation::ELMT_LABEL).toString().trimmed();
			const DiagramContext info = element->elementInformations();
			const QStringList places = placesFor(element->uuid(), parts,
					deviceKey(label, info.value(QETInformation::ELMT_PLANT).toString(),
							  info.value(QETInformation::ELMT_LOCATION).toString()), formula);
			if (!places.isEmpty()) {
				texts.insert(element, places.join(QLatin1Char('\n')));
			}
		}
	}
		//Shown by the texts reading it, with the function texts and the
		//summary symbols
	SummarySymbols::refresh(project, texts);
}
