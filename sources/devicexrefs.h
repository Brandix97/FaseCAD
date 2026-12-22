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
#ifndef DEVICEXREFS_H
#define DEVICEXREFS_H

#include <QHash>
#include <QStringList>
#include <QList>
#include <QUuid>

class Element;
class QETProject;
class QTimer;

/**
	@brief The DeviceXRefs namespace makes the cross references between
	the parts of one device: the symbols sharing a label that are no
	contact of a coil (a PLC drawn as its supply, its inputs and its
	outputs, a breaker and its auxiliary block...). A symbol shows them
	only where one of its texts reads the information "device_xref"
	(Brandon, 2026-12-18), put in the symbol editor or on the folio.

	The places are read from the project database, so the parts on
	folios not built count; they are worked out for the built folios,
	again each time the project changes. They are not saved.
*/
namespace DeviceXRefs
{
		/// One part of a device, as the database gives it
	struct Part
	{
		QUuid element;
		QUuid folio;
		int folio_index = 0;	///< 0 for the first folio
		QString folio_label;	///< what the title block calls the folio
		QString cell;			///< e.g. B4
		bool has_parts = false;	///< made of parts (its Parts tab)
	};

		/// What makes the symbols one device: the label, and the structure
		/// (plant and location) when it has one (Brandon, 2026-12-22): the
		/// same label in two structure boxes is two devices
	QString deviceKey(const QString &label, const QString &plant, const QString &location);
		/// The parts of every device of @p project with more than one,
		/// by deviceKey(), in the order of the folios
	QHash<QString, QList<Part>> devices(QETProject *project);
		/// Which of @p parts is the main one
	int mainOf(const QList<Part> &parts);
		/// @p part written with @p formula (the cross reference format of
		/// the project: %f folio number, %F folio text, %l row, %c column, %id folio number)
	QString placeText(const QString &formula, const Part &part);
		/// The places @p element shows: none when it is no part of a
		/// device with others. One with an article lists every other
		/// one, one without those with an article, or every other one
		/// when none has any (Brandon, 2026-12-18)
	QStringList placesFor(const QUuid &element, const QHash<QString, QList<Part>> &devices,
						  const QString &label, const QString &formula,
						  QList<QUuid> *targets = nullptr);

		/// Follow the changes of @p project to draw its references again
	void follow(QETProject *project);
		/// Work the references of the built folios of @p project out again, soon
	void scheduleRefresh(QETProject *project);
		/// Work them out now: a text of a symbol shows them with the
		/// information QETInformation::ELMT_DEVICE_XREF
	void refresh(QETProject *project);
}

#endif // DEVICEXREFS_H
