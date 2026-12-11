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
#include "terminalstripitem.h"
#include "../terminalfunctions.h"
#include "../../qetproject.h"

#include "../diagram.h"
#include "../../project/projectpropertieshandler.h"
#include "../../qetgraphicsitem/qgraphicsitemutility.h"
#include "../terminalstrip.h"
#include "../terminalstripbridge.h"
#include "../physicalterminal.h"
#include "../realterminal.h"
#include "../ui/terminalstripeditorwindow.h"
#include "trueterminalstrip.h"
#include "../../bordertitleblock.h"
#include "../../foliocontinuation.h"
#include "../../undocommand/adddiagramcommand.h"

#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QUndoCommand>
#include <QUndoStack>

#include <algorithm>

TerminalStripItem::TerminalStripItem(QPointer<TerminalStrip> strip,
									 QGraphicsItem *parent) :
	QetGraphicsItem { parent },
	m_strip { strip },
	m_drawer { QSharedPointer<TerminalStripDrawer::TrueTerminalStrip> {
			  new TerminalStripDrawer::TrueTerminalStrip { strip }}
	}
{
	setFlags(QGraphicsItem::ItemIsMovable | QGraphicsItem::ItemIsSelectable);
	setAcceptHoverEvents(true);
	setDefaultLayout();
	connectStrip(strip);
}

TerminalStripItem::TerminalStripItem(QGraphicsItem *parent) :
	QetGraphicsItem { parent }
{
	setFlags(QGraphicsItem::ItemIsMovable | QGraphicsItem::ItemIsSelectable);
	setAcceptHoverEvents(true);
}

void TerminalStripItem::setTerminalStrip(TerminalStrip *strip)
{
	m_strip = strip;
	connectStrip(strip);
	applyTerminalRange();
	m_pending_strip_uuid = QUuid();

	if (!m_drawer.haveLayout()) {
		setDefaultLayout();
	}
}

/**
 * @brief TerminalStripItem::terminalStrip
 * @return The strip drawed by this item
 */
QPointer<TerminalStrip> TerminalStripItem::terminalStrip() const {
	return m_strip;
}

void TerminalStripItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
	Q_UNUSED(option)
	Q_UNUSED(widget)

	m_drawer.paint(painter);

		//Where the terminals which do not fit on this folio go
	const auto texts_{linkTexts()};
	if (!texts_.isEmpty())
	{
		painter->save();
		QFont font_{painter->font()};
		font_.setPointSizeF(8);
		painter->setFont(font_);
		painter->setPen(Qt::black);
		const auto drawing_{drawingRect()};
		qreal y_{drawing_.bottom() + 14};
		for (const auto &text_ : texts_) {
			painter->drawText(QPointF{drawing_.left(), y_}, text_);
			y_ += 14;
		}
		painter->restore();
	}

	if (isSelected() || isHovered())
	{
		QGIUtility::drawBoundingRectSelection(this, painter);
	}
}

QRectF TerminalStripItem::boundingRect() const
{
	auto br_ = drawingRect();
	if (const auto lines_ = linkTexts().size()) {
		br_ |= QRectF{br_.left(), br_.bottom(),
					  std::max<qreal>(br_.width(), 200), 14.0 * lines_ + 4};
	}
	br_.adjust(-5,-5,5,5);

	return br_;
}

/**
 * @brief TerminalStripItem::name
 * @return usual name of this item
 */
QString TerminalStripItem::name() const {
	return tr("plan of terminals");
}

/**
 * @brief TerminalStripItem::pdfRefs
 * @return the xref texts of the plan which lead to an element,
 * as the folio and rectangles needed to make them clickable in a PDF.
 * The rectangles are those of the last paint, so call this after
 * the item was rendered.
 */
QList<TerminalStripItem::PdfRef> TerminalStripItem::pdfRefs() const
{
	QList<PdfRef> refs;
	if (m_strip.isNull()) {
		return refs;
	}

	const auto xref_rects = m_drawer.xrefRects();
	for (const auto &xref_rect : xref_rects)
	{
		const auto physical_terminal = m_strip->physicalTerminal(m_first + xref_rect.physical);
		if (physical_terminal.isNull()) {
			continue;
		}
		const auto real_terminal = physical_terminal->realTerminal(xref_rect.real);
		if (real_terminal.isNull() || !real_terminal->isElement()) {
			continue;
		}
		const QPointer<Element> element = real_terminal->element();
		if (element.isNull() || !element->diagram()) {
			continue;
		}

		PdfRef ref;
		ref.diagram = element->diagram();
		ref.here    = mapRectToScene(xref_rect.rect);
		ref.there   = element->mapRectToScene(element->boundingRect());
		refs.append(ref);
	}
	return refs;
}

void TerminalStripItem::hoverMoveEvent(QGraphicsSceneHoverEvent *event)
{
	QetGraphicsItem::hoverMoveEvent(event);
	m_drawer.setMouseHoverPos(hoverMousePos());
	if (m_drawer.needUpdate()) {
		update();
	}

		//The realistic styles don't write the xref : show it in a tool tip
	if (m_drawer.drawStyle() != TerminalStripLayoutPattern::DrawStyle::Schematic) {
		setToolTip(xrefToolTip(m_drawer.xrefAt(hoverMousePos())));
	}
}

void TerminalStripItem::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
	QetGraphicsItem::hoverLeaveEvent(event);
	m_drawer.setMouseHoverPos(QPointF{});
	setToolTip(QString());
		//Remove the highlight of the xref (or of the terminal) under the mouse
	update();
}

/**
 * @brief TerminalStripItem::xrefToolTip
 * @param terminal : physical and real index of a terminal of the strip
 * @return the text of the tool tip of @a terminal : its label and its xref,
 * or an empty string if @a terminal is invalid.
 */
QString TerminalStripItem::xrefToolTip(const TerminalStripDrawer::hoverTerminal &terminal) const
{
	if (!m_strip || terminal.physical < 0 || terminal.real < 0) {
		return QString();
	}
	const auto physical_terminal{m_strip->physicalTerminal(m_first + terminal.physical)};
	if (physical_terminal.isNull()) {
		return QString();
	}
	const auto real_terminal{physical_terminal->realTerminal(terminal.real)};
	if (real_terminal.isNull() || real_terminal->Xref().isEmpty()) {
		return QString();
	}
	return tr("%1 : %2\nDouble-click to go to the element")
			.arg(real_terminal->label(), real_terminal->Xref());
}

void TerminalStripItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
	Q_UNUSED (event);

	const auto hovered = m_drawer.hoveredXref();

	if (m_strip) {
		if (hovered.physical >= 0 &&
			hovered.real >= 0)
		{
			if (const auto physical_terminal = m_strip->physicalTerminal(m_first + hovered.physical);
				!physical_terminal.isNull())
			{
				if (const auto real_terminal = physical_terminal->realTerminal(hovered.real);
					!real_terminal.isNull() &&
					real_terminal->isElement())
				{
					if (QPointer<Element> element = real_terminal->element();
						!element.isNull())
					{
						//Unselect and ungrab mouse to prevent unwanted
						//move when element is in the same scene of this.
						setSelected(false);
						ungrabMouse();
						QetGraphicsItem::showItem(element);
					}
				}
			}
		} else {
			TerminalStripEditorWindow::edit(m_strip);
		}
	}
}

void TerminalStripItem::refreshPending()
{
	if (!m_pending_strip_uuid.isNull()
		&& diagram()
		&& diagram()->project())
	{
		for (const auto &strip_ : diagram()->project()->terminalStrip()) {
			if (strip_->uuid() == m_pending_strip_uuid) {
				setTerminalStrip(strip_);
				m_pending_strip_uuid = QUuid();
				break;
			}
		}
	}
}

void TerminalStripItem::setLayout(QSharedPointer<TerminalStripLayoutPattern> layout)
{
	m_drawer.setLayout(layout);
}

/**
 * @brief TerminalStripItem::setDrawStyle
 * Set how this item draw the terminals (schematic, realistic...).
 * The style is chosen when the item is added to a folio and saved with the item.
 * @param style
 */
void TerminalStripItem::setDrawStyle(TerminalStripLayoutPattern::DrawStyle style)
{
	if (style == m_drawer.drawStyle()) {
		return;
	}
	prepareGeometryChange();
	m_drawer.setDrawStyle(style);
	update();
}

TerminalStripLayoutPattern::DrawStyle TerminalStripItem::drawStyle() const {
	return m_drawer.drawStyle();
}

/**
 * @brief TerminalStripItem::setShowXrefFunction
 * A row of cross references over the terminals and a row of their
 * functions under them (TerminalFunctions)
 */
void TerminalStripItem::setShowXrefFunction(bool show)
{
	if (show == m_drawer.showXrefFunction()) {
		return;
	}
	prepareGeometryChange();
	m_drawer.setShowXrefFunction(show);
		//A function text changed: draw the functions again
	QObject::disconnect(m_functions_changed);
	if (show) {
		m_functions_changed = connect(TerminalFunctions::notifier(),
									  &TerminalFunctionsNotifier::changed,
									  this, [this]() { update(); });
	}
	update();
}

bool TerminalStripItem::showXrefFunction() const {
	return m_drawer.showXrefFunction();
}

/**
 * @brief TerminalStripItem::connectStrip
 * Redraw this item as soon as @a strip or one of its terminals changes
 * (terminal strip editor applied, undo, redo...).
 * The connections to the previous strip are removed.
 * @param strip
 */
void TerminalStripItem::connectStrip(TerminalStrip *strip)
{
	for (const auto &connection_ : std::as_const(m_strip_connections)) {
		disconnect(connection_);
	}
	m_strip_connections.clear();

	if (strip)
	{
		m_strip_connections << connect(strip, &TerminalStrip::orderChanged, this, &TerminalStripItem::stripChanged)
							<< connect(strip, &TerminalStrip::bridgeChanged, this, &TerminalStripItem::stripChanged)
							<< connect(strip, &TerminalStrip::bridgeColorChanged, this, &TerminalStripItem::stripChanged)
							<< connect(strip, &TerminalStrip::dataChanged, this, &TerminalStripItem::stripChanged);
	}
}

/**
 * @brief TerminalStripItem::stripChanged
 * The strip or one of its terminals changed : the size of the drawing
 * can change (width of the terminals, number of terminals...), redraw it.
 */
void TerminalStripItem::stripChanged()
{
	prepareGeometryChange();
	update();
	scheduleSplit();
}

/**
 * @brief TerminalStripItem::mouseReleaseEvent
 * The item was perhaps moved: what fits on the folio changes
 */
void TerminalStripItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	QetGraphicsItem::mouseReleaseEvent(event);
	scheduleSplit();
}

/**
 * @brief TerminalStripItem::setTerminalRange
 * Draw only @a count terminals from the terminal @a first of the strip
 * (all the terminals from @a first when @a count is negative)
 */
void TerminalStripItem::setTerminalRange(int first, int count)
{
	first = std::max(0, first);
	if (first == m_first && count == m_count) {
		return;
	}
	m_first = first;
	m_count = count;
	applyTerminalRange();
}

int TerminalStripItem::firstTerminal() const {
	return m_first;
}

int TerminalStripItem::terminalCount() const {
	return m_count;
}

void TerminalStripItem::applyTerminalRange()
{
	prepareGeometryChange();
	m_drawer.setStrip(QSharedPointer<TerminalStripDrawer::TrueTerminalStrip> {
						  new TerminalStripDrawer::TrueTerminalStrip { m_strip, m_first, m_count }});
	update();
}

QRectF TerminalStripItem::drawingRect() const {
	return m_drawer.boundingRect();
}

/**
 * @brief TerminalStripItem::linkTexts
 * @return "Comes from folio X" when this item goes on from another
 * folio, "Continues on folio Y" when it goes on on another folio.
 */
QStringList TerminalStripItem::linkTexts() const
{
	QStringList texts_;
	if (!m_strip || !diagram() || !diagram()->project()) {
		return texts_;
	}
	const auto folios_{diagram()->project()->folios()};
	const int index_ = folios_.indexOf(diagram());
	if (m_first > 0)
	{
		if (m_previous && m_previous->diagram()) {
			texts_ << FolioContinuation::comesFrom(m_previous->diagram());
		} else if (index_ > 0) {
				//Read from a file: the pieces are on folios next to
				//each other until the strip is cut again
			texts_ << FolioContinuation::comesFrom(folios_.at(index_ - 1));
		}
	}
	if (m_count >= 0 && m_first + m_count < m_strip->physicalTerminalCount())
	{
		if (m_next && m_next->diagram()) {
			texts_ << FolioContinuation::continuesOn(m_next->diagram());
		} else if (index_ >= 0 && index_ + 1 < folios_.size()) {
			texts_ << FolioContinuation::continuesOn(folios_.at(index_ + 1));
		}
	}
	return texts_;
}

/**
 * @brief TerminalStripItem::pieces
 * @return the items drawing the strip of this item on the folios of
 * its project, the first one first. With @a build, the folios not
 * built yet are built to look in them too.
 */
QList<TerminalStripItem *> TerminalStripItem::pieces(bool build) const
{
	QList<TerminalStripItem *> pieces_;
	if (!m_strip || !diagram() || !diagram()->project()) {
		return pieces_;
	}
	auto project_{diagram()->project()};
	const auto folios_{project_->folios()};
	if (build)
	{
		QList<Diagram *> unloaded_;
		for (const auto &folio_ : folios_) {
			if (!folio_->isLoaded()) {
				unloaded_ << folio_;
			}
		}
		if (!unloaded_.isEmpty()) {
			project_->buildFolios(unloaded_);
		}
	}
	for (const auto &folio_ : folios_)
	{
		if (!folio_->isLoaded()) {
			continue;
		}
		for (const auto &item_ : folio_->items())
		{
			if (auto strip_item = qgraphicsitem_cast<TerminalStripItem *>(item_);
				strip_item && strip_item->m_strip == m_strip) {
				pieces_ << strip_item;
			}
		}
	}
	std::stable_sort(pieces_.begin(), pieces_.end(),
					 [](TerminalStripItem *a, TerminalStripItem *b) {
		return a->m_first < b->m_first;
	});
	return pieces_;
}

/**
 * @brief TerminalStripItem::relink
 * Each piece of the strip knows the pieces before and after it, for
 * the texts "comes from" and "continues on"
 */
void TerminalStripItem::relink()
{
	QList<TerminalStripItem *> chain_;
	for (const auto &piece_ : pieces(false)) {
		if (piece_ == this || piece_->m_first > 0) {
			chain_ << piece_;
		}
	}
	for (int i = 0 ; i < chain_.size() ; ++i)
	{
		chain_[i]->prepareGeometryChange();
		chain_[i]->m_previous = i > 0 ? chain_.at(i - 1) : nullptr;
		chain_[i]->m_next = i + 1 < chain_.size() ? chain_.at(i + 1) : nullptr;
		chain_[i]->update();
	}
}

/**
 * @brief TerminalStripItem::scheduleSplit
 * Cut the strip on the folios a bit later, once the current change is
 * over (several signals come for one change). A piece other than the
 * first one asks the first one.
 */
void TerminalStripItem::scheduleSplit()
{
	if (m_first != 0)
	{
		for (const auto &piece_ : pieces(false)) {
			if (piece_->m_first == 0) {
				piece_->scheduleSplit();
				break;
			}
		}
		return;
	}
	if (m_split_scheduled) {
		return;
	}
	m_split_scheduled = true;
	QTimer::singleShot(0, this, &TerminalStripItem::splitOnFolios);
}

/**
 * @brief TerminalStripItem::terminalsFitting
 * @return how many terminals from @a first this item can draw before the
 * right edge of the frame of its folio, at least one.
 * The range of the item is changed by this function.
 */
int TerminalStripItem::terminalsFitting(int first)
{
	const int remaining_ = m_strip->physicalTerminalCount() - first;
	if (remaining_ <= 1 || !diagram()) {
		return std::max(remaining_, 1);
	}
	const qreal right_ = diagram()->border_and_titleblock.insideBorderRect().right();
	const auto fits_ = [&](int count) {
		setTerminalRange(first, count);
		return pos().x() + drawingRect().right() <= right_;
	};
	if (fits_(remaining_)) {
		return remaining_;
	}
	int low_{1}, high_{remaining_ - 1};
	int best_{1};
	while (low_ <= high_)
	{
		const int middle_ = (low_ + high_) / 2;
		if (fits_(middle_)) {
			best_ = middle_;
			low_ = middle_ + 1;
		} else {
			high_ = middle_ - 1;
		}
	}
	return best_;
}

namespace {
	/**
	 * @brief The CutStripCommand class
	 * Undo of a cut of a terminal strip on several folios: the
	 * folios added, the pieces added and removed, and the terminals
	 * each piece draws.
	 * Built once the cut is done: it is undone at once, then pushed on
	 * the undo stack which does it again.
	 */
	class CutStripCommand : public QUndoCommand
	{
		public:
			struct Range {
				QPointer<TerminalStripItem> item;
				int first{0};
				int count{-1};
			};
			struct Piece {
				QPointer<TerminalStripItem> item;
				QPointer<Diagram> folio;
			};

			CutStripCommand(TerminalStripItem *head) :
				m_head{head}
			{
				setText(QObject::tr("Cut the terminal strip on several folios",
									"undo command text"));
			}

			~CutStripCommand() override
			{
					//The pieces out of any folio belong to this command
				for (const auto &list_ : {m_added, m_removed}) {
					for (const auto &piece_ : list_) {
						if (piece_.item && !piece_.item->scene()) {
							delete piece_.item.data();
						}
					}
				}
			}

			void undo() override
			{
				for (const auto &piece_ : std::as_const(m_added)) {
					if (piece_.item && piece_.folio) {
						piece_.folio->removeItem(piece_.item);
					}
				}
				for (const auto &piece_ : std::as_const(m_removed)) {
					if (piece_.item && piece_.folio) {
						piece_.folio->addItem(piece_.item);
					}
				}
				for (const auto &range_ : std::as_const(m_before)) {
					if (range_.item) {
						range_.item->setTerminalRange(range_.first, range_.count);
					}
				}
					//The folios added, after their pieces
				QUndoCommand::undo();
				if (m_head) {
					m_head->relink();
				}
			}

			void redo() override
			{
				QUndoCommand::redo();
				for (const auto &piece_ : std::as_const(m_added)) {
					if (piece_.item && piece_.folio) {
						piece_.folio->addItem(piece_.item);
					}
				}
				for (const auto &piece_ : std::as_const(m_removed)) {
					if (piece_.item && piece_.folio) {
						piece_.folio->removeItem(piece_.item);
					}
				}
				for (const auto &range_ : std::as_const(m_after)) {
					if (range_.item) {
						range_.item->setTerminalRange(range_.first, range_.count);
					}
				}
				if (m_head) {
					m_head->relink();
				}
			}

			bool isEmpty() const
			{
				if (!m_added.isEmpty() || !m_removed.isEmpty() || childCount()) {
					return false;
				}
				for (int i = 0 ; i < m_before.size() ; ++i) {
					if (m_before.at(i).first != m_after.at(i).first
						|| m_before.at(i).count != m_after.at(i).count) {
						return false;
					}
				}
				return true;
			}

			QPointer<TerminalStripItem> m_head;
			QList<Range> m_before;
			QList<Range> m_after;
			QList<Piece> m_added;
			QList<Piece> m_removed;
	};
}

/**
 * @brief TerminalStripItem::splitOnFolios
 * Cut the drawing at the right edge of the frame of the folio : the
 * terminals which do not fit go on the next folio, (created if needed),
 * and so on. Used on the first item of a strip only.
 * The cut is one step of the undo stack. It is not done right after an
 * undo (the stack holds what comes next), the stack gives the pieces.
 */
void TerminalStripItem::splitOnFolios()
{
	m_split_scheduled = false;
	if (!m_strip || !diagram() || !diagram()->project() || m_first != 0) {
		return;
	}
	auto project_{diagram()->project()};
	auto stack_{project_->undoStack()};
	if (stack_ && stack_->index() < stack_->count()) {
		return;
	}

		//The pieces of the strip, wherever the folios were moved to.
		//A strip never cut has none: no need to build every folio
	const int head_first_{m_first}, head_count_{m_count};
	QList<TerminalStripItem *> old_pieces_;
	const int total_ = m_strip->physicalTerminalCount();
	const bool was_cut_ = m_count >= 0;
	if (was_cut_ || terminalsFitting(0) < total_) {
		for (const auto &piece_ : pieces(true)) {
			if (piece_->m_first > 0) {
				old_pieces_ << piece_;
			}
		}
	}

	auto command_{new CutStripCommand(this)};
	command_->m_before << CutStripCommand::Range{this, head_first_, head_count_};
	for (const auto &piece_ : std::as_const(old_pieces_)) {
		command_->m_before << CutStripCommand::Range{piece_, piece_->m_first, piece_->m_count};
	}

	TerminalStripItem *item_{this};
	int first_{0};
	int reused_{0};
	QList<TerminalStripItem *> chain_{this};
	while (true)
	{
		const int count_ = item_->terminalsFitting(first_);
		if (first_ + count_ >= total_) {
			item_->setTerminalRange(first_, -1);
			break;
		}
		item_->setTerminalRange(first_, count_);
		first_ += count_;

		TerminalStripItem *next_{nullptr};
		if (reused_ < old_pieces_.size()) {
			next_ = old_pieces_.at(reused_++);
			next_->setTerminalRange(first_, -1);
		}
		else
		{
			const int folios_before_ = project_->folios().size();
			auto folio_{FolioContinuation::nextFolio(item_->diagram())};
			if (!folio_) {
				item_->setTerminalRange(item_->firstTerminal(), -1);
				break;
			}
			if (project_->folios().size() > folios_before_) {
				new AddDiagramCommand(project_, folio_,
									  project_->folioIndex(folio_), command_);
			}
			next_ = new TerminalStripItem(m_strip);
			next_->setDrawStyle(drawStyle());
			next_->setShowXrefFunction(showXrefFunction());
			next_->m_first = first_;
			next_->applyTerminalRange();
			folio_->addItem(next_);
			next_->setPos(pos());
			command_->m_added << CutStripCommand::Piece{next_, folio_};
		}
		chain_ << next_;
		item_ = next_;
	}

		//The strip is shorter: the pieces no longer needed go
	for (int i = reused_ ; i < old_pieces_.size() ; ++i)
	{
		auto stale_{old_pieces_.at(i)};
		command_->m_removed << CutStripCommand::Piece{stale_, stale_->diagram()};
		stale_->diagram()->removeItem(stale_);
	}

	for (const auto &range_ : std::as_const(command_->m_before)) {
		command_->m_after << CutStripCommand::Range{range_.item,
													 range_.item->m_first,
													 range_.item->m_count};
	}
	for (const auto &piece_ : std::as_const(command_->m_added)) {
		command_->m_after << CutStripCommand::Range{piece_.item,
													 piece_.item->m_first,
													 piece_.item->m_count};
	}

	if (command_->isEmpty() || !stack_) {
		delete command_;
		relink();
		return;
	}
		//Done above: undo it, the stack does it again
	command_->undo();
	stack_->push(command_);
}

void TerminalStripItem::setDefaultLayout()
{
	if (m_strip && m_strip->project()) {
		m_drawer.setLayout(m_strip->project()->projectPropertiesHandler().terminalStripLayoutHandler().defaultLayout());
	}
}
