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
#ifndef PARTPREVIEW_H
#define PARTPREVIEW_H

#include "partsdatabase.h"

#include <QFrame>
#include <QIcon>
#include <QPainterPath>
#include <QPixmap>
#include <QWidget>

#include <functional>

class Cabinet3dView;
class QLabel;
class QStackedLayout;
class QToolButton;

/**
	A picture or a drawing as large as it fits, on white
*/
class PartPicture : public QWidget
{
	Q_OBJECT

	public:
		explicit PartPicture(QWidget *parent = nullptr);
		void setPixmap(const QPixmap &pixmap);
		void setPath(const QPainterPath &path);
		void setMessage(const QString &message);
		QPixmap pixmap() const {return m_pixmap;}
		QPainterPath path() const {return m_path;}

	protected:
		void paintEvent(QPaintEvent *event) override;

	private:
		QPixmap m_pixmap;
		QPainterPath m_path;
		QString m_message;
};

/**
	@brief The PartPreview class shows the image, the DXF drawing, the 3D
	model and the symbol of the part picked in the parts manager, side by
	side (Brandon, 2026-12-02). Several files of one kind are gone through
	with the arrows; a double click shows one larger.
*/
class PartPreview : public QWidget
{
	Q_OBJECT

	public:
		enum Kind { Image, Dxf, Step, Symbol, KindCount };

		explicit PartPreview(QWidget *parent = nullptr);
			/// @p describe : the icon of a symbol, from its location
		void setPart(PartsDatabase *database, const Part &part,
					 std::function<QPair<QIcon, QString>(const QString &)> describe);
		void clear();
			/// What a tile shows: "image", "dxf", "step", "symbol" or the
			/// message of an empty one
		PartPicture *picture(Kind kind) const {return m_tiles[kind].picture;}

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
		struct Tile
		{
			QWidget *frame = nullptr;
			QLabel *title = nullptr;
			QToolButton *back = nullptr;
			QToolButton *forth = nullptr;
			QStackedLayout *stack = nullptr;
			PartPicture *picture = nullptr;
			QList<qint64> files;
			QStringList symbols;
			int index = 0;
			int count() const {return int(files.isEmpty() ? symbols.size() : files.size());}
		};
		void show(Kind kind);
		void showStep(const QByteArray &step);
		void showLarge(Kind kind);
		QString titleOf(Kind kind) const;
		static QString emptyText(Kind kind);

		Tile m_tiles[KindCount];
		PartsDatabase *m_database = nullptr;
		Part m_part;
		std::function<QPair<QIcon, QString>(const QString &)> m_describe;
		Cabinet3dView *m_view = nullptr;
		QByteArray m_step;
		QString m_pose;
			/// Which part a model read in the background is for
		int m_turn = 0;
};

#endif // PARTPREVIEW_H
