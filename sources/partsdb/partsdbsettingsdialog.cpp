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
#include "partsdbsettingsdialog.h"

#include "partsserverdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

PartsDbSettingsDialog::PartsDbSettingsDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Parts database settings"));
	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout();

	m_enabled = new QCheckBox(tr("Use a parts database"), this);
	m_enabled->setObjectName(QStringLiteral("parts_db_enabled"));
	m_enabled->setChecked(PartsDatabase::isEnabled());
	form->addRow(m_enabled);

	m_where = new QComboBox(this);
	m_where->setObjectName(QStringLiteral("parts_db_where"));
	m_where->addItem(tr("In a database file"), false);
	m_where->addItem(tr("On a PostgreSQL server"), true);
	m_where->setToolTip(tr("A server keeps the parts for several computers at once, "
						   "each reading and writing them"));
	m_where->setCurrentIndex(PartsDatabase::useServer() ? 1 : 0);
	form->addRow(tr("Where:"), m_where);

	m_path = new QLineEdit(this);
	m_path->setObjectName(QStringLiteral("parts_db_path"));
	m_path->setText(QDir::toNativeSeparators(PartsDatabase::configuredPath()));
	m_path->setPlaceholderText(
		tr("This computer (%1)").arg(QDir::toNativeSeparators(PartsDatabase::defaultPath())));
	m_browse = new QPushButton(tr("Browse..."), this);
	auto *file_row = new QHBoxLayout();
	file_row->addWidget(m_path, 1);
	file_row->addWidget(m_browse);
	form->addRow(tr("File:"), file_row);
	connect(m_browse, &QPushButton::clicked, this, [this]() {
			//An existing file or a new one: a shared database may not
			//exist yet, the first one to use it creates it
		const QString path = QFileDialog::getSaveFileName(
			this, tr("Parts database"),
			m_path->text().isEmpty() ? PartsDatabase::defaultPath() : m_path->text(),
			tr("Parts databases (*.sqlite *.db)"), nullptr,
			QFileDialog::DontConfirmOverwrite);
		if (!path.isEmpty())
			m_path->setText(QDir::toNativeSeparators(path));
	});

	m_server = PartsDatabase::configuredServer();
	m_server_pb = new QPushButton(tr("Server..."), this);
	m_server_pb->setObjectName(QStringLiteral("parts_db_server"));
	m_server_pb->setToolTip(tr("Where the server is, who connects, and a test of the connection"));
	form->addRow(tr("Server:"), m_server_pb);
	connect(m_server_pb, &QPushButton::clicked, this, [this]() {
		PartsServerDialog dialog(this);
		dialog.setServer(m_server);
		dialog.setSourceFile(QDir::fromNativeSeparators(m_path->text().trimmed()));
		if (dialog.exec() == QDialog::Accepted)
			m_server = dialog.server();
	});
	layout->addLayout(form);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		save();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);

	connect(m_where, qOverload<int>(&QComboBox::currentIndexChanged),
			this, &PartsDbSettingsDialog::whereChanged);
	connect(m_enabled, &QCheckBox::toggled, this, &PartsDbSettingsDialog::whereChanged);
	whereChanged();
	resize(560, sizeHint().height());
}

void PartsDbSettingsDialog::whereChanged()
{
	const bool on = m_enabled->isChecked();
	const bool server = m_where->currentData().toBool();
	m_where->setEnabled(on);
	m_path->setEnabled(on && !server);
	m_browse->setEnabled(on && !server);
	m_server_pb->setEnabled(on && server);
}

void PartsDbSettingsDialog::save()
{
	PartsDatabase::setEnabled(m_enabled->isChecked());
	PartsDatabase::setConfiguredPath(QDir::fromNativeSeparators(m_path->text().trimmed()));
	PartsDatabase::setUseServer(m_where->currentData().toBool());
	if (m_server.isValid())
		PartsDatabase::setConfiguredServer(m_server);
}
