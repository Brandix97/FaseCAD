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
#include "foliocopy.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "NameList/nameslist.h"
#include "autoNum/elementautonumschemecommand.h"
#include "cabinet/cabinetitem.h"
#include "cabinet/cabinetplates.h"
#include "devicenaming.h"
#include "diagram.h"
#include "itemgroups.h"
#include "qetgraphicsitem/ViewItem/qetgraphicstableitem.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/diagramimageitem.h"
#include "qetgraphicsitem/dimensionitem.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/independenttextitem.h"
#include "qetgraphicsitem/qetshapeitem.h"
#include "qet.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "qetxml.h"
#include "titleblock/templatescollection.h"
#include "titleblockproperties.h"

#include <QApplication>
#include <QClipboard>
#include <QDomDocument>
#include <QHash>
#include <QMimeData>
#include <QSet>
#include <QSettings>
#include <QUndoStack>

namespace {

const QString embed_prefix = QStringLiteral("embed://");

	/// The paths, in their project's collection, of the symbols the
	/// folio @p diagram_xml uses
QSet<QString> embeddedSymbols(const QDomElement &diagram_xml)
{
	QSet<QString> paths;
	for (const QDomElement &element :
		 QET::findInDomElement(diagram_xml, QStringLiteral("elements"),
							   QStringLiteral("element"))) {
		const QString type = element.attribute(QStringLiteral("type"));
		if (type.startsWith(embed_prefix)) {
			paths.insert(type.mid(embed_prefix.size()));
		}
	}
	return paths;
}

	/// Put the symbol @p definition at @p path in the collection of
	/// @p project, unless a symbol is there already (it is kept, as a
	/// paste of elements keeps it)
void importSymbol(QETProject *project, const QString &path,
				  const QDomElement &definition)
{
	XmlElementCollection *collection = project->embeddedElementCollection();
	if (!collection || collection->exist(path) || definition.isNull()) {
		return;
	}
	QStringList parts = path.split(QLatin1Char('/'));
	const QString name = parts.takeLast();
	if (parts.isEmpty() || collection->directory(parts.first()).isNull()) {
		return;   //only under a top folder the project has ("import")
	}
	QString directory = parts.takeFirst();
	for (const QString &part : std::as_const(parts)) {
		if (!collection->createDir(directory, part, NamesList())) {
			return;
		}
		directory += QLatin1Char('/') + part;
	}
	collection->addElementDefinition(directory, name, definition);
}

	/// New uuids for the tables of @p folios, the chains of tables
	/// pasted together kept: a table whose previous one was not copied
	/// starts a chain of its own
void renewTables(QList<QDomElement> &folios)
{
	QHash<QString, QString> renewed;
	QList<QDomElement> tables;
	for (const QDomElement &folio : std::as_const(folios)) {
		for (const QDomElement &table :
			 QET::findInDomElement(folio, QStringLiteral("tables"),
								   QetGraphicsTableItem::xmlTagName())) {
			const QString uuid = table.attribute(QStringLiteral("uuid"));
			if (!uuid.isEmpty()) {
				renewed.insert(uuid, QUuid::createUuid().toString());
			}
			tables << table;
		}
	}
	for (QDomElement table : std::as_const(tables)) {
		const QString uuid = table.attribute(QStringLiteral("uuid"));
		if (renewed.contains(uuid)) {
			table.setAttribute(QStringLiteral("uuid"), renewed.value(uuid));
		}
		for (QDomElement previous : QETXML::directChild(table, QStringLiteral("previous_table"))) {
			const QString previous_uuid = previous.attribute(QStringLiteral("uuid"));
			if (renewed.contains(previous_uuid)) {
				previous.setAttribute(QStringLiteral("uuid"), renewed.value(previous_uuid));
			} else {
				table.removeChild(previous);
			}
		}
	}
}

	/// The title block, border and kind of folio of @p xml, as
	/// Diagram::fromXml() reads them for a folio of a file
void readHeader(Diagram *diagram, const QDomElement &xml)
{
	diagram->border_and_titleblock.titleBlockFromXml(xml);
	diagram->border_and_titleblock.borderFromXml(xml);
	diagram->setTitleBlockTemplate(diagram->border_and_titleblock.titleBlockTemplateName());
	QDomElement conductor = xml.firstChildElement(QStringLiteral("defaultconductor"));
	if (!conductor.isNull()) {
		diagram->defaultConductorProperties.fromXml(conductor);
	}
	const Diagram::FolioKind kind = Diagram::folioKindFromString(
				xml.attribute(QStringLiteral("folioKind")));
	if (kind != Diagram::FolioKind::Schematic) {
		diagram->setFolioKind(kind);
		bool read = false;
		const qreal scale = xml.attribute(QStringLiteral("cabinetScale")).toDouble(&read);
		if (read && scale > 0) {
			diagram->setCabinetScale(scale);
		}
	}
}

	/// A copy whose partner was not copied with it starts clean: what
	/// a contact shows comes from its master, which it has no more
void clearFreeSlave(Element *element)
{
	if (element->linkType() != Element::Slave || !element->isFree()) {
		return;
	}
	DiagramContext information = element->elementInformations();
	for (const QString &key : {QETInformation::ELMT_PLC_TYPE,
							   QETInformation::ELMT_PLC_ADDRESS,
							   QETInformation::ELMT_PLC_FUNCTION,
							   QETInformation::ELMT_PLC_COMMENT,
							   QETInformation::ELMT_PLC_CROSSREF,
							   QETInformation::ELMT_PLC_TC,
							   QETInformation::ELMT_PLC_T1,
							   QETInformation::ELMT_PLC_T2,
							   QETInformation::ELMT_PLC_T3,
							   QETInformation::ELMT_PLC_T4,
							   QETInformation::ELMT_LABEL,
							   QStringLiteral("xref")}) {
		information.remove(key);
	}
	element->setElementInformations(information);
	for (DynamicElementTextItem *text : element->dynamicTextItems()) {
		if (text->textFrom() != DynamicElementTextItem::UserText) {
			text->m_block_alignment = true;
			text->setPlainText(QString());
			text->m_block_alignment = false;
		}
	}
}

}

QString FolioCopy::mimeType()
{
	return QStringLiteral("application/x-fasecad-folios");
}

QByteArray FolioCopy::copy(const QList<Diagram *> &folios)
{
	QDomDocument document;
	QDomElement root = document.createElement(QStringLiteral("folios"));
	root.setAttribute(QStringLiteral("version"), 1);
	document.appendChild(root);
	QDomElement symbols = document.createElement(QStringLiteral("symbols"));
	QDomElement templates = document.createElement(QStringLiteral("titleblocktemplates"));
	QSet<QString> written_symbols, written_templates;

	for (Diagram *folio : folios) {
		QETProject *project = folio ? folio->project() : nullptr;
		if (!project) {
			continue;
		}
		if (!folio->isLoaded()) {
			project->buildFolios({folio});
		}
			//As Ctrl+C writes a selection: the texts of contacts and
			//folio references as their symbols have them, not as shown
		const QDomDocument folio_xml = folio->toXml(true, true);
		const QDomElement diagram_xml = folio_xml.documentElement();
		root.appendChild(document.importNode(diagram_xml, true));

		XmlElementCollection *collection = project->embeddedElementCollection();
		for (const QString &path : embeddedSymbols(diagram_xml)) {
			if (written_symbols.contains(path) || !collection) {
				continue;
			}
			const QDomElement definition = collection->element(path)
					.firstChildElement(QStringLiteral("definition"));
			if (definition.isNull()) {
				continue;
			}
			written_symbols.insert(path);
			QDomElement symbol = document.createElement(QStringLiteral("symbol"));
			symbol.setAttribute(QStringLiteral("path"), path);
			symbol.appendChild(document.importNode(definition, true));
			symbols.appendChild(symbol);
		}

		const QString template_name = folio->border_and_titleblock.titleBlockTemplateName();
		if (!template_name.isEmpty() && !written_templates.contains(template_name)) {
			const QDomElement description = project->embeddedTitleBlockTemplatesCollection()
					->getTemplateXmlDescription(template_name);
			if (!description.isNull()) {
				written_templates.insert(template_name);
				QDomElement held = document.createElement(QStringLiteral("template"));
				held.setAttribute(QStringLiteral("name"), template_name);
				held.appendChild(document.importNode(description, true));
				templates.appendChild(held);
			}
		}
	}
	root.appendChild(symbols);
	root.appendChild(templates);
	return document.toByteArray();
}

void FolioCopy::copyToClipboard(const QList<Diagram *> &folios)
{
	if (folios.isEmpty()) {
		return;
	}
	auto *mime = new QMimeData();
	mime->setData(mimeType(), copy(folios));
	QApplication::clipboard()->setMimeData(mime);
}

bool FolioCopy::clipboardHasFolios()
{
	const QMimeData *mime = QApplication::clipboard()->mimeData();
	return mime && mime->hasFormat(mimeType());
}

QList<Diagram *> FolioCopy::pasteFromClipboard(QETProject *project, int position)
{
	const QMimeData *mime = QApplication::clipboard()->mimeData();
	if (!mime || !mime->hasFormat(mimeType())) {
		return {};
	}
	return paste(project, mime->data(mimeType()), position);
}

QList<Diagram *> FolioCopy::paste(QETProject *project, const QByteArray &data,
								  int position)
{
	QList<Diagram *> pasted;
	if (!project || project->isReadOnly()) {
		return pasted;
	}
	QDomDocument document;
	if (!document.setContent(data)
			|| document.documentElement().tagName() != QLatin1String("folios")) {
		return pasted;
	}
	const QDomElement root = document.documentElement();
	QList<QDomElement> folios;
	for (QDomElement folio = root.firstChildElement(QStringLiteral("diagram")) ;
		 !folio.isNull() ; folio = folio.nextSiblingElement(QStringLiteral("diagram"))) {
		folios << folio;
	}
	if (folios.isEmpty()) {
		return pasted;
	}

		//What the folios need from their project: symbols and templates
		//of the same name the project has already are kept
	for (QDomElement symbol = root.firstChildElement(QStringLiteral("symbols"))
			 .firstChildElement(QStringLiteral("symbol")) ;
		 !symbol.isNull() ; symbol = symbol.nextSiblingElement(QStringLiteral("symbol"))) {
		importSymbol(project, symbol.attribute(QStringLiteral("path")),
					 symbol.firstChildElement(QStringLiteral("definition")));
	}
	TitleBlockTemplatesProjectCollection *templates =
			project->embeddedTitleBlockTemplatesCollection();
	for (QDomElement held = root.firstChildElement(QStringLiteral("titleblocktemplates"))
			 .firstChildElement(QStringLiteral("template")) ;
		 !held.isNull() ; held = held.nextSiblingElement(QStringLiteral("template"))) {
		const QString name = held.attribute(QStringLiteral("name"));
		if (!name.isEmpty() && !templates->templates().contains(name)) {
			templates->setTemplateXmlDescription(name, held.firstChildElement());
		}
	}

	renewTables(folios);

	project->undoStack()->beginMacro(
				QObject::tr("Paste %n sheet(s)", "undo caption", int(folios.size())));
	QList<Element *> elements;
	QList<QList<Element *>> elements_of_folios;
	QList<const Diagram *> sources;
	if (position < 0 || position > project->folios().size()) {
		position = project->folios().size();
	}
	for (QDomElement folio : std::as_const(folios)) {
		Diagram *diagram = project->addNewDiagram(position++);
		if (!diagram) {
			continue;
		}
			//The folio copied, when it is of this project: a numbering
			//counting per folio starts the copy where a folio starts
		const Diagram *source = nullptr;
		const QUuid source_uuid(folio.attribute(QStringLiteral("uuid")));
		for (Diagram *other : project->folios()) {
			if (!source_uuid.isNull() && other != diagram && other->uuid() == source_uuid) {
				source = other;
			}
		}
		readHeader(diagram, folio);
		diagram->fromXml(folio, QPointF(0, 0), false, nullptr);
		pasted << diagram;
		sources << source;
		elements_of_folios << diagram->elements();
		elements << elements_of_folios.last();
	}

		//Partners pasted together are linked to each other, before the
		//uuids they know each other by are renewed; a link to a symbol
		//not copied is dropped
	for (Element *element : std::as_const(elements)) {
		element->initLink(elements);
	}

	for (Diagram *diagram : std::as_const(pasted)) {
		QHash<QUuid, QUuid> renewed_groups;
		for (QGraphicsItem *item : diagram->items()) {
			if (auto element = qgraphicsitem_cast<Element *>(item)) {
				element->newUuid();
				if (element->linkType() == Element::Slave
						|| element->linkType() & Element::AllReport
						|| element->linkType() == Element::ConductorDefinition) {
					diagram->restoreText(element);
				}
				clearFreeSlave(element);
			}
			else if (auto text = dynamic_cast<IndependentTextItem *>(item)) {
				text->newUuid();
			}
			else if (auto image = dynamic_cast<DiagramImageItem *>(item)) {
				image->newUuid();
			}
			else if (auto shape = dynamic_cast<QetShapeItem *>(item)) {
				shape->newUuid();
			}
			else if (auto dimension = dynamic_cast<DimensionItem *>(item)) {
				dimension->newUuid();
			}
			else if (auto part = dynamic_cast<CabinetItem *>(item)) {
				part->newUuid();
			}
			else if (auto conductor = dynamic_cast<Conductor *>(item)) {
				conductor->newUuid();
			}
			else {
				continue;
			}
				//Groups pasted are new groups, never the source's
			const QUuid group = ItemGroups::groupOf(item);
			if (!group.isNull()) {
				if (!renewed_groups.contains(group)) {
					renewed_groups.insert(group, QUuid::createUuid());
				}
				diagram->setItemGroup(item, renewed_groups.value(group));
			}
		}
	}

		//A device following a numbering gets its next numbers, as on a
		//paste of elements; the others keep their names, if free
	const bool autonumber = QSettings().value(
				QStringLiteral("diagramcommands/autonumber-pasted-elements"), true).toBool();
	QList<QMap<QString, QVector<Element *>>> schemes;
	QSet<Element *> numbered;
	for (const QList<Element *> &folio_elements : std::as_const(elements_of_folios)) {
		schemes << (autonumber ? ElementAutoNumSchemeCommand::pastedSchemes(project, folio_elements)
							   : QMap<QString, QVector<Element *>>());
		for (const QVector<Element *> &scheme_elements : std::as_const(schemes.last())) {
			for (Element *element : scheme_elements) {
				numbered.insert(element);
			}
		}
	}
	keepOrRenamePasted(elements, numbered);
	ElementAutoNumSchemeCommand::linkPasted(project, elements);
	for (int i = 0 ; i < schemes.size() ; ++i) {
		if (schemes.at(i).isEmpty()) {
			continue;
		}
		auto *numbering = new QUndoCommand();
		if (ElementAutoNumSchemeCommand::numberPasted(project, schemes.at(i), numbering,
													  sources.at(i))) {
			project->undoStack()->push(numbering);
		} else {
			delete numbering;
		}
	}

	for (Diagram *diagram : std::as_const(pasted)) {
		for (QGraphicsItem *item : diagram->items()) {
			if (auto table = dynamic_cast<QetGraphicsTableItem *>(item)) {
				table->initLink();
			}
		}
	}
	project->undoStack()->endMacro();
	return pasted;
}

void FolioCopy::keepOrRenamePasted(const QList<Element *> &elements,
								   const QSet<Element *> &numbered)
{
	if (elements.isEmpty()) {
		return;
	}
	QETProject *project = nullptr;
	for (Element *element : elements) {
		if (element && element->diagram() && element->diagram()->project()) {
			project = element->diagram()->project();
			break;
		}
	}
	if (!project) {
		return;
	}
		//The names of the project, the pasted devices left out, whether
		//their folio is built or not
	const QSet<const Element *> pasted(elements.begin(), elements.end());
	QSet<QString> held;
	for (const auto &symbol : project->symbolNumbering()) {
		if (!symbol.element || !pasted.contains(symbol.element)) {
			held.insert(symbol.label.trimmed());
		}
	}
	for (Diagram *folio : project->builtFolios()) {
		for (Element *other : folio->elements()) {
			if (!pasted.contains(other)) {
				held.insert(other->elementInformations()
							.value(QETInformation::ELMT_LABEL).toString().trimmed());
			}
		}
	}
	held.unite(CabinetPlates::labels(project));
	held.remove(QString());

	QHash<QString, QString> named;
	for (Element *element : elements) {
		if (!element || numbered.contains(element)
				|| !(element->linkType() & (Element::Simple | Element::Master))) {
			continue;
		}
		DiagramContext information = element->elementInformations();
		const QString label = information.value(QETInformation::ELMT_LABEL).toString().trimmed();
		if (label.isEmpty() || label == QLatin1String("_")) {
			continue;
		}
		if (!named.contains(label)) {
			QString next = label;
			if (held.contains(label)) {
				QString base = label;
				while (!base.isEmpty() && base.back().isDigit()) {
					base.chop(1);
				}
				next = DeviceNaming::nextLabel(base, held);
			}
			held.insert(next);
			named.insert(label, next);
		}
		if (named.value(label) == label) {
			continue;
		}
		information.addValue(QETInformation::ELMT_LABEL, named.value(label));
		information.remove(QETInformation::ELMT_FORMULA);
		information.remove(QETInformation::ELMT_FORMULA_ID);
		element->setElementInformations(information);
	}
}
