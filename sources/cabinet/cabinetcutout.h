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
#ifndef CABINETCUTOUT_H
#define CABINETCUTOUT_H

#include <QCoreApplication>
#include <QList>
#include <QPainterPath>
#include <QTransform>
#include <QString>

class CabinetItem;
class Diagram;
class QWidget;

/**
	@brief The cut-out sheets of a cabinet sheet (Brandon, 2026-12-19).

	A cut-out sheet (Diagram::FolioKind::Cutout) stands for one mounting
	plate of a cabinet sheet: it shows the outline of that plate and, for
	each device on it whose part has a cut-out drawing in the parts
	database (PartFileKind::Cutout), that drawing with its middle on the
	middle of the device, turned as the device is. It is read from the
	cabinet sheet each time it is drawn, never copied, so what moves there
	moves here. It is exported to DXF at full size, in millimetres, for
	the workshop.
*/
namespace CabinetCutout
{
		/// The cabinet sheet and the plate of a cut-out sheet
	Diagram *sourceOf(const Diagram *cutout);
	CabinetItem *plateOf(const Diagram *cutout);

		/// The outline of the plate of @p cutout and its cut-outs, in
		/// millimetres, the top left corner of the plate at 0, y down
	QPainterPath drawingOf(const Diagram *cutout);
		/// From the millimetres of drawingOf() to the sheet
	QTransform toScene(const Diagram *cutout);
		/// How many devices of the plate have a cut-out
	int cutCount(const Diagram *cutout);

		/// Draws the plate of a cut-out sheet on it; done when it is read
		/// or made
	void attach(Diagram *cutout);
	void refresh(Diagram *cutout);

		/// Add after @p cabinet a cut-out sheet for each of its plates
	QList<Diagram *> addCutoutSheets(QWidget *parent, Diagram *cabinet);

		/// @p path, mm, y down, written as a DXF file at full size
	bool writeDxf(const QString &file_name, const QPainterPath &path, QString *error = nullptr);
	void exportDxfWithDialog(QWidget *parent, Diagram *cutout);
}

#endif // CABINETCUTOUT_H
