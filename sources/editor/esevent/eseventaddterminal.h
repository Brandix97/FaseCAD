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
#ifndef ESEVENTADDTERMINAL_H
#define ESEVENTADDTERMINAL_H

#include "eseventinterface.h"
#include "../../qet.h"

#include <QPointF>

class ElementScene;
class PartEllipse;
class PartTerminal;
class QGraphicsSceneMouseEvent;

/**
	@brief The ESEventAddTerminal class
	This ESEvent manage creation of terminal in an ElementScene
*/
class ESEventAddTerminal : public ESEventInterface
{
	public:
			/// @p with_circle: the terminal sits on a small circle,
			/// both placed together (Brandon, 2026-12-14)
		ESEventAddTerminal(ElementScene *scene, bool with_circle = false);
		~ESEventAddTerminal() override;

		bool mouseMoveEvent    (QGraphicsSceneMouseEvent *event) override;
		bool mouseReleaseEvent (QGraphicsSceneMouseEvent *event) override;
		bool keyPressEvent     (QKeyEvent *event) override;

	private:
		void newParts(Qet::Orientation orientation, const QPointF &pos);
		void placeCircle();

		PartTerminal *m_terminal;
			/// The circle the terminal sits on, null without one
		PartEllipse *m_circle = nullptr;
		bool m_with_circle = false;
};

#endif // ESEVENTADDTERMINAL_H
