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
#include <QMenu>
#include "projectview.h"
#include "branding/projectextensions.h"
#include "utils/qetsettings.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "autoNum/assignvariables.h"
#include "cabinet/cabinetdialogs.h"
#include "diagram.h"
#include "diagramview.h"
#include "editor/ui/qetelementeditor.h"
#include "exportdialog.h"
#include "qetapp.h"
#include "qeticons.h"
#include "qetmessagebox.h"
#include "qetproject.h"
#include "titleblock/qettemplateeditor.h"
#include "ui/borderpropertieswidget.h"
#include "ui/conductorpropertieswidget.h"
#include "ui/dialogwaiting.h"
#include "ui/projectpropertiesdialog.h"
#include "ui/titleblockpropertieswidget.h"
#include "undocommand/movediagramcommand.h"
#include "undocommand/removediagramcommand.h"

/**
	Constructeur
	@param project projet a visualiser
	@param parent Widget parent
*/
ProjectView::ProjectView(QETProject *project, QWidget *parent) :
	QWidget(parent),
	m_project(nullptr)
{
	initActions();
	initWidgets();
	initLayout();

	setProject(project);
}

/**
	Destructeur
	Supprime les DiagramView embarquees
*/
ProjectView::~ProjectView()
{
	if (m_split_view) {
		QSettings().setValue(QStringLiteral("diagrameditor/split_view_sizes"),
							 m_splitter->saveState());
		delete m_split_view;
		m_split_view = nullptr;
	}
	for (auto dv_ : m_diagram_ids.values())
		dv_->deleteLater();
}

/**
	@return le projet actuellement visualise par le ProjectView
*/
QETProject *ProjectView::project()
{
	return(m_project);
}

/**
	@brief ProjectView::setProject
	Set the project display by the project view
	@param project
*/
void ProjectView::setProject(QETProject *project)
{
	if (!m_project)
	{
		m_project = project;
		connect(m_project, &QETProject::projectTitleChanged, this, &ProjectView::updateWindowTitle);
		connect(m_project, &QETProject::projectModified, this, &ProjectView::updateWindowTitle);
		connect(m_project, &QETProject::readOnlyChanged, this, &ProjectView::adjustReadOnlyState);
		connect(m_project, &QETProject::addAutoNumDiagram, [this](){this->project()->addNewDiagram();});

		connect(m_project, &QETProject::diagramAdded, [this](QETProject *project, Diagram *diagram) {
			Q_UNUSED(project)
			this->diagramAdded(diagram);
		});
		connect(m_project, &QETProject::diagramRemoved, [this](QETProject *project, Diagram *diagram) {
			Q_UNUSED(project)
			this->diagramRemoved(diagram);
		});

		adjustReadOnlyState();
		loadDiagrams();
	}
}

/**
	@return la liste des schemas ouverts dans le projet
*/
QList<DiagramView *> ProjectView::diagram_views() const
{
	return(m_diagram_view_list);
}

/**
	@brief ProjectView::currentDiagram
	@return The current active diagram view or nullptr if there isn't diagramView in this project view.
*/
DiagramView *ProjectView::currentDiagram() const
{
	if (m_split_view && m_split_focused)
		return m_split_view;
	int current_tab_index = m_tab -> currentIndex();
	if (current_tab_index == -1)
		return nullptr;
	return(m_diagram_ids[current_tab_index]);
}

/**
	Gere la fermeture du schema.
	@param qce Le QCloseEvent decrivant l'evenement
*/
void ProjectView::closeEvent(QCloseEvent *qce) {
	bool can_close_project = tryClosing();
	if (can_close_project) {
		qce -> accept();
		emit(projectClosed(this));
	} else {
		qce -> ignore();
	}
}

/**
	@brief change current diagramview to next folio
*/
void ProjectView::changeTabDown()
{
	DiagramView *nextDiagramView = this->nextDiagram();
	if (nextDiagramView!=nullptr){
		rebuildDiagramsMap();
		takeOutTab(nextDiagramView);
		m_tab -> setCurrentWidget(nextDiagramView);
	}
}

/**
	@return next folio of current diagramview
*/
DiagramView *ProjectView::nextDiagram()
{
	int current_tab_index = m_tab -> currentIndex();
	int next_tab_index = current_tab_index + 1;	//get next tab index
	if (next_tab_index<m_diagram_ids.count()) //if next tab index >= greatest tab the last tab is activated so no need to change tab.
		return(m_diagram_ids[next_tab_index]);
	else
		return nullptr;
}

/**
	@brief change current diagramview to previous tab
*/
void ProjectView::changeTabUp()
{
	DiagramView *previousDiagramView = this->previousDiagram();
	if (previousDiagramView!=nullptr){
		rebuildDiagramsMap();
		takeOutTab(previousDiagramView);
		m_tab -> setCurrentWidget(previousDiagramView);
	}
}

/**
	@return previous folio of current diagramview
*/
DiagramView *ProjectView::previousDiagram()
{
	int current_tab_index = m_tab -> currentIndex();
	int previous_tab_index = current_tab_index - 1;	//get previous tab index
	if (previous_tab_index>=0) //if previous tab index = 0 then the first tab is activated so no need to change tab.
		return(m_diagram_ids[previous_tab_index]);
	else
		return nullptr;
}

/**
	@brief change current diagramview to last tab
*/
void ProjectView::changeLastTab()
{
	DiagramView *lastDiagramView = this->lastDiagram();
	takeOutTab(lastDiagramView);
	m_tab->setCurrentWidget(lastDiagramView);
}

/**
	@return last folio of current project
*/
DiagramView *ProjectView::lastDiagram()
{
	return(m_diagram_ids.last());
}

/**
	@brief change current diagramview to first tab
*/
void ProjectView::changeFirstTab()
{
	DiagramView *firstDiagramView = this->firstDiagram();
	takeOutTab(firstDiagramView);
	m_tab->setCurrentWidget(firstDiagramView);
}

/**
	@return first folio of current project, or nullptr if the project
	has no diagram.
*/
DiagramView *ProjectView::firstDiagram()
{
	if (m_diagram_ids.isEmpty()) {
		return(nullptr);
	}
	return(m_diagram_ids.first());
}


/**
	Cette methode essaye de fermer successivement les editeurs d'element puis
	les schemas du projet. L'utilisateur peut refuser de fermer un schema ou un
	editeur.
	@return true si tout a pu etre ferme, false sinon
	@see tryClosingElementEditors()
	@see tryClosingDiagrams()
*/
bool ProjectView::tryClosing()
{
	if (!m_project) return(true);

	// First step: require external editors closing -- users may either cancel
	// the whole closing process or save (and therefore add) content into this
	// project. Of course, they may also discard them.
	if (!tryClosingElementEditors()) {
		return(false);
	}

	// Check how different the current situation is from a brand new, untouched project
	if (m_project -> filePath().isEmpty() && !m_project -> projectWasModified()) {
		return(true);
	}

	// Second step: users are presented with a dialog that enables them to
	// choose whether they want to:
	//   - cancel the closing process,
	//   - discard all modifications,
	//   - or specify what is to be saved, i.e. they choose whether they wants to
	// save/give up/remove diagrams considered as modified.
	int user_input = tryClosingDiagrams();
	if (user_input == QMessageBox::Cancel) {
		return(false); // the closing process was cancelled
	} else if (user_input == QMessageBox::Discard) {
		return(true); // all modifications were discarded
	}

	// Check how different the current situation is from a brand new, untouched project (yes , again)
	if (m_project -> filePath().isEmpty() && !m_project -> projectWasModified()) {
		return(true);
	}

	if (m_project -> filePath().isEmpty()) {
		QString filepath = askUserForFilePath();
		if (filepath.isEmpty()) return(false); // users may cancel the closing
	}
	bool cancelled = false;
	QETResult result = writeProject(&cancelled);
	if (cancelled) return(false);
	updateWindowTitle();
	if (!result.isOk()) emit(errorEncountered(result.errorMessage()));
	return(result.isOk());
}

/**
	Un projet comporte des elements integres. Cette methode ferme les editeurs
	d'elements associes a ce projet. L'utilisateur peut refuser la fermeture
	d'un editeur d'element.
	@return true si tous les editeurs d'element ont pu etre fermes, false sinon
*/
bool ProjectView::tryClosingElementEditors()
{
	if (!m_project) return(true);
	/*
		La QETApp permet d'acceder rapidement aux editeurs d'element
		editant un element du projet.
	*/
	QList<QETElementEditor *> editors = QETApp::elementEditors(m_project);
	foreach(QETElementEditor *editor, editors) {
		if (!editor -> close()) return(false);
	}

	QList<QETTitleBlockTemplateEditor *> template_editors = QETApp::titleBlockTemplateEditors(m_project);
	foreach(QETTitleBlockTemplateEditor *template_editor, template_editors) {
		if (!template_editor -> close()) return(false);
	}
	return(true);
}

/**
	@brief ProjectView::tryClosingDiagrams
	try to close this project, if diagram or project option are changed
	a dialog ask if user want to save the modification.
	@return the answer of dialog or discard if no change.
*/
int ProjectView::tryClosingDiagrams()
{
	if (!m_project) return(QMessageBox::Discard);

	if (!project()->projectOptionsWereModified() &&
		project()->undoStack()->isClean() &&
		!project()->filePath().isEmpty()) {
		// nothing was modified, and we have a filepath, i.e. everything was already
		// saved, i.e we can close the project right now
		return(QMessageBox::Discard);
	}

	QString title = project()->title();
	if (title.isEmpty()) title = "FaseCAD ";

	int close_dialog = QMessageBox::question(this, title,
								   tr("The project was modified.\n"
									  "Do you want to save changes?"),
								   QMessageBox::Save | QMessageBox::Discard
								   | QMessageBox::Cancel,
								   QMessageBox::Save);

	return(close_dialog);
}

/**
	Ask the user to provide a file path in which the currently edited project will
	be saved.
	@param assign When true, assign the provided filepath to the project through
	setFilePath(). Defaults to true.
	@return the file path, or an empty string if none were provided
*/
QString ProjectView::askUserForFilePath(bool assign) {
	// ask the user for a filepath in order to save the project
		//FaseCAD saves as .edrw, .edrwz and .edrwdb (ProjectExtensions)
	const QString qet_filter = tr("Project QElectroTech (*%1)", "filetypes allowed when saving a project file").arg(ProjectExtensions::xml());
	const QString qetz_filter = tr("Zipped project QElectroTech (*%1)", "filetypes allowed when saving a project file").arg(ProjectExtensions::zipped());
		//One SQLite file, offered only with its setting on (experimental)
	const QString qetdb_filter = tr("Project QElectroTech, one database file (*%1)", "filetypes allowed when saving a project file").arg(ProjectExtensions::database());
		//A project is saved as a .qetz unless a .qet is chosen
		//(stage D1)
	QString selected_filter = qetz_filter;
	QString filters = qetz_filter + ";;" + qet_filter;
	if (QetSettings::qetdbEnabled())
		filters += ";;" + qetdb_filter;
	QString filepath = QFileDialog::getSaveFileName(
		this,
		tr("Save as", "dialog title"),
		m_project -> currentDir() + "/" + tr("untitled")
				+ (selected_filter == qetz_filter ? ProjectExtensions::zipped() : ProjectExtensions::xml()),
		filters,
		&selected_filter
	);

	// if no filepath is provided, return an empty string
	if (filepath.isEmpty()) return(filepath);

	// Ensure the path ends with exactly one .qet extension, regardless of
	// whether the active file dialog already appended one. Whether it does
	// depends on which backend actually shows the dialog (Qt's own vs. the
	// xdg-desktop-portal used by sandboxed Snap/Flatpak builds), and that
	// isn't reliably predictable from environment variables alone -- an
	// earlier attempt at that (only appending when *not* Snap/Flatpak,
	// assuming the portal always appends it) left Snap saves with no
	// extension at all whenever the portal didn't (bugtracker #270).
	// Stripping any existing suffix first and re-appending it once is
	// correct either way.
	// Zipped (.qetz) when that file type is chosen, or when the name typed
	// says .qetz anywhere in its trailing extensions: typing "plan.qetz"
	// over the selected "untitled" of "untitled.qet" gives "plan.qetz.qet"
	// with the GTK dialog, and still means a .qetz.
	bool zipped = selected_filter == qetz_filter;
	bool database = selected_filter == qetdb_filter;
		//The old names (.qet, .qetz, .qetdb) typed in say the same, and
		//are written with FaseCAD's own
	for (bool stripped = true; stripped; ) {
		stripped = false;
		for (const QString &suffix : ProjectExtensions::all()) {
			if (!filepath.endsWith(suffix, Qt::CaseInsensitive)) continue;
			if (ProjectExtensions::isZipped(suffix)) zipped = true;
			if (ProjectExtensions::isDatabase(suffix)) database = QetSettings::qetdbEnabled();
			filepath.chop(suffix.size());
			stripped = true;
			break;
		}
	}
	filepath += database ? ProjectExtensions::database()
			     : zipped ? ProjectExtensions::zipped() : ProjectExtensions::xml();

		//Not onto a file someone else has open
	if (!refuseIfLockedByOther(filepath)) return(QString());

		//A .qetdb does not store bridges yet -- the hand is asked
		//rather than the bridges vanish without a word on the next
		//open of the file (review of #1651)
	if (database && !m_project->bridges().isEmpty()) {
		const auto answer = QMessageBox::question(
					this,
					tr("Save as .qetdb?", "dialog title"),
					tr("%n bridge(s) are drawn in this project. The .qetdb "
					   "format does not store bridges yet -- they are kept in "
					   "the normal .qet format only. Save it as .qetdb anyway?",
					   "also asked when the file name says .qetdb",
					   int(m_project->bridges().size())),
					QMessageBox::Yes | QMessageBox::No,
					QMessageBox::No);
		if (answer != QMessageBox::Yes) {
			return QString();
		}
	}

	if (assign) {
		// assign the provided filepath to the currently edited project
		m_project -> setFilePath(filepath);
	}

	return(filepath);
}

/**
	@brief ProjectView::refuseIfLockedByOther
	@return false, after telling the user, when another session holds the
	lock of the file @p filepath this project is about to be saved to
*/
bool ProjectView::refuseIfLockedByOther(const QString &filepath)
{
	if (!ProjectLock::mayTake()) return(true);
	const ProjectLock::Holder holder = ProjectLock::liveHolder(
				filepath, m_project && m_project->lock() ? m_project->lock()->session() : QString());
	if (!holder.valid) return(true);
	QMessageBox::warning(
		this,
		tr("Project in use", "message box title"),
		tr("%1 is open by %2 on %3. Choose another file name, or save again "
		   "once it has been closed there.")
			.arg(QFileInfo(filepath).fileName(), holder.user, holder.host));
	return(false);
}

/**
	@return the QETResult object to be returned when it appears this project
	view is not associated to any project.
*/
QETResult ProjectView::noProjectResult() const
{
	QETResult no_project(tr("no active project", "error message"), false);
	return(no_project);
}

/**
 * @brief ProjectView::removeDiagram
 * Remove a diagram (folio) of the project
 * @param diagram_view : diagram view to remove
 * @param silent : if true, bypasses the confirmation message box
 */
void ProjectView::removeDiagram(DiagramView *diagram_view, bool silent)
{
	if (!diagram_view)
		return;
	if (m_project -> isReadOnly())
		return;
	if (!m_diagram_ids.values().contains(diagram_view))
		return;

	if (!silent) {
		//Ask confirmation to user.
		int answer = QET::QetMessageBox::question(
			this,
			tr("Delete this sheet ?", "message box title"),
												  tr("Are you sure you want to delete this sheet from the project?", "message box content"),
												  QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
											QMessageBox::No
		);
		if (answer != QMessageBox::Yes) {
			return;
		}
	}

	m_project->undoStack()->push(new RemoveDiagramCommand(m_project, diagram_view->diagram()));
}

/**
	@brief ProjectView::diagramRemoved
	Slot called when the project emits diagramRemoved (either from a direct,
	non-undoable QETProject::removeDiagram() call, or -- the normal UI path
	-- from a RemoveDiagramCommand's redo()/undo()). Tears down the tab and
	DiagramView for the given diagram; the diagram itself is left untouched,
	since by this point it has already been detached (and possibly parked
	for undo) by the caller.
	@param diagram
*/
void ProjectView::diagramRemoved(Diagram *diagram)
{
		//The second pane must not keep a view of a folio going away
	if (m_split_view && m_split_view->diagram() == diagram)
		setSplitView(false);
	fillSplitTabs();

	DiagramView *diagram_view = findDiagram(diagram);
	if (!diagram_view)
		return;

	int index_to_remove = m_diagram_ids.key(diagram_view);
	m_tab->removeTab(index_to_remove);
	m_diagram_view_list.removeAll(diagram_view);
	rebuildDiagramsMap();

	emit(diagramRemoved(diagram_view));
	delete diagram_view;

	updateAllTabsTitle();
	m_project -> setModified(true);
}

/**
 * Enleve un schema du ProjectView
 * @param diagram Schema a enlever
 * @param silent  Si vrai, supprime sans demander confirmation
 */
void ProjectView::removeDiagram(Diagram *diagram, bool silent) {
	if (!diagram) return;

	if (DiagramView *diagram_view = findDiagram(diagram)) {
		removeDiagram(diagram_view, silent);
	}
}

/**
	@brief ProjectView::putAwayTab
	Take the tab @p tab away; the sheet stays in the project. The last one
	shown stays.
*/
void ProjectView::putAwayTab(int tab)
{
	if (visibleTabs(m_tab) < 2 || tab < 0 || tab >= m_tab->count()) return;
	m_tab->setTabVisible(tab, false);
}

/**
	@brief ProjectView::takeOutTab
	Show the tab of @p view again when it was put away
*/
void ProjectView::takeOutTab(QWidget *view)
{
	const int tab = m_tab->indexOf(view);
	if (tab >= 0 && !m_tab->isTabVisible(tab)) m_tab->setTabVisible(tab, true);
}

/**
	Active l'onglet adequat pour afficher le schema passe en parametre
	@param diagram Schema a afficher
*/
void ProjectView::showDiagram(DiagramView *diagram) {
	if (!diagram) return;
	takeOutTab(diagram);
	m_tab -> setCurrentWidget(diagram);
}

/**
	Active l'onglet adequat pour afficher le schema passe en parametre
	@param diagram Schema a afficher
*/
void ProjectView::showDiagram(Diagram *diagram) {
	if (!diagram) return;
		//Two panes: each keeps its own folio. A folio already shown in a
		//pane stays there (an undo in the second pane must not change the
		//tab of the first one), another one goes to the pane with the
		//focus (Brandon, 2026-12-22)
	if (m_split_view) {
		if (m_split_view->diagram() == diagram) return;
		DiagramView *tab_view = m_diagram_ids.value(m_tab->currentIndex());
		if (tab_view && tab_view->diagram() == diagram) return;
		if (m_split_focused) {
			setSplitDiagram(diagram);
			return;
		}
	}
	if (DiagramView *diagram_view = findDiagram(diagram)) {
		takeOutTab(diagram_view);
		m_tab -> setCurrentWidget(diagram_view);
	}
}

/**
	Enable the user to edit properties of the current project through a
	configuration dialog.
*/
void ProjectView::editProjectProperties()
{
	if (!m_project) return;
	ProjectPropertiesDialog dialog(m_project, parentWidget());
	dialog.exec();
}

/**
	Edite les proprietes du schema courant
*/
void ProjectView::editCurrentDiagramProperties()
{
	editDiagramProperties(currentDiagram());
}

/**
	Edite les proprietes du schema diagram_view
*/
void ProjectView::editDiagramProperties(DiagramView *diagram_view) {
	if (!diagram_view) return;
	showDiagram(diagram_view);
	diagram_view -> editDiagramProperties();
}

/**
	Edite les proprietes du schema diagram
*/
void ProjectView::editDiagramProperties(Diagram *diagram) {
	editDiagramProperties(findDiagram(diagram));
}

/**
	Deplace le schema diagram_view vers le haut / la gauche
*/
void ProjectView::moveDiagramUp(DiagramView *diagram_view) {
	if (!diagram_view) return;

	int diagram_view_position = m_diagram_ids.key(diagram_view);
	if (!diagram_view_position) {
		// le schema est le premier du projet
		return;
	}
	m_project->undoStack()->push(new MoveDiagramCommand(this, diagram_view->diagram(), diagram_view_position - 1));
}

/**
	Deplace le schema diagram vers le haut / la gauche
*/
void ProjectView::moveDiagramUp(Diagram *diagram) {
	moveDiagramUp(findDiagram(diagram));
}

/**
	Deplace le schema diagram_view vers le bas / la droite
*/
void ProjectView::moveDiagramDown(DiagramView *diagram_view) {
	if (!diagram_view) return;

	int diagram_view_position = m_diagram_ids.key(diagram_view);
	if (diagram_view_position + 1 == m_diagram_ids.count()) {
		// le schema est le dernier du projet
		return;
	}
	m_project->undoStack()->push(new MoveDiagramCommand(this, diagram_view->diagram(), diagram_view_position + 1));
}

/**
	Deplace le schema diagram vers le bas / la droite
*/
void ProjectView::moveDiagramDown(Diagram *diagram) {
	moveDiagramDown(findDiagram(diagram));
}

/*
	Deplace le schema diagram_view vers le haut / la gauche en position 0
*/
void ProjectView::moveDiagramUpTop(DiagramView *diagram_view)
{
	if (!diagram_view) return;

	int diagram_view_position = m_diagram_ids.key(diagram_view);
	if (!diagram_view_position) {
		// le schema est le premier du projet
		return;
	}
	m_project->undoStack()->push(new MoveDiagramCommand(this, diagram_view->diagram(), 0));
}

/*
	Deplace le schema diagram vers le haut / la gauche en position 0
*/
void ProjectView::moveDiagramUpTop(Diagram *diagram)
{
	moveDiagramUpTop(findDiagram(diagram));
}

/**
	Deplace le schema diagram_view vers le haut / la gauche x10
*/
void ProjectView::moveDiagramUpx10(DiagramView *diagram_view) {
	if (!diagram_view) return;

	int diagram_view_position = m_diagram_ids.key(diagram_view);
	if (!diagram_view_position) {
		// le schema est le premier du projet
		return;
	}
	m_project->undoStack()->push(new MoveDiagramCommand(this, diagram_view->diagram(), diagram_view_position - 10));
}

/**
	Deplace le schema diagram vers le haut / la gauche x10
*/
void ProjectView::moveDiagramUpx10(Diagram *diagram) {
	moveDiagramUpx10(findDiagram(diagram));
}

/**
 * @brief ProjectView::moveDiagramUpx100
 * Moves the diagram_view up / left x100
 * @param diagram_view View to move
 */
void ProjectView::moveDiagramUpx100(DiagramView *diagram_view) {
	if (!diagram_view) return;

	int diagram_view_position = m_diagram_ids.key(diagram_view);
	if (!diagram_view_position) {
		// The diagram is the first of the project
		return;
	}
	m_project->undoStack()->push(new MoveDiagramCommand(this, diagram_view->diagram(), diagram_view_position - 100));
}

/**
 * @brief ProjectView::moveDiagramUpx100
 * Moves the diagram up / left x100
 * @param diagram Diagram to move
 */
void ProjectView::moveDiagramUpx100(Diagram *diagram) {
	moveDiagramUpx100(findDiagram(diagram));
}

/**
 * @brief ProjectView::moveDiagramDownx100
 * Moves the diagram_view down / right x100
 * @param diagram_view View to move
 */
void ProjectView::moveDiagramDownx100(DiagramView *diagram_view) {
	if (!diagram_view) return;

	int diagram_view_position = m_diagram_ids.key(diagram_view);
	if (diagram_view_position + 1 == m_diagram_ids.count()) {
		// The diagram is the last of the project
		return;
	}
	m_project->undoStack()->push(new MoveDiagramCommand(this, diagram_view->diagram(), diagram_view_position + 100));
}

/**
 * @brief ProjectView::moveDiagramDownx100
 * Moves the diagram down / right x100
 * @param diagram Diagram to move
 */
void ProjectView::moveDiagramDownx100(Diagram *diagram) {
	moveDiagramDownx100(findDiagram(diagram));
}

/**
	Deplace le schema diagram_view vers le bas / la droite x10
*/
void ProjectView::moveDiagramDownx10(DiagramView *diagram_view) {
	if (!diagram_view) return;

	int diagram_view_position = m_diagram_ids.key(diagram_view);
	if (diagram_view_position + 1 == m_diagram_ids.count()) {
		// le schema est le dernier du projet
		return;
	}
	m_project->undoStack()->push(new MoveDiagramCommand(this, diagram_view->diagram(), diagram_view_position + 10));
}

/**
	Deplace le schema diagram vers le bas / la droite x10
*/
void ProjectView::moveDiagramDownx10(Diagram *diagram) {
	moveDiagramDownx10(findDiagram(diagram));
}

/**
	Exporte le schema.
*/
void ProjectView::exportProject()
{
	if (!m_project) return;

	ExportDialog ed(m_project, parentWidget());
#ifdef Q_OS_MACOS
	ed.setWindowFlags(Qt::Sheet);
#endif
	ed.exec();
}

/**
	Save project properties along with all modified diagrams.
	@see filePath()
	@see setFilePath()
	@return a QETResult object reflecting the situation
*/
QETResult ProjectView::save()
{
	return(doSave());
}

/**
	Ask users for a filepath in order to save the project.
	@param options May be used to specify what should be saved; defaults to
	all modified diagrams.
	@return a QETResult object reflecting the situation; note that a valid
	QETResult object is returned if the operation was cancelled.
*/
QETResult ProjectView::saveAs()
{
	if (!m_project) return(noProjectResult());

	QString filepath = askUserForFilePath();
	if (filepath.isEmpty()) return(QETResult());
	return(doSave());
}

/**
	@brief ProjectView::saveCopyForOlderVersions
	Ask for a .qet path and write the project there, for a version of
	QElectroTech that cannot open a .qetz. The project keeps its file.
	@return a QETResult object reflecting the situation; a valid one if
	the operation was cancelled
*/
QETResult ProjectView::saveCopyForOlderVersions()
{
	if (!m_project) return(noProjectResult());

	QString base = m_project->filePath().isEmpty()
			? m_project->currentDir() + "/" + tr("untitled")
			: m_project->filePath();
	for (const QString &suffix : ProjectExtensions::all())
		if (base.endsWith(suffix, Qt::CaseInsensitive)) { base.chop(suffix.size()); break; }
	QString path = QFileDialog::getSaveFileName(
				this,
				tr("Save a copy for an older QElectroTech", "dialog title"),
				base + ".qet",
				tr("Project QElectroTech (*.qet)", "filetypes allowed when saving a project file"));
	if (path.isEmpty()) return(QETResult());
	if (!path.endsWith(".qet", Qt::CaseInsensitive)) path += ".qet";
	return(m_project->writeCopyForOlderVersions(path));
}

/**
	@brief ProjectView::writeProject
	Write the project file. If the file was changed on disk since this QET
	read or wrote it, ask what to do first: a plain save would replace
	the other change.
	@param cancelled set to true if the user gave up, or chose to save a
	copy and did not complete it: nothing was saved to the project's file
	@return the result of the write
*/
QETResult ProjectView::writeProject(bool *cancelled)
{
	*cancelled = false;
	QDateTime when;
	if (!m_project -> changedOnDisk(&when)) {
		return(m_project -> write());
	}

	const QString name = QFileInfo(m_project -> filePath()).fileName();
	QMessageBox box(QMessageBox::Warning,
					tr("File changed on disk", "message box title"),
					tr("Someone else changed %1 on disk at %2 since you opened it.\n\n"
					   "Saving over it would lose their changes.")
						.arg(name, QLocale::system().toString(when, QLocale::ShortFormat)),
					QMessageBox::NoButton, this);
	QPushButton *copy_button = box.addButton(tr("Save as a copy"), QMessageBox::AcceptRole);
	QPushButton *overwrite_button = box.addButton(tr("Overwrite"), QMessageBox::DestructiveRole);
	box.addButton(QMessageBox::Cancel);
	box.setDefaultButton(copy_button);
	box.setEscapeButton(QMessageBox::Cancel);
	box.exec();

	if (box.clickedButton() == overwrite_button) {
		return(m_project -> write(true));
	}
	if (box.clickedButton() == copy_button) {
		QETResult result = saveAs();
			//The Save As dialog was cancelled: the project is still modified
		if (m_project -> projectWasModified()) *cancelled = true;
		return(result);
	}
	*cancelled = true;
	return(QETResult());
}

/**
	Save project content, then write the project file. May
	call saveAs if no filepath was provided before.
	@return a QETResult object reflecting the situation; note that a valid
	QETResult object is returned if the operation was cancelled.
*/
QETResult ProjectView::doSave()
{
	if (!m_project) return(noProjectResult());

	if (m_project -> filePath().isEmpty()) {
		// The project has not been saved to a file yet,
		// so save() actually means saveAs().
		return(saveAs());
	}

	// write to file
	bool cancelled = false;
	QETResult result = writeProject(&cancelled);
	if (cancelled) return(QETResult());
	updateWindowTitle();
	// This marks the stack's current index as the new "saved" point (so isClean()/cleanChanged() correctly
	// resume tracking unsaved changes from here) without discarding the undo history. Edits made before this save 
	// stay undoable for the rest of the session.
	project()->undoStack()->setClean();
	return(result);
}

/**
	Allow the user to clean the project, which includes:
	  * deleting unused title block templates
	  * deleting unused elements
	  * deleting empty categories
	@return an integer value above zero if elements and/or categories were
	cleaned.
*/
int ProjectView::cleanProject()
{
	if (!m_project) return(0);

	// s'assure que le schema n'est pas en lecture seule
	if (m_project -> isReadOnly()) {
		QET::QetMessageBox::critical(
			this,
			tr("Read-only project", "message box title"),
			tr("This project is read-only. Thus it can not be cleaned.", "message box content")
		);
		return(0);
	}

	// construit un petit dialogue pour parametrer le nettoyage
	QCheckBox *clean_tbt		= new QCheckBox(tr("delete unused templates in the project"));
	QCheckBox *clean_elements   = new QCheckBox(tr("Delete unused elements in  the project"));
	QCheckBox *clean_categories = new QCheckBox(tr("Delete empty categories"));
	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

	clean_tbt		-> setChecked(true);
	clean_elements   -> setChecked(true);
	clean_categories -> setChecked(true);

	QDialog clean_dialog(parentWidget());
#ifdef Q_OS_MACOS
	clean_dialog.setWindowFlags(Qt::Sheet);
#endif

	clean_dialog.setWindowTitle(tr("Clean project", "window title"));
	QVBoxLayout *clean_dialog_layout = new QVBoxLayout();
	clean_dialog_layout -> addWidget(clean_tbt);
	clean_dialog_layout -> addWidget(clean_elements);
	clean_dialog_layout -> addWidget(clean_categories);
	clean_dialog_layout -> addWidget(buttons);
	clean_dialog.setLayout(clean_dialog_layout);

	connect(buttons, &QDialogButtonBox::accepted, &clean_dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &clean_dialog, &QDialog::reject);

	int clean_count = 0;
	if (clean_dialog.exec() == QDialog::Accepted)
	{
		if (clean_tbt -> isChecked()) {
			m_project->embeddedTitleBlockTemplatesCollection()->deleteUnusedTitleBlocKTemplates();
		}
		if (clean_elements->isChecked()) {
			m_project->embeddedElementCollection()->cleanUnusedElement();
		}
		if (clean_categories->isChecked()) {
			m_project->embeddedElementCollection()->cleanUnusedDirectory();
		}
	}
	
	m_project -> setModified(true);
	return(clean_count);
}

/**
	Initialize actions for this widget.
*/
void ProjectView::initActions()
{
	m_add_new_diagram = new QAction(QET::Icons::AddFolio, tr("Add a sheet"), this);
	connect(m_add_new_diagram, &QAction::triggered, [this](){this->m_project->addNewDiagram();});
	
	m_first_view = new QAction(QET::Icons::ArrowLeftDouble, tr("Go back to the start of the project"),this);
	connect(m_first_view, &QAction::triggered, [this](){this->showDiagram(firstDiagram());});
	
	m_end_view = new QAction(QET::Icons::ArrowRightDouble, tr("Go to the end of the project"),this);
	connect(m_end_view, &QAction::triggered, [this](){this->showDiagram(lastDiagram());});

		// button to scroll one page left
	m_next_view_left = new QAction(QET::Icons::ArrowLeft, tr("go one page left"),this);
	connect(m_next_view_left, &QAction::triggered, [this](){this->showDiagram(previousDiagram());});

		// button to scroll one page right
	m_next_view_right = new QAction(QET::Icons::ArrowRight, tr("go one page right"),this);
	connect(m_next_view_right, &QAction::triggered, [this](){this->showDiagram(nextDiagram());});
}

/**
	Initialize child widgets for this widget.
*/
void ProjectView::initWidgets()
{
	setObjectName("ProjectView");
	setWindowIcon(QET::Icons::ProjectFileGP);

	// initialize the "fallback" widget
	fallback_widget_ = new QWidget();
	fallback_label_ = new QLabel(
		tr(
			"This project does not contain any sheet",
			"label displayed when a project contains no diagram"
		)
	);
	fallback_label_ -> setAlignment(Qt::AlignVCenter | Qt::AlignHCenter);

	// initialize tabs
#ifdef Q_OS_MACOS
	m_tab = new WheelEnabledTabBar(this);
#else
	m_tab = new QTabWidget(this);
#endif
	setUpFolioTabs(m_tab, {m_first_view, m_next_view_left},
				   {m_next_view_right, m_end_view, m_add_new_diagram});

		// manage signals
	connect(m_tab, &QTabWidget::tabCloseRequested, this, &ProjectView::putAwayTab);
	connect(m_tab, &QTabWidget::currentChanged, this, &ProjectView::tabChanged);
	connect(m_tab, &QTabWidget::tabBarDoubleClicked, this, &ProjectView::tabDoubleClicked);
	connect(m_tab->tabBar(), &QTabBar::tabMoved, this, &ProjectView::tabMoved, Qt::QueuedConnection);

		//The second pane: the same folio tabs, its own folio shown beside
		//the first pane (Brandon, 2026-12-22)
	m_splitter = new QSplitter(Qt::Horizontal, this);
	m_splitter->setChildrenCollapsible(false);
	m_splitter->addWidget(m_tab);
	m_split_pane = new QTabWidget(m_splitter);
	m_split_first = new QAction(m_first_view->icon(), m_first_view->text(), this);
	m_split_previous = new QAction(m_next_view_left->icon(), m_next_view_left->text(), this);
	m_split_next = new QAction(m_next_view_right->icon(), m_next_view_right->text(), this);
	m_split_last = new QAction(m_end_view->icon(), m_end_view->text(), this);
	connect(m_split_first, &QAction::triggered, this, [this]() { showSplitTab(0); });
	connect(m_split_last, &QAction::triggered, this, [this]() {
		showSplitTab(m_split_pane->count() - 1);
	});
	connect(m_split_previous, &QAction::triggered, this, [this]() {
		const int i = m_split_pane->currentIndex();
		if (i > 0) showSplitTab(i - 1);
	});
	connect(m_split_next, &QAction::triggered, this, [this]() {
		const int i = m_split_pane->currentIndex();
		if (i + 1 < m_split_pane->count()) showSplitTab(i + 1);
	});
	setUpFolioTabs(m_split_pane, {m_split_first, m_split_previous},
				   {m_split_next, m_split_last, m_add_new_diagram});
	m_splitter->addWidget(m_split_pane);
	m_split_pane->setVisible(false);
	connect(m_split_pane, &QTabWidget::tabCloseRequested, this, [this](int tab) {
		if (visibleTabs(m_split_pane) < 2 || tab < 0) return;
		m_split_pane->setTabVisible(tab, false);
	});
	connect(m_split_pane, &QTabWidget::currentChanged, this, [this](int index) {
		auto *diagram = reinterpret_cast<Diagram *>(
					m_split_pane->tabBar()->tabData(index).value<quintptr>());
		if (!diagram || !m_project || !m_project->diagrams().contains(diagram))
			return;
		setSplitDiagram(diagram);
			//A tab of this pane chosen: the commands go to this pane
		setSplitFocused(true);
	});
	connect(m_split_pane, &QTabWidget::tabBarDoubleClicked, this, [this](int index) {
		auto *diagram = reinterpret_cast<Diagram *>(
					m_split_pane->tabBar()->tabData(index).value<quintptr>());
		if (m_split_view && m_split_view->diagram() == diagram)
			m_split_view->editDiagramProperties();
	});
	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
		if (!now || !m_split_view) return;
		if (m_split_pane->isAncestorOf(now))
			setSplitFocused(true);
		else if (m_tab->isAncestorOf(now))
			setSplitFocused(false);
	});

	fallback_widget_ -> setVisible(false);
	m_splitter -> setVisible(false);
}

/**
	@brief ProjectView::setUpFolioTabs
	The folio tabs of a pane: both panes look and work the same. The tabs
	are not moved by dragging: the order of the folios changes only with
	the commands of the project tree (Brandon, 2026-12-22).
	@param tabs : the tabs of the pane
	@param left : the actions of the buttons left of the tabs
	@param right : the actions of the buttons right of the tabs
*/
void ProjectView::setUpFolioTabs(QTabWidget *tabs, const QList<QAction *> &left,
								 const QList<QAction *> &right)
{
	tabs->setMovable(false);
		// setting UsesScrollButton ensures that when the tab bar is full, the tabs are scrolled.
	tabs->setUsesScrollButtons(true);
		// disable the internal scroll buttons of the TabWidget, we will use our own buttons.
	tabs->setStyleSheet("QTabBar::scroller {width: 0px;}");

	auto *right_layout = new QHBoxLayout();
	right_layout->setContentsMargins(0, 0, 0, 0);
	right_layout->addSpacing(10);
	for (QAction *action : right) {
		auto *button = new QToolButton;
		button->setDefaultAction(action);
		button->setAutoRaise(true);
		right_layout->addWidget(button);
	}
	right_layout->addSpacing(5);

	auto *left_layout = new QHBoxLayout();
	left_layout->setContentsMargins(0, 0, 0, 0);
	for (QAction *action : left) {
		auto *button = new QToolButton;
		button->setDefaultAction(action);
		button->setAutoRaise(true);
		left_layout->addWidget(button);
	}
	left_layout->addSpacing(10);

	auto *right_widget = new QWidget(this);
	right_widget->setLayout(right_layout);
	tabs->setCornerWidget(right_widget, Qt::TopRightCorner);
	auto *left_widget = new QWidget(this);
	left_widget->setLayout(left_layout);
	tabs->setCornerWidget(left_widget, Qt::TopLeftCorner);

		//A sheet is put away with the cross of its tab, not deleted: shown
		//again from the project tree (Brandon, 2026-12-03)
	tabs->setTabsClosable(true);
	tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(tabs->tabBar(), &QWidget::customContextMenuRequested, this,
			[this, tabs](const QPoint &point) { showFolioTabMenu(tabs, point); });
}

/**
	@return the number of tabs of @p tabs not put away
*/
int ProjectView::visibleTabs(QTabWidget *tabs) const
{
	int shown = 0;
	for (int i = 0 ; i < tabs->count() ; ++i)
		shown += tabs->isTabVisible(i) ? 1 : 0;
	return shown;
}

/**
	@brief ProjectView::showFolioTabMenu
	The menu of a folio tab, the same in both panes
*/
void ProjectView::showFolioTabMenu(QTabWidget *tabs, const QPoint &point)
{
	const int tab = tabs->tabBar()->tabAt(point);
	if (tab < 0) return;
	const bool second = tabs == m_split_pane;
	QMenu menu(this);
	QAction *close = menu.addAction(tr("Close this sheet"));
	QAction *others = menu.addAction(tr("Close the other sheets"));
	menu.addSeparator();
	QAction *all = menu.addAction(tr("Open every sheet"));
	menu.addSeparator();
	QAction *other = menu.addAction(tr("Show in other pane"));
	QAction *chosen = menu.exec(tabs->tabBar()->mapToGlobal(point));
	if (chosen == other) {
		if (second) {
			auto *diagram = reinterpret_cast<Diagram *>(
						tabs->tabBar()->tabData(tab).value<quintptr>());
			if (DiagramView *dv = findDiagram(diagram)) {
				takeOutTab(dv);
				m_tab->setCurrentWidget(dv);
			}
		} else if (DiagramView *dv = m_diagram_ids.value(tab)) {
			showInOtherPane(dv->diagram());
		}
		return;
	}
	if (chosen == close) {
		if (visibleTabs(tabs) >= 2) tabs->setTabVisible(tab, false);
	} else if (chosen == others) {
		tabs->setCurrentIndex(tab);
		for (int i = 0 ; i < tabs->count() ; ++i)
			if (i != tab) tabs->setTabVisible(i, false);
	} else if (chosen == all) {
		for (int i = 0 ; i < tabs->count() ; ++i)
			tabs->setTabVisible(i, true);
	}
}

/**
	@brief ProjectView::showSplitTab
	Show the tab @p index of the second pane, taken out if it was put away
*/
void ProjectView::showSplitTab(int index)
{
	if (index < 0 || index >= m_split_pane->count()) return;
	m_split_pane->setTabVisible(index, true);
	m_split_pane->setCurrentIndex(index);
}

/**
	@return true when a second pane shows a folio beside the tabs
*/
bool ProjectView::isSplit() const
{
	return m_split_view != nullptr;
}

/**
	@return the view of the second pane, or nullptr when it is closed
*/
DiagramView *ProjectView::splitView() const
{
	return m_split_view;
}

/**
	@brief ProjectView::setSplitView
	Open or close the second pane. It opens on the folio after the one
	shown, or the same one when it is the last.
*/
void ProjectView::setSplitView(bool split)
{
	if (split == isSplit()) return;
	if (split) {
		if (!m_project || m_project->diagrams().isEmpty()) {
			emit splitViewChanged(false);
			return;
		}
		const QList<Diagram *> diagrams = m_project->diagrams();
		Diagram *diagram = diagrams.first();
		if (DiagramView *dv = currentDiagram()) {
			const int i = diagrams.indexOf(dv->diagram());
			diagram = diagrams.value(i + 1, dv->diagram());
		}
		m_split_pane->setVisible(true);
		const QByteArray state = QSettings().value(
					QStringLiteral("diagrameditor/split_view_sizes")).toByteArray();
		if (state.isEmpty() || !m_splitter->restoreState(state)) {
			const int half = qMax(1, m_splitter->width() / 2);
			m_splitter->setSizes({half, half});
		}
		m_split_pane->setVisible(true);
		setSplitDiagram(diagram);
	} else {
		setSplitFocused(false);
		QSettings().setValue(QStringLiteral("diagrameditor/split_view_sizes"),
							 m_splitter->saveState());
		delete m_split_view;
		m_split_view = nullptr;
		m_split_pane->setVisible(false);
		applyPassiveViews();
	}
	emit splitViewChanged(isSplit());
}

/**
	@brief ProjectView::showInOtherPane
	Show @p diagram in the second pane, opening it if needed
*/
void ProjectView::showInOtherPane(Diagram *diagram)
{
	if (!diagram || !m_project || !m_project->diagrams().contains(diagram))
		return;
	if (!isSplit()) {
		setSplitView(true);
	}
	setSplitDiagram(diagram);
}

/**
	@brief ProjectView::setSplitDiagram
	Show @p diagram in the second pane: a view of its own on the same
	scene as the tab of the folio.
*/
void ProjectView::setSplitDiagram(Diagram *diagram)
{
	if (!diagram || m_split_pane->isHidden()) return;
	if (m_split_view && m_split_view->diagram() == diagram) {
		fillSplitTabs();
		return;
	}
	const bool focused = m_split_focused;
	if (m_split_view) {
		m_split_focused = false;
		delete m_split_view;
		m_split_view = nullptr;
	}
	m_split_view = new DiagramView(diagram, m_split_pane);
	m_split_view->setFrameStyle(QFrame::Plain | QFrame::NoFrame);
	connect(m_split_view, &DiagramView::showDiagram, this, QOverload<Diagram*>::of(&ProjectView::showDiagram));
	connect(m_split_view, &DiagramView::findElementRequired, this, &ProjectView::findElementRequired);
		//A folio not built yet (lazy folios) is built now
	m_split_view->buildFolio();
		//fillSplitTabs() puts the view in the page of its tab
	fillSplitTabs();
	emit splitViewAdded(m_split_view);
	applyPassiveViews();
	if (focused) {
		m_split_view->setFocus();
		m_split_focused = true;
		applyPassiveViews();
		emit diagramActivated(m_split_view);
		diagram->diagramActivated();
	}
}

/**
	@brief ProjectView::setSplitFocused
	The commands work on the folio of the pane with the focus
*/
void ProjectView::setSplitFocused(bool focused)
{
	if (!m_split_view) focused = false;
	if (focused == m_split_focused) return;
	DiagramView *previous = currentDiagram();
	m_split_focused = focused;
	DiagramView *current = currentDiagram();
	applyPassiveViews();
	if (previous && current && previous->diagram() != current->diagram())
		previous->diagram()->clearEventInterface();
	emit diagramActivated(current);
	if (current) current->diagram()->diagramActivated();
}

/**
	@brief ProjectView::applyPassiveViews
	Two views of one folio: only the one with the focus sets the grid
	and the inverted drawing of the folio
*/
void ProjectView::applyPassiveViews()
{
	DiagramView *tab_view = m_diagram_ids.value(m_tab->currentIndex());
	for (DiagramView *dv : std::as_const(m_diagram_view_list)) {
		dv->setProperty("qet_passive_view",
						m_split_view && m_split_focused
						&& dv->diagram() == m_split_view->diagram());
	}
	if (m_split_view) {
		m_split_view->setProperty("qet_passive_view",
								  !m_split_focused && tab_view
								  && tab_view->diagram() == m_split_view->diagram());
	}
	if (DiagramView *dv = currentDiagram())
		QMetaObject::invokeMethod(dv, "adjustGridToZoom");
}

/**
	@brief ProjectView::fillSplitTabs
	The tabs of the second pane: one per folio, with the text and icon of
	the folio's tab in the first pane. The tab of the folio shown holds
	the view of the pane.
*/
void ProjectView::fillSplitTabs()
{
	if (!m_split_pane || !m_project || m_split_pane->isHidden()) return;
	const QList<Diagram *> diagrams = m_project->diagrams();
	QSignalBlocker blocker(m_split_pane);
	QTabBar *bar = m_split_pane->tabBar();
	bool same = m_split_pane->count() == diagrams.size();
	for (int i = 0 ; same && i < diagrams.size() ; ++i)
		same = bar->tabData(i).value<quintptr>()
			   == reinterpret_cast<quintptr>(diagrams.at(i));
	if (!same) {
		QSet<quintptr> hidden;
		for (int i = 0 ; i < m_split_pane->count() ; ++i)
			if (!m_split_pane->isTabVisible(i))
				hidden.insert(bar->tabData(i).value<quintptr>());
			//The view lives on while its page goes
		if (m_split_view) m_split_view->setParent(m_split_pane);
		while (m_split_pane->count()) {
			QWidget *page = m_split_pane->widget(0);
			m_split_pane->removeTab(0);
			delete page;
		}
		for (Diagram *diagram : diagrams) {
			auto *page = new QWidget();
			auto *layout = new QVBoxLayout(page);
			layout->setContentsMargins(0, 0, 0, 0);
			layout->setSpacing(0);
			const int i = m_split_pane->addTab(page, QString());
			const quintptr key = reinterpret_cast<quintptr>(diagram);
			bar->setTabData(i, QVariant::fromValue<quintptr>(key));
			if (hidden.contains(key)) m_split_pane->setTabVisible(i, false);
		}
	}
	for (int i = 0 ; i < diagrams.size() ; ++i) {
		const int tab = m_tab->indexOf(findDiagram(diagrams.at(i)));
		if (tab < 0) continue;
		m_split_pane->setTabText(i, m_tab->tabText(tab));
		m_split_pane->setTabIcon(i, m_tab->tabIcon(tab));
	}
	if (!m_split_view) return;
	const int index = diagrams.indexOf(m_split_view->diagram());
	if (index < 0) return;
	m_split_pane->setTabVisible(index, true);
	m_split_pane->setCurrentIndex(index);
	QWidget *page = m_split_pane->widget(index);
	if (m_split_view->parentWidget() != page) {
		page->layout()->addWidget(m_split_view);
		m_split_view->show();
	}
}

/**
	Initialize layout for this widget.
*/
void ProjectView::initLayout()
{
	QVBoxLayout *fallback_widget_layout_ = new QVBoxLayout(fallback_widget_);
	fallback_widget_layout_ -> addWidget(fallback_label_);

	layout_ = new QVBoxLayout(this);
#ifdef Q_OS_MACOS
	layout_ -> setContentsMargins(0, 8, 0, 0);
#else
	layout_ -> setContentsMargins(0, 0, 0, 0);
#endif
	layout_ -> setSpacing(0);
	layout_ -> addWidget(fallback_widget_);
	layout_ -> addWidget(m_splitter);
}


/**
	@brief ProjectView::loadDiagrams
	Load diagrams of project.
	We create a diagram view for each diagram,
	and add it to the project view.
*/
void ProjectView::loadDiagrams()
{
	if (!m_project) return;

		//The folios' items are built when their tab is first shown
		//(tabChanged()), not here: a tab needs only the folio's own data
	setDisplayFallbackWidget(m_project -> folios().isEmpty());

	auto dialog = DialogWaiting::instance();
	if(dialog)
	{
		dialog->setTitle( tr("<p align=\"center\"><b>Opening the project "
												"...</b><br/>Creating sheet tabs :</p>"));
	}

	for(auto diagram : m_project->folios())
	{
		if(dialog)
		{
			dialog->setDetail(diagram->title());
			dialog->setProgressBar(dialog->progressBarValue()+1);
		}

		auto dv = new DiagramView(diagram);
		dv->setFrameStyle(QFrame::Plain | QFrame::NoFrame);

		auto index = m_project->folioIndex(diagram);
		m_tab->insertTab(index, dv,
						 diagram->isCabinetFolio() ? CabinetDialogs::folioIcon()
						 : diagram->isRoutingFolio() ? CabinetDialogs::routingIcon()
						 : diagram->isCutoutFolio() ? CabinetDialogs::dxfIcon()
												   : QET::Icons::Diagram,
						 dv->title());
		m_diagram_view_list.insert(index, dv);

		connect(dv, &DiagramView::showDiagram,         this, QOverload<Diagram*>::of(&ProjectView::showDiagram));
		connect(dv, &DiagramView::titleChanged,        this, &ProjectView::updateTabTitle);
		connect(dv, &DiagramView::findElementRequired, this, &ProjectView::findElementRequired);
		connect(&dv->diagram()->border_and_titleblock , &BorderTitleBlock::titleBlockFolioChanged, [this, dv]() {this->updateTabTitle(dv);});
	}

	rebuildDiagramsMap();
	updateAllTabsTitle();

	m_tab->setCurrentWidget(firstDiagram());
}

/**
	@brief ProjectView::updateWindowTitle
	Update the project view title
*/
void ProjectView::updateWindowTitle()
{
	QString title;
	if (m_project) {
		title = m_project -> pathNameTitle();
	} else {
		title = tr("Project", "window title for a project-less ProjectView");
	}
	setWindowTitle(title);
}

/**
	Effectue les actions necessaires lorsque le projet visualise entre ou sort
	du mode lecture seule.
*/
void ProjectView::adjustReadOnlyState()
{
	bool editable = !(m_project -> isReadOnly());

		//The tabs are never moved by dragging (Brandon, 2026-12-22)
	// prevent users from adding new diagrams
	m_add_new_diagram -> setEnabled(editable);

	// on met a jour le titre du widget, qui reflete l'etat de lecture seule
	updateWindowTitle();
}

/**
	@brief ProjectView::diagramAdded
	Slot called when qetproject emit diagramAdded
	@param diagram
*/
void ProjectView::diagramAdded(Diagram *diagram)
{
	auto dv = new DiagramView(diagram);
	auto index = m_project->folioIndex(diagram);
	m_tab->insertTab(index, dv,
					 diagram->isCabinetFolio() ? CabinetDialogs::folioIcon()
					 : diagram->isRoutingFolio() ? CabinetDialogs::routingIcon()
						 : diagram->isCutoutFolio() ? CabinetDialogs::dxfIcon()
											   : QET::Icons::Diagram,
					 dv->title());
	dv->setFrameStyle(QFrame::Plain | QFrame::NoFrame);

	m_diagram_view_list.insert(index, dv);

	rebuildDiagramsMap();
	updateAllTabsTitle();

	connect(dv, &DiagramView::showDiagram,         this, QOverload<Diagram*>::of(&ProjectView::showDiagram));
	connect(dv, &DiagramView::titleChanged,        this, &ProjectView::updateTabTitle);
	connect(dv, &DiagramView::findElementRequired, this, &ProjectView::findElementRequired);
	connect(&dv->diagram()->border_and_titleblock , &BorderTitleBlock::titleBlockFolioChanged, [this, dv]() {this->updateTabTitle(dv);});

	fillSplitTabs();
		// signal diagram view was added
	emit(diagramAdded(dv));
	m_project->setModified(true);
	showDiagram(dv);
}

/**
	@brief ProjectView::updateTabTitle
	Update the title of the tab which display the diagram view.
	@param diagram_view : The diagram view.
*/
void ProjectView::updateTabTitle(DiagramView *diagram_view)
{
	int diagram_tab_id = m_diagram_ids.key(diagram_view, -1);
	
	if (diagram_tab_id != -1)
	{
		QSettings settings;
		QString title;
		Diagram *diagram = diagram_view->diagram();
		
		if (settings.value("genericpanel/folio", false).toBool())
		{
			QString formula = diagram->border_and_titleblock.folio();
			autonum::sequentialNumbers seq;
			title = autonum::AssignVariables::formulaToLabel(
						formula,
						seq,
						diagram);
		}
		else
			title = QString::number(diagram->folioIndex() + 1);
		
		title += " - ";
		title += diagram->title();
		m_tab->setTabText(diagram_tab_id ,title);
	}
	fillSplitTabs();
}

/**
	@brief ProjectView::updateAllTabsTitle
	Update all tabs title
*/
void ProjectView::updateAllTabsTitle()
{
	for (DiagramView *dv : m_diagram_ids.values())
		updateTabTitle(dv);
	fillSplitTabs();
}

/**
	@param from Index de l'onglet avant le deplacement
	@param to   Index de l'onglet apres le deplacement
*/
void ProjectView::tabMoved(int from, int to)
{
	if (!m_project)
		return;

	m_project->diagramOrderChanged(from, to);
	rebuildDiagramsMap();

		//Rebuild the title of each diagram in range from - to
	for (int i= qMin(from,to) ; i< qMax(from,to)+1 ; ++i)
	{
		DiagramView *dv = m_diagram_ids.value(i);
		updateTabTitle(dv);
	}
}

/**
	@brief ProjectView::setDiagramPosition
	Move \p diagram's tab to \p new_position (out-of-range values are
	clamped by the underlying tab bar, same as a direct QTabBar::moveTab()
	call). Used by MoveDiagramCommand for both redo and undo.

	tabMoved() -- the slot that normally keeps the project's diagram list in
	sync with the tab bar -- is connected with Qt::QueuedConnection (needed
	so interactive drag-and-drop reordering settles before the model
	updates). That queued call would run a second, redundant
	diagramOrderChanged() after this method already performed it
	synchronously, so that one connection is temporarily dropped around the
	move (blocking all of the tab bar's signals instead would also suppress
	QTabWidget's own internal tabMoved connection, which is what keeps its
	page stack in the same order as the tab bar -- breaking the move
	visually).
	@param diagram
	@param new_position
*/
void ProjectView::setDiagramPosition(Diagram *diagram, int new_position)
{
	if (!m_project)
		return;

	DiagramView *diagram_view = findDiagram(diagram);
	if (!diagram_view)
		return;

	int current_position = m_diagram_ids.key(diagram_view, -1);
	if (current_position < 0)
		return;

	disconnect(m_tab->tabBar(), &QTabBar::tabMoved, this, &ProjectView::tabMoved);
	m_tab->tabBar()->moveTab(current_position, new_position);
	connect(m_tab->tabBar(), &QTabBar::tabMoved, this, &ProjectView::tabMoved, Qt::QueuedConnection);

	rebuildDiagramsMap();

	int actual_new_position = m_tab->indexOf(diagram_view);
	if (actual_new_position != current_position)
		m_project->diagramOrderChanged(current_position, actual_new_position);

	for (int i = qMin(current_position, actual_new_position); i <= qMax(current_position, actual_new_position); ++i)
		updateTabTitle(m_diagram_ids.value(i));
}

/**
	@param diagram Schema a trouver
	@return le DiagramView correspondant au schema passe en parametre, ou 0 si
	le schema n'est pas trouve
*/
DiagramView *ProjectView::findDiagram(Diagram *diagram) {
	foreach(DiagramView *diagram_view, diagram_views()) {
		if (diagram_view -> diagram() == diagram) {
			return(diagram_view);
		}
	}
	return(nullptr);
}

/**
	Reconstruit la map associant les index des onglets avec les DiagramView
*/
void ProjectView::rebuildDiagramsMap()
{
	// vide la map
	m_diagram_ids.clear();

	foreach(DiagramView *diagram_view, m_diagram_view_list) {
		int dv_idx = m_tab -> indexOf(diagram_view);
		if (dv_idx == -1) continue;
		m_diagram_ids.insert(dv_idx, diagram_view);
	}
}

/**
	@brief ProjectView::tabChanged
	Manage the tab change.
	If tab_id == -1 (there is no diagram opened),
	we display the fallback widget.
	@param tab_id
*/
void ProjectView::tabChanged(int tab_id)
{
		//A folio opened without its items (lazy folios) is built when
		//its tab is first shown. Read the tab itself: the first tab is
		//shown while loadDiagrams() is still filling m_diagram_ids
	if (auto dv = qobject_cast<DiagramView *>(m_tab->widget(tab_id)))
		dv->buildFolio();

		//A tab chosen: the commands go to the tabs, not the second pane
	m_split_focused = false;
	applyPassiveViews();

	if (tab_id == -1)
		setDisplayFallbackWidget(true);
	else if(m_tab->count() == 1)
		setDisplayFallbackWidget(false);
	
	emit(diagramActivated(m_diagram_ids[tab_id]));
	
	if (m_diagram_ids[tab_id] != nullptr)
		m_diagram_ids[tab_id]->diagram()->diagramActivated();

		//Clear the event interface of the previous diagram
	if (DiagramView *dv = m_diagram_ids[m_previous_tab_index])
		dv->diagram()->clearEventInterface();
	m_previous_tab_index = tab_id;
}

/**
	Gere le double-clic sur un onglet : edite les proprietes du schema
	@param tab_id Index de l'onglet concerne
*/
void ProjectView::tabDoubleClicked(int tab_id) {
	// repere le schema concerne
	DiagramView *diagram_view = m_diagram_ids[tab_id];
	if (!diagram_view) return;

	diagram_view -> editDiagramProperties();
}

/**
	@param fallback true pour afficher le widget de fallback, false pour
	afficher les onglets.
	Le widget de Fallback est le widget affiche lorsque le projet ne comporte
	aucun schema.
*/
void ProjectView::setDisplayFallbackWidget(bool fallback) {
	fallback_widget_ -> setVisible(fallback);
	m_splitter -> setVisible(!fallback);
}
