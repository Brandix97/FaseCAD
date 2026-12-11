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
#ifndef BUSBARNAVIGATOR_H
#define BUSBARNAVIGATOR_H

#include <QDialog>
#include <QPointer>
#include <QStringList>

#include <functional>

class DiagramView;
class QETProject;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
	@brief The BusbarNavigator window (Brandon, 2026-12-08): the busbars of
	a project as the terminal strip navigator shows its strips.
	A tree busbar > phase > taps (device, terminal, section, folio), read
	from the project database without building any folio; for the busbar
	chosen its name (Rename: every tap, one step of undo), its part
	(Choose part…: every tap, one step of undo, with its sizes) and its
	phases (Add a phase: a tap of it placed). A double click on a tap
	shows it on its folio.
*/
class BusbarNavigator : public QDialog
{
	Q_OBJECT

	public:
			/// The navigator of @p project, made once and shown
			/// @p current_view: the folio a phase added is placed on
		static BusbarNavigator *instance(QETProject *project, QWidget *parent,
										 std::function<DiagramView *()> current_view);
		BusbarNavigator(QETProject *project, QWidget *parent,
						std::function<DiagramView *()> current_view = {});
		void refresh();
		QString currentBusbar() const;
		void selectBusbar(const QString &busbar);
		QString renameProblem(const QString &name) const;
		bool rename(const QString &name);
		void showTap(QTreeWidgetItem *item);

	private:
		void updatePanel();
		void choosePart();
		void addPhase();

		QPointer<QETProject> m_project;
		std::function<DiagramView *()> m_current_view;
		QTreeWidget *m_tree = nullptr;
		QLineEdit *m_name = nullptr;
		QPushButton *m_rename = nullptr;
		QLabel *m_part = nullptr;
		QPushButton *m_choose_part = nullptr;
		QListWidget *m_phases = nullptr;
		QPushButton *m_add_phase = nullptr;
};

/**
	@brief The dialog of a new busbar: its name, its phases and its part.
	Accepted, a click on the folio places a tap of each phase.
*/
namespace BusbarCreation
{
		/// The dialog, then the placement on @p view
	void newBusbar(DiagramView *view, QWidget *parent);
}

#endif // BUSBARNAVIGATOR_H
