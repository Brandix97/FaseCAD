/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "eseventaddterminal.h"

#include "../UndoCommand/addpartcommand.h"
#include "../elementscene.h"
#include "../graphicspart/partellipse.h"
#include "../graphicspart/partterminal.h"

#include <QObject>

/**
	@brief ESEventAddTerminal::ESEventAddTerminal
	@param scene
*/
ESEventAddTerminal::ESEventAddTerminal(ElementScene *scene, bool with_circle) :
	ESEventInterface(scene),
	m_with_circle(with_circle)
{
		//On the left of the symbol to start with (Brandon, 2026-12-03)
	newParts(Qet::West, QPointF());
	m_running  = true;
}

/**
	@brief ESEventAddTerminal::newParts
	The terminal to place next, with its circle when there is one
*/
void ESEventAddTerminal::newParts(Qet::Orientation orientation, const QPointF &pos)
{
	m_terminal = new PartTerminal(m_editor);
	m_scene -> addItem(m_terminal);
	m_terminal -> setOrientation(orientation);
	m_terminal -> setPos(pos);
	if (m_with_circle) {
		m_circle = new PartEllipse(m_editor);
		m_scene -> addItem(m_circle);
	}
	placeCircle();
}

/**
	@brief ESEventAddTerminal::placeCircle
	The circle of 8 drawn behind the terminal: the terminal stands on its
	edge, the wire leaving away from the circle (Brandon, 2026-12-14)
*/
void ESEventAddTerminal::placeCircle()
{
	if (!m_circle) return;
	QPointF away;
	switch (m_terminal -> orientation()) {
		case Qet::North : away = QPointF(0, -4); break;
		case Qet::East  : away = QPointF(4, 0);  break;
		case Qet::South : away = QPointF(0, 4);  break;
		default         : away = QPointF(-4, 0); break;
	}
	m_circle -> setPos(m_terminal -> pos() - away);
	m_circle -> setRect(QRectF(-4, -4, 8, 8));
}

/**
	@brief ESEventAddTerminal::~ESEventAddTerminal
*/
ESEventAddTerminal::~ESEventAddTerminal()
{
	delete m_terminal;
	delete m_circle;
}

/**
	@brief ESEventAddTerminal::mouseMoveEvent
	@param event
	@return
*/
bool ESEventAddTerminal::mouseMoveEvent(QGraphicsSceneMouseEvent *event) {
	QPointF pos = m_scene -> snapToGrid(event -> scenePos());
	updateHelpCross(pos);
	m_terminal -> setPos(pos);
	placeCircle();
	return true;
}

/**
	@brief ESEventAddTerminal::mouseReleaseEvent
	@param event
	@return
*/
bool ESEventAddTerminal::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
	if (event -> button() == Qt::LeftButton) {
		if (m_circle) {
				//The circle and its terminal in one step
			m_scene -> undoStack().push(new AddPartCommand(QObject::tr("Terminal"), m_scene,
					QVector<QGraphicsItem *>{m_circle, m_terminal}));
		} else {
			m_scene -> undoStack().push(new AddPartCommand(QObject::tr("Terminal"), m_scene, m_terminal));
		}

		//Set new terminal with same rotation
		newParts(m_terminal -> orientation(), m_scene -> snapToGrid(event -> scenePos()));

		return true;
	}
	else if (event -> button() == Qt::RightButton) {
		m_running = false;
		return true;
	}

	return false;
}

/**
	@brief ESEventAddTerminal::keyPressEvent
	@param event
	@return
*/
bool ESEventAddTerminal::keyPressEvent(QKeyEvent *event) {
	if (event -> key() == Qt::Key_Space) {
	
		switch (m_terminal->orientation()) {
			case Qet::North :
				m_terminal -> setOrientation(Qet::East);
				break;
			case Qet::East :
				m_terminal -> setOrientation(Qet::South);
				break;
			case Qet::South :
				m_terminal -> setOrientation(Qet::West);
				break;
			case Qet::West :
				m_terminal -> setOrientation(Qet::North);
				break;
			default :
				m_terminal -> setOrientation(Qet::North);
				break;
		}
		placeCircle();
		return true;
	}
	return (ESEventInterface::keyPressEvent(event));
}
