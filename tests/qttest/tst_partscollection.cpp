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
#include "qetapptest.h"
#include "ElementsCollection/elementscollectionmodel.h"
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "ElementsCollection/partscollectionitem.h"
#include "ElementsCollection/elementpreviewdelegate.h"
#include "diagram.h"
#include "diagramevent/diagrameventaddelement.h"
#include "partsdb/partsdatabase.h"
#include "partsdb/partslinks.h"
#include "partsdb/partsplacement.h"
#include "partsdb/partsmaterial.h"
#include "devicenaming.h"
#include "qetgraphicsitem/element.h"
#include "qetpalette.h"
#include "qetproject.h"

#include <QBuffer>
#include <QDomDocument>
#include <QStandardItemModel>
#include <QKeyEvent>
#include <QMimeData>
#include <QScopeGuard>
#include <QUuid>
#include <QUndoCommand>
#include <functional>

/**
	The parts collection of the collection panel:

	 - it lists the parts of the parts database by category, in the
	   order of the parts manager (categories by name, a part without one
	   last; parts by manufacturer and order number);
	 - a part is dragged as its symbol (the usual element uri) with the
	   part itself; a part without a symbol only with the part; a category
	   is not dragged;
	 - it reads the database again when told;
	 - a symbol placed with a part gets the part in its Parts tab and the
	   article in its information; a part dropped onto a symbol already
	   placed only goes into its Parts tab, one unit more when it is there.
*/
	/// The delegate of the collection panel, its option open to the test
class OpenDelegate : public ElementPreviewDelegate
{
	public:
		using ElementPreviewDelegate::ElementPreviewDelegate;
		using ElementPreviewDelegate::initStyleOption;
};

class tst_partscollection : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	const QString m_symbol = QStringLiteral(
			"common://10_electric/05_iec_60617_cuadros/01_contactos/"
			"contacto_conmutado.elmt");

	static Part part(const QString &manufacturer, const QString &order,
					 const QString &category, const QString &symbol = QString())
	{
		Part result;
		result.manufacturer = manufacturer;
		result.order_number = order;
		result.category = category;
		if (!symbol.isEmpty()) {
			result.symbols << symbol;
		}
		result.description = manufacturer + QStringLiteral(" part");
		return result;
	}

	static QStringList texts(QStandardItem *parent)
	{
		QStringList list;
		for (int row = 0 ; row < parent->rowCount() ; ++row) {
			list << parent->child(row)->text();
		}
		return list;
	}

	static PartsCollectionItem *root(ElementsCollectionModel &model)
	{
		for (int row = 0 ; row < model.rowCount() ; ++row) {
			if (model.item(row)->type() == PartsCollectionItem::Type) {
				return static_cast<PartsCollectionItem *>(model.item(row));
			}
		}
		return nullptr;
	}

	private slots:
		void initTestCase()
		{
			QVERIFY(m_dir.isValid());
			QETProject::setBackupEnabled(false);
			PartsDatabase::setConfiguredPath(
						m_dir.filePath(QStringLiteral("parts.sqlite")));
			PartsDatabase::setEnabled(true);

			PartsDatabase db;
			QString error;
			QVERIFY2(db.open(PartsDatabase::path(), &error), qPrintable(error));
				//CB-1016 has no symbol to place: not listed (Brandon,
				//2026-11-21), nor its category
			for (const Part &p : {part("ACME", "PLC-1214", "PLC", m_symbol),
								  part("Bravo", "RL-0900", "relés", m_symbol),
								  part("Charlie", "CB-1016", "Fuentes"),
								  part("Charlie", "RL-0024", "relés", m_symbol),
								  part("Delta", "TB-4102", QString(), m_symbol)}) {
				QVERIFY2(db.addPart(p, &error), qPrintable(error));
			}
		}

		void treeFollowsThePartsManager()
		{
			ElementsCollectionModel model;
			model.addPartsCollection();
			PartsCollectionItem *parts = root(model);
			QVERIFY(parts);
			QVERIFY(parts->isCollectionRoot());
			QCOMPARE(parts->text(), QStringLiteral("Parts collection"));
			QCOMPARE(texts(parts), (QStringList{"PLC", "relés", "(No category)"}));
			QCOMPARE(texts(parts->child(1)),
					 (QStringList{"Bravo RL-0900 Bravo part", "Charlie RL-0024 Charlie part"}));
			QCOMPARE(texts(parts->child(2)), (QStringList{"Delta TB-4102 Delta part"}));
		}

		void partIsDraggedWithItsSymbol()
		{
			ElementsCollectionModel model;
			model.addPartsCollection();
			PartsCollectionItem *parts = root(model);
			QVERIFY(parts);

			auto *cpu = static_cast<PartsCollectionItem *>(parts->child(0)->child(0));
			QVERIFY(cpu->isElement());
			QScopedPointer<QMimeData> with_symbol(model.mimeData({cpu->index()}));
			QCOMPARE(with_symbol->text(), m_symbol);
			QCOMPARE(with_symbol->data(QStringLiteral("application/x-qet-element-uri")),
					 m_symbol.toLatin1());
			const auto key = PartsPlacement::decode(with_symbol.data());
			QVERIFY(key);
			QCOMPARE(key->manufacturer, QStringLiteral("ACME"));
			QCOMPARE(key->order_number, QStringLiteral("PLC-1214"));
			QCOMPARE(key->symbols, QStringList{m_symbol});

			QScopedPointer<QMimeData> category(model.mimeData({parts->child(0)->index()}));
			QVERIFY(category->formats().isEmpty());
		}

		/// While a part is placed, Tab puts its next symbol in place of
		/// the one following the mouse, Shift+Tab the one before, round at
		/// both ends; the folio's own Tab, going through its items, waits
		void tabGoesThroughTheSymbols()
		{
				//Placing finds the symbol through the projects the
				//application has open
			QETProject project;
			QETApp::registerProject(&project);
			const auto unregister = qScopeGuard([&project]() {
				QETApp::unregisterProject(&project);
			});
			Diagram *diagram = project.addNewDiagram();
			const QString folder = QStringLiteral("common://10_electric/05_iec_60617_cuadros/");
			const QList<ElementsLocation> symbols{
				ElementsLocation(folder + QStringLiteral("02_bobinas/bobina.elmt")),
				ElementsLocation(folder + QStringLiteral("01_contactos/contacto_na.elmt")),
				ElementsLocation(folder + QStringLiteral("10_senalizacion_medida/piloto_senalizacion.elmt"))};
			for (const ElementsLocation &symbol : symbols) {
				QVERIFY2(symbol.exist(), qPrintable(symbol.toString()));
			}
			const auto shown = [](DiagramEventAddElement *placing) {
				return placing->pendingElement()->location().fileName();
			};

			ElementsLocation first = symbols.first();
			auto *event = new DiagramEventAddElement(first, diagram, QPointF(200, 100));
			QVERIFY(event->isRunning());
			diagram->setEventInterface(event);
			event->setAlternatives(symbols);
			QCOMPARE(shown(event), QStringLiteral("bobina.elmt"));
			event->pendingElement()->setRotation(90);

			const auto press = [diagram](int key, Qt::KeyboardModifiers modifiers) {
				QKeyEvent tab(QEvent::KeyPress, key, modifiers);
				QCoreApplication::sendEvent(diagram, &tab);
			};
			press(Qt::Key_Tab, Qt::NoModifier);
			QCOMPARE(shown(event), QStringLiteral("contacto_na.elmt"));
			QCOMPARE(event->pendingElement()->pos(), QPointF(200, 100));
			QCOMPARE(event->pendingElement()->rotation(), 90.0);
			press(Qt::Key_Tab, Qt::NoModifier);
			press(Qt::Key_Tab, Qt::NoModifier);
			QCOMPARE(shown(event), QStringLiteral("bobina.elmt"));
			press(Qt::Key_Backtab, Qt::ShiftModifier);
			QCOMPARE(shown(event), QStringLiteral("piloto_senalizacion.elmt"));
				//The one following the mouse is the only one on the folio
			QCOMPARE(diagram->elements().size(), 1);
			diagram->clearEventInterface();
		}

		void readAgainWhenTold()
		{
			ElementsCollectionModel model;
			model.addPartsCollection();
			PartsCollectionItem *parts = root(model);
			QCOMPARE(parts->rowCount(), 3);

			PartsDatabase db;
			QVERIFY(db.open(PartsDatabase::path()));
			QVERIFY(db.addPart(part("Echo", "TB-2000", "Bornas", m_symbol)));
			model.reloadPartsCollection();
			QCOMPARE(texts(parts).first(), QStringLiteral("Bornas"));
			QCOMPARE(parts->rowCount(), 4);
		}

		void aSubcategoryIsAFolderInItsCategory()
		{
				//PLC › Modules (Brandon, 2026-11-21): a folder in PLC,
				//before the parts of PLC
			PartsDatabase db;
			QVERIFY(db.open(PartsDatabase::path()));
			QVERIFY(db.addPart(part("Foxtrot", "IO-16", QStringLiteral("PLC")
									+ PartCategoryPath::separator() + QStringLiteral("Modules"),
									m_symbol)));
			ElementsCollectionModel model;
			model.addPartsCollection();
			PartsCollectionItem *parts = root(model);
			QVERIFY(parts);
			QStandardItem *plc = nullptr;
			for (int row = 0 ; row < parts->rowCount() ; ++row) {
				if (parts->child(row)->text() == QLatin1String("PLC")) {
					plc = parts->child(row);
				}
			}
			QVERIFY(plc);
			QCOMPARE(texts(plc), (QStringList{"Modules", "ACME PLC-1214 ACME part"}));
			QCOMPARE(texts(plc->child(0)), QStringList{"Foxtrot IO-16 Foxtrot part"});
		}

		void placedSymbolTakesThePart()
		{
			const QString fixture = QFINDTESTDATA("fixtures/every_feature.qet");
			QVERIFY(!fixture.isEmpty());
			QETProject project(fixture);
			QCOMPARE(project.state(), QETProject::Ok);
			Element *element = nullptr;
			for (Diagram *diagram : project.diagrams()) {
				for (Element *candidate : diagram->elements()) {
					if (!element && candidate->linkType() == Element::Simple
						&& candidate->elementInformations()
							.value(PartsLinks::infoKey()).toString().isEmpty()) {
						element = candidate;
					}
				}
			}
			QVERIFY(element);
			const DiagramContext before = element->elementInformations();
			const PartsPlacement::Key key{QStringLiteral("ACME"),
										  QStringLiteral("PLC-1214")};

				//Placed with the part: the part and its article
			QUndoCommand placed;
			PartsPlacement::preparer(key)(element, &placed);
			placed.redo();
			QList<PartsLinks::Link> links = PartsLinks::decode(
						element->elementInformations().value(PartsLinks::infoKey()).toString());
			QCOMPARE(links.size(), 1);
			QCOMPARE(links.first().order_number, key.order_number);
			QCOMPARE(element->elementInformations().value(QStringLiteral("manufacturer"))
					 .toString(), QStringLiteral("ACME"));

				//Dropped onto it again: one unit more, nothing else
			const DiagramContext with_one = element->elementInformations();
			QUndoCommand dropped;
			PartsPlacement::addPart(element, key, false, &dropped);
			dropped.redo();
			links = PartsLinks::decode(
						element->elementInformations().value(PartsLinks::infoKey()).toString());
			QCOMPARE(links.size(), 1);
			QCOMPARE(links.first().units, 2.0);
			dropped.undo();
			QVERIFY(element->elementInformations() == with_one);
			placed.undo();
			QVERIFY(element->elementInformations() == before);
		}
			/// A part with no order number (the INVT drive of Brandon's
			/// parts, 2026-12-11) is dragged, named and placed like any
			/// other: it stands as "#<id>"; the description and the model
			/// written into the symbol are in the language of the program
		void aPartWithNoOrderNumberAndTranslatedTexts()
		{
			const QString language = QETApp::langFromSetting().section(QLatin1Char('_'), 0, 0);
			PartsDatabase db;
			QVERIFY(db.open(PartsDatabase::path()));
			Part drive = part(QStringLiteral("INVT"), QString(), QStringLiteral("Drives"), m_symbol);
			drive.code_letter = QStringLiteral("TBB");
			drive.model = QStringLiteral("GD20");
			PartTranslations::setTranslation(drive, QStringLiteral("description"), language,
											 QStringLiteral("Drive translated"));
			PartTranslations::setTranslation(drive, QStringLiteral("model"), language,
											 QStringLiteral("GD20 translated"));
			QString error;
			QVERIFY2(db.addPart(drive, &error), qPrintable(error));
			qint64 id = 0;
			for (const Part &each : db.parts(QStringLiteral("INVT")))
				if (each.manufacturer == QLatin1String("INVT")) id = each.id;
			QVERIFY(id > 0);
			const QString key_number = PartsDatabase::orderKey(id, QString());
			QCOMPARE(key_number, QStringLiteral("#%1").arg(id));
			QCOMPARE(db.findPart(QStringLiteral("invt"), key_number), id);
				//Not another manufacturer's, nor a part with a number
			QCOMPARE(db.findPart(QStringLiteral("ACME"), key_number), qint64(0));

				//Dragged from the collection: a part, not a loose symbol
			ElementsCollectionModel model;
			model.addPartsCollection();
			PartsCollectionItem *parts = root(model);
			QVERIFY(parts);
			PartsCollectionItem *found = nullptr;
			std::function<void(QStandardItem *)> look = [&](QStandardItem *item) {
				for (int row = 0 ; row < item->rowCount() ; ++row) {
					auto *child = static_cast<PartsCollectionItem *>(item->child(row));
					if (child->partId() == id) found = child;
					look(child);
				}
			};
			look(parts);
			QVERIFY(found);
			QScopedPointer<QMimeData> data(model.mimeData({found->index()}));
			const auto key = PartsPlacement::decode(data.data());
			QVERIFY(key);
			QCOMPARE(key->order_number, key_number);
				//Its device letter
			QCOMPARE(DeviceNaming::partLetter(key->manufacturer, key->order_number),
					 QStringLiteral("TBB"));

				//Placed: in its Parts tab, its texts in the language
			const QString fixture = QFINDTESTDATA("fixtures/every_feature.qet");
			QETProject project(fixture);
			QCOMPARE(project.state(), QETProject::Ok);
			Element *element = nullptr;
			for (Diagram *diagram : project.diagrams())
				for (Element *candidate : diagram->elements())
					if (!element && candidate->linkType() == Element::Simple
						&& candidate->elementInformations()
							.value(PartsLinks::infoKey()).toString().isEmpty())
						element = candidate;
			QVERIFY(element);
			QUndoCommand placed;
			PartsPlacement::preparer(*key)(element, &placed);
			placed.redo();
			const QList<PartsLinks::Link> links = PartsLinks::decode(
						element->elementInformations().value(PartsLinks::infoKey()).toString());
			QCOMPARE(links.size(), 1);
			QCOMPARE(links.first().order_number, key_number);
			const DiagramContext info = element->elementInformations();
			QCOMPARE(info.value(QStringLiteral("manufacturer")).toString(), QStringLiteral("INVT"));
			QCOMPARE(info.value(QStringLiteral("description")).toString(),
					 QStringLiteral("Drive translated"));
			QCOMPARE(PartsMaterial::record(*db.part(id)).value(QStringLiteral("model")),
					 QStringLiteral("GD20"));
			QCOMPARE(PartsMaterial::record(*db.part(id), std::nullopt, language)
					 .value(QStringLiteral("model")), QStringLiteral("GD20 translated"));
			placed.undo();
		}

			/// "Manufacturer OrderNumber Description", single spaces, the
			/// description in the language asked (Brandon, 2026-12-06)
		void textIsManufacturerOrderAndDescription()
		{
			Part p = part("Golf", "GX-10", QString());
			p.description = QStringLiteral("Contactor  3 poles");
			QCOMPARE(PartsCollectionItem::partText(p, QStringLiteral("en")),
					 QStringLiteral("Golf GX-10 Contactor 3 poles"));
				//No order number: the description after the manufacturer
			p.order_number.clear();
			QCOMPARE(PartsCollectionItem::partText(p, QStringLiteral("en")),
					 QStringLiteral("Golf Contactor 3 poles"));
			p.manufacturer.clear();
			QCOMPARE(PartsCollectionItem::partText(p, QStringLiteral("en")),
					 QStringLiteral("Contactor 3 poles"));
				//A description in "en", the program in "en"
			p.manufacturer = QStringLiteral("Golf");
			p.order_number = QStringLiteral("GX-10");
			p.description = QStringLiteral("Contactor de 3 polos");
			PartTranslations::setTranslation(p, QStringLiteral("description"),
											 QStringLiteral("en"), QStringLiteral("3-pole contactor"));
			QCOMPARE(PartsCollectionItem::partText(p, QStringLiteral("en")),
					 QStringLiteral("Golf GX-10 3-pole contactor"));
				//A language it has no translation in: its own text
			QCOMPARE(PartsCollectionItem::partText(p, QStringLiteral("de")),
					 QStringLiteral("Golf GX-10 Contactor de 3 polos"));
		}

			/// A picture with a transparent background is shown on white
		void transparentPictureIsOnWhite()
		{
			QImage picture(72, 72, QImage::Format_ARGB32);
			picture.fill(Qt::transparent);
			const QIcon icon = PartsCollectionItem::iconOnWhite(picture);
			QVERIFY(!icon.isNull());
			const QImage shown = icon.pixmap(QSize(24, 24), 1.0).toImage();
			QVERIFY(!shown.isNull());
			const QColor middle = shown.pixelColor(shown.width() / 2, shown.height() / 2);
			QCOMPARE(middle.alpha(), 255);
			QCOMPARE(middle.rgb(), QColor(Qt::white).rgb());
		}

			/// On a dark palette the photo of a part is not inverted like
			/// the line art of a symbol: a white photo stays white, in the
			/// tree and in the search results (Brandon, 2026-12-07)
		void partPhotoIsNotInvertedOnADarkPalette()
		{
			PartsDatabase db;
			QVERIFY(db.open(PartsDatabase::path()));
			const qint64 id = db.addPart(part("Hotel", "PH-1", QStringLiteral("Photos"), m_symbol));
			QVERIFY(id > 0);
			QImage white(72, 72, QImage::Format_RGB32);
			white.fill(Qt::white);
			QByteArray png;
			QBuffer buffer(&png);
			QVERIFY(buffer.open(QIODevice::WriteOnly));
			QVERIFY(white.save(&buffer, "PNG"));
			QVERIFY(db.addFile(id, PartFileKind::Image, QStringLiteral("white.png"), png) > 0);

			ElementsCollectionModel model;
			model.addPartsCollection();
			PartsCollectionItem *parts = root(model);
			QVERIFY(parts);
			QStandardItem *photo = nullptr;
			for (int row = 0 ; row < parts->rowCount() ; ++row)
				for (int r = 0 ; r < parts->child(row)->rowCount() ; ++r)
					if (parts->child(row)->child(r)->text().startsWith(QLatin1String("Hotel")))
						photo = parts->child(row)->child(r);
			QVERIFY(photo);
			QVERIFY(photo->data(ElementPreviewDelegate::KeepIconRole).toBool());

				//The search results copy the item: the same role
			QStandardItemModel results;
			auto *hit = new QStandardItem(photo->icon(), photo->text());
			hit->setData(photo->data(ElementPreviewDelegate::KeepIconRole),
						 ElementPreviewDelegate::KeepIconRole);
			results.appendRow(hit);

			OpenDelegate delegate;
			for (const QModelIndex &index : {photo->index(), results.index(0, 0)}) {
				QStyleOptionViewItem option;
				option.palette = QET::Palette::fusionDark();
				option.decorationSize = QSize(24, 24);
				delegate.initStyleOption(&option, index);
				const QImage shown = option.icon.pixmap(QSize(24, 24), 1.0).toImage();
				QVERIFY(!shown.isNull());
				QCOMPARE(shown.pixelColor(shown.width() / 2, shown.height() / 2).rgb(),
						 QColor(Qt::white).rgb());
			}
		}
};

	/// The symbols of the repository's collection, set before the
	/// application starts: it reads the folder once
static void useTheCollection()
{
	QETApp::overrideCommonElementsDir(QStringLiteral(QET_ELEMENTS_DIR));
}

QET_APP_TEST_MAIN_PREPARED(tst_partscollection, useTheCollection)
#include "tst_partscollection.moc"
