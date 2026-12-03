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
#include "partpreview.h"

#include "partthumbnails.h"
#include "../cabinet/cabinet3dview.h"
#include "../cabinet/cabinetstep.h"
#include "../cabinet/dxfreader.h"

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace
{
		/// The model of @p step alone, as it stands in the cabinet
	void showModel(Cabinet3dView *view, const QByteArray &step, const QString &pose)
	{
		CabinetStep::Model model;
		if (!CabinetStep::cached(step, &model) || !model.ok) return;
		Cabinet3d::Solid device;
		device.kind = Cabinet3d::Solid::Kind::Device;
		device.color = QColor(226, 226, 220);
		device.step = step;
		device.pose = StepPose::fromString(pose);
		if (!device.pose.set) device.pose.set = true;
		const QVector3D turned = device.pose.turn.map(model.max - model.min);
		device.max = QVector3D(qAbs(turned.x()), qAbs(turned.y()), qAbs(turned.z()));
		device.pose.move = QVector3D();
		view->setSolids({device});
		view->fit();
	}
}

PartPicture::PartPicture(QWidget *parent) :
	QWidget(parent)
{
	setMinimumSize(60, 60);
}

void PartPicture::setPixmap(const QPixmap &pixmap)
{
	m_pixmap = pixmap;
	m_path = QPainterPath();
	m_message.clear();
	update();
}

void PartPicture::setPath(const QPainterPath &path)
{
	m_path = path;
	m_pixmap = QPixmap();
	m_message.clear();
	update();
}

void PartPicture::setMessage(const QString &message)
{
	m_message = message;
	m_pixmap = QPixmap();
	m_path = QPainterPath();
	update();
}

void PartPicture::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	const QRectF room = QRectF(rect()).adjusted(4, 4, -4, -4);
	if (!m_pixmap.isNull())
	{
		painter.fillRect(rect(), Qt::white);
		QSizeF size = m_pixmap.deviceIndependentSize();
			//A small symbol is not blown up beyond reading
		const qreal scale = qMin(qMin(room.width() / size.width(), room.height() / size.height()), 3.0);
		size *= scale;
		painter.drawPixmap(QRectF(room.center() - QPointF(size.width(), size.height()) / 2, size),
						   m_pixmap, QRectF(m_pixmap.rect()));
	}
	else if (!m_path.isEmpty())
	{
		painter.fillRect(rect(), Qt::white);
		const QRectF bounds = m_path.boundingRect();
		const qreal scale = qMin(room.width() / qMax(bounds.width(), 0.1),
								 room.height() / qMax(bounds.height(), 0.1));
		painter.translate(room.center());
		painter.scale(scale, scale);
		painter.translate(-bounds.center());
		QPen pen(Qt::black, 1);
		pen.setCosmetic(true);
		painter.setPen(pen);
		painter.drawPath(m_path);
	}
	else
	{
		painter.setPen(palette().color(QPalette::Disabled, QPalette::WindowText));
		painter.drawText(room, Qt::AlignCenter | Qt::TextWordWrap, m_message);
	}
}

PartPreview::PartPreview(QWidget *parent) :
	QWidget(parent)
{
	setMinimumHeight(110);
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(4);
	for (int i = 0 ; i < KindCount ; ++i)
	{
		Tile &tile = m_tiles[i];
		auto *frame = new QFrame(this);
		frame->setFrameShape(QFrame::StyledPanel);
		tile.frame = frame;
		tile.title = new QLabel(titleOf(Kind(i)), frame);
		tile.back = new QToolButton(frame);
		tile.back->setText(QStringLiteral("\u2039"));
		tile.back->setAutoRaise(true);
		tile.forth = new QToolButton(frame);
		tile.forth->setText(QStringLiteral("\u203a"));
		tile.forth->setAutoRaise(true);
		auto *head = new QHBoxLayout();
		head->addWidget(tile.title, 1);
		head->addWidget(tile.back);
		head->addWidget(tile.forth);
		tile.picture = new PartPicture(frame);
		tile.picture->setToolTip(tr("Double click: larger"));
		tile.picture->installEventFilter(this);
		auto *stage = new QWidget(frame);
		tile.stack = new QStackedLayout(stage);
		tile.stack->addWidget(tile.picture);
		auto *column = new QVBoxLayout(frame);
		column->setContentsMargins(4, 2, 4, 4);
		column->setSpacing(2);
		column->addLayout(head);
		column->addWidget(stage, 1);
		layout->addWidget(frame, 1);
		for (int step : {-1, 1}) {
			connect(step < 0 ? tile.back : tile.forth, &QToolButton::clicked, this, [this, i, step]() {
				Tile &changed = m_tiles[i];
				if (changed.count() < 2) return;
				changed.index = (changed.index + step + changed.count()) % changed.count();
				show(Kind(i));
			});
		}
	}
	clear();
}

QString PartPreview::titleOf(Kind kind) const
{
	QString title;
	switch (kind)
	{
		case Image: title = tr("Image"); break;
		case Dxf: title = QStringLiteral("DXF"); break;
		case Step: title = QStringLiteral("3D"); break;
		default: title = tr("Symbol"); break;
	}
	const Tile &tile = m_tiles[kind];
	return tile.count() > 1 ? QStringLiteral("%1 %2/%3").arg(title).arg(tile.index + 1).arg(tile.count())
							: title;
}

QString PartPreview::emptyText(Kind kind)
{
	switch (kind)
	{
		case Image: return tr("No image");
		case Dxf: return tr("No DXF");
		case Step: return tr("No 3D model");
		default: return tr("No symbol");
	}
}

void PartPreview::clear()
{
	++m_turn;
	m_database = nullptr;
	for (int i = 0 ; i < KindCount ; ++i) {
		m_tiles[i].files.clear();
		m_tiles[i].symbols.clear();
		m_tiles[i].index = 0;
		show(Kind(i));
	}
}

void PartPreview::setPart(PartsDatabase *database, const Part &part,
						  std::function<QPair<QIcon, QString>(const QString &)> describe)
{
	++m_turn;
	m_database = database;
	m_part = part;
	m_describe = std::move(describe);
	for (Tile &tile : m_tiles) {
		tile.files.clear();
		tile.symbols.clear();
		tile.index = 0;
	}
	if (database && part.id) {
		for (const PartFile &file : database->files(part.id))
		{
			if (file.kind == PartFileKind::Image) m_tiles[Image].files << file.id;
			else if (file.kind == PartFileKind::Dxf) m_tiles[Dxf].files << file.id;
			else if (file.kind == PartFileKind::Step) m_tiles[Step].files << file.id;
		}
	}
	m_tiles[Symbol].symbols = part.symbols;
	for (int i = 0 ; i < KindCount ; ++i) show(Kind(i));
}

void PartPreview::show(Kind kind)
{
	Tile &tile = m_tiles[kind];
	tile.title->setText(titleOf(kind));
	tile.back->setVisible(tile.count() > 1);
	tile.forth->setVisible(tile.count() > 1);
	tile.stack->setCurrentWidget(tile.picture);
	if (!tile.count()) {
		tile.picture->setMessage(emptyText(kind));
		if (kind == Step) m_step.clear();
		return;
	}
	if (kind == Symbol) {
		const QString location = tile.symbols.at(tile.index);
		const QPair<QIcon, QString> described = m_describe ? m_describe(location)
														   : qMakePair(QIcon(), location);
		const QPixmap pixmap = described.first.pixmap(QSize(1024, 1024));
		if (pixmap.isNull()) tile.picture->setMessage(described.second);
		else tile.picture->setPixmap(pixmap);
		return;
	}
	const qint64 file = tile.files.at(tile.index);
	const QByteArray data = m_database ? m_database->fileContent(file) : QByteArray();
	if (kind == Image) {
		const QImage image = PartThumbnails::scaled(data, 1024);
		if (image.isNull()) tile.picture->setMessage(tr("This image cannot be shown."));
		else tile.picture->setPixmap(QPixmap::fromImage(image));
	} else if (kind == Dxf) {
		const DxfReader::Result read = DxfReader::read(data);
		if (!read.ok || read.path.isEmpty()) tile.picture->setMessage(read.error.isEmpty() ? tr("This DXF cannot be shown.") : read.error);
		else tile.picture->setPath(read.path);
	} else {
		m_pose = m_database ? m_database->stepPose(file) : QString();
		showStep(data);
	}
}

/**
	@brief PartPreview::showStep
	Show the model @p step, read in the background when it was not yet
*/
void PartPreview::showStep(const QByteArray &step)
{
	m_step = step;
	Tile &tile = m_tiles[Step];
	if (step.isEmpty() || !CabinetStep::available()) {
		tile.picture->setMessage(emptyText(Step));
		return;
	}
	CabinetStep::Model model;
	if (CabinetStep::cached(step, &model))
	{
		if (!model.ok) {
			tile.picture->setMessage(model.error.isEmpty() ? tr("This 3D model cannot be shown.") : model.error);
			return;
		}
			//Made the first time only: it needs OpenGL
		if (!m_view) {
			m_view = new Cabinet3dView(tile.frame);
			m_view->setMinimumSize(60, 60);
			m_view->setToolTip(tr("Left button: turn. Double click: larger"));
			m_view->installEventFilter(this);
			tile.stack->addWidget(m_view);
		}
		showModel(m_view, step, m_pose);
		tile.stack->setCurrentWidget(m_view);
		return;
	}
	tile.picture->setMessage(tr("Reading the 3D model..."));
	QPointer<PartPreview> self(this);
	const int turn = m_turn;
	(void)QtConcurrent::run([self, step, turn]() {
		const QString error = CabinetStep::read(step).error;
		QMetaObject::invokeMethod(qApp, [self, step, turn, error]() {
			if (!self || self->m_turn != turn || self->m_step != step) return;
			if (error.isEmpty()) self->showStep(step);
			else self->m_tiles[Step].picture->setMessage(error);
		}, Qt::QueuedConnection);
	});
}

bool PartPreview::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::MouseButtonDblClick)
	{
		for (int i = 0 ; i < KindCount ; ++i) {
			if (watched == m_tiles[i].picture || (i == Step && watched == m_view)) {
				showLarge(Kind(i));
				return true;
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}

void PartPreview::showLarge(Kind kind)
{
	const Tile &tile = m_tiles[kind];
	QDialog dialog(window());
	dialog.setWindowTitle(QStringLiteral("%1 %2 - %3").arg(m_part.manufacturer, m_part.order_number,
														   titleOf(kind)).trimmed());
	dialog.resize(900, 700);
	auto *layout = new QVBoxLayout(&dialog);
	if (kind == Step)
	{
		CabinetStep::Model model;
		if (m_step.isEmpty() || !CabinetStep::cached(m_step, &model) || !model.ok) return;
		auto *view = new Cabinet3dView(&dialog);
		layout->addWidget(view);
		showModel(view, m_step, m_pose);
	}
	else
	{
		if (tile.picture->pixmap().isNull() && tile.picture->path().isEmpty()) return;
		auto *picture = new PartPicture(&dialog);
		if (tile.picture->path().isEmpty()) picture->setPixmap(tile.picture->pixmap());
		else picture->setPath(tile.picture->path());
		layout->addWidget(picture);
	}
	dialog.exec();
}
