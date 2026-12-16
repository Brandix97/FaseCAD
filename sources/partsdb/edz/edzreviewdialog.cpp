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
#include "edzreviewdialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

EdzReviewDialog::EdzReviewDialog(const PartsArchive::Content &content,
								 const QStringList &remarks,
								 const QList<QPair<QString, QString>> &categories,
								 const QString &source,
								 QWidget *parent) :
	QDialog(parent),
	m_content(content)
{
	setWindowTitle(tr("Import a part package"));
	auto *layout = new QVBoxLayout(this);

	auto *intro = new QLabel(tr("This part will be imported into the parts"
								" database from %1. Check its data and"
								" correct it if needed.").arg(source));
	intro->setWordWrap(true);
	layout->addWidget(intro);

	auto *middle = new QHBoxLayout();
	auto *form = new QFormLayout();
	const Part &part = content.part;
		//The fields in the order of the part form of the parts manager
	const QList<QPair<QString, QString Part::*>> fields = {
		{tr("Manufacturer"), &Part::manufacturer},
		{tr("Order number"), &Part::order_number},
		{tr("Article number"), &Part::designation},
		{tr("Internal number"), &Part::internal_reference},
		{tr("Supplier"), &Part::supplier},
		{tr("Supplier reference"), &Part::supplier_reference},
		{tr("GTIN / EAN"), &Part::gtin},
		{tr("Short description"), &Part::description},
		{tr("Description"), &Part::model},
		{QString(), nullptr},
		{tr("Device letter"), &Part::code_letter},
		{tr("Rated voltage"), &Part::voltage},
		{tr("Rated current"), &Part::current},
		{tr("Unity"), &Part::unit},
		{tr("Datasheet"), &Part::datasheet_url}
	};
	for (const auto &field : fields) {
		if (!field.second) {
			m_category = new QComboBox(this);
			m_category->setObjectName(QStringLiteral("category_cb"));
			m_category->setEditable(true);
			m_category->setInsertPolicy(QComboBox::NoInsert);
			for (const auto &category : categories) {
				m_category->addItem(category.first, category.second);
			}
			m_category->setCurrentIndex(-1);
			const int known = m_category->findData(part.category);
			if (known >= 0) {
				m_category->setCurrentIndex(known);
			} else {
				m_category->setEditText(part.category);
			}
			form->addRow(tr("Category"), m_category);
			continue;
		}
		auto *edit = new QLineEdit(part.*(field.second), this);
		edit->setMinimumWidth(320);
		form->addRow(field.first, edit);
		m_fields.append({field.second, edit});
	}
	middle->addLayout(form, 1);

	auto *side = new QVBoxLayout();
	for (const PartsArchive::File &file : content.files) {
		if (file.kind != PartFileKind::Image) continue;
		QPixmap pixmap;
		if (pixmap.loadFromData(file.content)) {
			auto *picture = new QLabel(this);
			picture->setPixmap(pixmap.scaled(200, 200, Qt::KeepAspectRatio,
											 Qt::SmoothTransformation));
			side->addWidget(picture);
		}
		break;
	}
	QStringList names;
	for (const PartsArchive::File &file : content.files) {
		names << file.name;
	}
	for (const PartsArchive::SymbolFile &symbol : content.symbols) {
		names << symbol.name;
	}
	auto *files = new QLabel(names.isEmpty() ? tr("No files")
											 : tr("Files:") + QLatin1Char('\n')
											   + names.join(QLatin1Char('\n')), this);
	files->setWordWrap(true);
	side->addWidget(files);
	side->addStretch();
	middle->addLayout(side);
	layout->addLayout(middle);

	if (!remarks.isEmpty()) {
		auto *notes = new QLabel(remarks.join(QLatin1Char('\n')), this);
		notes->setWordWrap(true);
		notes->setTextInteractionFlags(Qt::TextSelectableByMouse);
		layout->addWidget(notes);
	}

	auto *buttons = new QDialogButtonBox(this);
	QPushButton *import_pb = buttons->addButton(tr("Import"), QDialogButtonBox::AcceptRole);
	QPushButton *skip_pb = buttons->addButton(tr("Skip"), QDialogButtonBox::RejectRole);
	QPushButton *cancel_pb = buttons->addButton(tr("Cancel all"), QDialogButtonBox::DestructiveRole);
	import_pb->setDefault(true);
	connect(import_pb, &QPushButton::clicked, this, [this]() {
		m_answer = Answer::Import;
		accept();
	});
	connect(skip_pb, &QPushButton::clicked, this, [this]() {
		m_answer = Answer::Skip;
		reject();
	});
	connect(cancel_pb, &QPushButton::clicked, this, [this]() {
		m_answer = Answer::CancelAll;
		reject();
	});
	layout->addWidget(buttons);
}

PartsArchive::Content EdzReviewDialog::content() const
{
	PartsArchive::Content result = m_content;
	for (const Field &field : m_fields) {
		result.part.*(field.member) = field.edit->text().trimmed();
	}
		//A category of the list is kept by its path, a typed one as typed
	const int index = m_category->findText(m_category->currentText());
	result.part.category = index >= 0
			? m_category->itemData(index).toString()
			: m_category->currentText().trimmed();
	return result;
}
