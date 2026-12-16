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
#ifndef EDZREVIEWDIALOG_H
#define EDZREVIEWDIALOG_H

#include "../partsarchive.h"

#include <QDialog>
#include <QList>
#include <QPair>
#include <QString>

class QComboBox;
class QLineEdit;

/**
	@brief The EdzReviewDialog class
	Shows the data of a part read from a manufacturer's part package
	(.edz) before it is imported into the parts database: the user checks
	and corrects it, then imports it, skips it or stops importing.
*/
class EdzReviewDialog : public QDialog
{
		Q_OBJECT

	public:
		enum class Answer {Import, Skip, CancelAll};

		EdzReviewDialog(const PartsArchive::Content &content,
						const QStringList &remarks,
						const QList<QPair<QString, QString>> &categories,
						const QString &source,
						QWidget *parent = nullptr);

			/// What the user chose
		Answer answer() const { return m_answer; }
			/// The part as the user left it
		PartsArchive::Content content() const;

	private:
		struct Field {
			QString Part::*member;
			QLineEdit *edit;
		};

		PartsArchive::Content m_content;
		QList<Field> m_fields;
		QComboBox *m_category = nullptr;
		Answer m_answer = Answer::Skip;
};

#endif // EDZREVIEWDIALOG_H
