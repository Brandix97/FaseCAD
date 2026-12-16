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
#ifndef MACRODXF_H
#define MACRODXF_H

#include <QByteArray>
#include <QSizeF>

/**
	The front view of a device as a DXF in millimetres, taken from the 2D
	panel layout of a manufacturer's window macro (.ema, XML): the variant
	of DocumentType 8. Its lines (S31x5), polylines (S34x5) and arcs or
	circles (S32x5) become LINE, POLYLINE, ARC and CIRCLE entities (DXF
	R12), moved so that the lower left corner is at 0,0. Texts are left out.
*/
namespace MacroDxf
{
	struct Result {
		bool ok = false;	///< A front view with something to draw
		QByteArray dxf;
		int lines = 0;
		int polylines = 0;
		int arcs = 0;
		int texts = 0;		///< Left out
		QSizeF size;		///< mm
	};
	Result fromMacro(const QByteArray &xml);
}

#endif // MACRODXF_H
