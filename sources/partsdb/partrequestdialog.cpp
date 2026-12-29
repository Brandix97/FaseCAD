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
#include "partrequestdialog.h"

#include "../utils/fasecadservices.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

PartRequestDialog::PartRequestDialog(const QString &manufacturer, const QString &article,
									 QWidget *parent) :
	QDialog(parent)
{
	setObjectName(QStringLiteral("part_request_dialog"));
	setWindowTitle(tr("Request a device"));
	resize(520, 340);
	auto *layout = new QVBoxLayout(this);
	auto *intro = new QLabel(tr("Tell the FaseCAD team which device is missing from the official "
								"catalog. They get your request by email."), this);
	intro->setWordWrap(true);
	layout->addWidget(intro);

	auto *form = new QFormLayout();
	m_manufacturer = new QLineEdit(manufacturer, this);
	m_manufacturer->setObjectName(QStringLiteral("request_manufacturer"));
	m_manufacturer->setMaxLength(80);
	form->addRow(tr("Manufacturer:"), m_manufacturer);
	m_article = new QLineEdit(article, this);
	m_article->setObjectName(QStringLiteral("request_article"));
	m_article->setMaxLength(100);
	form->addRow(tr("Order number:"), m_article);
	m_link = new QLineEdit(this);
	m_link->setObjectName(QStringLiteral("request_link"));
	m_link->setMaxLength(500);
	m_link->setPlaceholderText(tr("The page or the data sheet of the device (optional)"));
	form->addRow(tr("Link:"), m_link);
	m_comments = new QPlainTextEdit(this);
	m_comments->setObjectName(QStringLiteral("request_comments"));
	m_comments->setPlaceholderText(tr("Anything else that helps (optional)"));
	m_comments->setTabChangesFocus(true);
	form->addRow(tr("Comments:"), m_comments);
	layout->addLayout(form, 1);

	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("request_status"));
	m_status->setWordWrap(true);
	layout->addWidget(m_status);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
	m_send = buttons->addButton(tr("Send"), QDialogButtonBox::AcceptRole);
	m_send->setObjectName(QStringLiteral("request_send_pb"));
	layout->addWidget(buttons);

	auto enable = [this]() {m_send->setEnabled(isComplete() && !m_sending);};
	connect(m_manufacturer, &QLineEdit::textChanged, this, enable);
	connect(m_article, &QLineEdit::textChanged, this, enable);
	connect(buttons, &QDialogButtonBox::accepted, this, &PartRequestDialog::send);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(FaseCadServices::instance(), &FaseCadServices::sent, this,
			[this, enable](bool ok, const QString &message) {
		if (!m_sending) return;
		m_sending = false;
		enable();
		if (ok) {
			emit requested();
			accept();
		} else {
			m_status->setText(message);
		}
	});
	enable();
	(manufacturer.isEmpty() ? m_manufacturer : article.isEmpty() ? m_article : m_link)->setFocus();
}

bool PartRequestDialog::isComplete() const
{
	return !m_manufacturer->text().trimmed().isEmpty() && !m_article->text().trimmed().isEmpty();
}

void PartRequestDialog::send()
{
	if (m_sending || !isComplete()) return;
	m_sending = true;
	m_send->setEnabled(false);
	m_status->setText(tr("Sending..."));
	const QString manufacturer = m_manufacturer->text().trimmed();
	const QString article = m_article->text().trimmed();
		//Read by the FaseCAD team, so not in the language of the user
	QStringList text{QStringLiteral("Manufacturer: ") + manufacturer,
					 QStringLiteral("Order number: ") + article};
	const QString link = m_link->text().trimmed();
	if (!link.isEmpty()) text << QStringLiteral("Link: ") + link;
	const QString comments = m_comments->toPlainText().trimmed();
	if (!comments.isEmpty()) text << QStringLiteral("Comments: ") + comments;
	FaseCadServices::instance()->send(FaseCadServices::Kind::Device,
									  manufacturer + QLatin1Char(' ') + article,
									  text.join(QLatin1Char('\n')));
}
