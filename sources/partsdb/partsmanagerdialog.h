/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef PARTSMANAGERDIALOG_H
#define PARTSMANAGERDIALOG_H

#include "partsarchive.h"
#include "partsdatabase.h"

#include <QDialog>
#include <QIcon>
#include <QList>
#include <QPair>
#include <QTemporaryDir>

#include <functional>
#include <memory>

class PartThumbnails;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QSplitter;
class QTabWidget;
class QTableWidget;
class QTreeWidget;

/**
	@brief The PartsDatabaseChanges class tells that the parts manager
	wrote the parts database (a part saved or deleted, a file added or
	removed): what shows the parts, such as the parts collection of the
	collection panel, reads them again.
*/
class PartsDatabaseChanges : public QObject
{
	Q_OBJECT

	public:
		static PartsDatabaseChanges *instance();

	signals:
		void changed();
};

/**
	@brief The PartsManagerDialog class is the window where the user keeps
	the parts database : a tree of categories or manufacturers, a searchable
	table of parts, and the form of the selected part with its technical
	data, mounting data, functions, connection points, accessories, image,
	DXF drawing and 3D model.

	The window is not modal, so the user can look up parts while drawing.
	Only one is open at a time : use showManager().
*/
class PartPreview;
class QToolButton;

class PartsManagerDialog : public QDialog
{
	Q_OBJECT

	public:
			/// The parts manager, part @p part_id shown when it is given
		static void showManager(QWidget *parent, qint64 part_id = 0);
			/// Sends a .faspart somewhere, then calls done with what went
			/// wrong, empty when it is saved
		using ArchiveSaver = std::function<void(
				const QByteArray &faspart,
				const std::function<void(const QString &error)> &done)>;
			/// The form of the parts manager for one part which is not in
			/// the parts database: @p content, of the official catalog.
			/// It is kept in a database of its own while it is edited, and
			/// given to @p saver when saved. nullptr when it cannot be
		static PartsManagerDialog *editArchive(const PartsArchive::Content &content,
											   const ArchiveSaver &saver,
											   QWidget *parent, QString *error = nullptr);
			/// Show the part @p id: every part listed, it picked
		void goToPart(qint64 id);
			/// The window asking for the symbol of a part, which gives
			/// it as an ElementsLocation string (empty when cancelled).
			/// Without one, the symbol is typed.
		static void setSymbolChooser(
				std::function<QString(QWidget *parent)> chooser);
			/// How a symbol is opened in the symbol editor, from its
			/// ElementsLocation string and the parts database it may be
			/// kept in. Without one, it cannot be edited.
		static void setSymbolEditor(
				std::function<void(const QString &location, const QString &database)> editor);
			/// The name and icon a symbol is shown with in the Symbols
			/// tab, from the same. Without one, the string itself is shown.
		static void setSymbolDescriber(
				std::function<QPair<QIcon, QString>(const QString &location,
													const QString &database)> describer);
			/// How the symbols of a part are read for its .faspart, and
			/// put in the collection when one is imported. Without them a
			/// .faspart goes without symbols.
		static void setSymbolArchiver(PartsArchive::SymbolReader reader,
									  PartsArchive::SymbolWriter writer);
		~PartsManagerDialog() override;

	public slots:
		void reject() override;

	protected:
		void closeEvent(QCloseEvent *event) override;

	private:
		explicit PartsManagerDialog(QWidget *parent = nullptr);
			/// The one of editArchive()
		PartsManagerDialog(const ArchiveSaver &saver, QWidget *parent);
		bool loadArchive(const PartsArchive::Content &content, QString *error);
		void saveArchive();
		void archiveSaved(const PartsArchive::Content &content, const QString &error);
			/// The symbols kept with the part, to see one was edited
		QList<QByteArray> storedSymbols() const;
			/// The files of the part were written: told to what shows the
			/// parts, or still to be saved for editArchive()
		void databaseWritten();

		void buildUi();
		QWidget *buildGeneralTab();
		QWidget *buildMountingTab();
		QWidget *buildTechnicalTab();
		QWidget *buildFunctionsTab();
		QWidget *buildConnectionsTab();
		QWidget *buildAccessoriesTab();
		QWidget *buildCableTab();
		QWidget *buildFilesTab();
		QWidget *buildSymbolsTab();
		void exportParts(const QList<qint64> &ids);
		void importParts();
		void addSymbolRow(const QString &location);
		void moveSymbol(int step);
	public:
			/// Keep a symbol file in the parts database for the part shown
		bool importSymbolFile(const QString &path);
		bool importSymbolDefinition(const QString &base_name,
									const QByteArray &definition,
									const QString &shown);
	private:
		QLineEdit *addNumberEdit(QFormLayout *layout, const QString &label,
								 std::optional<double> Part::*member);

		void reloadTree();
		void reloadParts(qint64 select_id = 0);
		void treeSelectionChanged();
		void partSelectionChanged();
		qint64 selectedPartId() const;
			/// Every part selected in the table (Brandon, 2026-11-21)
		QList<qint64> selectedPartIds() const;
		void selectPart(qint64 id);
			/// The parts @p ids selected, @p current the one shown
		void selectParts(const QList<qint64> &ids, qint64 current);

		void showPart(const Part &part, bool is_new);
		Part partFromForm() const;
		void setModified(bool modified);
		bool maySwitchPart();
		bool save();
		void revert();
		void newPart();
		void duplicatePart();
		void removePart();

		void addTechnicalRow();
		void removeTechnicalRow();
			/// The selected rows of the technical data to the clipboard,
			/// a name and a value by line separated by a tab, as a
			/// spreadsheet copies them
		void copyTechnicalRows();
			/// Rows from the clipboard: a name already there takes the
			/// value pasted, the others are added under the selection
		void pasteTechnicalRows();
			/// The categories offered to the part, @p select chosen
		void fillCategories(const QString &select);
			/// The categories manager, from the end of the list of
			/// categories
		void manageCategories();

		void addFunctionRow();
		void removeFunctionRow();
		void moveFunctionRow(int delta);
		void setFunctionRow(int row, const PartFunction &function);
		PartFunction functionAt(int row) const;

		void addConnectionRow();
		void removeConnectionRow();
		void connectionsFromFunctions();
		void setConnectionRow(int row, const PartConnection &connection);
		bool connectionAt(int row, PartConnection *connection,
						  int *bad_column) const;

		void addAccessory();
		void removeAccessory();
		void appendAccessoryRow(const PartAccessory &accessory);

		void reloadFiles();
		void fileSelectionChanged();
		void addFile(PartFileKind kind);
		void linkFile();
		void saveFileAs();
		void removeFile();

		void showError(const QString &error);
		void showField(QWidget *field);
		static QString numberText(const std::optional<double> &value);
		static std::optional<double> numberFromText(const QString &text,
													bool *ok);
		static QString nextText(const QString &text);

			/// editArchive(): the folder of its database, removed after it
			/// is closed; the part as it was last saved, and its category
			/// as that database calls it
		std::unique_ptr<QTemporaryDir> m_archive_dir;
		ArchiveSaver m_archive_saver;
		PartsArchive::Content m_archive;
		QString m_archive_category;
		QList<QByteArray> m_archive_symbols;
		bool m_saving = false;
		bool m_close_when_saved = false;
			/// The path of the database shown
		QString m_db_path;
		PartsDatabase m_db;
		bool m_db_ok = false;
		Part m_current;
		bool m_is_new = false;
			/// The part a new one was duplicated from: its files are
			/// copied when the new one is saved (2026-12-14)
		qint64 m_duplicate_of = 0;
		bool m_modified = false;
		bool m_filling = false;

		QLabel *m_path_label = nullptr;
		QSplitter *m_splitter = nullptr;
		QComboBox *m_group_cb = nullptr;
		QTreeWidget *m_tree = nullptr;
		QLineEdit *m_search_le = nullptr;
		QTableWidget *m_parts_table = nullptr;
		QPushButton *m_new_pb = nullptr;
		QPushButton *m_duplicate_pb = nullptr;
		QPushButton *m_remove_pb = nullptr;
		QWidget *m_form = nullptr;
		QTabWidget *m_tabs = nullptr;
		struct TextEdit {
			QString Part::*member;
			QLineEdit *edit;
		};
		struct NumberEdit {
			std::optional<double> Part::*member;
			QLineEdit *edit;
		};
		QList<TextEdit> m_text_edits;
		QList<NumberEdit> m_number_edits;
		QPlainTextEdit *m_notes_te = nullptr;
		QSpinBox *m_cores_sb = nullptr;
			/// The category of the part, picked in a list (Brandon,
			/// 2026-11-21) with "Manage categories..." at its end
		QComboBox *m_category_cb = nullptr;
		QString m_category_shown;
			/// The pictures of the first column of the table of the parts
		PartThumbnails *m_thumbnails = nullptr;
		QTableWidget *m_technical_table = nullptr;
			/// The description and the model in other languages: a row
			/// per language (PartTranslations)
		QTableWidget *m_translations_table = nullptr;
			/// Shown only for a part of the category Cables
		QWidget *m_cable_tab = nullptr;
			/// Shown only for a part of a busbar category
		QWidget *m_busbar_tab = nullptr;
		QFormLayout *m_mounting_layout = nullptr;
		QLineEdit *m_power_loss_edit = nullptr;
		QLineEdit *m_cooling_edit = nullptr;
		QLineEdit *m_airflow_edit = nullptr;
		QComboBox *m_climate_kind_cb = nullptr;
		QWidget *buildBusbarTab();
		QWidget *buildTranslationsTab();
		void editTranslations(int column, const QString &label);
		int translationRow(const QString &language) const;
		QString shownTranslation(const Part &part, int column) const;
		void showTranslatedTexts();
		void showCableTab();
		QTableWidget *m_functions_table = nullptr;
		QTableWidget *m_connections_table = nullptr;
		QTableWidget *m_accessories_table = nullptr;
		QListWidget *m_files_list = nullptr;
		QListWidget *m_symbols_list = nullptr;
		QLabel *m_files_hint = nullptr;
		QLabel *m_preview_label = nullptr;
		QList<QPushButton *> m_file_buttons;
		PartPreview *m_preview = nullptr;
		QSplitter *m_form_splitter = nullptr;
		QToolButton *m_preview_tb = nullptr;
			/// Show the files of the part shown in the preview
		void refreshPreview();
		QPushButton *m_plate_pb = nullptr;
		void choosePlate();
		QPushButton *m_axes_pb = nullptr;
		void editStepAxes();
		QPushButton *m_save_file_pb = nullptr;
		QPushButton *m_remove_file_pb = nullptr;
		QPushButton *m_save_pb = nullptr;
		QPushButton *m_revert_pb = nullptr;
};

#endif // PARTSMANAGERDIALOG_H
