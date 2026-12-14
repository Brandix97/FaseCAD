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
#include "partssyncdialog.h"

#include "../qetproject.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QUndoStack>
#include <QVBoxLayout>

namespace {
	QStringList fileNames(const QList<PartsArchive::File> &files)
	{
		QStringList names;
		for (const PartsArchive::File &file : files) names << file.name;
		return names;
	}

	std::optional<PartsArchive::Content> databaseContent(const PartsDatabase &database,
														 qint64 id)
	{
		return PartsArchive::contentOf(database, id, [](const QString &) {
			return PartsArchive::SymbolFile();
		});
	}
}

/**
	@brief PartsSync::rows
	@return the parts of @p project on one side only, or not the same on
	both: its copies the database has not or has otherwise, and the parts
	it uses that the database has and it keeps no copy of
*/
QList<PartsSync::Row> PartsSync::rows(QETProject *project, const PartsDatabase &database)
{
	QList<Row> result;
	if (!project) return result;
	QSet<QString> seen;
	for (const ProjectParts::Copy &copy : project->parts().copies()) {
		seen.insert(ProjectParts::key(copy.manufacturer, copy.order_number));
		Row row;
		row.manufacturer = copy.manufacturer;
		row.order_number = copy.order_number;
		if (const auto content = ProjectParts::contentOf(copy)) {
			row.project_description = content->part.description;
			row.project_files = fileNames(content->files);
		}
		const qint64 id = database.isOpen() ? database.findPart(copy.manufacturer, copy.order_number) : 0;
		if (id <= 0) {
			row.state = State::NotInDatabase;
			result << row;
			continue;
		}
		const auto content = databaseContent(database, id);
		if (!content || ProjectParts::fingerprint(*content) == copy.fingerprint) continue;
		row.state = State::Different;
		row.database_description = content->part.description;
		row.database_files = fileNames(content->files);
		result << row;
	}
	if (!database.isOpen()) return result;
	for (const auto &used : ProjectParts::usedParts(project)) {
		if (seen.contains(ProjectParts::key(used.first, used.second))) continue;
		const qint64 id = database.findPart(used.first, used.second);
		if (id <= 0) continue;
		const auto content = databaseContent(database, id);
		if (!content) continue;
		Row row;
		row.manufacturer = content->part.manufacturer;
		row.order_number = content->part.order_number;
		row.state = State::NotInProject;
		row.database_description = content->part.description;
		row.database_files = fileNames(content->files);
		result << row;
	}
	return result;
}

bool PartsSync::apply(QETProject *project, PartsDatabase &database,
					  const QList<Row> &rows, const QList<Direction> &directions,
					  QString *error)
{
	if (!project) return false;
	const QList<ProjectParts::Copy> before = project->parts().copies();
	QList<ProjectParts::Copy> after = before;
	const auto indexOf = [&after](const QString &manufacturer, const QString &order_number) {
		const QString key = ProjectParts::key(manufacturer, order_number);
		for (int i = 0 ; i < after.size() ; ++i)
			if (ProjectParts::key(after.at(i).manufacturer, after.at(i).order_number) == key)
				return i;
		return -1;
	};

	for (int i = 0 ; i < rows.size() && i < directions.size() ; ++i) {
		const Row &row = rows.at(i);
		if (directions.at(i) == Direction::ToDatabase) {
			const std::optional<ProjectParts::Copy> copy =
					project->parts().copy(row.manufacturer, row.order_number);
			if (!copy) continue;
			const auto content = ProjectParts::contentOf(*copy, error);
			if (!content) return false;
			const qint64 old = database.findPart(row.manufacturer, row.order_number);
				//A part replaced keeps its symbols: a copy has none
			const QStringList symbols = old > 0 && database.part(old)
					? database.part(old)->symbols : QStringList();
			const qint64 id = PartsArchive::store(database, *content, qMax<qint64>(old, 0),
												  PartsArchive::SymbolWriter(), error);
			if (id <= 0) return false;
			if (!symbols.isEmpty()) {
				if (std::optional<Part> stored = database.part(id)) {
					stored->symbols = symbols;
					if (!database.updatePart(*stored, error)) return false;
				}
			}
		} else if (directions.at(i) == Direction::ToProject) {
			const qint64 id = database.findPart(row.manufacturer, row.order_number);
			if (id <= 0) continue;
			const auto content = databaseContent(database, id);
			if (!content) continue;
			const std::optional<ProjectParts::Copy> copy = ProjectParts::copyOf(*content, error);
			if (!copy) return false;
			const int at = indexOf(row.manufacturer, row.order_number);
			if (at < 0) after << *copy;
			else after[at] = *copy;
		}
	}
	if (after != before) {
		project->undoStack()->push(new ChangeProjectPartsCommand(project, before, after));
	}
	return true;
}

ChangeProjectPartsCommand::ChangeProjectPartsCommand(QETProject *project,
													 const QList<ProjectParts::Copy> &before,
													 const QList<ProjectParts::Copy> &after,
													 QUndoCommand *parent) :
	QUndoCommand(QCoreApplication::translate("PartsSyncDialog",
											 "Copy parts into the project"), parent),
	m_project(project),
	m_before(before),
	m_after(after)
{}

void ChangeProjectPartsCommand::undo()
{
	if (m_project) m_project->parts().setCopies(m_before);
}

void ChangeProjectPartsCommand::redo()
{
	if (m_project) m_project->parts().setCopies(m_after);
}

PartsSyncDialog::PartsSyncDialog(QETProject *project, QWidget *parent) :
	QDialog(parent),
	m_project(project)
{
	setWindowTitle(tr("Sync the parts of the project"));
	auto *layout = new QVBoxLayout(this);
	auto *hint = new QLabel(tr("The project keeps a copy of each part it uses. These parts "
							   "are not the same in the project and in your parts database, "
							   "or are on one side only. Choose which way to copy each one."), this);
	hint->setWordWrap(true);
	layout->addWidget(hint);

	m_table = new QTableWidget(this);
	m_table->setObjectName(QStringLiteral("parts_sync_table"));
	m_table->setColumnCount(5);
	m_table->setHorizontalHeaderLabels({tr("Part"), tr("State"), tr("In the project"),
										tr("In your parts database"), tr("Copy")});
	m_table->verticalHeader()->hide();
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	m_table->horizontalHeader()->setStretchLastSection(true);
	layout->addWidget(m_table);

	m_taken = new QLabel(this);
	m_taken->setObjectName(QStringLiteral("parts_sync_taken"));
	m_taken->setWordWrap(true);
	m_taken->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addWidget(m_taken);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	auto *copy = buttons->addButton(tr("Copy"), QDialogButtonBox::ApplyRole);
	copy->setObjectName(QStringLiteral("parts_sync_copy"));
	connect(copy, &QPushButton::clicked, this, &PartsSyncDialog::apply);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	if (PartsDatabase::isEnabled()) m_database.open(PartsDatabase::path());
	fill();
	resize(900, 480);
}

void PartsSyncDialog::fill()
{
	m_rows = PartsSync::rows(m_project, m_database);
	m_table->setRowCount(int(m_rows.size()));
	for (int i = 0 ; i < m_rows.size() ; ++i) {
		const PartsSync::Row &row = m_rows.at(i);
		const auto side = [](const QString &description, const QStringList &files) {
			if (description.isEmpty() && files.isEmpty()) return QString();
			return files.isEmpty() ? description
								   : tr("%1\nFiles: %2").arg(description, files.join(QStringLiteral(", ")));
		};
		QString state;
		switch (row.state) {
			case PartsSync::State::NotInDatabase: state = tr("Not in your parts database"); break;
			case PartsSync::State::NotInProject:  state = tr("Not in the project"); break;
			case PartsSync::State::Different:     state = tr("Different"); break;
		}
		m_table->setItem(i, 0, new QTableWidgetItem(
							 tr("%1 %2").arg(row.manufacturer, row.order_number)));
		m_table->setItem(i, 1, new QTableWidgetItem(state));
		m_table->setItem(i, 2, new QTableWidgetItem(side(row.project_description, row.project_files)));
		m_table->setItem(i, 3, new QTableWidgetItem(side(row.database_description, row.database_files)));
		auto *direction = new QComboBox(m_table);
		direction->addItem(tr("Nothing"), int(PartsSync::Direction::None));
		if (row.state != PartsSync::State::NotInProject && m_database.isOpen())
			direction->addItem(tr("Project to your database"), int(PartsSync::Direction::ToDatabase));
		if (row.state != PartsSync::State::NotInDatabase)
			direction->addItem(tr("Your database to the project"), int(PartsSync::Direction::ToProject));
		m_table->setCellWidget(i, 4, direction);
	}
	m_table->resizeRowsToContents();

		//The parts read from the project's own copies
	QStringList taken;
	for (const auto &part : m_project->parts().takenFromCopies(m_project, m_database))
		taken << tr("%1 %2").arg(part.first, part.second);
	m_taken->setText(taken.isEmpty()
					 ? tr("The project takes every part it uses from your parts database.")
					 : tr("The project takes these parts from its own copies, your parts "
						  "database does not have them: %1").arg(taken.join(QStringLiteral(", "))));
	m_table->setVisible(!m_rows.isEmpty());
}

void PartsSyncDialog::apply()
{
	QList<PartsSync::Direction> directions;
	for (int i = 0 ; i < m_rows.size() ; ++i) {
		const auto *box = qobject_cast<QComboBox *>(m_table->cellWidget(i, 4));
		directions << (box ? PartsSync::Direction(box->currentData().toInt())
						   : PartsSync::Direction::None);
	}
	QString error;
	if (!PartsSync::apply(m_project, m_database, m_rows, directions, &error)) {
		QMessageBox::warning(this, windowTitle(), error);
	}
	fill();
}
