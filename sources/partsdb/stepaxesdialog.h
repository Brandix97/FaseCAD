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
#ifndef STEPAXESDIALOG_H
#define STEPAXESDIALOG_H

#include "../cabinet/cabinetstep.h"
#include "../cabinet/steppose.h"

#include <QDialog>

class Cabinet3dView;
class QComboBox;
class QDoubleSpinBox;
class QLabel;

/**
	@brief The StepAxesDialog class sets how the STEP model of a part
	stands in the cabinet (Brandon, 2026-12-02): which axes of the model
	are its width, height and depth, quarter turns, and where its origin
	is; with the model on a plate as it will stand.
*/
class StepAxesDialog : public QDialog
{
	Q_OBJECT

	public:
			/// @p size : width, height and depth of the part, 0 when not
			/// known
		StepAxesDialog(const QByteArray &step, const QVector3D &size,
					   const StepPose &pose, QWidget *parent = nullptr);
		StepPose pose() const {return m_pose;}

	private:
		void refresh();
		void axesEdited(bool width);
		void turn(int axis, bool backwards);
		StepPose shownPose() const;

		QByteArray m_step;
		CabinetStep::Model m_model;
		QVector3D m_size;
		StepPose m_pose;
		Cabinet3dView *m_view = nullptr;
		QComboBox *m_width_cb = nullptr;
		QComboBox *m_height_cb = nullptr;
		QLabel *m_depth_label = nullptr;
		QLabel *m_state_label = nullptr;
		QDoubleSpinBox *m_move[3] = {nullptr, nullptr, nullptr};
};

#endif // STEPAXESDIALOG_H
