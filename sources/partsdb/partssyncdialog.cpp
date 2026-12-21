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

#include "partssymbolfiles.h"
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
														 qint64 id, QStringList *unread = nullptr)
	{
			//Its symbols with it, as a save copies it (Brandon, 2026-12-15)
		return ProjectParts::databaseContent(database, id, unread);
	}

	qint64 localPart(const PartsDatabase &database, const ProjectParts::Copy &copy)
	{
		return ProjectParts::localPart(database, copy.manufacturer, copy.order_number,
									   copy.fingerprint, copy.with_symbols);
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
		const auto project_content = ProjectParts::contentOf(copy);
		if (project_content) {
			row.project_description = project_content->part.description;
			row.project_files = fileNames(project_content->files);
		}
		const qint64 id = localPart(database, copy);
		if (id <= 0) {
			row.state = State::NotInDatabase;
			result << row;
			continue;
		}
		auto content = databaseContent(database, id);
			//A category is the same in another language: stored, the
			//project's takes the database's name (Brandon, 2026-12-21)
		if (content && project_content
				&& content->part.category == database.categoryCalledHere(
					project_content->part.category.trimmed()))
			content->part.category = project_content->part.category;
		if (!content || ProjectParts::fingerprintAgainst(copy, *content) == copy.fingerprint) continue;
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
			//As the project names it: "#<id>" for a part with no number
		row.manufacturer = used.first;
		row.order_number = used.second;
		row.state = State::NotInProject;
		row.database_description = content->part.description;
		row.database_files = fileNames(content->files);
		result << row;
	}
	return result;
}

QList<PartsSync::Direction> PartsSync::allTo(const QList<Row> &rows, Direction direction)
{
	QList<Direction> result;
	for (const Row &row : rows) {
		const bool possible = direction == Direction::ToDatabase
				? row.state != State::NotInProject
				: direction == Direction::ToProject && row.state != State::NotInDatabase;
		result << (possible ? direction : Direction::None);
	}
	return result;
}

int PartsSync::overwritten(const QList<Row> &rows, const QList<Direction> &directions)
{
	int count = 0;
	for (int i = 0 ; i < rows.size() && i < directions.size() ; ++i)
		if (rows.at(i).state == State::Different && directions.at(i) != Direction::None)
			++count;
	return count;
}

bool PartsSync::apply(QETProject *project, PartsDatabase &database,
					  const QList<Row> &rows, const QList<Direction> &directions,
					  QString *error, QStringList *unread)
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
			const qint64 old = localPart(database, *copy);
				//The symbols of the copy go to the collection, under
				//"Imported parts". A copy made before 1.7.9 has none: a part
				//replaced then keeps its own. A copy made since with none
				//means the part has none (Brandon, 2026-12-15)
			const QStringList symbols = !copy->with_symbols && content->symbols.isEmpty()
					&& old > 0 && database.part(old)
					? database.part(old)->symbols : QStringList();
			const qint64 id = PartsArchive::store(database, *content, qMax<qint64>(old, 0),
												  &PartsSymbolFiles::write, error);
			if (id <= 0) return false;
			if (!symbols.isEmpty()) {
				if (std::optional<Part> stored = database.part(id)) {
					stored->symbols = symbols;
					if (!database.updatePart(*stored, error)) return false;
				}
			}
		} else if (directions.at(i) == Direction::ToProject) {
			const std::optional<ProjectParts::Copy> kept =
					project->parts().copy(row.manufacturer, row.order_number);
			const qint64 id = kept ? localPart(database, *kept)
								   : database.findPart(row.manufacturer, row.order_number);
			if (id <= 0) continue;
			QStringList missing;
			const auto content = databaseContent(database, id, &missing);
			if (!content) continue;
			if (unread) {
				for (const QString &location : std::as_const(missing))
					unread->append(QStringLiteral("%1 %2: %3")
								   .arg(row.manufacturer, row.order_number, location));
			}
			std::optional<ProjectParts::Copy> copy = ProjectParts::copyOf(*content, error);
			if (!copy) return false;
				//Named as the project names it: "#<id>" for a part with no
				//order number
			copy->manufacturer = row.manufacturer;
			copy->order_number = row.order_number;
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
		//Every part at once, instead of one by one (Brandon, 2026-12-15)
	auto *to_database = buttons->addButton(tr("Copy all to my database"),
										   QDialogButtonBox::ActionRole);
	to_database->setObjectName(QStringLiteral("parts_sync_all_to_database"));
	connect(to_database, &QPushButton::clicked, this,
			[this]() {copyAll(PartsSync::Direction::ToDatabase);});
	auto *to_project = buttons->addButton(tr("Copy all to the project"),
										  QDialogButtonBox::ActionRole);
	to_project->setObjectName(QStringLiteral("parts_sync_all_to_project"));
	connect(to_project, &QPushButton::clicked, this,
			[this]() {copyAll(PartsSync::Direction::ToProject);});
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
		//The symbols the last save could not copy into the project
	const QStringList unread = m_project->parts().unreadSymbols();
	if (!unread.isEmpty())
		m_taken->setText(m_taken->text() + QStringLiteral("\n\n")
						 + tr("The last save could not copy these symbols into the project: %1")
						 .arg(unread.join(QStringLiteral(", "))));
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
	run(directions);
}

void PartsSyncDialog::copyAll(PartsSync::Direction direction)
{
	if (direction == PartsSync::Direction::ToDatabase && !m_database.isOpen()) return;
	const QList<PartsSync::Direction> directions = PartsSync::allTo(m_rows, direction);
	if (!directions.contains(direction)) return;
	const int replaced = PartsSync::overwritten(m_rows, directions);
	if (replaced > 0) {
		const QString question = direction == PartsSync::Direction::ToDatabase
				? tr("%n part(s) of your parts database differ from the project and "
					 "will be replaced by the project's copy. Continue?", nullptr, replaced)
				: tr("%n part(s) of the project differ from your parts database and "
					 "will be replaced by your database's version. Continue?", nullptr, replaced);
		if (QMessageBox::question(this, windowTitle(), question) != QMessageBox::Yes)
			return;
	}
	run(directions);
}

void PartsSyncDialog::run(const QList<PartsSync::Direction> &directions)
{
	QString error;
	QStringList unread;
	if (!PartsSync::apply(m_project, m_database, m_rows, directions, &error, &unread)) {
		QMessageBox::warning(this, windowTitle(), error);
	} else if (!unread.isEmpty()) {
		QMessageBox::warning(this, windowTitle(),
							 tr("These symbols could not be read and were left out:\n%1")
							 .arg(unread.join(QLatin1Char('\n'))));
	}
	fill();
}
