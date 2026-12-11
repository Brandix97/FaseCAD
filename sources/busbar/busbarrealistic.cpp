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
#include "busbarrealistic.h"

#include "busbars.h"
#include "../darkimagerendering.h"
#include "../diagram.h"
#include "../foliocontinuation.h"
#include "../partsdb/partsdatabase.h"
#include "../partsdb/partslinks.h"
#include "../qetgraphicsitem/ViewItem/qetgraphicstableitem.h"
#include "../qetgraphicsitem/element.h"
#include "../qetinformation.h"
#include "../qetproject.h"

#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QHash>
#include <QLocale>
#include <QPainter>

namespace {
	/// The layout, in folio units
const int column_width = 60;
const int label_width = 40;
const int title_height = 22;
const int bar_height = 10;
const int bar_gap = 6;
const int drop = 24;
const int text_line = 12;
const int text_lines = 4;
const int footer = 16;

	/// Columns of the summary query
enum Column {BusbarColumn = 0, PhaseColumn, DeviceColumn, TerminalColumn,
			 SectionColumn, FolioColumn};

QHash<QString, QString> s_part_texts;

	/// IEC 60445 colours of the phases; copper for any other
QColor phaseColor(const QString &phase)
{
	if (phase == QLatin1String("L1")) return QColor(0x8b, 0x45, 0x13);
	if (phase == QLatin1String("L2")) return QColor(0x20, 0x20, 0x20);
	if (phase == QLatin1String("L3")) return QColor(0x80, 0x80, 0x80);
	if (phase == QLatin1String("N")) return QColor(0x1e, 0x64, 0xc8);
	if (phase == QLatin1String("PE")) return QColor(0x2e, 0x8b, 0x3a);
	return QColor(0xb8, 0x73, 0x33);
}

const QColor copper(0xb8, 0x73, 0x33);

QString number(double value)
{
	return QLocale().toString(value, 'g', 6);
}
}

int BusbarRealistic::columnWidth() {return column_width;}
int BusbarRealistic::labelWidth() {return label_width;}

int BusbarRealistic::height()
{
	const int phases = Busbars::phases().size();
	return title_height + phases * (bar_height + bar_gap) + drop
			+ text_lines * text_line + footer;
}

int BusbarRealistic::columnsIn(int width)
{
	return std::max(1, (width - label_width) / column_width);
}

void BusbarRealistic::forget()
{
	s_part_texts.clear();
}

QString BusbarRealistic::partText(const QetGraphicsTableItem *table, const QString &busbar)
{
	Diagram *folio = table ? table->diagram() : nullptr;
	QETProject *project = folio ? folio->project() : nullptr;
	if (!project || busbar.isEmpty()) {
		return QString();
	}
	const QString cache_key = QString::number(quintptr(project)) + QLatin1Char('|') + busbar;
	const auto kept = s_part_texts.constFind(cache_key);
	if (kept != s_part_texts.constEnd()) {
		return *kept;
	}
	QString text;
	if (PartsDatabase::isEnabled()) {
			//The part of the busbar (Busbars::partInfo), else the part of
		//a tap of it on a built folio
		QList<PartsLinks::Link> links;
		const QPair<QString, QString> part = Busbars::busbarPart(project, busbar);
		if (!part.second.isEmpty()) {
			PartsLinks::Link link;
			link.manufacturer = part.first;
			link.order_number = part.second;
			links << link;
		}
		for (Diagram *diagram : project->folios()) {
			if (!diagram->isLoaded() || !links.isEmpty()) {
				continue;
			}
			for (QGraphicsItem *item : diagram->items()) {
				auto *element = qgraphicsitem_cast<Element *>(item);
				if (!element || !Busbars::isTap(element)) {
					continue;
				}
				const DiagramContext information = element->elementInformations();
				if (information.value(QETInformation::ELMT_LABEL).toString().trimmed() != busbar) {
					continue;
				}
				links = PartsLinks::decode(information.value(PartsLinks::infoKey()).toString());
				if (!links.isEmpty()) {
					break;
				}
			}
		}
		PartsDatabase database;
		if (!links.isEmpty() && database.open(PartsDatabase::path())) {
			for (const PartsLinks::Link &link : links) {
				const std::optional<Part> part = database.part(
							database.findPart(link.manufacturer, link.order_number));
				if (!part || (!part->bar_width && !part->bar_length)) {
					continue;
				}
				QStringList pieces;
				if (part->bar_width && part->bar_thickness) {
					pieces << QCoreApplication::translate("BusbarRealistic", "%1×%2 mm")
							  .arg(number(*part->bar_width), number(*part->bar_thickness));
				}
				if (part->bar_length) {
					pieces << QCoreApplication::translate("BusbarRealistic", "%1 mm")
							  .arg(number(*part->bar_length));
				}
				if (!part->current.trimmed().isEmpty()) {
					pieces << QCoreApplication::translate("BusbarRealistic", "%1 A")
							  .arg(part->current.trimmed());
				}
				text = pieces.join(QStringLiteral(" · "));
				break;
			}
		}
	}
	s_part_texts.insert(cache_key, text);
	return text;
}

void BusbarRealistic::paint(const QetGraphicsTableItem *table, QPainter *painter, const QRectF &rect)
{
	QAbstractItemModel *model = table ? table->model() : nullptr;
	painter->save();
	if (table && table->isSelected()) {
		QColor color(Qt::darkBlue);
		color.setAlpha(20);
		painter->fillRect(rect, color);
	}
	if (!model) {
		painter->restore();
		return;
	}
	const int first = table->previousTable() ? table->previousTable()->displayNRowOffset() : 0;
	const int count = table->displayedRowCount();

		//The phases drawn: the usual ones, then any other the rows have
	QStringList phases = Busbars::phases();
	for (int row = first ; row < first + count ; ++row) {
		const QString phase = model->index(row, PhaseColumn).data().toString().trimmed().toUpper();
		if (!phase.isEmpty() && !phases.contains(phase)) {
			phases << phase;
		}
	}
	const auto bar_y = [&phases](const QString &phase) {
		const int index = std::max(0, int(phases.indexOf(phase)));
		return qreal(title_height + index * (bar_height + bar_gap));
	};
	const qreal bars_bottom = title_height + phases.size() * (bar_height + bar_gap);

	QFont font = painter->font();
	font.setPointSizeF(7);
	painter->setFont(font);
	QPen pen(Qt::black);
	pen.setWidthF(0.7);
	painter->setPen(pen);

		//The names of the phases, at the left
	for (const QString &phase : std::as_const(phases)) {
		painter->drawText(QRectF(0, bar_y(phase), label_width - 4, bar_height),
						  Qt::AlignRight | Qt::AlignVCenter, phase);
	}

		//Busbar by busbar: the taps of one busbar follow each other
	int row = first;
	while (row < first + count) {
		const QString busbar = model->index(row, BusbarColumn).data().toString();
		int end = row;
		while (end < first + count
			   && model->index(end, BusbarColumn).data().toString() == busbar) {
			++end;
		}
		const qreal left = label_width + (row - first) * column_width;
		const qreal right = label_width + (end - first) * column_width;

			//Its name and part
		QString title = busbar;
		const QString part = partText(table, busbar);
		if (!part.isEmpty()) {
			title += QStringLiteral("   ") + part;
		}
		QFont bold = font;
		bold.setBold(true);
		painter->setFont(bold);
		painter->drawText(QRectF(left, 0, right - left, title_height - 4),
						  Qt::AlignLeft | Qt::AlignBottom, title);
		painter->setFont(font);

			//The bars and the colours of the phases, as they are in a
			//dark view
		const QRectF drawn(0, title_height, right, bars_bottom - title_height);
		DarkImageRendering::paintAsIs(painter, drawn, [&]() {
			for (const QString &phase : std::as_const(phases)) {
				const qreal y = bar_y(phase);
				const QRectF bar(left, y, right - left - 4, bar_height);
				painter->setPen(QPen(copper.darker(140), 0.7));
				painter->setBrush(copper);
				painter->drawRect(bar);
					//The colour of the phase at the start of the bar
				painter->setBrush(phaseColor(phase));
				painter->drawRect(QRectF(left, y, 8, bar_height));
				if (phase == QLatin1String("PE")) {
					painter->setPen(QPen(QColor(0xf2, 0xd2, 0x1b), 2));
					painter->drawLine(QPointF(left + 4, y + 1), QPointF(left + 4, y + bar_height - 1));
				}
			}
		});
		painter->setPen(pen);
		painter->setBrush(Qt::NoBrush);

			//Each tap: a dot on its phase and a line down to its texts
		for (int tap = row ; tap < end ; ++tap) {
			const qreal x = label_width + (tap - first) * column_width + column_width / 2.0;
			const QString phase = model->index(tap, PhaseColumn).data().toString().trimmed().toUpper();
			const qreal y = bar_y(phase) + bar_height / 2.0;
			painter->setBrush(Qt::black);
			painter->drawEllipse(QPointF(x, y), 2.5, 2.5);
			painter->setBrush(Qt::NoBrush);
			painter->drawLine(QPointF(x, y), QPointF(x, bars_bottom + drop));
			const QStringList texts {
				model->index(tap, DeviceColumn).data().toString(),
				model->index(tap, TerminalColumn).data().toString(),
				model->index(tap, SectionColumn).data().toString(),
				phase};
			for (int line = 0 ; line < texts.size() ; ++line) {
				painter->drawText(QRectF(x - column_width / 2.0 + 2,
										 bars_bottom + drop + line * text_line,
										 column_width - 4, text_line),
								  Qt::AlignHCenter | Qt::AlignVCenter, texts.at(line));
			}
		}
		row = end;
	}

		//Where it goes on and where it comes from
	const qreal footer_y = rect.bottom() - footer;
	if (table->previousTable() && table->previousTable()->diagram()) {
		painter->drawText(QRectF(0, footer_y, rect.width() / 2, footer),
						  Qt::AlignLeft | Qt::AlignVCenter,
						  FolioContinuation::comesFrom(table->previousTable()->diagram()));
	}
	if (table->nextTable() && table->nextTable()->diagram()) {
		painter->drawText(QRectF(rect.width() / 2, footer_y, rect.width() / 2, footer),
						  Qt::AlignRight | Qt::AlignVCenter,
						  FolioContinuation::continuesOn(table->nextTable()->diagram()));
	}
	painter->restore();
}
