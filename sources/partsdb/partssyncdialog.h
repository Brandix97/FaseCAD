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
#ifndef PARTSSYNCDIALOG_H
#define PARTSSYNCDIALOG_H

#include "projectparts.h"

#include <QDialog>
#include <QList>
#include <QUndoCommand>

class QETProject;
class QLabel;
class QTableWidget;

/**
	@brief The PartsSync namespace compares the copies of its parts a
	project keeps with the parts database, and copies parts from one to
	the other (Brandon, 2026-12-14). Pure values but the database and the
	project: the tests use it without the dialog.
*/
namespace PartsSync
{
	enum class State {
		NotInDatabase,	///< the project has a copy, the database not the part
		NotInProject,	///< the project uses the part, but keeps no copy
		Different		///< both have it, not the same
	};
	enum class Direction {None, ToDatabase, ToProject};
		/// A part on one side only, or not the same on both
	struct Row {
		QString manufacturer;
		QString order_number;
		State state = State::NotInDatabase;
			/// What each side says: description, files
		QString project_description;
		QStringList project_files;
		QString database_description;
		QStringList database_files;
	};
	QList<Row> rows(QETProject *project, const PartsDatabase &database);
		/// Copy the parts of @p rows each into what @p directions says:
		/// into @p database at once, into @p project through its undo
		/// stack (one step). False with @p error when a part could not be
		/// written. @p unread gets the symbols of the parts copied into
		/// the project that could not be read.
	bool apply(QETProject *project, PartsDatabase &database,
			   const QList<Row> &rows, const QList<Direction> &directions,
			   QString *error = nullptr, QStringList *unread = nullptr);
		/// Every row of @p rows copied to @p direction, where it can be
		/// (Brandon, 2026-12-15: "Copy all")
	QList<Direction> allTo(const QList<Row> &rows, Direction direction);
		/// How many parts @p directions would overwrite: different on
		/// both sides, and copied
	int overwritten(const QList<Row> &rows, const QList<Direction> &directions);
}

/**
	@brief The ChangeProjectPartsCommand class changes the copies of its
	parts a project keeps, and undoes it.
*/
class ChangeProjectPartsCommand : public QUndoCommand
{
	public:
		ChangeProjectPartsCommand(QETProject *project,
								  const QList<ProjectParts::Copy> &before,
								  const QList<ProjectParts::Copy> &after,
								  QUndoCommand *parent = nullptr);
		void undo() override;
		void redo() override;

	private:
		QETProject *m_project;
		QList<ProjectParts::Copy> m_before;
		QList<ProjectParts::Copy> m_after;
};

/**
	@brief The PartsSyncDialog class shows the parts which differ between
	the project and the parts database, or are on one side only, and
	copies those the user chooses, either way. It says too which parts the
	project reads from its own copies.
*/
class PartsSyncDialog : public QDialog
{
	Q_OBJECT

	public:
		PartsSyncDialog(QETProject *project, QWidget *parent = nullptr);

	private:
		void fill();
		void apply();
		void copyAll(PartsSync::Direction direction);
		void run(const QList<PartsSync::Direction> &directions);

		QETProject *m_project;
		PartsDatabase m_database;
		QList<PartsSync::Row> m_rows;
		QTableWidget *m_table = nullptr;
		QLabel *m_taken = nullptr;
};

#endif // PARTSSYNCDIALOG_H
