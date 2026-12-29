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
#ifndef PARTSCATALOGDIALOG_H
#define PARTSCATALOGDIALOG_H

#include <QDialog>
#include <QHash>
#include <QJsonObject>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QUrl>

#include <functional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;
class QTableWidget;
class QTimer;
class QStackedWidget;
class QTreeWidget;
class PartsManagerDialog;
struct Part;
class SearchComboBox;

/**
	The official parts catalog of FaseCAD (Brandon, 2026-11-25): the parts
	fasecad.com offers (catalogo.php), searched by text and category, each
	with its photo, put into the user's parts database as a .faspart is.
	The fasecad.com account of the user (FaseCadAccount) goes with each
	request: the server asks for it, and for FaseCAD Pro, to search, to
	show the photos and to download a part (Brandon, 2026-12-24), and says
	why when it refuses. The photos are kept in a disk cache.

	An administrator of fasecad.com (the server says so with each list)
	also uploads parts, changes their data and removes them.
*/
class PartsCatalogDialog : public QDialog
{
	Q_OBJECT

	public:
		explicit PartsCatalogDialog(QWidget *parent = nullptr);

			/// The address of the catalog (fixed for the user; the tests
			/// change it)
		static QUrl serverUrl();
		static void setServerUrl(const QUrl &url);
			/// The icon of the catalog. Waiting for its own: a mark
		static QIcon icon();

			/// Ask the server for the parts matching what is written
		void search(int page = 1);
			/// Put the parts of the rows selected into the parts database
		void addSelected();

			/// The parts listed, as the server gave them
		QList<QJsonObject> listed() const {return m_listed;}
		bool isBusy() const {return m_busy > 0;}
		QString status() const;
			/// The server lets this account change the catalog
		bool isAdmin() const {return m_admin;}

			/// Administrators: send these .faspart files to the catalog.
			/// A part with the same manufacturer and order number is
			/// replaced there
		void upload(const QStringList &paths);
			/// Administrators: the same with these parts of the parts
			/// database in use. What is only the user's own (internal
			/// number, supplier, price) stays out
		void uploadParts(const QList<qint64> &ids);
			/// Administrators: the part of the row selected in the form of
			/// the parts manager (PartsManagerDialog::editArchive())
		void editSelected();
			/// Administrators: take the parts of the rows selected out of
			/// the catalog, once askRemove() agrees
		void removeSelected();

			/// Ask the FaseCAD team for a device the catalog has not
		void requestDevice();

			/// The question asked before removing @p names from the
			/// catalog; true to remove them. The tests change it
		static std::function<bool(QWidget *, const QStringList &)> askRemove;

			/// Put @p faspart, as the server gave it, into the parts
			/// database in use: 1 when it is there now, 0 when it was
			/// already and @p replace is not asked, -1 with @p error.
			/// @p stored gets the data of the part
		static int store(const QByteArray &faspart, bool replace, QString *error, Part *stored = nullptr);

	public slots:
		void reject() override;

	signals:
			/// A list came, a part was added: for whoever waits on it
		void listShown();
		void partsAdded(int count);
			/// An administrator's change is over (upload, data, removal)
		void catalogChanged(bool ok);

	private:
		void showList(const QByteArray &data);
		void showRefusal(QNetworkReply *reply);
		QString refusal(QNetworkReply *reply, const QString &name = QString());
			/// Why the catalog cannot be used, said instead of it
		enum class Gate {
			SignIn,		///< no account signed in
			Wrong,		///< the user or the password is not good
			Closed,		///< the account was opened on another computer
			NoPro		///< signed in, without FaseCAD Pro
		};
		QWidget *makeGate();
		void showGate(Gate gate);
		void showCatalog();
		void enter();
		void fillCategories(const QStringList &catalog, bool only_used, const QStringList &used);
		void askPhoto(int row, const QString &id);
		void signIn();
		void showAccount();
		void showAdmin(bool admin);
			/// A part to upload: how it is called, and its .faspart, read
			/// when its turn comes (empty with the error set)
		struct Upload {
			QString name;
			std::function<QByteArray(QString *error)> read;
		};
		void send(const QList<Upload> &uploads);
		void chooseUploads();
		void chooseUploadParts();
			/// @p faspart in place of the part @p id of the catalog
		void saveEdited(const QString &id, const QByteArray &faspart,
						const std::function<void(const QString &error)> &done);
		QNetworkReply *get(const QUrl &url, bool cached = false);
		QNetworkReply *post(const QUrl &url, const QByteArray &body, const QByteArray &type);
		QUrl urlFor(const QString &query) const;
		QStringList selectedNames() const;

		QNetworkAccessManager *m_network = nullptr;
		QLineEdit *m_search = nullptr;
		SearchComboBox *m_manufacturer = nullptr;
			/// The part being edited, if any
		QPointer<PartsManagerDialog> m_editor;
		QTreeWidget *m_category = nullptr;
			/// The categories the user has collapsed
		QSet<QString> m_closed;
			/// The categories which come with FaseCAD (path, icon)
		QList<QPair<QString, QByteArray>> m_defaults;
			/// Each category of the catalog, as the parts database of the
			/// user calls it, and as it is shown
		QHash<QString, QString> m_called;
		QHash<QString, QString> m_labels;
		QTableWidget *m_table = nullptr;
		QPushButton *m_add = nullptr;
		QPushButton *m_previous = nullptr;
		QPushButton *m_next = nullptr;
		QLabel *m_status = nullptr;
		QPushButton *m_account = nullptr;
			/// The catalog, or the sign-in screen in its place
		QStackedWidget *m_stack = nullptr;
		QWidget *m_catalog = nullptr;
		QWidget *m_gate = nullptr;
		QWidget *m_gate_form = nullptr;
		QLabel *m_gate_title = nullptr;
		QLabel *m_gate_text = nullptr;
		QLabel *m_gate_error = nullptr;
		QLineEdit *m_user = nullptr;
		QLineEdit *m_password = nullptr;
		QPushButton *m_enter = nullptr;
		QPushButton *m_subscribe = nullptr;
		QPushButton *m_other_account = nullptr;
		QCheckBox *m_replace = nullptr;
		QPushButton *m_request = nullptr;
		QWidget *m_admin_bar = nullptr;
		QPushButton *m_upload = nullptr;
		QPushButton *m_edit = nullptr;
		QPushButton *m_remove = nullptr;
		QTimer *m_typing = nullptr;
		QList<QJsonObject> m_listed;
		QHash<QString, QPixmap> m_photos;
		int m_page = 1;
		int m_pages = 1;
		int m_busy = 0;
		bool m_admin = false;
};

#endif // PARTSCATALOGDIALOG_H
