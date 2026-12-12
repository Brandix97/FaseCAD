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
#include "terminalfunctions.h"

#include "../diagram.h"
#include "../dataBase/projectdatabase.h"
#include "../qetproject.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/functiontextitem.h"

#include <QHash>
#include <QPair>
#include <QPointer>

#include <cmath>
#include <limits>

namespace {
	//The functions found, with where the terminal stood: kept until a
	//function text, the languages or the database change
QHash<const Element *, QPair<QPointF, QString>> &cache()
{
	static QHash<const Element *, QPair<QPointF, QString>> found;
	return found;
}
}

TerminalFunctionsNotifier *TerminalFunctions::notifier()
{
	static TerminalFunctionsNotifier one;
	return &one;
}

void TerminalFunctionsNotifier::invalidate()
{
	if (!cache().isEmpty()) {
		cache().clear();
	}
	emit changed();
}

static QString findFunction(const Element *terminal_element);

QString TerminalFunctions::functionOf(const Element *terminal_element)
{
	if (!terminal_element || !terminal_element->diagram()) {
		return notFound();
	}
		//A change of the database of its project forgets what was found
	if (QETProject *project = terminal_element->diagram()->project()) {
		QObject::connect(project->dataBase(), &projectDataBase::dataBaseUpdated,
						 notifier(), &TerminalFunctionsNotifier::invalidate,
						 Qt::UniqueConnection);
	}
	const QPointF at = terminal_element->scenePos();
	const auto known = cache().constFind(terminal_element);
	if (known != cache().constEnd() && known->first == at) {
		return known->second;
	}
	const QString function = findFunction(terminal_element);
	cache().insert(terminal_element, qMakePair(at, function));
	return function;
}

	//The function of @p terminal_element, worked out (functionOf()): a
	//function text applies from where it starts, to its right, up to where
	//the next one starts (Brandon, 2026-12-12). So the function of a
	//terminal is the text on its folio that starts nearest to its left; of
	//two starting at the same place, the one nearer in height.
static QString findFunction(const Element *terminal_element)
{
	const QRectF terminal_rect = terminal_element->mapRectToScene(
				terminal_element->drawingRect());
	const QPointF at = terminal_rect.center();

	const FunctionTextItem *found = nullptr;
	qreal found_start = -std::numeric_limits<qreal>::max();
	qreal found_height = std::numeric_limits<qreal>::max();
	for (QGraphicsItem *item : terminal_element->diagram()->items()) {
		const auto *text = dynamic_cast<const FunctionTextItem *>(item);
		if (!text || !text->isVisible()) {
			continue;
		}
		const QRectF band = text->sceneBoundingRect();
		if (band.left() > at.x()) {
			continue;
		}
		const qreal height = qMax<qreal>(0, qMax(band.top() - at.y(),
												 at.y() - band.bottom()));
		if (band.left() > found_start
			|| (qFuzzyCompare(band.left(), found_start) && height < found_height)) {
			found = text;
			found_start = band.left();
			found_height = height;
		}
	}
	if (!found) {
		return TerminalFunctions::notFound();
	}
	const QString shown = found->shownText().trimmed();
	return shown.isEmpty() ? TerminalFunctions::notFound() : shown;
}

QString TerminalFunctions::notFound()
{
	return tr("NOT FOUND FUNCTION");
}

QStringList TerminalFunctions::withRepeats(const QStringList &functions)
{
	QStringList written;
	for (int i = 0; i < functions.size(); ++i) {
		const QString &function = functions.at(i);
		written << (i > 0 && !function.isEmpty() && function == functions.at(i - 1)
					? QStringLiteral("=") : function);
	}
	return written;
}
