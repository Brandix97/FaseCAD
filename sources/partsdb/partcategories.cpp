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
#include "partcategories.h"
#include "partsdefaults.h"

#include "partsdatabase.h"

#include <QTableWidget>
#include <QLocale>
#include <QHeaderView>
#include <QApplication>
#include <QBuffer>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QListWidget>
#include <QTreeWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
		///Role of an item holding the name of its category
	const int name_role = Qt::UserRole;
		///An icon of a file larger than this is refused: it is kept in
		///the database, read for every category shown
	const qint64 largest_icon_file = 512 * 1024;

		/**
			The drawing shown for the icon @p data of a category. The
			database keeps the icons of FaseCAD as they were first drawn:
			the default categories are found by those bytes, so they never
			change. What is shown is the drawing of today.
		*/
	QByteArray shownDrawing(const QByteArray &data)
	{
		static const QHash<QByteArray, QString> ids = []() {
			QHash<QByteArray, QString> found;
			for (const PartCategoryIcons::Builtin &each : PartCategoryIcons::builtins()) {
				const QByteArray stored = PartCategoryIcons::builtinData(each.id);
				if (!stored.isEmpty()) found.insert(stored, each.id);
			}
			return found;
		}();
		const auto id = ids.constFind(data);
		if (id == ids.constEnd()) return data;
		QFile file(QStringLiteral(":/ico/fasecad/categories/%1.svg").arg(*id));
		return file.open(QIODevice::ReadOnly) ? file.readAll() : data;
	}
}

QIcon PartCategoryIcons::icon(const QByteArray &stored)
{
	const QByteArray data = shownDrawing(stored);
	if (data.isEmpty()) {
		return QIcon();
	}
	QPixmap pixmap;
	const bool svg = data.contains("<svg");
	if (!pixmap.loadFromData(data, svg ? "SVG" : nullptr)) {
		return QIcon();
	}
	return QIcon(pixmap);
}

QIcon PartCategoryIcons::smallIcon(const QByteArray &stored, int side)
{
	const QByteArray data = shownDrawing(stored);
	QImage image;
	if (data.isEmpty() || !image.loadFromData(data, data.contains("<svg") ? "SVG" : nullptr)) {
		return QIcon();
	}
	return sized(image, side);
}

QIcon PartCategoryIcons::sized(const QImage &image, int side)
{
	if (image.isNull()) {
		return QIcon();
	}
	QIcon icon;
		//The picture at 1 first: its size is the size of the icon
	for (const qreal ratio : {1.0, 1.25, 1.5, 1.75, 2.0, 3.0}) {
		const int pixels = qRound(side * ratio);
		QPixmap pixmap = QPixmap::fromImage(image.scaled(pixels, pixels, Qt::KeepAspectRatio,
														 Qt::SmoothTransformation));
		pixmap.setDevicePixelRatio(ratio);
		icon.addPixmap(pixmap);
	}
	return icon;
}

QList<PartCategoryIcons::Builtin> PartCategoryIcons::builtins()
{
	return {
		{QStringLiteral("terminal_block"), QCoreApplication::translate("PartCategoryIcons", "Terminal block")},
		{QStringLiteral("terminal_block_2l"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 2 levels")},
		{QStringLiteral("terminal_block_3l"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 3 levels")},
		{QStringLiteral("terminal_block_4l"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 4 levels")},
		{QStringLiteral("terminal_block_s2_5"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 2.5 mm²")},
		{QStringLiteral("terminal_block_s4"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 4 mm²")},
		{QStringLiteral("terminal_block_s6"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 6 mm²")},
		{QStringLiteral("terminal_block_s10"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 10 mm²")},
		{QStringLiteral("terminal_block_s16"), QCoreApplication::translate("PartCategoryIcons", "Terminal block, 16 mm²")},
		{QStringLiteral("circuit_breaker"), QCoreApplication::translate("PartCategoryIcons", "Circuit breaker")},
		{QStringLiteral("circuit_breaker_1p"), QCoreApplication::translate("PartCategoryIcons", "Circuit breaker, 1 pole")},
		{QStringLiteral("circuit_breaker_2p"), QCoreApplication::translate("PartCategoryIcons", "Circuit breaker, 2 poles")},
		{QStringLiteral("circuit_breaker_3p"), QCoreApplication::translate("PartCategoryIcons", "Circuit breaker, 3 poles")},
		{QStringLiteral("circuit_breaker_1pn"), QCoreApplication::translate("PartCategoryIcons", "Circuit breaker, 1 pole + N")},
		{QStringLiteral("rcd"), QCoreApplication::translate("PartCategoryIcons", "Residual current device")},
		{QStringLiteral("motor_protector"), QCoreApplication::translate("PartCategoryIcons", "Motor protection")},
		{QStringLiteral("fuse"), QCoreApplication::translate("PartCategoryIcons", "Fuse")},
		{QStringLiteral("contactor"), QCoreApplication::translate("PartCategoryIcons", "Contactor")},
		{QStringLiteral("relay"), QCoreApplication::translate("PartCategoryIcons", "Relay")},
		{QStringLiteral("disconnector"), QCoreApplication::translate("PartCategoryIcons", "Disconnector")},
		{QStringLiteral("pilot_light"), QCoreApplication::translate("PartCategoryIcons", "Pilot light")},
		{QStringLiteral("push_button"), QCoreApplication::translate("PartCategoryIcons", "Push button")},
		{QStringLiteral("signal_tower"), QCoreApplication::translate("PartCategoryIcons", "Signal tower")},
		{QStringLiteral("hmi"), QCoreApplication::translate("PartCategoryIcons", "Operator panel")},
		{QStringLiteral("plc"), QCoreApplication::translate("PartCategoryIcons", "PLC")},
		{QStringLiteral("plc_cpu"), QCoreApplication::translate("PartCategoryIcons", "PLC CPU")},
		{QStringLiteral("plc_di"), QCoreApplication::translate("PartCategoryIcons", "PLC digital inputs")},
		{QStringLiteral("plc_dq"), QCoreApplication::translate("PartCategoryIcons", "PLC digital outputs")},
		{QStringLiteral("plc_ai"), QCoreApplication::translate("PartCategoryIcons", "PLC analog inputs")},
		{QStringLiteral("plc_aq"), QCoreApplication::translate("PartCategoryIcons", "PLC analog outputs")},
		{QStringLiteral("plc_other"), QCoreApplication::translate("PartCategoryIcons", "PLC, others")},
		{QStringLiteral("drive"), QCoreApplication::translate("PartCategoryIcons", "Drive")},
		{QStringLiteral("power_supply"), QCoreApplication::translate("PartCategoryIcons", "Power supply")},
		{QStringLiteral("signal_conditioner"), QCoreApplication::translate("PartCategoryIcons", "Signal conditioner")},
		{QStringLiteral("network"), QCoreApplication::translate("PartCategoryIcons", "Network")},
		{QStringLiteral("sensor"), QCoreApplication::translate("PartCategoryIcons", "Sensor")},
		{QStringLiteral("sensor_inductive"), QCoreApplication::translate("PartCategoryIcons", "Inductive sensor")},
		{QStringLiteral("sensor_capacitive"), QCoreApplication::translate("PartCategoryIcons", "Capacitive sensor")},
		{QStringLiteral("sensor_photo"), QCoreApplication::translate("PartCategoryIcons", "Photoelectric sensor")},
		{QStringLiteral("sensor_magnetic"), QCoreApplication::translate("PartCategoryIcons", "Magnetic cylinder sensor")},
		{QStringLiteral("sensor_limit"), QCoreApplication::translate("PartCategoryIcons", "Limit switch")},
		{QStringLiteral("sensor_temperature"), QCoreApplication::translate("PartCategoryIcons", "Temperature sensor")},
		{QStringLiteral("sensor_pressure"), QCoreApplication::translate("PartCategoryIcons", "Pressure sensor")},
		{QStringLiteral("sensor_level"), QCoreApplication::translate("PartCategoryIcons", "Level sensor")},
		{QStringLiteral("sensor_flow"), QCoreApplication::translate("PartCategoryIcons", "Flow sensor")},
		{QStringLiteral("sensor_encoder"), QCoreApplication::translate("PartCategoryIcons", "Encoder")},
		{QStringLiteral("sensor_other"), QCoreApplication::translate("PartCategoryIcons", "Sensor, others")},
		{QStringLiteral("cable"), QCoreApplication::translate("PartCategoryIcons", "Cable")},
		{QStringLiteral("connector"), QCoreApplication::translate("PartCategoryIcons", "Connector")},
		{QStringLiteral("ferrule"), QCoreApplication::translate("PartCategoryIcons", "Wire end ferrule")},
		{QStringLiteral("busbar"), QCoreApplication::translate("PartCategoryIcons", "Busbar")},
		{QStringLiteral("din_rail"), QCoreApplication::translate("PartCategoryIcons", "DIN rail")},
		{QStringLiteral("enclosure"), QCoreApplication::translate("PartCategoryIcons", "Enclosure")},
		{QStringLiteral("fan"), QCoreApplication::translate("PartCategoryIcons", "Fan")},
		{QStringLiteral("lighting"), QCoreApplication::translate("PartCategoryIcons", "Lighting")},
		{QStringLiteral("tools"), QCoreApplication::translate("PartCategoryIcons", "Tools")},
		{QStringLiteral("pneumatics"), QCoreApplication::translate("PartCategoryIcons", "Pneumatics")},
		{QStringLiteral("hydraulics"), QCoreApplication::translate("PartCategoryIcons", "Hydraulics")},
		{QStringLiteral("transformer"), QCoreApplication::translate("PartCategoryIcons", "Transformer")},
		{QStringLiteral("motor"), QCoreApplication::translate("PartCategoryIcons", "Motor")},
		{QStringLiteral("other"), QCoreApplication::translate("PartCategoryIcons", "Other")}
	};
}

QByteArray PartCategoryIcons::builtinData(const QString &id)
{
	QFile file(QStringLiteral(":/ico/categories/%1.svg").arg(id));
	if (id.isEmpty() || !file.open(QIODevice::ReadOnly)) {
		return QByteArray();
	}
		//The same bytes on every build: a checkout on Windows may give the
		//files CRLF, and the categories are found by their icon
	return file.readAll().replace("\r\n", "\n");
}

bool PartCategoryIcons::isBusbarCategory(const PartsDatabase &database, const QString &path)
{
	if (path.isEmpty()) {
		return false;
	}
	const QByteArray busbar_icon = builtinData(QStringLiteral("busbar"));
	if (busbar_icon.isEmpty()) {
		return false;
	}
	const QList<PartCategory> categories = database.categoryList();
	for (const PartCategory &category : categories) {
		if (category.icon == busbar_icon
				&& PartCategoryPath::isWithin(path, category.name)) {
			return true;
		}
	}
	return false;
}

bool PartCategoryIcons::isClimateCategory(const PartsDatabase &database, const QString &path)
{
	if (path.isEmpty()) return false;
	const QByteArray fan = builtinData(QStringLiteral("fan"));
	if (fan.isEmpty()) return false;
	for (const PartCategory &category : database.categoryList())
		if (category.icon == fan && PartCategoryPath::isWithin(path, category.name))
			return true;
	return false;
}

PartCategoriesDialog::PartCategoriesDialog(PartsDatabase &database, QWidget *parent) :
	QDialog(parent),
	m_db(database)
{
	setWindowTitle(tr("Categories of the parts"));
	resize(500, 560);

		//A tree: a category, then its subcategories (Brandon, 2026-11-21)
	m_tree = new QTreeWidget(this);
	m_tree->setObjectName(QStringLiteral("categories_tree"));
	m_tree->setHeaderHidden(true);
	m_tree->setIconSize(QSize(28, 28));

	auto *add_pb = new QPushButton(tr("Add..."), this);
	add_pb->setObjectName(QStringLiteral("add_category_pb"));
	auto *sub_pb = new QPushButton(tr("Add a subcategory..."), this);
	sub_pb->setObjectName(QStringLiteral("add_subcategory_pb"));
	auto *rename_pb = new QPushButton(tr("Rename..."), this);
	rename_pb->setObjectName(QStringLiteral("rename_category_pb"));
	auto *icon_pb = new QPushButton(tr("Icon"), this);
	icon_pb->setObjectName(QStringLiteral("icon_category_pb"));
	auto *icon_menu = new QMenu(icon_pb);
	icon_menu->addAction(tr("FaseCAD icons..."), this, &PartCategoriesDialog::chooseBuiltin);
	icon_menu->addAction(tr("Image file..."), this, &PartCategoriesDialog::chooseFile);
	icon_menu->addAction(tr("No icon"), this, [this]() {
		setIcon(current(), QByteArray());
	});
	icon_pb->setMenu(icon_menu);
	auto *remove_pb = new QPushButton(tr("Remove"), this);
	remove_pb->setObjectName(QStringLiteral("remove_category_pb"));
	auto *translate_pb = new QPushButton(QIcon::fromTheme(QStringLiteral("translate")), tr("Translate..."), this);
	translate_pb->setObjectName(QStringLiteral("translate_category_pb"));
	translate_pb->setToolTip(tr("The name of the category in other languages"));
	connect(translate_pb, &QPushButton::clicked, this, &PartCategoriesDialog::translate);
	m_on_selection = {sub_pb, rename_pb, translate_pb, icon_pb, remove_pb};

	connect(add_pb, &QPushButton::clicked, this, &PartCategoriesDialog::add);
	connect(sub_pb, &QPushButton::clicked, this, &PartCategoriesDialog::addSubcategory);
	connect(rename_pb, &QPushButton::clicked, this, &PartCategoriesDialog::rename);
	connect(remove_pb, &QPushButton::clicked, this, &PartCategoriesDialog::remove);
	connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &PartCategoriesDialog::chooseBuiltin);
	connect(m_tree, &QTreeWidget::currentItemChanged, this, [this]() {updateButtons();});

	auto *buttons_layout = new QVBoxLayout();
	buttons_layout->addWidget(add_pb);
	buttons_layout->addWidget(sub_pb);
	buttons_layout->addWidget(rename_pb);
	buttons_layout->addWidget(translate_pb);
	buttons_layout->addWidget(icon_pb);
	buttons_layout->addWidget(remove_pb);
	buttons_layout->addStretch();

	auto *top = new QHBoxLayout();
	top->addWidget(m_tree, 1);
	top->addLayout(buttons_layout);

	auto *close_box = new QDialogButtonBox(QDialogButtonBox::Close, this);
	connect(close_box, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *layout = new QVBoxLayout(this);
	layout->addLayout(top, 1);
	layout->addWidget(close_box);

	reload();
}

QString PartCategoriesDialog::current() const
{
	const QTreeWidgetItem *item = m_tree->currentItem();
	return item ? item->data(0, name_role).toString() : QString();
}

/**
	@brief PartCategoriesDialog::reload
	List the categories again, in a tree, @p select current
*/
void PartCategoriesDialog::reload(const QString &select)
{
	const QString keep = select.isEmpty() ? current() : select;
	m_tree->clear();
	QHash<QString, QTreeWidgetItem *> items;
	for (const PartCategory &category : m_db.categoryList()) {
		QTreeWidgetItem *parent = items.value(PartCategoryPath::parent(category.name).toLower());
		auto *item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
		item->setText(0, PartCategoryPath::leaf(m_db.categoryLabel(category.name)));
		item->setIcon(0, PartCategoryIcons::icon(category.icon));
		item->setData(0, name_role, category.name);
		const int own = m_db.partsInCategory(category.name);
		const int all = m_db.partsInCategory(category.name, true);
		item->setToolTip(0, all == own ? tr("%n part(s)", "", own)
									   : tr("%n part(s) with its subcategories", "", all));
		items.insert(category.name.toLower(), item);
		if (category.name.compare(keep, Qt::CaseInsensitive) == 0) {
			m_tree->setCurrentItem(item);
		}
	}
	m_tree->expandAll();
	updateButtons();
}

/**
	@brief PartCategoriesDialog::updateButtons
	The buttons of the category selected; Cables, which comes with
	FaseCAD, is neither renamed nor removed (Brandon, 2026-11-27)
*/
void PartCategoriesDialog::updateButtons()
{
	const bool fixed = PartsDatabase::isDefaultCategory(current());
		//Every category that comes with FaseCAD is kept (Brandon,
		//2026-12-18); only Cables is not renamed either
	const bool builtin = fixed || PartsDefaults::isBuiltinCategory(m_db, current());
	for (QPushButton *button : std::as_const(m_on_selection)) {
		const QString name = button->objectName();
		const bool locked = name == QLatin1String("rename_category_pb") ? fixed
				: name == QLatin1String("remove_category_pb") ? builtin : false;
		button->setEnabled(m_tree->currentItem() && !locked);
		if (name == QLatin1String("remove_category_pb")
				|| name == QLatin1String("rename_category_pb"))
			button->setToolTip(locked ? tr("This category comes with FaseCAD") : QString());
	}
}

bool PartCategoriesDialog::warn(bool ok, const QString &error)
{
	if (!ok) {
		QMessageBox::warning(this, windowTitle(), error);
	}
	return ok;
}

/**
	@brief PartCategoriesDialog::follow
	The paths of @p moved changed: those the caller was told of before
	follow them
*/
void PartCategoriesDialog::follow(const QHash<QString, QString> &moved)
{
		//Its names in other languages go with it
	for (auto change = moved.cbegin() ; change != moved.cend() ; ++change) {
		const QMap<QString, QString> texts = m_db.categoryTexts(change.key());
		if (texts.isEmpty()
				|| change.key().compare(change.value(), Qt::CaseInsensitive) == 0) continue;
		m_db.setCategoryTexts(change.key(), {});
			//A category removed goes into the one it was in, which has its own
		if (!change.value().isEmpty()
				&& PartCategoryPath::split(change.key()).size() == PartCategoryPath::split(change.value()).size())
			m_db.setCategoryTexts(change.value(), texts);
	}
	for (auto it = m_renamed.begin(); it != m_renamed.end(); ++it) {
		for (auto change = moved.cbegin() ; change != moved.cend() ; ++change) {
			if (it.value().compare(change.key(), Qt::CaseInsensitive) == 0) {
				it.value() = change.value();
				break;
			}
		}
	}
	for (auto change = moved.cbegin() ; change != moved.cend() ; ++change) {
		if (!m_renamed.contains(change.key())) {
			m_renamed.insert(change.key(), change.value());
		}
	}
}

void PartCategoriesDialog::addCategory(const QString &name)
{
	QString error;
	if (warn(m_db.addCategory(name, &error), error)) {
		m_changed = true;
		reload(PartCategoryPath::normalized(name));
	}
}

void PartCategoriesDialog::renameCategory(const QString &name, const QString &new_name)
{
	QString error;
	QHash<QString, QString> moved;
	if (warn(m_db.renameCategory(name, new_name, &error, &moved), error)) {
		m_changed = true;
		follow(moved);
		reload(PartCategoryPath::normalized(new_name));
	}
}

void PartCategoriesDialog::removeCategory(const QString &name)
{
	QString error;
	QHash<QString, QString> moved;
	if (warn(m_db.removeCategory(name, &error, &moved), error)) {
		m_changed = true;
		follow(moved);
		reload(PartCategoryPath::parent(name));
	}
}

void PartCategoriesDialog::setIcon(const QString &name, const QByteArray &icon)
{
	if (name.isEmpty()) {
		return;
	}
	QString error;
	if (warn(m_db.setCategoryIcon(name, icon, &error), error)) {
		m_changed = true;
		reload(name);
	}
}

void PartCategoriesDialog::add()
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("New category"),
											   tr("Name of the category:"),
											   QLineEdit::Normal, QString(), &ok);
	if (ok && !name.trimmed().isEmpty()) {
		addCategory(name);
	}
}

void PartCategoriesDialog::addSubcategory()
{
	const QString parent = current();
	if (parent.isEmpty()) {
		return;
	}
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("New subcategory"),
											   tr("Name of the subcategory of %1:").arg(parent),
											   QLineEdit::Normal, QString(), &ok);
	if (ok && !name.trimmed().isEmpty()) {
		addCategory(parent + PartCategoryPath::separator() + name.trimmed());
	}
}

void PartCategoriesDialog::setTexts(const QString &name, const QMap<QString, QString> &texts)
{
	QString error;
	if (warn(m_db.setCategoryTexts(name, texts, &error), error)) {
		m_changed = true;
		reload(name);
	}
}

/**
	@brief PartCategoriesDialog::translate
	The name of the selected category in each language
*/
void PartCategoriesDialog::translate()
{
	const QString name = current();
	if (name.isEmpty()) {
		return;
	}
	QDialog dialog(this);
	dialog.setWindowTitle(tr("%1 in other languages").arg(PartCategoryPath::leaf(name)));
	auto *layout = new QVBoxLayout(&dialog);
	QMap<QString, QString> texts = m_db.categoryTexts(name);
	QStringList languages = PartTranslations::languages();
	for (const QString &more : {QStringLiteral("ru"), QStringLiteral("uk"), QStringLiteral("pl"), QStringLiteral("cs")})
		if (!languages.contains(more)) languages << more;
	auto *table = new QTableWidget(int(languages.size()), 2, &dialog);
	table->setHorizontalHeaderLabels({tr("Language"), tr("Category")});
	table->verticalHeader()->hide();
	table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
	for (int row = 0 ; row < languages.size() ; ++row) {
		QString shown = PartTranslations::languageName(languages.at(row));
		if (shown.isEmpty() || shown == languages.at(row)) {
			shown = QLocale(languages.at(row)).nativeLanguageName();
			if (!shown.isEmpty()) shown[0] = shown.at(0).toUpper();
		}
		auto *language = new QTableWidgetItem(shown);
		language->setFlags(Qt::ItemIsEnabled);
		table->setItem(row, 0, language);
		table->setItem(row, 1, new QTableWidgetItem(texts.value(languages.at(row))));
	}
	table->resizeColumnToContents(0);
	layout->addWidget(table, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	layout->addWidget(buttons);
	dialog.resize(480, 460);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	for (int row = 0 ; row < languages.size() ; ++row)
		texts.insert(languages.at(row), table->item(row, 1)->text().trimmed());
	setTexts(name, texts);
}

void PartCategoriesDialog::rename()
{
	const QString name = current();
	if (name.isEmpty()) {
		return;
	}
	bool ok = false;
	const QString leaf = PartCategoryPath::leaf(name);
	const QString new_leaf = QInputDialog::getText(this, tr("Rename the category"),
												   tr("New name of the category:"),
												   QLineEdit::Normal, leaf, &ok);
	if (ok && !new_leaf.trimmed().isEmpty() && new_leaf.trimmed() != leaf) {
		const QString parent = PartCategoryPath::parent(name);
		renameCategory(name, parent.isEmpty()
					   ? new_leaf.trimmed()
					   : parent + PartCategoryPath::separator() + new_leaf.trimmed());
	}
}

void PartCategoriesDialog::remove()
{
	const QString name = current();
	if (name.isEmpty()) {
		return;
	}
	if (PartsDefaults::isBuiltinCategory(m_db, name)) {
		return;
	}
	const int count = m_db.partsInCategory(name);
	const QString parent = PartCategoryPath::parent(name);
	QStringList said{tr("Remove the category %1?").arg(name)};
	if (count) {
		said << (parent.isEmpty()
				 ? tr("Its %n part(s) are left without category.", "", count)
				 : tr("Its %n part(s) go to %1.", "", count).arg(parent));
	}
	if (m_db.partsInCategory(name, true) > count
		|| (m_tree->currentItem() && m_tree->currentItem()->childCount())) {
		said << tr("Its subcategories go up one level, with their parts.");
	}
	if (QMessageBox::question(this, tr("Remove the category"), said.join(QLatin1Char(' ')))
			== QMessageBox::Yes) {
		removeCategory(name);
	}
}

void PartCategoriesDialog::chooseBuiltin()
{
	const QString name = current();
	if (name.isEmpty()) {
		return;
	}
	PartCategoryIconPicker picker(this);
	if (picker.exec() == QDialog::Accepted && !picker.picked().isEmpty()) {
		setIcon(name, PartCategoryIcons::builtinData(picker.picked()));
	}
}

/**
	@brief PartCategoriesDialog::chooseFile
	An image of the user as the icon: an SVG as it is, another image made
	a PNG no larger than 64 pixels, to keep the database small
*/
void PartCategoriesDialog::chooseFile()
{
	const QString name = current();
	if (name.isEmpty()) {
		return;
	}
	const QString path = QFileDialog::getOpenFileName(
				this, tr("Icon of the category"), QString(),
				tr("Images (*.svg *.png *.jpg *.jpeg *.bmp *.ico)"));
	if (path.isEmpty()) {
		return;
	}
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly) || file.size() > largest_icon_file) {
		warn(false, tr("The file %1 cannot be read or is larger than 512 KB.")
			 .arg(QFileInfo(path).fileName()));
		return;
	}
	QByteArray data = file.readAll();
	if (!data.contains("<svg")) {
		QImage image;
		if (!image.loadFromData(data)) {
			warn(false, tr("The file %1 is not an image.").arg(QFileInfo(path).fileName()));
			return;
		}
		if (image.width() > 64 || image.height() > 64) {
			image = image.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
		data.clear();
		QBuffer buffer(&data);
		buffer.open(QIODevice::WriteOnly);
		image.save(&buffer, "PNG");
	} else if (PartCategoryIcons::icon(data).isNull()) {
		warn(false, tr("The file %1 is not an image.").arg(QFileInfo(path).fileName()));
		return;
	}
	setIcon(name, data);
}

PartCategoryIconPicker::PartCategoryIconPicker(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Icon of the category"));
	resize(560, 420);
	m_list = new QListWidget(this);
	m_list->setObjectName(QStringLiteral("builtin_icons_list"));
	m_list->setViewMode(QListView::IconMode);
	m_list->setIconSize(QSize(48, 48));
	m_list->setGridSize(QSize(104, 84));
	m_list->setResizeMode(QListView::Adjust);
	m_list->setMovement(QListView::Static);
	m_list->setWordWrap(true);
	for (const PartCategoryIcons::Builtin &builtin : PartCategoryIcons::builtins()) {
		auto *item = new QListWidgetItem(
					PartCategoryIcons::icon(PartCategoryIcons::builtinData(builtin.id)),
					builtin.name, m_list);
		item->setData(Qt::UserRole, builtin.id);
	}
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
	auto *layout = new QVBoxLayout(this);
	layout->addWidget(m_list, 1);
	layout->addWidget(buttons);
}

QString PartCategoryIconPicker::picked() const
{
	const QListWidgetItem *item = m_list->currentItem();
	return item ? item->data(Qt::UserRole).toString() : QString();
}
