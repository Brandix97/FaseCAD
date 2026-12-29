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
#ifndef ASSISTANTPARTS_H
#define ASSISTANTPARTS_H

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QUrl;
struct Part;

/**
	The real articles for the AI (Brandon, 2026-12-29): it looks for them in
	the parts database of the user and in the official catalog of
	fasecad.com, reads their technical data, and puts one of the catalog
	into the user's database so a symbol can be given it
	(qet.setElementPart()). The catalog asks for the user's account, as its
	window does. What is only the user's own -- supplier, prices, internal
	number, notes -- is never told.
*/
class AssistantParts : public QObject
{
	Q_OBJECT

	public:
		using Done = std::function<void(const QJsonObject &answer)>;

		explicit AssistantParts(QNetworkAccessManager *network, QObject *parent = nullptr);

			/// The tools, as the Messages API takes them
		static QJsonArray tools();
		static bool handles(const QString &tool);
			/// Run @p tool; @p done gets its answer, now or once the
			/// catalog has answered. One at a time
		void run(const QString &tool, const QJsonObject &input, const Done &done);
			/// Forget the one under way: its answer does not come
		void abort();

			/// What is told of @p part
		static QJsonObject described(const Part &part);

	signals:
			/// A part of the catalog is in the user's database now
		void added(const QString &name);

	private:
		QJsonObject searchMine(const QJsonObject &input) const;
		QJsonObject detailsMine(const QString &manufacturer, const QString &order_number) const;
		void askCatalog(const QUrl &url, const Done &done,
						const std::function<QJsonObject(const QByteArray &data)> &read);

		QNetworkAccessManager *m_network = nullptr;
		QPointer<QNetworkReply> m_reply;
};

#endif // ASSISTANTPARTS_H
