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
#include "terminalpartsdialog.h"

#include "partpickerdialog.h"
#include "partsdatabase.h"
#include "terminalparts.h"
#include "../terminals/faseterminal.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace
{
	QString cellId(const QString &row, const QString &code)
	{
		return row + QLatin1Char('|') + code;
	}

	QString shown(const PartsPlacement::Key &key)
	{
		return PartsDatabase::shownOrder(key.order_number);
	}
}

TerminalPartsDialog::TerminalPartsDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Default terminal blocks"));
	auto *layout = new QVBoxLayout(this);
	layout->addWidget(new QLabel(tr("The terminal block a terminal gets by itself, by its "
									"cross-section and its colour. Click a cell to change it."), this));

	const QStringList rows = TerminalParts::rows();
	const QStringList codes = TerminalParts::colours();
	m_table = new QTableWidget(int(rows.size()), int(codes.size()), this);
	m_table->setObjectName(QStringLiteral("terminal_parts_table"));
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->setSelectionMode(QAbstractItemView::SingleSelection);
	QStringList headers;
	for (const QString &code : codes) {
		QString name = code;
		for (const FaseTerminal::ColorChoice &choice : FaseTerminal::colorChoices())
			if (choice.code == code) name = choice.name;
		headers << name;
	}
	m_table->setHorizontalHeaderLabels(headers);
	QStringList row_names;
	for (const QString &row : rows) {
		if (row.endsWith(QLatin1Char('L')))
			row_names << tr("%n levels, 2.5 mm²", nullptr, row.left(row.size() - 1).toInt());
		else
			row_names << tr("%1 mm²").arg(QLocale().toString(row.toDouble()));
	}
	m_table->setVerticalHeaderLabels(row_names);
	for (int r = 0 ; r < rows.size() ; ++r)
	{
		for (int c = 0 ; c < codes.size() ; ++c)
		{
			auto *item = new QTableWidgetItem();
			if (!TerminalParts::colours(rows.at(r)).contains(codes.at(c))) {
					//No terminal of several levels in that colour
				item->setFlags(Qt::NoItemFlags);
			} else {
				item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
			}
			m_table->setItem(r, c, item);
			if (item->flags() != Qt::NoItemFlags)
				setPart(rows.at(r), codes.at(c), TerminalParts::defaultPart(rows.at(r), codes.at(c)));
		}
	}
	m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_table->setMinimumWidth(640);
	connect(m_table, &QTableWidget::cellClicked, this, &TerminalPartsDialog::chooseCell);
	layout->addWidget(m_table);

	auto *bracket_row = new QHBoxLayout();
	bracket_row->addWidget(new QLabel(tr("End bracket:"), this));
	m_bracket_shown = new QLineEdit(this);
	m_bracket_shown->setReadOnly(true);
	m_bracket_shown->setObjectName(QStringLiteral("end_bracket"));
	bracket_row->addWidget(m_bracket_shown, 1);
	auto *bracket_button = new QPushButton(tr("Choose..."), this);
	connect(bracket_button, &QPushButton::clicked, this, [this]() {
		PartsPlacement::Key key = m_bracket;
		if (pick(tr("The end bracket at the start of a row of terminal blocks"), &key))
			setEndBracket(key);
	});
	bracket_row->addWidget(bracket_button);
	layout->addLayout(bracket_row);
	setEndBracket(TerminalParts::endBracket());

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		save();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);
}

PartsPlacement::Key TerminalPartsDialog::part(const QString &row, const QString &code) const
{
	return m_parts.value(cellId(row, code));
}

void TerminalPartsDialog::setPart(const QString &row, const QString &code,
								  const PartsPlacement::Key &key)
{
	const int r = int(TerminalParts::rows().indexOf(row));
	const int c = int(TerminalParts::colours().indexOf(code));
	QTableWidgetItem *item = m_table->item(r, c);
	if (!item || item->flags() == Qt::NoItemFlags) return;
	m_parts.insert(cellId(row, code), key);
	item->setText(shown(key));
	item->setToolTip(QStringLiteral("%1 %2").arg(key.manufacturer, shown(key)).trimmed());
}

void TerminalPartsDialog::setEndBracket(const PartsPlacement::Key &key)
{
	m_bracket = key;
	m_bracket_shown->setText(QStringLiteral("%1 %2").arg(key.manufacturer, shown(key)).trimmed());
}

void TerminalPartsDialog::save()
{
	for (auto it = m_parts.cbegin() ; it != m_parts.cend() ; ++it) {
		const QStringList cell = it.key().split(QLatin1Char('|'));
		TerminalParts::setDefaultPart(cell.at(0), cell.at(1), it.value().manufacturer,
									  it.value().order_number);
	}
	TerminalParts::setEndBracket(m_bracket.manufacturer, m_bracket.order_number);
}

void TerminalPartsDialog::chooseCell(int row, int column)
{
	const QString r = TerminalParts::rows().value(row);
	const QString code = TerminalParts::colours().value(column);
	QTableWidgetItem *item = m_table->item(row, column);
	if (!item || item->flags() == Qt::NoItemFlags) return;
	PartsPlacement::Key key = part(r, code);
	if (pick(tr("The terminal block of %1, %2")
			 .arg(m_table->verticalHeaderItem(row)->text(),
				  m_table->horizontalHeaderItem(column)->text()), &key))
		setPart(r, code, key);
}

bool TerminalPartsDialog::pick(const QString &purpose, PartsPlacement::Key *key)
{
	PartsDatabase database;
	QString error;
	if (!PartsDatabase::isEnabled() || !database.open(PartsDatabase::path(), &error)) {
		QMessageBox::warning(this, windowTitle(), error.isEmpty()
							 ? tr("The parts database is not in use.") : error);
		return false;
	}
	PartPickerDialog picker(&database, this, purpose);
	if (picker.exec() != QDialog::Accepted) return false;
	const std::optional<Part> picked = picker.selectedPart();
	if (!picked) return false;
	key->manufacturer = picked->manufacturer;
	key->order_number = picked->order_number;
	return true;
}
