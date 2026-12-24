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
#ifndef PARTSDEFAULTS_H
#define PARTSDEFAULTS_H

#include <QString>

class PartsDatabase;

/**
	What every user has in the parts database from the start (Brandon,
	2026-12-02): the categories with their icons, and an enclosure to try
	the cabinet with. Added once: what the user removes stays removed.
*/
namespace PartsDefaults
{
		/// At the start of the program: the parts database put in use
		/// unless the user has chosen, and filled
	void atStart();
		/// Whether category @p path of @p database comes with FaseCAD:
		/// it has the icon of one of the categories made here, whatever
		/// its name; those are not removed (Brandon, 2026-12-18)
	bool isBuiltinCategory(const PartsDatabase &database, const QString &path);
		/// The categories @p database has not, in the language in use
	void addCategories(PartsDatabase &database);
		/// The names of those categories in the languages of FaseCAD, for
		/// the categories with their icons; what is translated stays.
		/// False when @p folder has none of the languages, or @p database
		/// none of the categories
	bool translateCategories(PartsDatabase &database, const QString &folder);
		/// The subcategories of the circuit breakers, by their poles,
		/// under the category with the circuit breaker icon
	void addSubcategories(PartsDatabase &database);
		/// CPU, inputs, outputs and others under the PLC (2026-12-18)
	void addPlcKinds(PartsDatabase &database);
		/// The most usual kinds of sensor under the sensors (2026-12-22)
	void addSensorKinds(PartsDatabase &database);
		/// Those subcategories still under their English names, renamed
		/// into the language of FaseCAD (2026-12-22)
	void translateSubcategories(PartsDatabase &database);
		/// The generic example parts (Brandon, 2026-12-12), those
		/// @p database has not: one or two in each category
		/// @p only: just those whose category icon starts with it
	void addExampleParts(PartsDatabase &database, const QString &only = QString());
		/// The terminal blocks (Brandon, 2026-12-14): under the terminal
		/// blocks, a subcategory for each section from 2.5 to 16 mm²
		/// in six colours; under the 2.5 mm² one a category for 2, 3
		/// and 4 levels, grey only; and an end bracket
	void addTerminalBlocks(PartsDatabase &database);
		/// In a database which has them already: the drawn files of the
		/// terminal blocks in place of those made of their measures, and
		/// the colours they had not (Brandon, 2026-12-14)
	void updateTerminalBlocks(PartsDatabase &database);
		/// How the models of the terminal blocks stand: their axes as
		/// they are, 5 mm into the plate, over the rail (StepPose)
	QString terminalPose();
		/// That pose on the models of the terminal blocks of @p database
		/// which have none: one set by hand stays
	void poseTerminalBlocks(PartsDatabase &database);
		/// In a database made before 2026-12-16: the categories of terminal
		/// blocks of several levels moved under the 2.5 mm² one, and the
		/// blue and green-yellow ones FaseCAD put removed, unless changed
	void moveLevelTerminalBlocks(PartsDatabase &database);
		/// The enclosure of 1000 x 1000 x 300 mm with its plate; false
		/// when its model cannot be made
	bool addEnclosure(PartsDatabase &database);
}

#endif // PARTSDEFAULTS_H
