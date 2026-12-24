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
#include "partscatalogdialog.h"

#include "partcategories.h"
#include "partpickerdialog.h"
#include "partsarchive.h"
#include "partsdatabase.h"
#include "partsdefaults.h"
#include "partsmanagerdialog.h"
#include "partssymbolfiles.h"
#include "../ui/accountbuttons.h"
#include "../ui/searchcombobox.h"
#include "../utils/fasecadaccount.h"
#include "../utils/fasecadservices.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QUrlQuery>
#include <QVBoxLayout>

#include <memory>

namespace {
	const QString url_key = QStringLiteral("parts-catalog/url");
	const QString default_url = QStringLiteral("https://api.fasecad.com/catalogo.php");
	constexpr int photo_side = 40;
		///The category of an item of the tree, empty for all of them
	constexpr int path_role = Qt::UserRole;
	constexpr qint64 photo_cache_size = 50 * 1024 * 1024;
	enum Column { Photo, Manufacturer, OrderNumber, Description, Category, Columns };
	const QString pro_url = QStringLiteral("https://my.fasecad.com");

		/// A part of the catalog in the messages: manufacturer and order
		/// number
	QString nameOf(const QJsonObject &part)
	{
		return QStringLiteral("%1 %2").arg(part.value(QStringLiteral("manufacturer")).toString(),
										   part.value(QStringLiteral("order_number")).toString()).trimmed();
	}
}

namespace {
		///What a filter asks, for a QUrlQuery: it leaves "+" and "&" as they
		///are, and the server reads them as a space and as another filter
	QString asked(const QString &text)
	{
		return QString::fromLatin1(QUrl::toPercentEncoding(text));
	}
}

std::function<bool(QWidget *, const QStringList &)> PartsCatalogDialog::askRemove =
	[](QWidget *parent, const QStringList &names) {
		return QMessageBox::question(parent, tr("Remove from the catalog"),
									 tr("Remove %n part(s) from the official catalog?", "", int(names.size()))
									 + QStringLiteral("\n\n") + names.join(QLatin1Char('\n'))
									 + QStringLiteral("\n\n")
									 + tr("Every user stops seeing them. The server keeps them in its "
										  "bin, from where they can be put back."))
				== QMessageBox::Yes;
	};

QUrl PartsCatalogDialog::serverUrl()
{
	QSettings settings;
	return QUrl(settings.value(url_key, default_url).toString());
}

void PartsCatalogDialog::setServerUrl(const QUrl &url)
{
	QSettings settings;
	if (url.isEmpty() || url.toString() == default_url)
		settings.remove(url_key);
	else
		settings.setValue(url_key, url.toString());
}

QIcon PartsCatalogDialog::icon()
{
		//A mark till the catalog has an icon of its own
	QPixmap pixmap(32, 32);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(QPen(QColor(250, 19, 12), 2, Qt::DashLine));
	painter.setBrush(Qt::NoBrush);
	painter.drawRoundedRect(QRectF(3, 3, 26, 26), 5, 5);
	QFont font = painter.font();
	font.setPixelSize(12);
	font.setBold(true);
	painter.setFont(font);
	painter.setPen(QColor(250, 19, 12));
	painter.drawText(QRectF(3, 3, 26, 26), Qt::AlignCenter, QStringLiteral("FC"));
	painter.end();
	return QIcon(pixmap);
}

PartsCatalogDialog::PartsCatalogDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Official FaseCAD parts catalog"));
	setWindowIcon(icon());
	m_network = new QNetworkAccessManager(this);
		//The photos, kept from one opening to the next
	auto *cache = new QNetworkDiskCache(m_network);
	cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
							 + QStringLiteral("/parts-catalog"));
	cache->setMaximumCacheSize(photo_cache_size);
	m_network->setCache(cache);

	auto *root = new QVBoxLayout(this);
	m_stack = new QStackedWidget(this);
	m_catalog = new QWidget(m_stack);
	m_stack->addWidget(m_catalog);
	m_gate = makeGate();
	m_stack->addWidget(m_gate);
	root->addWidget(m_stack, 1);

	auto *layout = new QVBoxLayout(m_catalog);
	layout->setContentsMargins(0, 0, 0, 0);
		//Each filter under its name: the maker and the article
	auto *filters = new QGridLayout();
	m_manufacturer = new SearchComboBox(this);
	m_manufacturer->setObjectName(QStringLiteral("catalog_manufacturer"));
	m_manufacturer->addItem(tr("Every manufacturer"), QString());
	m_manufacturer->setMinimumWidth(220);
	m_manufacturer->setSearchPlaceholder(tr("Search a manufacturer"));
	m_search = new QLineEdit(this);
	m_search->setObjectName(QStringLiteral("catalog_search"));
	m_search->setPlaceholderText(tr("Order number, article number, description..."));
	m_search->setClearButtonEnabled(true);
	m_account = new QPushButton(this);
	m_account->setObjectName(QStringLiteral("catalog_account_pb"));
	showAccount();
	auto *clear = new QPushButton(tr("Clear filters"), this);
	clear->setObjectName(QStringLiteral("catalog_clear_pb"));
	clear->setAutoDefault(false);
	const auto filter = [this, filters](int column, const QString &name, QWidget *widget) {
		auto *label = new QLabel(name, this);
		label->setBuddy(widget);
		filters->addWidget(label, 0, column);
		filters->addWidget(widget, 1, column);
	};
	filter(0, tr("Manufacturer"), m_manufacturer);
	filter(1, tr("Article"), m_search);
	filters->addWidget(clear, 1, 2);
	filters->addWidget(m_account, 1, 3);
	filters->setColumnStretch(1, 1);
	layout->addLayout(filters);

		//The categories on the left, as in the parts manager
	auto *splitter = new QSplitter(Qt::Horizontal, this);
	m_category = new QTreeWidget(splitter);
	m_category->setObjectName(QStringLiteral("catalog_category"));
	m_category->setHeaderHidden(true);
	fillCategories({}, false, {});
	m_table = new QTableWidget(0, Columns, splitter);
	m_table->setObjectName(QStringLiteral("catalog_table"));
	m_table->setHorizontalHeaderLabels({QString(), tr("Manufacturer"), tr("Order number"),
										tr("Description"), tr("Category")});
	m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
	m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
	m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_table->verticalHeader()->hide();
	m_table->verticalHeader()->setDefaultSectionSize(photo_side + 4);
	m_table->setIconSize(QSize(photo_side, photo_side));
	m_table->horizontalHeader()->setSectionResizeMode(Description, QHeaderView::Stretch);
	m_table->setColumnWidth(Photo, photo_side + 8);
	splitter->setStretchFactor(0, 0);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({260, 800});
	splitter->setChildrenCollapsible(false);
	layout->addWidget(splitter, 1);

	auto *pages = new QHBoxLayout();
	m_previous = new QPushButton(tr("< Previous"), this);
	m_next = new QPushButton(tr("Next >"), this);
	m_status = new QLabel(this);
	m_status->setObjectName(QStringLiteral("catalog_status"));
	m_status->setWordWrap(true);
	m_status->setOpenExternalLinks(true);
	pages->addWidget(m_previous);
	pages->addWidget(m_next);
	pages->addWidget(m_status, 1);
	layout->addLayout(pages);

		//What an administrator of fasecad.com does to the catalog
	m_admin_bar = new QWidget(this);
	m_admin_bar->setObjectName(QStringLiteral("catalog_admin"));
	auto *admin = new QHBoxLayout(m_admin_bar);
	admin->setContentsMargins(0, 0, 0, 0);
	m_upload = new QPushButton(tr("Upload parts..."), m_admin_bar);
	m_upload->setObjectName(QStringLiteral("catalog_upload_pb"));
	m_upload->setToolTip(tr("Send parts to the official catalog. "
							"A part with the same manufacturer and order number is replaced."));
	auto *sources = new QMenu(m_upload);
	QAction *from_database = sources->addAction(tr("From my parts database..."));
	from_database->setObjectName(QStringLiteral("catalog_upload_database"));
	QAction *from_files = sources->addAction(tr("From .faspart files..."));
	from_files->setObjectName(QStringLiteral("catalog_upload_files"));
	m_upload->setMenu(sources);
	m_edit = new QPushButton(tr("Edit data..."), m_admin_bar);
	m_edit->setObjectName(QStringLiteral("catalog_edit_pb"));
	m_remove = new QPushButton(tr("Remove from the catalog"), m_admin_bar);
	m_remove->setObjectName(QStringLiteral("catalog_remove_pb"));
	admin->addWidget(new QLabel(tr("Administrator:"), m_admin_bar));
	admin->addWidget(m_upload);
	admin->addWidget(m_edit);
	admin->addWidget(m_remove);
	admin->addStretch();
	layout->addWidget(m_admin_bar);
	showAdmin(false);

	m_replace = new QCheckBox(tr("Replace the parts my database has already"), this);
	m_replace->setObjectName(QStringLiteral("catalog_replace"));
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_add = buttons->addButton(tr("Add to my parts database"), QDialogButtonBox::ActionRole);
	m_add->setObjectName(QStringLiteral("catalog_add_pb"));
	m_add->setEnabled(false);
	auto *bottom = new QHBoxLayout();
	bottom->addWidget(m_replace);
	bottom->addStretch();
	bottom->addWidget(buttons);
	root->addLayout(bottom);

	m_typing = new QTimer(this);
	m_typing->setSingleShot(true);
	m_typing->setInterval(400);
	connect(m_typing, &QTimer::timeout, this, [this]() {search(1);});
	connect(m_manufacturer, qOverload<int>(&QComboBox::activated), this, [this]() {search(1);});
	connect(clear, &QPushButton::clicked, this, [this]() {
		m_typing->stop();
		m_manufacturer->setCurrentIndex(0);
		m_search->clear();
		{
			const QSignalBlocker blocker(m_category);
			m_category->setCurrentItem(m_category->topLevelItem(0));
		}
		search(1);
	});
	connect(m_search, &QLineEdit::textEdited, m_typing, qOverload<>(&QTimer::start));
	connect(m_category, &QTreeWidget::itemSelectionChanged, this, [this]() {search(1);});
	connect(m_previous, &QPushButton::clicked, this, [this]() {search(m_page - 1);});
	connect(m_next, &QPushButton::clicked, this, [this]() {search(m_page + 1);});
	connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() {
		const qsizetype selected = m_table->selectionModel()->selectedRows().size();
		m_add->setEnabled(selected > 0 && !m_busy);
		m_edit->setEnabled(selected == 1);
		m_remove->setEnabled(selected > 0);
	});
	connect(m_add, &QPushButton::clicked, this, &PartsCatalogDialog::addSelected);
	connect(from_database, &QAction::triggered, this, &PartsCatalogDialog::chooseUploadParts);
	connect(from_files, &QAction::triggered, this, &PartsCatalogDialog::chooseUploads);
	connect(m_edit, &QPushButton::clicked, this, &PartsCatalogDialog::editSelected);
	connect(m_remove, &QPushButton::clicked, this, &PartsCatalogDialog::removeSelected);
	connect(m_account, &QPushButton::clicked, this, &PartsCatalogDialog::signIn);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	setProperty("replace", false);
	connect(m_replace, &QCheckBox::toggled, this, [this](bool on) {setProperty("replace", on);});

		//Enter in a filter searches: it presses no button
	for (QPushButton *button : findChildren<QPushButton *>()) button->setAutoDefault(false);
	resize(1100, 640);
		//Closed by another computer while this window is open
	connect(FaseCadServices::instance(), &FaseCadServices::sessionLost,
			this, [this]() {showGate(Gate::Closed);});
	if (FaseCadAccount::isSet()) showCatalog();
	else showGate(Gate::SignIn);
	QTimer::singleShot(0, this, [this]() {search(1);});
}

QString PartsCatalogDialog::status() const
{
	return m_status->text();
}

QUrl PartsCatalogDialog::urlFor(const QString &query) const
{
	QUrl url = serverUrl();
	QUrlQuery items(query);
	url.setQuery(items);
	return url;
}

QNetworkReply *PartsCatalogDialog::get(const QUrl &url, bool cached)
{
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FaseCAD"));
	request.setTransferTimeout(30000);
	if (cached)
		request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
							 QNetworkRequest::PreferCache);
	FaseCadAccount::applyTo(request);
	return m_network->get(request);
}

QNetworkReply *PartsCatalogDialog::post(const QUrl &url, const QByteArray &body, const QByteArray &type)
{
	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FaseCAD"));
	request.setHeader(QNetworkRequest::ContentTypeHeader, type);
		//A part with its 3D model takes a while to go up
	request.setTransferTimeout(300000);
	FaseCadAccount::applyTo(request);
	return m_network->post(request, body);
}

void PartsCatalogDialog::search(int page)
{
	m_page = qMax(1, page);
	QUrlQuery query;
	query.addQueryItem(QStringLiteral("lista"), QString());
	if (!m_search->text().trimmed().isEmpty())
		query.addQueryItem(QStringLiteral("articulo"), asked(m_search->text().trimmed()));
	const QString manufacturer = m_manufacturer->currentData().toString();
	if (!manufacturer.isEmpty())
		query.addQueryItem(QStringLiteral("fabricante"), asked(manufacturer));
		//A category holds the parts of its subcategories, each asked for as
		//the catalog calls it
	if (const QTreeWidgetItem *item = m_category->currentItem()) {
		const QString path = item->data(0, path_role).toString();
		QStringList names;
		for (auto it = m_called.constBegin() ; it != m_called.constEnd() ; ++it)
			if (!path.isEmpty() && PartCategoryPath::isWithin(it.value(), path)) names << it.key();
			//None in the catalog: asked for all the same, nothing is listed
		if (!path.isEmpty() && names.isEmpty()) names << path;
		names.sort();
		for (const QString &name : std::as_const(names))
			query.addQueryItem(QStringLiteral("categoria[]"), asked(name));
	}
	query.addQueryItem(QStringLiteral("pagina"), QString::number(m_page));
	QUrl url = serverUrl();
	url.setQuery(query);
	m_status->setText(tr("Asking %1...").arg(url.host()));
	++m_busy;
	QNetworkReply *reply = get(url);
	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		reply->deleteLater();
		--m_busy;
		if (reply->error() != QNetworkReply::NoError) {
			showRefusal(reply);
			emit listShown();
			return;
		}
		showList(reply->readAll());
	});
}

void PartsCatalogDialog::showRefusal(QNetworkReply *reply)
{
		//Nothing listed: the server tells why (no account, no FaseCAD Pro,
		//the session closed) or it cannot be reached
	m_listed.clear();
	m_table->setRowCount(0);
	m_pages = 1;
	m_previous->setEnabled(false);
	m_next->setEnabled(false);
	showAdmin(false);
	const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	m_status->setText(refusal(reply));
	if (code == 401) showGate(FaseCadAccount::isSet() ? Gate::Wrong : Gate::SignIn);
	else if (code == 402) showGate(Gate::NoPro);
	else if (code == 409) showGate(Gate::Closed);
	else if (m_stack->currentWidget() == m_gate) {
			//Not the account: the server does not answer
		m_gate_error->setText(m_status->text());
		m_gate_error->show();
	}
}

/**
	@brief PartsCatalogDialog::makeGate
	The screen in the place of the catalog for who cannot use it: signing in
	right there, or subscribing
*/
QWidget *PartsCatalogDialog::makeGate()
{
	auto *gate = new QWidget(m_stack);
	gate->setObjectName(QStringLiteral("catalog_gate"));
	auto *column = new QWidget(gate);
	column->setFixedWidth(400);
	auto *middle = new QGridLayout(gate);
	middle->addWidget(column, 1, 1);
	middle->setRowStretch(0, 1);
	middle->setRowStretch(2, 1);
	middle->setColumnStretch(0, 1);
	middle->setColumnStretch(2, 1);

	auto *layout = new QVBoxLayout(column);
	layout->setSpacing(12);
	auto *logo = new QLabel(column);
	logo->setPixmap(QIcon(QStringLiteral(":/ico/branding/logo.svg")).pixmap(QSize(72, 72), devicePixelRatioF()));
	logo->setAlignment(Qt::AlignCenter);
	layout->addWidget(logo);
	m_gate_title = new QLabel(column);
	m_gate_title->setObjectName(QStringLiteral("catalog_gate_title"));
	m_gate_title->setAlignment(Qt::AlignCenter);
	m_gate_title->setWordWrap(true);
	QFont font = m_gate_title->font();
	font.setPointSizeF(font.pointSizeF() * 1.6);
	font.setBold(true);
	m_gate_title->setFont(font);
	layout->addWidget(m_gate_title);
	m_gate_text = new QLabel(column);
	m_gate_text->setObjectName(QStringLiteral("catalog_gate_text"));
	m_gate_text->setAlignment(Qt::AlignCenter);
	m_gate_text->setWordWrap(true);
	layout->addWidget(m_gate_text);
	m_gate_error = new QLabel(column);
	m_gate_error->setObjectName(QStringLiteral("catalog_gate_error"));
	m_gate_error->setAlignment(Qt::AlignCenter);
	m_gate_error->setWordWrap(true);
	m_gate_error->setStyleSheet(QStringLiteral("color: #E74C3C; font-weight: bold;"));
	layout->addWidget(m_gate_error);

	m_gate_form = new QWidget(column);
	auto *form = new QVBoxLayout(m_gate_form);
	form->setContentsMargins(0, 0, 0, 0);
	m_user = new QLineEdit(m_gate_form);
	m_user->setObjectName(QStringLiteral("catalog_user"));
	m_password = new QLineEdit(m_gate_form);
	m_password->setObjectName(QStringLiteral("catalog_password"));
	m_password->setEchoMode(QLineEdit::Password);
	const auto field = [this, form](const QString &name, QLineEdit *edit) {
		auto *label = new QLabel(name, m_gate_form);
		label->setBuddy(edit);
		edit->setMinimumHeight(32);
		form->addWidget(label);
		form->addWidget(edit);
	};
	field(tr("User or email"), m_user);
	field(tr("Password"), m_password);
	m_enter = new QPushButton(tr("Sign in"), m_gate_form);
	m_enter->setObjectName(QStringLiteral("catalog_enter_pb"));
	m_enter->setMinimumHeight(36);
	form->addSpacing(6);
	form->addWidget(m_enter);
	auto *links = new QLabel(QStringLiteral("<a href=\"%1/registro.php\">%2</a> · <a href=\"%1/olvido.php\">%3</a>")
							 .arg(pro_url, tr("Create an account"), tr("Forgot the password?")), m_gate_form);
	links->setAlignment(Qt::AlignCenter);
	links->setOpenExternalLinks(true);
	links->setTextInteractionFlags(Qt::TextBrowserInteraction);
	form->addWidget(links);
	layout->addWidget(m_gate_form);

	m_subscribe = new QPushButton(tr("Subscribe to FaseCAD Pro"), column);
	m_subscribe->setObjectName(QStringLiteral("catalog_subscribe_pb"));
	m_subscribe->setMinimumHeight(36);
	layout->addWidget(m_subscribe);
	m_other_account = new QPushButton(tr("Use another account"), column);
	m_other_account->setObjectName(QStringLiteral("catalog_other_account_pb"));
	layout->addWidget(m_other_account);

	connect(m_enter, &QPushButton::clicked, this, &PartsCatalogDialog::enter);
	connect(m_password, &QLineEdit::returnPressed, this, &PartsCatalogDialog::enter);
	connect(m_user, &QLineEdit::returnPressed, m_password, qOverload<>(&QWidget::setFocus));
	connect(m_subscribe, &QPushButton::clicked, this, []() {QDesktopServices::openUrl(QUrl(pro_url));});
	connect(m_other_account, &QPushButton::clicked, this, [this]() {
		showGate(Gate::SignIn);
		m_user->clear();
		m_user->setFocus();
	});
	return gate;
}

void PartsCatalogDialog::showGate(Gate gate)
{
	QString title = tr("Sign in to use the catalog");
	QString text = tr("The official parts catalog is part of FaseCAD Pro. Sign in with your "
					  "fasecad.com account to search it and add its parts to your database.");
	QString error;
	if (gate == Gate::NoPro) {
		title = tr("This account has no FaseCAD Pro");
		text = tr("You are signed in as %1. The official parts catalog needs a FaseCAD Pro "
				  "subscription running.").arg(FaseCadAccount::user());
	} else if (gate == Gate::Wrong) {
		error = tr("The user or the password is wrong.");
	} else if (gate == Gate::Closed) {
		error = tr("Your session was closed: the account is open on another computer.");
	}
	m_gate_title->setText(title);
	m_gate_text->setText(text);
	m_gate_error->setText(error);
	m_gate_error->setVisible(!error.isEmpty());
	m_gate_form->setVisible(gate != Gate::NoPro);
	m_subscribe->setVisible(gate == Gate::NoPro);
	m_other_account->setVisible(gate == Gate::NoPro);
	if (m_user->text().isEmpty()) m_user->setText(FaseCadAccount::user());
	m_password->clear();
	m_stack->setCurrentWidget(m_gate);
	m_add->hide();
	m_replace->hide();
	(m_user->text().isEmpty() ? m_user : m_password)->setFocus();
}

void PartsCatalogDialog::showCatalog()
{
	if (m_stack->currentWidget() == m_gate) m_search->setFocus();
	m_stack->setCurrentWidget(m_catalog);
	m_add->show();
	m_replace->show();
}

/**
	@brief PartsCatalogDialog::enter
	Sign in with what is written in the sign-in screen
*/
void PartsCatalogDialog::enter()
{
	if (!m_enter->isEnabled()) return;
	const QString user = m_user->text().trimmed();
	if (user.isEmpty() || m_password->text().isEmpty()) {
		(user.isEmpty() ? m_user : m_password)->setFocus();
		return;
	}
	m_enter->setEnabled(false);
	m_enter->setText(tr("Signing in..."));
	m_gate_error->hide();
	FaseCadAccount::set(user, m_password->text());
	QString error;
	const bool open = AccountButtons::openSession(this, &error);
	m_enter->setEnabled(true);
	m_enter->setText(tr("Sign in"));
	showAccount();
	if (open) {
			//The answer shows the catalog, or that it needs FaseCAD Pro
		m_password->clear();
		search(1);
	} else if (!error.isEmpty()) {
		m_gate_error->setText(error);
		m_gate_error->show();
		m_password->selectAll();
		m_password->setFocus();
	}
}

QString PartsCatalogDialog::refusal(QNetworkReply *reply, const QString &name)
{
	const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	const QString message = QJsonDocument::fromJson(reply->readAll()).object()
			.value(QStringLiteral("error")).toString();
	QString text;
	if (code == 409) {
		text = tr("Your session was closed: the account is open on another computer (Sign in...)");
		FaseCadServices::instance()->sessionClosed();
	} else if (code == 402) {
		text = tr("The official parts catalog is part of FaseCAD Pro: subscribe at %1")
				.arg(QStringLiteral("<a href=\"%1\">my.fasecad.com</a>").arg(pro_url));
	} else if (code == 401) {
		text = FaseCadAccount::isSet()
				? tr("The catalog does not accept this user and password (Sign in...)")
				: tr("Sign in with a FaseCAD Pro account to use the official catalog (Sign in...)");
	} else if (code == 403) {
		text = tr("Only the administrators of fasecad.com can change the catalog.");
	} else if (code >= 400 && !message.isEmpty()) {
		text = tr("The catalog refused it: %1").arg(message);
	} else {
		text = tr("The catalog cannot be reached: %1").arg(reply->errorString());
	}
	return name.isEmpty() ? text : QStringLiteral("%1: %2").arg(name, text);
}

/**
	@brief PartsCatalogDialog::fillCategories
	The tree of the categories: those which come with FaseCAD, as the parts
	database of the user calls them and in the language in use, and those
	of @p catalog (which has each in one language only). One without parts
	in the catalog is grey. The chosen one stays chosen
	@param catalog every category of the catalog
	@param only_used true to leave only the categories of @p used and those
	they are in: the ones the chosen manufacturer has parts in
	@param used
*/
void PartsCatalogDialog::fillCategories(const QStringList &catalog, bool only_used, const QStringList &used)
{
	PartsDatabase database;
	const bool known = PartsDatabase::isEnabled() && database.open(PartsDatabase::path());
	if (known && m_defaults.isEmpty())
		for (const PartCategory &category : database.categoryList())
			if (PartsDefaults::isBuiltinCategory(database, category.name))
				m_defaults.append({category.name, category.icon});

	m_called.clear();
	m_labels.clear();
	QStringList paths;
	QHash<QString, QByteArray> icons;
	for (const auto &[path, icon] : std::as_const(m_defaults)) {
		paths << path;
		icons.insert(path.toLower(), icon);
	}
	for (const QString &name : catalog) {
		const QString path = PartCategoryPath::normalized(
				known ? database.categoryCalledHere(name) : name);
		m_called.insert(name, path);
		m_labels.insert(name, known ? database.categoryLabel(path) : path);
		for (QString up = path ; !up.isEmpty() ; up = PartCategoryPath::parent(up))
			if (!paths.contains(up, Qt::CaseInsensitive)) paths << up;
	}
	const auto holds = [this](const QStringList &names, const QString &path) {
		return std::any_of(names.constBegin(), names.constEnd(), [this, &path](const QString &name) {
			return PartCategoryPath::isWithin(m_called.value(name), path);
		});
	};
	if (only_used)
		paths.removeIf([&](const QString &path) {return !holds(used, path);});
	std::sort(paths.begin(), paths.end(), &PartCategoryPath::less);

	const QTreeWidgetItem *current = m_category->currentItem();
	const QString chosen = current ? current->data(0, path_role).toString() : QString();
		//Kept for the ones not shown now
	for (QTreeWidgetItemIterator it(m_category) ; *it ; ++it) {
		if (!(*it)->childCount()) continue;
		const QString path = (*it)->data(0, path_role).toString();
		if ((*it)->isExpanded()) m_closed.remove(path);
		else m_closed.insert(path);
	}

	const QSignalBlocker blocker(m_category);
	m_category->clear();
	auto *all = new QTreeWidgetItem(m_category, {tr("Every category")});
	QTreeWidgetItem *to_select = all;
	QHash<QString, QTreeWidgetItem *> items;
	for (const QString &path : std::as_const(paths)) {
		QTreeWidgetItem *parent = items.value(PartCategoryPath::parent(path).toLower(), all);
		auto *item = new QTreeWidgetItem(parent, {PartCategoryPath::leaf(
				known ? database.categoryLabel(path) : path)});
		item->setData(0, path_role, path);
		item->setIcon(0, PartCategoryIcons::icon(icons.value(path.toLower())));
		if (!holds(catalog, path)) item->setForeground(0, palette().brush(QPalette::Disabled, QPalette::Text));
		items.insert(path.toLower(), item);
		if (path == chosen) to_select = item;
	}
	for (QTreeWidgetItemIterator it(m_category) ; *it ; ++it)
		(*it)->setExpanded(!m_closed.contains((*it)->data(0, path_role).toString()));
	m_category->setCurrentItem(to_select);
}

void PartsCatalogDialog::showList(const QByteArray &data)
{
	const QJsonObject answer = QJsonDocument::fromJson(data).object();
	if (!answer.contains(QStringLiteral("piezas"))) {
		m_status->setText(tr("The catalog gave no list of parts."));
		emit listShown();
		return;
	}
	showCatalog();
	const auto names = [&answer](const QString &key) {
		QStringList list;
		for (const QJsonValue &name : answer.value(key).toArray()) list << name.toString();
		return list;
	};
	const auto chosen = [this]() {
		const QTreeWidgetItem *item = m_category->currentItem();
		return item ? item->data(0, path_role).toString() : QString();
	};
	const QString category = chosen();
		//Told by the server when a manufacturer is asked for
	const QString of_maker = QStringLiteral("categorias_fabricante");
	fillCategories(names(QStringLiteral("categorias")), answer.contains(of_maker), names(of_maker));
	if (chosen() != category) {
			//The manufacturer has nothing in it: all its parts instead
		search(1);
		return;
	}
		//The manufacturers, the chosen one kept
	const QString maker = m_manufacturer->currentData().toString();
	{
		const QSignalBlocker blocker(m_manufacturer);
		m_manufacturer->clear();
		m_manufacturer->addItem(tr("Every manufacturer"), QString());
		for (const QJsonValue &name : answer.value(QStringLiteral("fabricantes")).toArray())
			m_manufacturer->addItem(name.toString(), name.toString());
		m_manufacturer->setCurrentIndex(qMax(0, m_manufacturer->findData(maker)));
	}

	m_listed.clear();
	m_table->setRowCount(0);
	const QJsonArray parts = answer.value(QStringLiteral("piezas")).toArray();
	m_table->setRowCount(int(parts.size()));
	for (int row = 0 ; row < parts.size() ; ++row) {
		const QJsonObject part = parts.at(row).toObject();
		m_listed << part;
		auto cell = [this, row](int column, const QString &text) {
			m_table->setItem(row, column, new QTableWidgetItem(text));
		};
		cell(Photo, QString());
		cell(Manufacturer, part.value(QStringLiteral("manufacturer")).toString());
		cell(OrderNumber, part.value(QStringLiteral("order_number")).toString());
		const QString description = part.value(QStringLiteral("description")).toString();
		cell(Description, description.isEmpty() ? part.value(QStringLiteral("designation")).toString()
												: description);
		cell(Category, m_labels.value(part.value(QStringLiteral("category")).toString()));
		const QString id = part.value(QStringLiteral("id")).toString();
		if (part.value(QStringLiteral("photo")).toBool()) askPhoto(row, id);
	}
	const int total = answer.value(QStringLiteral("total")).toInt();
	const int per_page = qMax(1, answer.value(QStringLiteral("por_pagina")).toInt(60));
	m_pages = qMax(1, (total + per_page - 1) / per_page);
	m_previous->setEnabled(m_page > 1);
	m_next->setEnabled(m_page < m_pages);
	showAdmin(answer.value(QStringLiteral("admin")).toBool());
	m_status->setText(tr("%n part(s) found, page %1 of %2.", "", total).arg(m_page).arg(m_pages));
	emit listShown();
}

void PartsCatalogDialog::showAdmin(bool admin)
{
	m_admin = admin;
	m_admin_bar->setVisible(admin);
	m_edit->setEnabled(false);
	m_remove->setEnabled(false);
}

void PartsCatalogDialog::askPhoto(int row, const QString &id)
{
	if (m_photos.contains(id)) {
		if (QTableWidgetItem *item = m_table->item(row, Photo)) item->setIcon(QIcon(m_photos.value(id)));
		return;
	}
	QNetworkReply *reply = get(urlFor(QStringLiteral("foto=") + QString::fromLatin1(QUrl::toPercentEncoding(id))), true);
	connect(reply, &QNetworkReply::finished, this, [this, reply, row, id]() {
		reply->deleteLater();
		if (reply->error() != QNetworkReply::NoError) return;
		QPixmap pixmap;
		if (!pixmap.loadFromData(reply->readAll())) return;
		pixmap = pixmap.scaled(photo_side, photo_side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		m_photos.insert(id, pixmap);
			//Still the same part on that row
		if (row < m_listed.size() && m_listed.at(row).value(QStringLiteral("id")).toString() == id) {
			if (QTableWidgetItem *item = m_table->item(row, Photo)) item->setIcon(QIcon(pixmap));
		}
	});
}

void PartsCatalogDialog::addSelected()
{
	if (!PartsDatabase::isEnabled()) {
		m_status->setText(tr("The parts database is not in use (Settings > General)."));
		return;
	}
	QList<int> rows;
	for (const QModelIndex &index : m_table->selectionModel()->selectedRows())
		rows << index.row();
	std::sort(rows.begin(), rows.end());
	if (rows.isEmpty()) return;
	m_add->setEnabled(false);
	auto state = std::make_shared<QPair<int, QStringList>>();  //added, failed
	auto left = std::make_shared<int>(int(rows.size()));
	for (const int row : std::as_const(rows)) {
		const QJsonObject listed = m_listed.value(row);
		const QString id = listed.value(QStringLiteral("id")).toString();
		++m_busy;
		QNetworkReply *reply = get(urlFor(QStringLiteral("pieza=") + QString::fromLatin1(QUrl::toPercentEncoding(id))));
		connect(reply, &QNetworkReply::finished, this, [this, reply, listed, state, left]() {
			reply->deleteLater();
			--m_busy;
			const QString name = QStringLiteral("%1 %2").arg(listed.value(QStringLiteral("manufacturer")).toString(),
															 listed.value(QStringLiteral("order_number")).toString()).trimmed();
			const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
			if (code == 409) {
				state->second << tr("%1: your session was closed, the account is open on another computer (Sign in...)").arg(name);
				FaseCadServices::instance()->sessionClosed();
			} else if (code == 402) {
				state->second << tr("%1: the parts of the official catalog are part of FaseCAD Pro (my.fasecad.com)").arg(name);
			} else if (code == 401 || code == 403) {
				state->second << (FaseCadAccount::isSet()
								  ? tr("%1: the catalog does not accept this user and password (Sign in...)").arg(name)
								  : tr("%1: sign in to download it (Sign in...)").arg(name));
			} else if (reply->error() != QNetworkReply::NoError) {
				state->second << QStringLiteral("%1: %2").arg(name, reply->errorString());
			} else {
				QString error;
				const int added = addPart(reply->readAll(), listed, &error);
				if (added > 0) ++state->first;
				else if (added < 0) state->second << QStringLiteral("%1: %2").arg(name, error);
				else state->second << tr("%1: your database has it already").arg(name);
			}
			if (--*left > 0) return;
			if (state->first > 0) emit PartsDatabaseChanges::instance()->changed();
			QString text = tr("%n part(s) added to your parts database.", "", state->first);
			if (!state->second.isEmpty())
				text += QLatin1Char(' ') + tr("Not added: %1").arg(state->second.join(QStringLiteral("; ")));
			m_status->setText(text);
			m_add->setEnabled(!m_table->selectionModel()->selectedRows().isEmpty());
			emit partsAdded(state->first);
		});
	}
}

int PartsCatalogDialog::addPart(const QByteArray &faspart, const QJsonObject &listed, QString *error)
{
	Q_UNUSED(listed)
	QTemporaryDir dir;
	if (!dir.isValid()) {
		if (error) *error = tr("No folder for the downloaded file.");
		return -1;
	}
	const QString path = dir.filePath(QStringLiteral("part.") + PartsArchive::suffix());
	{
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly) || file.write(faspart) != faspart.size()) {
			if (error) *error = tr("The downloaded file cannot be written.");
			return -1;
		}
	}
	const std::optional<PartsArchive::Content> content = PartsArchive::read(path, error);
	if (!content) return -1;
	PartsDatabase database;
	if (!database.open(PartsDatabase::path(), error)) return -1;
	const Part &part = content->part;
	const qint64 existing = part.order_number.isEmpty()
			? 0 : database.findPart(part.manufacturer, part.order_number);
	if (existing && !property("replace").toBool()) return 0;
	const qint64 id = PartsArchive::store(database, *content, existing, &PartsSymbolFiles::write, error);
	return id > 0 ? 1 : -1;
}

void PartsCatalogDialog::signIn()
{
	if (!AccountButtons::signIn(this)) return;
	showAccount();
		//Signed out: nothing of the catalog stays in sight
	if (!FaseCadAccount::isSet()) {
		m_user->clear();
		showGate(Gate::SignIn);
	}
	search(m_page);
}

void PartsCatalogDialog::showAccount()
{
	if (FaseCadAccount::isSet()) {
		m_account->setText(FaseCadAccount::user());
		m_account->setToolTip(tr("Signed in to fasecad.com as %1. Click to change or sign out.")
							  .arg(FaseCadAccount::user()));
	} else {
		m_account->setText(tr("Sign in..."));
		m_account->setToolTip(tr("Sign in to fasecad.com with a FaseCAD Pro account to use the catalog"));
	}
}

QStringList PartsCatalogDialog::selectedNames() const
{
	QStringList names;
	for (const QModelIndex &index : m_table->selectionModel()->selectedRows())
		names << nameOf(m_listed.value(index.row()));
	return names;
}

void PartsCatalogDialog::chooseUploads()
{
	const QStringList paths = QFileDialog::getOpenFileNames(
			this, tr("Upload parts to the official catalog"), QString(),
			tr("FaseCAD parts (*.%1)").arg(PartsArchive::suffix()));
	upload(paths);
}

void PartsCatalogDialog::chooseUploadParts()
{
	if (!PartsDatabase::isEnabled()) {
		m_status->setText(tr("The parts database is not in use (Settings > General)."));
		return;
	}
	PartsDatabase database;
	QString error;
	if (!database.open(PartsDatabase::path(), &error)) {
		m_status->setText(error);
		return;
	}
	PartPickerDialog picker(&database, this, QStringLiteral("catalog"));
	picker.allowSeveral();
	if (picker.exec() == QDialog::Accepted) uploadParts(picker.selectedIds());
}

void PartsCatalogDialog::upload(const QStringList &paths)
{
	QList<Upload> uploads;
	for (const QString &path : paths)
		uploads.append({QFileInfo(path).fileName(), [path](QString *error) {
			QFile file(path);
			if (file.open(QIODevice::ReadOnly)) return file.readAll();
			*error = tr("the file cannot be read");
			return QByteArray();
		}});
	send(uploads);
}

void PartsCatalogDialog::uploadParts(const QList<qint64> &ids)
{
	PartsDatabase database;
	QString open_error;
	if (!database.open(PartsDatabase::path(), &open_error)) {
		m_status->setText(open_error);
		return;
	}
	QList<Upload> uploads;
	for (const qint64 id : ids) {
		const std::optional<Part> part = database.part(id);
		if (!part) continue;
		const QString name = QStringLiteral("%1 %2").arg(part->manufacturer, part->order_number).trimmed();
		uploads.append({name, [id](QString *error) {
			PartsDatabase database;
			if (!database.open(PartsDatabase::path(), error)) return QByteArray();
			std::optional<PartsArchive::Content> content =
					PartsArchive::contentOf(database, id, &PartsSymbolFiles::read, error);
			if (!content) return QByteArray();
				//The user's own: every user of the catalog would see it
			content->part.internal_reference.clear();
			content->part.supplier.clear();
			content->part.supplier_reference.clear();
			content->part.price.reset();
			return PartsArchive::toBytes(*content, error);
		}});
	}
	send(uploads);
}

void PartsCatalogDialog::send(const QList<Upload> &uploads)
{
	if (uploads.isEmpty()) return;
		//One after the other: a part can carry a 3D model of many MB
	auto left = std::make_shared<QList<Upload>>(uploads);
	auto state = std::make_shared<QPair<QStringList, QStringList>>();  //sent, failed
	auto next = std::make_shared<std::function<void()>>();
	std::weak_ptr<std::function<void()>> weak_next = next;
	*next = [this, left, state, weak_next]() {
		const auto next = weak_next.lock();
		if (!next) return;
		if (left->isEmpty()) {
			QString text = tr("%n part(s) uploaded to the catalog.", "", int(state->first.size()));
			if (!state->second.isEmpty())
				text += QLatin1Char(' ') + tr("Not uploaded: %1").arg(state->second.join(QStringLiteral("; ")));
			search(m_page);
				//The list asked above says "Asking..."; the result of the upload stays
			connect(this, &PartsCatalogDialog::listShown, this, [this, text]() {
				m_status->setText(text);
			}, Qt::SingleShotConnection);
			emit catalogChanged(state->second.isEmpty());
			return;
		}
		const Upload upload = left->takeFirst();
		const QString name = upload.name;
		QString error;
		const QByteArray faspart = upload.read(&error);
		if (faspart.isEmpty()) {
			state->second << QStringLiteral("%1: %2").arg(name, error);
			(*next)();
			return;
		}
		m_status->setText(tr("Uploading %1...").arg(name));
		++m_busy;
		QNetworkReply *reply = post(urlFor(QStringLiteral("subir")), faspart, "application/octet-stream");
		connect(reply, &QNetworkReply::finished, this, [this, reply, name, left, state, next]() {
			reply->deleteLater();
			--m_busy;
			if (reply->error() == QNetworkReply::NoError) {
				state->first << name;
			} else {
				if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 409)
					left->clear();  //no session any more: the next ones would fail alike
				state->second << refusal(reply, name);
			}
			(*next)();
		});
	};
	(*next)();
}

void PartsCatalogDialog::editSelected()
{
	const QModelIndexList rows = m_table->selectionModel()->selectedRows();
	if (rows.size() != 1) return;
	const QJsonObject listed = m_listed.value(rows.first().row());
	const QString id = listed.value(QStringLiteral("id")).toString();
		//Every data of the part, not only those the list shows
	++m_busy;
	QNetworkReply *reply = get(urlFor(QStringLiteral("datos=") + QString::fromLatin1(QUrl::toPercentEncoding(id))));
	connect(reply, &QNetworkReply::finished, this, [this, reply, id, listed]() {
		reply->deleteLater();
		--m_busy;
		if (reply->error() != QNetworkReply::NoError) {
			m_status->setText(refusal(reply, nameOf(listed)));
			return;
		}
		const QJsonObject part = QJsonDocument::fromJson(reply->readAll()).object()
				.value(QStringLiteral("part")).toObject();

		struct Field {
			QString key;
			QString label;
			bool number;
		};
			//The names the parts manager gives them
		const QList<Field> fields = {
			{QStringLiteral("manufacturer"), tr("Manufacturer"), false},
			{QStringLiteral("order_number"), tr("Order number"), false},
			{QStringLiteral("designation"), tr("Article number"), false},
			{QStringLiteral("description"), tr("Short description"), false},
			{QStringLiteral("model"), tr("Description"), false},
			{QStringLiteral("category"), tr("Category"), false},
			{QStringLiteral("voltage"), tr("Rated voltage"), false},
			{QStringLiteral("current"), tr("Rated current"), false},
			{QStringLiteral("datasheet_url"), tr("Datasheet"), false},
			{QStringLiteral("width"), tr("Width (mm)"), true},
			{QStringLiteral("height"), tr("Height (mm)"), true},
			{QStringLiteral("depth"), tr("Depth (mm)"), true},
			{QStringLiteral("notes"), tr("Notes"), false}
		};
		QDialog dialog(this);
		dialog.setWindowTitle(tr("Data of %1").arg(nameOf(listed)));
		auto *form = new QFormLayout(&dialog);
		QHash<QString, QLineEdit *> edits;
		const QLocale locale;
		for (const Field &field : fields) {
			auto *edit = new QLineEdit(&dialog);
			edit->setObjectName(QStringLiteral("catalog_data_") + field.key);
			const QJsonValue value = part.value(field.key);
			if (field.number && value.isDouble())
				edit->setText(locale.toString(value.toDouble()));
			else
				edit->setText(value.toVariant().toString());
			form->addRow(field.label, edit);
			edits.insert(field.key, edit);
		}
		auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
		form->addRow(buttons);
		connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
		connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
		dialog.resize(480, dialog.sizeHint().height());
		if (dialog.exec() != QDialog::Accepted) return;

			//Only what changed goes to the server
		QJsonObject changes;
		for (const Field &field : fields) {
			const QString text = edits.value(field.key)->text().trimmed();
			const QJsonValue before = part.value(field.key);
			if (field.number) {
				bool ok = text.isEmpty();
				double number = 0;
				if (!text.isEmpty()) {
					number = locale.toDouble(text, &ok);
					if (!ok) number = QString(text).replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
				}
				if (!ok) {
					m_status->setText(tr("%1 has to be a number.").arg(field.label));
					return;
				}
				if (text.isEmpty() ? !before.isUndefined() : (!before.isDouble() || before.toDouble() != number))
					changes.insert(field.key, text.isEmpty() ? QJsonValue(QString()) : QJsonValue(number));
			} else if (text != before.toVariant().toString()) {
				changes.insert(field.key, text);
			}
		}
		if (changes.isEmpty()) return;
		saveData(id, changes);
	});
}

void PartsCatalogDialog::saveData(const QString &id, const QJsonObject &changes)
{
	const QByteArray body = QJsonDocument(QJsonObject{{QStringLiteral("part"), changes}})
			.toJson(QJsonDocument::Compact);
	++m_busy;
	QNetworkReply *reply = post(urlFor(QStringLiteral("datos=") + QString::fromLatin1(QUrl::toPercentEncoding(id))),
								body, "application/json");
	connect(reply, &QNetworkReply::finished, this, [this, reply, id]() {
		reply->deleteLater();
		--m_busy;
		if (reply->error() != QNetworkReply::NoError) {
			m_status->setText(refusal(reply, id));
			emit catalogChanged(false);
			return;
		}
		const QJsonObject part = QJsonDocument::fromJson(reply->readAll()).object()
				.value(QStringLiteral("part")).toObject();
		const QString text = tr("The data of %1 are saved.").arg(nameOf(part));
		search(m_page);
		connect(this, &PartsCatalogDialog::listShown, this, [this, text]() {
			m_status->setText(text);
		}, Qt::SingleShotConnection);
		emit catalogChanged(true);
	});
}

void PartsCatalogDialog::removeSelected()
{
	QList<QJsonObject> parts;
	for (const QModelIndex &index : m_table->selectionModel()->selectedRows())
		parts << m_listed.value(index.row());
	if (parts.isEmpty() || !askRemove(this, selectedNames())) return;
	auto state = std::make_shared<QPair<int, QStringList>>();  //removed, failed
	auto left = std::make_shared<int>(int(parts.size()));
	for (const QJsonObject &part : std::as_const(parts)) {
		const QString id = part.value(QStringLiteral("id")).toString();
		++m_busy;
		QNetworkReply *reply = post(urlFor(QStringLiteral("borrar=") + QString::fromLatin1(QUrl::toPercentEncoding(id))),
									QByteArray(), "application/octet-stream");
		connect(reply, &QNetworkReply::finished, this, [this, reply, part, state, left]() {
			reply->deleteLater();
			--m_busy;
			if (reply->error() == QNetworkReply::NoError) ++state->first;
			else state->second << refusal(reply, nameOf(part));
			if (--*left > 0) return;
			QString text = tr("%n part(s) removed from the catalog.", "", state->first);
			if (!state->second.isEmpty())
				text += QLatin1Char(' ') + tr("Not removed: %1").arg(state->second.join(QStringLiteral("; ")));
			search(m_page);
			connect(this, &PartsCatalogDialog::listShown, this, [this, text]() {
				m_status->setText(text);
			}, Qt::SingleShotConnection);
			emit catalogChanged(state->second.isEmpty());
		});
	}
}
