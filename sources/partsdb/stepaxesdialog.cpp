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
#include "stepaxesdialog.h"

#include "../cabinet/cabinet3dview.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace
{
	QString axisName(int axis)
	{
		static const char *const names[] = {"X", "Y", "Z"};
		return (axis < 0 ? QStringLiteral("-") : QStringLiteral("+"))
				+ QLatin1String(names[qAbs(axis) - 1]);
	}
}

StepAxesDialog::StepAxesDialog(const QByteArray &step, const QVector3D &size,
							   const StepPose &pose, QWidget *parent) :
	QDialog(parent),
	m_step(step),
	m_model(CabinetStep::read(step)),
	m_size(size),
	m_pose(pose)
{
	setWindowTitle(tr("Axes of the 3D model"));
	m_view = new Cabinet3dView(this);
	m_view->setMinimumSize(420, 380);

	auto *axes_box = new QGroupBox(tr("Axes of the model"), this);
	auto *axes = new QFormLayout(axes_box);
	m_width_cb = new QComboBox(axes_box);
	m_height_cb = new QComboBox(axes_box);
	m_width_cb->setObjectName(QStringLiteral("width"));
	m_height_cb->setObjectName(QStringLiteral("height"));
	for (int axis : {1, -1, 2, -2, 3, -3}) {
		m_width_cb->addItem(axisName(axis), axis);
		m_height_cb->addItem(axisName(axis), axis);
	}
	m_depth_label = new QLabel(axes_box);
	axes->addRow(tr("To the right (red):"), m_width_cb);
	axes->addRow(tr("Up (green):"), m_height_cb);
	axes->addRow(tr("Out of the plate (blue):"), m_depth_label);
	connect(m_width_cb, &QComboBox::activated, this, [this]() {axesEdited(true);});
	connect(m_height_cb, &QComboBox::activated, this, [this]() {axesEdited(false);});

	auto *turn_box = new QGroupBox(tr("Turn 90°"), this);
	auto *turns = new QGridLayout(turn_box);
	const QString names[3] = {tr("Around the red axis"), tr("Around the green axis"),
							  tr("Around the blue axis")};
	for (int axis = 0 ; axis < 3 ; ++axis)
	{
		auto *back = new QPushButton(QStringLiteral("-90°"), turn_box);
		auto *forth = new QPushButton(QStringLiteral("+90°"), turn_box);
		forth->setObjectName(QStringLiteral("turn%1").arg(axis));
		turns->addWidget(new QLabel(names[axis], turn_box), axis, 0);
		turns->addWidget(back, axis, 1);
		turns->addWidget(forth, axis, 2);
		connect(back, &QPushButton::clicked, this, [this, axis]() {turn(axis, true);});
		connect(forth, &QPushButton::clicked, this, [this, axis]() {turn(axis, false);});
	}

	auto *move_box = new QGroupBox(tr("Origin"), this);
	move_box->setToolTip(tr("How far the model is moved from where it would stand:"
							" in the middle of the part's drawing, its back on the plate."));
	auto *moves = new QFormLayout(move_box);
	const QString ways[3] = {tr("To the right:"), tr("Up:"), tr("Out of the plate:")};
	for (int i = 0 ; i < 3 ; ++i)
	{
		m_move[i] = new QDoubleSpinBox(move_box);
		m_move[i]->setRange(-5000, 5000);
		m_move[i]->setDecimals(2);
		m_move[i]->setSuffix(tr(" mm"));
		m_move[i]->setObjectName(QStringLiteral("move%1").arg(i));
		moves->addRow(ways[i], m_move[i]);
		connect(m_move[i], &QDoubleSpinBox::valueChanged, this, [this, i](double value) {
			m_pose = shownPose();
			m_pose.move[i] = float(value);
			refresh();
		});
	}

	m_state_label = new QLabel(this);
	m_state_label->setWordWrap(true);
	auto *automatic = new QPushButton(tr("Automatic"), this);
	automatic->setObjectName(QStringLiteral("automatic"));
	automatic->setToolTip(tr("Forget these axes: the model is turned the way its size"
							 " best matches the part."));
	connect(automatic, &QPushButton::clicked, this, [this]() {
		m_pose = StepPose();
		refresh();
	});

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *side = new QVBoxLayout();
	side->addWidget(axes_box);
	side->addWidget(turn_box);
	side->addWidget(move_box);
	side->addWidget(m_state_label);
	side->addWidget(automatic);
	side->addStretch();
	auto *top = new QHBoxLayout();
	top->addWidget(m_view, 1);
	top->addLayout(side);
	auto *layout = new QVBoxLayout(this);
	layout->addLayout(top, 1);
	layout->addWidget(buttons);

	if (!m_model.ok) {
		axes_box->setEnabled(false);
		turn_box->setEnabled(false);
		move_box->setEnabled(false);
		buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
		automatic->setEnabled(false);
		m_state_label->setText(m_model.error.isEmpty() ? tr("This 3D model cannot be read.")
													   : m_model.error);
		return;
	}
	refresh();
}

/**
	@return the pose the model is shown with: the one set, or the automatic
	one as it would be set by hand
*/
StepPose StepAxesDialog::shownPose() const
{
	if (m_pose.set) return m_pose;
	StepPose pose;
	pose.turn = CabinetStep::orientation(m_model.max - m_model.min, m_size);
	pose.set = true;
	return pose;
}

void StepAxesDialog::axesEdited(bool width)
{
	StepPose pose = shownPose();
	const int old_width = pose.axis(0);
	const int old_height = pose.axis(1);
	int new_width = m_width_cb->currentData().toInt();
	int new_height = m_height_cb->currentData().toInt();
		//Both on one axis: the other takes the axis left free
	if (qAbs(new_width) == qAbs(new_height)) {
		if (width) new_height = old_width;
		else new_width = old_height;
		if (qAbs(new_width) == qAbs(new_height))
			return refresh();
	}
	pose.setAxes(new_width, new_height);
	m_pose = pose;
	refresh();
}

void StepAxesDialog::turn(int axis, bool backwards)
{
	m_pose = shownPose();
	m_pose.quarterTurn(axis, backwards);
	refresh();
}

void StepAxesDialog::refresh()
{
	const StepPose pose = shownPose();
	m_width_cb->setCurrentIndex(m_width_cb->findData(pose.axis(0)));
	m_height_cb->setCurrentIndex(m_height_cb->findData(pose.axis(1)));
	m_depth_label->setText(axisName(pose.axis(2)));
	for (int i = 0 ; i < 3 ; ++i) {
		const QSignalBlocker blocker(m_move[i]);
		m_move[i]->setValue(double(pose.move[i]));
	}
	m_state_label->setText(m_pose.set ? tr("Set by hand.")
									  : tr("Automatic: turned by its size."));

		//The part on a plate around it
	const QVector3D turned = pose.turn.map(m_model.max - m_model.min);
	QVector3D size(qAbs(turned.x()), qAbs(turned.y()), qAbs(turned.z()));
	for (int i = 0 ; i < 2 ; ++i)
		if (m_size[i] > 0) size[i] = m_size[i];
	const float margin = qMax(size.x(), size.y()) * 0.5f;
	Cabinet3d::Solid plate;
	plate.kind = Cabinet3d::Solid::Kind::Plate;
	plate.min = QVector3D(-margin, -margin, -Cabinet3d::plate_thickness);
	plate.max = QVector3D(size.x() + margin, size.y() + margin, 0);
	plate.color = QColor(200, 204, 208);
	Cabinet3d::Solid device;
	device.kind = Cabinet3d::Solid::Kind::Device;
	device.min = QVector3D();
	device.max = size;
	device.color = QColor(226, 226, 220);
	device.step = m_step;
	device.pose = pose;
	m_view->setSolids({plate, device});

		//The axes, and the place the part takes in the drawing
	const float length = qMax(size.x(), qMax(size.y(), size.z())) * 1.25f;
	const float thick = length * 0.012f;
	const QVector3D half(thick, thick, thick);
	QList<Cabinet3dView::Mark> marks;
	const QColor colors[3] = {QColor(220, 40, 40), QColor(40, 170, 60), QColor(50, 90, 230)};
	for (int i = 0 ; i < 3 ; ++i) {
		QVector3D end;
		end[i] = length;
		marks << Cabinet3dView::Mark{-half, end + half, colors[i]};
	}
	marks << Cabinet3dView::Mark{QVector3D(), QVector3D(size.x(), size.y(), 1), QColor(255, 190, 0)};
	m_view->setMarks(marks);
}
