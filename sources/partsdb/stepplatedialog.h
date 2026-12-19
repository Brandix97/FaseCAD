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
#ifndef STEPPLATEDIALOG_H
#define STEPPLATEDIALOG_H

#include "../cabinet/cabinetenclosure.h"
#include "../cabinet/cabinetstep.h"

#include <QDialog>

class Cabinet3dView;
class QLabel;
class QMenu;
class QPushButton;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;

/**
	@brief The StepPlateDialog class asks which parts of the STEP model of
	an enclosure are its mounting plates (Brandon, 2026-12-02), and the
	face of each the devices stand on. The parts in front, a door, can be
	hidden to reach them.
*/
class StepPlateDialog : public QDialog
{
	Q_OBJECT

	public:
		StepPlateDialog(const QByteArray &step, const QString &plates, QWidget *parent = nullptr);
			/// The plates (CabinetEnclosure::Enclosure::plateText())
		QString plate() const;
			/// Add part @p id, its face @p face, or change its face
		void addPlate(const QString &id, const QString &face = QString());
		void removePlate(const QString &id);
			/// Make plate @p id a front panel, or a mounting plate; the
			/// first plate is always a mounting plate
		void setFront(const QString &id, bool front);
		void setHidden(const QString &id, bool hidden);
			/// What plate @p id is called
		void setName(const QString &id, const QString &name);
			/// Say that part @p id opens: a door
		void setDoor(const QString &id, bool door);
			/// Move what is drawn on plate @p id along its normal, mm
		void setOffset(const QString &id, double offset);
		Cabinet3dView *view() const {return m_view;}
			/// The actions of the menu of part @p id
		void addPartActions(QMenu *menu, const QString &id);

	private:
		bool eventFilter(QObject *watched, QEvent *event) override;
		void fitColumns();
		bool m_fitting = false;
		bool m_columns_dragged = false;

		struct Plate {QString id; QString face; QString name; bool front = false; double offset = 0;};
		QString current() const;
		void fillPlates();
		void showEnclosure(bool fit);
		QSizeF sizeOf(const Plate &plate) const;

		CabinetStep::Model m_model;
		QList<Plate> m_plates;
		QStringList m_hidden;
		QStringList m_doors;
		QString m_clicked_face;
		bool m_filling = false;
		Cabinet3dView *m_view = nullptr;
		QTreeWidget *m_tree = nullptr;
		QTableWidget *m_table = nullptr;
		QPushButton *m_add = nullptr;
		QPushButton *m_hide = nullptr;
		QLabel *m_label = nullptr;
};

#endif // STEPPLATEDIALOG_H
