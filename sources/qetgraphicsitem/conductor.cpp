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
#include <QTransform>
#include "../qetgraphicsitem/conductor.h"
#include "../palettegraphicsview.h"
#include "../shownkinds.h"
#include "../lastusedstyle.h"
#include "../qetproject.h"
#include "../QPropertyUndoCommand/qpropertyundocommand.h"
#include "../autoNum/numerotationcontextcommands.h"
#include "../conductorautonumerotation.h"
#include "../conductorsegment.h"
#include "../conductorsegmentprofile.h"
#include "../diagram.h"
#include "../dataBase/projectdatabase.h"
#include "../diagramcommands.h"
#include "../qetdiagrameditor.h"
#include "../qetgraphicsitem/terminal.h"
#include "../ui/conductorpropertiesdialog.h"
#include "conductortextitem.h"
#include "conductordefinitionmark.h"
#include "element.h"
#include "../QetGraphicsItemModeler/qetgraphicshandleritem.h"
#include "../utils/qetutils.h"
#include "../wirehops.h"

#include <QMultiHash>
#include <QSet>

#include <optional>
#include <QtDebug>

#include <cmath>
#include <QPointer>

#include <algorithm>
#include <limits>
#include <QTimer>

namespace {
		//Bumped whenever a conductor changes shape, moves, or enters or
		//leaves a folio: the hops of every conductor may then change.
		//0 is never current, so a fresh cache is always rebuilt.
	quint64 s_conductor_geometry_generation = 1;
	void conductorGeometryChanged() { ++s_conductor_geometry_generation; }

		//The folios whose hops are to be checked once the event loop is
		//back: a conductor drawn, moved or removed changes the hops of the
		//conductors it crosses, which the view does not repaint by itself
		//(only the area of the conductor that changed is)
	QList<QPointer<Diagram>> s_hop_refresh;
	bool s_hop_refresh_queued = false;
	void scheduleHopRefresh(Diagram *diagram)
	{
		if (!diagram || !diagram->project()
			|| diagram->project()->wireHops() == WireHops::Mode::None) {
			return;
		}
		bool listed = false;
		for (const QPointer<Diagram> &d : std::as_const(s_hop_refresh))
			listed = listed || d == diagram;
		if (!listed) s_hop_refresh << diagram;
		if (s_hop_refresh_queued) return;
		s_hop_refresh_queued = true;
		QTimer::singleShot(0, []() {
			s_hop_refresh_queued = false;
			const QList<QPointer<Diagram>> diagrams = s_hop_refresh;
			s_hop_refresh.clear();
			for (const QPointer<Diagram> &d : diagrams) {
				if (d) Conductor::refreshHops(d);
			}
		});
	}

		//The conductors of the last folio whose hops were computed, as
		//scene points and plain path bounds. Rebuilt only when the folio
		//or the generation changes, so a repaint (pan, zoom, selection)
		//costs no scene query: asking the scene for the conductors in a
		//rect strokes each one's shape, and on a folio of a few hundred
		//conductors that made every repaint 0.6 s slower.
	struct HopCandidate {
		const Conductor *conductor;
		QRectF rect;
		QVector<QPointF> points;
	};
	const Diagram *s_hop_candidates_diagram = nullptr;
	quint64 s_hop_candidates_generation = 0;
	QVector<HopCandidate> s_hop_candidates;
}

#define PR(x) qDebug() << #x " = " << x;

bool Conductor::pen_and_brush_initialized = false;
QPen Conductor::conductor_pen = QPen();
QBrush Conductor::conductor_brush = QBrush();


class ConductorXmlRetroCompatibility
{
		friend class Conductor;

		static void loadSequential(const QDomElement &dom_element, const QString& seq, QStringList* list)
		{
			int i = 0;
			while (!dom_element.attribute(seq + QString::number(i+1)).isEmpty())
			{
					list->append(dom_element.attribute(seq + QString::number(i+1)));
					i++;
			}
		}

		static void loadSequential(const QDomElement &dom_element, Conductor *conductor)
		{
			autonum::sequentialNumbers sn;

			loadSequential(dom_element,"sequ_",&sn.unit);
			loadSequential(dom_element,"sequf_",&sn.unit_folio);
			loadSequential(dom_element,"seqt_",&sn.ten);
			loadSequential(dom_element,"seqtf_",&sn.ten_folio);
			loadSequential(dom_element,"seqh_",&sn.hundred);
			loadSequential(dom_element,"seqhf_",&sn.hundred_folio);

			conductor->replaceSequenceNum(sn);
		}
};

/**
	@brief Conductor::Conductor
	Default constructor.
	@param p1 : first terminal of this conductor.
	@param p2 : second terminal of this conductor.
*/
Conductor::Conductor(Terminal *p1, Terminal* p2) :
	terminal1(p1),
	terminal2(p2),
	m_mouse_over(false),
	m_text_item(nullptr),
	segments(nullptr),
	m_moving_segment(false),
	modified_path(false),
	has_to_save_profile(false),
	must_highlight_(Conductor::None)
{
		//set Zvalue at 11 to be upper than the DiagramImageItem and element
	setZValue(11);
	m_previous_z_value = zValue();
	m_uuid = QUuid::createUuid();
	static quint64 created = 0;
	m_creation_rank = ++created;

		//Add this conductor to the list of conductors of each of the two terminals
	bool ajout_p1 = terminal1 -> addConductor(this);
	bool ajout_p2 = terminal2 -> addConductor(this);
		//m_valid become false if the conductor can't be added to terminal (conductor already exist)
	m_valid = (!ajout_p1 || !ajout_p2) ? false : true;

		//Default attribute to paint a conductor
	if (!pen_and_brush_initialized)
	{
		conductor_pen.setJoinStyle(Qt::MiterJoin);
		conductor_pen.setCapStyle(Qt::SquareCap);
		conductor_pen.setColor(Qt::black);
		conductor_pen.setStyle(Qt::SolidLine);
		conductor_pen.setWidthF(1.0);
		conductor_brush.setColor(Qt::white);
		conductor_brush.setStyle(Qt::NoBrush);
		pen_and_brush_initialized = true;
	}

		//By default, the 4 profiles are nuls -> we must use priv_calculeConductor
	conductor_profiles.insert(Qt::TopLeftCorner,     ConductorProfile());
	conductor_profiles.insert(Qt::TopRightCorner,    ConductorProfile());
	conductor_profiles.insert(Qt::BottomLeftCorner,  ConductorProfile());
	conductor_profiles.insert(Qt::BottomRightCorner, ConductorProfile());

		//Generate the path of this conductor.
	generateConductorPath(terminal1 -> dockConductor(), terminal1 -> orientation(), terminal2 -> dockConductor(), terminal2 -> orientation());
	setFlags(QGraphicsItem::ItemIsSelectable | QGraphicsItem::ItemSendsScenePositionChanges);
	setAcceptHoverEvents(true);

		// Add the text field
	m_text_item = new ConductorTextItem(m_properties.text, this);
	connect(m_text_item, &ConductorTextItem::textEdited, this, &Conductor::displayedTextChanged);

		//Set the default conductor properties. The color, specifically, is
		//overridden by the last one applied via the F2 color editor this
		//session (#879), the same way LastUsedStyle already does for shapes.
	Diagram *dia = p1->diagram() ? p1->diagram() : p2->diagram();
	if (dia)
	{
		ConductorProperties properties = dia->defaultConductorProperties;
		if (LastUsedStyle::hasConductorColor())
			properties.color = LastUsedStyle::conductorColor();
		setProperties(properties);
	}
}

/**
	@brief Conductor::~Conductor
	Destructor. The conductor is removed from its terminal
*/
Conductor::~Conductor()
{
	conductorGeometryChanged();
	removeHandler();
	terminal1->removeConductor(this);
	terminal2->removeConductor(this);
	deleteSegments();
}

/**
	@brief Conductor::isValid
	@return true if conductor is valid else false;
	A non valid conductor, is a conductor without two terminal
*/
bool Conductor::isValid() const
{
	return m_valid;
}

/**
	Met a jour la representation graphique du conducteur en recalculant son
	trace. Cette fonction est typiquement appelee lorsqu'une seule des bornes du
	conducteur a change de position.
	@param rect Rectangle a mettre a jour
	@see QGraphicsPathItem::update()
*/
void Conductor::updatePath(const QRectF &rect) {
	QPointF p1, p2;
	p1 = terminal1 -> dockConductor();
	p2 = terminal2 -> dockConductor();
	if (segmentsCount() && !conductor_profiles[currentPathType()].isNull())
		updateConductorPath(p1, terminal1 -> orientation(), p2, terminal2 -> orientation());
	else
		generateConductorPath(p1, terminal1 -> orientation(), p2, terminal2 -> orientation());
	calculateTextItemPosition();
	QGraphicsObject::update(rect);
}

/**
	@brief Conductor::segmentsToPath
	Generate the QPainterPath from the list of points
*/
void Conductor::segmentsToPath()
{
	QPainterPath path;

	if (segments == nullptr)
		setPath(path);

		//A name moved by hand and standing beside the wire goes along with it
	if (m_text_item && m_text_item->wasMovedByUser() && m_text_anchor.segment < 0
			&& diagram() && diagram()->isLoaded())
	{
		qreal away = 0;
		const TextAnchor anchor = textAnchor(m_text_item->pos(), &away);
		if (away < 8) m_text_anchor = anchor;
	}

		//Start the path
	path.moveTo(segments -> firstPoint());
		//Each segments
	ConductorSegment *segment = segments;
	while(segment -> hasNextSegment()) {
		path.lineTo(segment -> secondPoint());
		segment = segment -> nextSegment();
	}
		//Finish the path
	path.lineTo(segment -> secondPoint());

	setPath(path);
	storePath();

		//If conductor is selected and he's not being modified
		//we update the position of the handlers
	if (isSelected() && !m_moving_segment)
	{
		if(handlerPoints().size() == m_handler_vector.size())
			adjustHandlerPos();
		else
		{
			removeHandler();
			addHandler();
		}
	}
}

/**
	Gere les updates
	@param p1 Coordonnees du point d'amarrage de la borne 1
	@param o1 Orientation de la borne 1
	@param p2 Coordonnees du point d'amarrage de la borne 2
	@param o2 Orientation de la borne 2
*/
void Conductor::updateConductorPath(const QPointF &p1, Qet::Orientation o1, const QPointF &p2, Qet::Orientation o2) {
	ConductorProfile &conductor_profile = conductor_profiles[currentPathType()];

	Q_ASSERT_X(conductor_profile.segmentsCount(QET::Both) > 1, "Conductor::priv_modifieConductor", "pas de points a modifier");
	Q_ASSERT_X(!conductor_profile.isNull(),                 "Conductor::priv_modifieConductor", "pas de profil utilisable");

	// recupere les coordonnees fournies des bornes
	// retrieve the coordinates provided for the terminals
	QPointF new_p1 = mapFromScene(p1);
	QPointF new_p2 = mapFromScene(p2);
	QRectF new_rect = QRectF(new_p1, new_p2);

	// recupere la largeur et la hauteur du profil
	// retrieve the width and height of the profile
	qreal profile_width  = conductor_profile.width();
	qreal profile_height = conductor_profile.height();

	// calcule les differences verticales et horizontales a appliquer
	// calculates the vertical and horizontal differences to be applied
	qreal h_diff = (qAbs(new_rect.width())  - qAbs(profile_width) ) * getSign(profile_width);
	qreal v_diff = (qAbs(new_rect.height()) - qAbs(profile_height)) * getSign(profile_height);

	// A profile with no segment of non-zero length along an axis has nowhere
	// to put a difference along that axis: it would be dropped and the last
	// point would join the terminal diagonally. Every straight conductor
	// loaded from a file is like this, as a zero-length segment is saved as
	// horizontal (bugtracker #105). Generate a new path instead, as when
	// there is no profile for this path type.
	const auto can_absorb = [](qreal diff, const QList<ConductorSegmentProfile *> &segments_list) {
		if (qAbs(diff) <= 0.01) return(true);
		for (ConductorSegmentProfile *csp : segments_list) {
			if (csp -> length) return(true);
		}
		return(false);
	};
	if (!can_absorb(h_diff, conductor_profile.horizontalSegments()) ||
		!can_absorb(v_diff, conductor_profile.verticalSegments())) {
		generateConductorPath(p1, o1, p2, o2);
		return;
	}

	// applique les differences aux segments
	// apply the differences to the segments
	QMultiHash<ConductorSegmentProfile *, qreal> segments_lengths;
	segments_lengths.unite(shareOffsetBetweenSegments(h_diff, conductor_profile.horizontalSegments()));
	segments_lengths.unite(shareOffsetBetweenSegments(v_diff, conductor_profile.verticalSegments()));

	// en deduit egalement les coefficients d'inversion (-1 pour une inversion, +1 pour conserver le meme sens)
	// also deduce the inversion coefficients (-1 for inversion, +1 to keep the same direction)
	int horiz_coeff = getCoeff(new_rect.width(),  profile_width);
	int verti_coeff = getCoeff(new_rect.height(), profile_height);

	// genere les nouveaux points
	// generate the new points
	QList<QPointF> points;
	points << new_p1;
	int limit = conductor_profile.segments.count() - 1;
	for (int i = 0 ; i < limit ; ++ i) {
		// dernier point
		// last point
		QPointF previous_point = points.last();

		// profil de segment de conducteur en cours
		// current conductor segment profile
		ConductorSegmentProfile *csp = conductor_profile.segments.at(i);

		// coefficient et offset a utiliser pour ce point
		// coefficient and offset to be used for this point
		qreal coeff = csp -> isHorizontal ? horiz_coeff : verti_coeff;
		qreal offset_applied = segments_lengths.value(csp);

		// applique l'offset et le coeff au point
		// apply coefficient and offset to point
		if (csp -> isHorizontal) {
			points << QPointF (
				previous_point.x() + (coeff * offset_applied),
				previous_point.y()
			);
		} else {
			points << QPointF (
				previous_point.x(),
				previous_point.y() + (coeff * offset_applied)
			);
		}
	}
	points << new_p2;
	pointsToSegments(points);
	segmentsToPath();
}

/**
	@param offset Longueur a repartir entre les segments
	@param segments_list Segments sur lesquels il faut repartir la longueur
	@param precision seuil en-deca duquel on considere qu'il ne reste rien a repartir
*/
QHash<ConductorSegmentProfile *, qreal> Conductor::shareOffsetBetweenSegments(
	const qreal &offset,
	const QList<ConductorSegmentProfile *> &segments_list,
	const qreal &precision
) const
{
	// construit le QHash qui sera retourne
	QHash<ConductorSegmentProfile *, qreal> segments_hash;
	foreach(ConductorSegmentProfile *csp, segments_list) {
		segments_hash.insert(csp, csp -> length);
	}

	// memorise le signe de la longueur de chaque segement
	QHash<ConductorSegmentProfile *, int> segments_signs;
	foreach(ConductorSegmentProfile *csp, segments_hash.keys()) {
		segments_signs.insert(csp, getSign(csp -> length));
	}

	//qDebug() << "repartition d'un offset de" << offset << "px sur" << segments_list.count() << "segments";

	// repartit l'offset sur les segments
	qreal remaining_offset = offset;
	while (remaining_offset > precision || remaining_offset < -precision) {
		// recupere le nombre de segments differents ayant une longueur non nulle
		uint segments_count = 0;
		foreach(ConductorSegmentProfile *csp, segments_hash.keys()) if (segments_hash[csp]) ++ segments_count;
		//qDebug() << "  remaining_offset =" << remaining_offset;
		qreal local_offset = remaining_offset / segments_count;
		//qDebug() << "  repartition d'un offset local de" << local_offset << "px sur" << segments_count << "segments";
		remaining_offset = 0.0;
		foreach(ConductorSegmentProfile *csp, segments_hash.keys()) {
			// ignore les segments de longueur nulle
			if (!segments_hash[csp]) continue;
			// applique l'offset au segment
			//qreal segment_old_length = segments_hash[csp];
			segments_hash[csp] += local_offset;

			// (la longueur du segment change de signe) <=> (le segment n'a pu absorbe tout l'offset)
			if (segments_signs[csp] != getSign(segments_hash[csp])) {

				// on remet le trop-plein dans la reserve d'offset
				remaining_offset += qAbs(segments_hash[csp]) * getSign(local_offset);
				//qDebug() << "    trop-plein de" << qAbs(segments_hash[csp]) * getSign(local_offset) << "remaining_offset =" << remaining_offset;
				segments_hash[csp] = 0.0;
			} else {
				//qDebug() << "    offset local de" << local_offset << "accepte";
			}
		}
	}

	return(segments_hash);
}

/**
	Calcule un trajet "par defaut" pour le conducteur
	@param p1 Coordonnees du point d'amarrage de la borne 1
	@param o1 Orientation de la borne 1
	@param p2 Coordonnees du point d'amarrage de la borne 2
	@param o2 Orientation de la borne 2
*/
void Conductor::generateConductorPath(const QPointF &p1, Qet::Orientation o1, const QPointF &p2, Qet::Orientation o2) {
	pointsToSegments(automaticPath(p1, o1, p2, o2));
	segmentsToPath();
}

QList<QPointF> Conductor::automaticPath(const QPointF &p1, Qet::Orientation o1,
										const QPointF &p2, Qet::Orientation o2,
										int at, MiddleStretch *stretch) const
{
	QPointF sp1, sp2, depart, newp1, newp2, arrivee, depart0, arrivee0;
	Qet::Orientation ori_depart, ori_arrivee;

	// s'assure qu'il n'y a ni points
	QList<QPointF> points;

	// mappe les points par rapport a la scene
	sp1 = mapFromScene(p1);
	sp2 = mapFromScene(p2);

	// prolonge les bornes
	newp1 = extendTerminal(sp1, o1);
	newp2 = extendTerminal(sp2, o2);

		//The place of the middle stretch: the one asked for, the one
		//computed below otherwise, written in stretch (keepApart())
	const auto middle = [at, stretch](bool vertical, qreal from, qreal to, int computed) {
		if (stretch) {
			stretch->exists = true;
			stretch->vertical = vertical;
			stretch->from = qMin(from, to);
			stretch->to = qMax(from, to);
		}
		const int place = at == INT_MIN ? computed : at;
		if (stretch) {
			stretch->at = place;
		}
		return place;
	};

	// distingue le depart de l'arrivee : le trajet se fait toujours de gauche a droite (apres prolongation)
	if (newp1.x() <= newp2.x()) {
		depart      = newp1;
		arrivee     = newp2;
		depart0     = sp1;
		arrivee0    = sp2;
		ori_depart  = o1;
		ori_arrivee = o2;
	} else {
		depart      = newp2;
		arrivee     = newp1;
		depart0     = sp2;
		arrivee0    = sp1;
		ori_depart  = o2;
		ori_arrivee = o1;
	}

	// debut du trajet
	points << depart0;

	// prolongement de la borne de depart
	// extend start terminal
	points << depart;

	// commence le vrai trajet
	// starts the real path
	//
	// Each cas "3"/"4" below inserts a two-point bridge along one axis, at a
	// coordinate on the OTHER axis computed as a midpoint and then snapped
	// to the grid by a loop that walks it strictly downward until it
	// divides evenly. Whenever depart and arrivee already agree on the axis
	// the bridge would run along, that bridge is unneeded -- the midpoint
	// starts on the correct value already, but the snap can still walk it
	// off, or, if it happens to already be on-grid, the two bridge points
	// just duplicate depart and arrivee outright. Either way the result is
	// a short out-and-back excursion, or a longer looping detour, at a join
	// that needed no bridge in the first place (bugtracker #734). Skip the
	// bridge in exactly that case; depart and arrivee already form the
	// direct run. Which axis each cas guards on is noted at each site below
	// -- descendant and montant are not mirror images of each other here.
	if (depart.y() < arrivee.y()) {
		// trajet descendant
		if ((ori_depart == Qet::North && (ori_arrivee == Qet::South || ori_arrivee == Qet::West)) || (ori_depart == Qet::East && ori_arrivee == Qet::West)) {
			// cas "3": bridge is vertical, at a shared x between depart.y()
			// and arrivee.y() -- unnecessary exactly when depart and
			// arrivee already share an x. Compared qRound()ed, the same
			// rounding the bridge coordinate itself is computed with below:
			// an exact != would miss a pair that's already grid-equal after
			// rounding but off by a sub-pixel remainder, and still route a
			// degenerate bridge for it.
			if (qRound(depart.x()) != qRound(arrivee.x())) {
				int ligne_inter_x = qRound(depart.x() + arrivee.x()) / 2;
				while (ligne_inter_x % Diagram::xGrid) -- ligne_inter_x;
				ligne_inter_x = middle(true, depart.x(), arrivee.x(), ligne_inter_x);
				points << QPointF(ligne_inter_x, depart.y());
				points << QPointF(ligne_inter_x, arrivee.y());
			}
		} else if ((ori_depart == Qet::South && (ori_arrivee == Qet::North || ori_arrivee == Qet::East)) || (ori_depart == Qet::West && ori_arrivee == Qet::East)) {
			// cas "4": bridge is horizontal, at a shared y between
			// depart.x() and arrivee.x() -- unnecessary exactly when depart
			// and arrivee already share a y. (Always true in this branch,
			// since "descendant" requires depart.y() < arrivee.y() strictly
			// -- kept for symmetry with the "montant" branch below.)
			if (qRound(depart.y()) != qRound(arrivee.y())) {
				int ligne_inter_y = qRound(depart.y() + arrivee.y()) / 2;
				while (ligne_inter_y % Diagram::yGrid) -- ligne_inter_y;
				ligne_inter_y = middle(false, depart.y(), arrivee.y(), ligne_inter_y);
				points << QPointF(depart.x(), ligne_inter_y);
				points << QPointF(arrivee.x(), ligne_inter_y);
			}
		} else if ((ori_depart == Qet::North || ori_depart == Qet::East) && (ori_arrivee == Qet::North || ori_arrivee == Qet::East)) {
			points << QPointF(arrivee.x(), depart.y()); // cas "2"
		} else {
			points << QPointF(depart.x(), arrivee.y()); // cas "1"
		}
	} else {
		// trajet montant
		if ((ori_depart == Qet::West && (ori_arrivee == Qet::East || ori_arrivee == Qet::South)) || (ori_depart == Qet::North && ori_arrivee == Qet::South)) {
			// cas "3": bridge is horizontal, at a shared y between
			// depart.x() and arrivee.x() -- unnecessary exactly when depart
			// and arrivee already share a y (the West->East case
			// diagnosed for #734: two stubs extended onto the same y run
			// straight into each other, no bridge needed). Compared
			// qRound()ed, same as the other three guards.
			if (qRound(depart.y()) != qRound(arrivee.y())) {
				int ligne_inter_y = qRound(depart.y() + arrivee.y()) / 2;
				while (ligne_inter_y % Diagram::yGrid) -- ligne_inter_y;
				ligne_inter_y = middle(false, depart.y(), arrivee.y(), ligne_inter_y);
				points << QPointF(depart.x(), ligne_inter_y);
				points << QPointF(arrivee.x(), ligne_inter_y);
			}
		} else if ((ori_depart == Qet::East && (ori_arrivee == Qet::West || ori_arrivee == Qet::North)) || (ori_depart == Qet::South && ori_arrivee == Qet::North)) {
			// cas "4": bridge is vertical, at a shared x between depart.y()
			// and arrivee.y() -- unnecessary exactly when depart and
			// arrivee already share an x.
			if (qRound(depart.x()) != qRound(arrivee.x())) {
				int ligne_inter_x = qRound(depart.x() + arrivee.x()) / 2;
				while (ligne_inter_x % Diagram::xGrid) -- ligne_inter_x;
				ligne_inter_x = middle(true, depart.x(), arrivee.x(), ligne_inter_x);
				points << QPointF(ligne_inter_x, depart.y());
				points << QPointF(ligne_inter_x, arrivee.y());
			}
		} else if ((ori_depart == Qet::West || ori_depart == Qet::North) && (ori_arrivee == Qet::West || ori_arrivee == Qet::North)) {
			points << QPointF(depart.x(), arrivee.y()); // cas "2"
		} else {
			points << QPointF(arrivee.x(), depart.y()); // cas "1"
		}
	}

	// fin du vrai trajet
	points << arrivee;

	// prolongement de la borne d'arrivee
	points << arrivee0;

	// inverse eventuellement l'ordre des points afin que le trajet soit exprime de la borne 1 vers la borne 2
	if (newp1.x() > newp2.x()) {
		QList<QPointF> points2;
		for (int i = points.size() - 1 ; i >= 0 ; -- i) points2 << points.at(i);
		points = points2;
	}

	return points;
}

namespace {
		/// A straight piece of a wire, in scene coordinates
	struct WirePiece
	{
		QPointF a;
		QPointF b;
		bool horizontal() const {return qAbs(a.y() - b.y()) < 0.5;}
		bool vertical() const {return qAbs(a.x() - b.x()) < 0.5;}
	};

		/// The pieces between @p points, those of no length left out
	QList<WirePiece> piecesOf(const QList<QPointF> &points)
	{
		QList<WirePiece> pieces;
		for (int i = 1 ; i < points.size() ; ++i) {
			if (QLineF(points.at(i - 1), points.at(i)).length() > 0.5) {
				pieces.append({points.at(i - 1), points.at(i)});
			}
		}
		return pieces;
	}

		/// How far a path lies on the other wires, and how many times it
		/// crosses them
	struct ApartScore
	{
		qreal along = 0.0;
		int crossings = 0;
	};

	ApartScore scoreOf(const QList<WirePiece> &path, const QList<WirePiece> &others)
	{
		ApartScore score;
		for (const WirePiece &mine : path) {
			for (const WirePiece &other : others) {
				if (mine.horizontal() && other.horizontal()) {
					if (qAbs(mine.a.y() - other.a.y()) < 0.5) {
						const qreal on = qMin(qMax(mine.a.x(), mine.b.x()), qMax(other.a.x(), other.b.x()))
								- qMax(qMin(mine.a.x(), mine.b.x()), qMin(other.a.x(), other.b.x()));
						if (on > 0.5) score.along += on;
					}
				} else if (mine.vertical() && other.vertical()) {
					if (qAbs(mine.a.x() - other.a.x()) < 0.5) {
						const qreal on = qMin(qMax(mine.a.y(), mine.b.y()), qMax(other.a.y(), other.b.y()))
								- qMax(qMin(mine.a.y(), mine.b.y()), qMin(other.a.y(), other.b.y()));
						if (on > 0.5) score.along += on;
					}
				} else {
					const WirePiece &h = mine.horizontal() ? mine : other;
					const WirePiece &v = mine.horizontal() ? other : mine;
					if (!h.horizontal() || !v.vertical()) continue;
					const qreal x = v.a.x(), y = h.a.y();
					if (x > qMin(h.a.x(), h.b.x()) + 0.5 && x < qMax(h.a.x(), h.b.x()) - 0.5
						&& y > qMin(v.a.y(), v.b.y()) + 0.5 && y < qMax(v.a.y(), v.b.y()) - 0.5) {
						++score.crossings;
					}
				}
			}
		}
		return score;
	}
}

bool Conductor::keepApart(QUndoCommand *parent)
{
	Diagram *folio = diagram();
	if (modified_path || !folio || !folio->project() || !folio->project()->wiresApart()
		|| !terminal1 || !terminal2 || endsTouch()) {
		return false;
	}
	const QPointF p1 = terminal1->dockConductor(), p2 = terminal2->dockConductor();
	const Qet::Orientation o1 = terminal1->orientation(), o2 = terminal2->orientation();
	MiddleStretch stretch;
	const QList<QPointF> current = automaticPath(p1, o1, p2, o2, INT_MIN, &stretch);
	if (!stretch.exists) {
		return false;
	}

	QList<WirePiece> others;
	for (Conductor *other : folio->conductors()) {
		if (other == this) continue;
		const QPainterPath path = other->mapToScene(other->path());
		QList<QPointF> points;
		for (int i = 0 ; i < path.elementCount() ; ++i) {
			points << QPointF(path.elementAt(i));
		}
		others << piecesOf(points);
	}
	const auto inScene = [this](const QList<QPointF> &points) {
		QList<QPointF> scene_points;
		for (const QPointF &point : points) scene_points << mapToScene(point);
		return piecesOf(scene_points);
	};
	const ApartScore before = scoreOf(inScene(current), others);
	if (before.along <= 0.0) {
		return false;
	}

		//Each place on the grid strictly between its two ends: on an end,
		//a piece of the path would have no length
	const int grid = stretch.vertical ? Diagram::xGrid : Diagram::yGrid;
	if (grid <= 0) return false;
	int first = static_cast<int>(std::ceil(stretch.from / grid)) * grid;
	if (first <= stretch.from + 0.5) first += grid;
	QList<QPointF> best_points;
	ApartScore best = before;
	int best_distance = 0;
	for (int place = first ; place < stretch.to - 0.5 ; place += grid) {
		if (place == stretch.at) continue;
		const QList<QPointF> points = automaticPath(p1, o1, p2, o2, place);
		const ApartScore score = scoreOf(inScene(points), others);
		const int distance = qAbs(place - stretch.at);
		const bool better = score.along < best.along - 0.5
				|| (qAbs(score.along - best.along) <= 0.5
					&& (score.crossings < best.crossings
						|| (score.crossings == best.crossings && !best_points.isEmpty()
							&& distance < best_distance)));
		if (better && score.along < before.along - 0.5) {
			best = score;
			best_points = points;
			best_distance = distance;
		}
	}
	if (best_points.isEmpty()) {
		return false;
	}

		//As a path moved by hand (setPathPoints())
	before_mov_text_pos_ = m_text_item->pos();
	const Qt::Corner path_type = currentPathType();
	const ConductorProfile old_profile(conductor_profiles[path_type]);
	pointsToSegments(best_points);
	modified_path = true;
	segmentsToPath();
	calculateTextItemPosition();
	conductor_profiles[path_type].fromConductor(this);
	if (parent) {
		auto *step = new ChangeConductorCommand(this, old_profile, conductor_profiles[path_type],
												path_type, parent);
		step->setConductorTextItemMove(before_mov_text_pos_, m_text_item->pos());
	}
	storePath();
	return true;
}

/**
 * @brief Conductor::extendTerminal
 * @param terminal : point to extend (must be the docking point of a terminal)
 * @param terminal_orientation : the orientation of the terminal
 * @param ext_size : how many to extrend (10 by default)
 * @return the point with an extension of @ext_size
 * and rounded to nearest multiple of ten
 * in order to be snapped to the grid of the diagram.
 */
QPointF Conductor::extendTerminal(const QPointF &terminal, Qet::Orientation terminal_orientation, qreal ext_size)
{
	QPointF extended_terminal;
	switch(terminal_orientation) {
		case Qet::North:
			extended_terminal = QPointF(terminal.x(),
										std::round((terminal.y() - ext_size)/10)*10);
			break;
		case Qet::East:
			extended_terminal = QPointF(std::round((terminal.x() + ext_size)/10)*10,
										terminal.y());
			break;
		case Qet::South:
			extended_terminal = QPointF(terminal.x(),
										std::round((terminal.y() + ext_size)/10)*10);
			break;
		case Qet::West:
			extended_terminal = QPointF(std::round((terminal.x() - ext_size)/10)*10,
										terminal.y());
			break;
		default: extended_terminal = terminal;
	}

	return(extended_terminal);
}

/**
	Dessine le conducteur sans antialiasing.
	@param painter Le QPainter a utiliser pour dessiner le conducteur
	@param options Les options de style pour le conducteur
	@param qw Le QWidget sur lequel on dessine
*/
void Conductor::paint(QPainter *painter, const QStyleOptionGraphicsItem *options, QWidget *qw)
{
		//Nothing to draw between two terminals on the same point: the
		//path would be the two terminals' stubs, drawn over their symbols
	if (endsTouch())
		return;
	painter -> save();
	painter -> setRenderHint(QPainter::Antialiasing, false);

		// Set the color of conductor
		//In the dark mode a red pick and a blue highlight would look like
		//the red and light blue conductors around them
	const QET::Palette::SheetInk sheet_ink = PaletteGraphicsView::paintingInk(qw);
	PotentialType potential_type;
	const bool typed = potentialTypeFormat(&potential_type);
	QColor final_conductor_color(typed ? potential_type.color : m_properties.color);
	if (m_preview) {
		final_conductor_color = QColor(160, 160, 160);
	} else if (must_highlight_ == Normal) {
		final_conductor_color = QET::Palette::highlightColor(sheet_ink);
	} else if (must_highlight_ == Alert) {
		final_conductor_color =QColor::fromRgb(255, 69, 0, 255);
	} else if (isSelected()) {
		final_conductor_color = QET::Palette::pickedColor(sheet_ink);
	} else {
		if (Diagram *parent_diagram = diagram()) {
			if (!parent_diagram -> drawColoredConductors()) {
				final_conductor_color = Qt::black;
			}
		}
	}

		//Draw the conductor bigger when is hovered
	const qreal cond_size = typed ? potential_type.width : m_properties.cond_size;
	conductor_pen.setWidthF(m_mouse_over? cond_size +4 : cond_size);

		//Set the QPen and QBrush to the QPainter
	painter -> setBrush(conductor_brush);
	QPen final_conductor_pen = conductor_pen;

		//Set the conductor style. Qt's own dashes (4 on, 2 off) leave
		//gaps too short to tell a dashed or a dash-dotted conductor from
		//a solid one at a normal zoom, so these two get longer gaps
	final_conductor_pen.setColor(final_conductor_color);
	const Qt::PenStyle cond_style = typed ? potential_type.style : m_properties.style;
		//The type says how the line looks, so the conductor's own pattern
		//stays stored but is not applied
	const bool custom_pattern = !typed && m_properties.m_dash_pattern.apply(
				final_conductor_pen, m_properties.style);
	if (!custom_pattern)
	{
		if (cond_style == Qt::DashLine)
			final_conductor_pen.setDashPattern({5, 4});
		else if (cond_style == Qt::DashDotLine)
			final_conductor_pen.setDashPattern({6, 4, 1, 4});
		else
			final_conductor_pen.setStyle(cond_style);
	}
	final_conductor_pen.setJoinStyle(Qt::SvgMiterJoin); // better rendering with dot

		//Use a cosmetic line, below a certain zoom. A custom pattern is
		//in drawing units, which a cosmetic pen cannot follow
	if (!custom_pattern && options && options->levelOfDetailFromTransform(painter->worldTransform()) < 0.5)
	{
		final_conductor_pen.setCosmetic(true);
	}

	painter -> setPen(final_conductor_pen);

		//Draw the conductor, with a hop at each crossing if the project asks for them
	const QPainterPath painted_path = paintedPath();
	m_painted_path = painted_path;
	painter -> drawPath(painted_path);
		//Draw the second color
	if(m_properties.m_bicolor && !typed)
	{
		final_conductor_pen.setColor(m_properties.m_color_2);
		final_conductor_pen.setStyle(Qt::CustomDashLine);
		QVector<qreal> dash_pattern;
		dash_pattern << m_properties.m_dash_size << m_properties.m_dash_size *2;
		final_conductor_pen.setDashPattern(dash_pattern);
		painter->save();
		painter->setPen(final_conductor_pen);
		painter->drawPath(painted_path);
		painter->restore();
	}

	if (m_properties.type == ConductorProperties::Single) {
		painter -> setBrush(final_conductor_color);
		m_properties.singleLineProperties.draw(
			painter,
			middleSegment() -> isHorizontal() ? QET::Horizontal : QET::Vertical,
			QRectF(middleSegment() -> middle() - QPointF(12.0, 12.0), QSizeF(24.0, 24.0))
		);
		if (isSelected()) painter -> setBrush(Qt::NoBrush);
	}

		//Draw the junctions
	QList<QPointF> junctions_list = junctions();
	if (!junctions_list.isEmpty()) {
		final_conductor_pen.setStyle(Qt::SolidLine);
		QBrush junction_brush(final_conductor_color, Qt::SolidPattern);
		painter -> setPen(final_conductor_pen);
		painter -> setBrush(junction_brush);
		painter -> setRenderHint(QPainter::Antialiasing, true);
			// The junction dot has to read as a dot on top of the conductor
			// that carries it, so it scales with the conductor width instead
			// of being a fixed 3.0 across: on a wide conductor a 3.0 dot is
			// narrower than the line and simply disappears (bugtracker #108).
			//
			// Floored at the historic 3.0 so nothing changes for the default
			// width of 1.0 or anything thinner -- only the wide conductors
			// the report is about are affected. m_properties.cond_size is
			// used rather than the pen, whose width is inflated by 4 while
			// the mouse is over the conductor.
		const qreal junction_diameter = qMax(3.0, 3.0 * cond_size);
		const qreal junction_radius = junction_diameter / 2.0;
		foreach(QPointF point, junctions_list) {
			painter -> drawEllipse(QRectF(point.x() - junction_radius,
						      point.y() - junction_radius,
						      junction_diameter,
						      junction_diameter));
		}
	}

	painter -> restore();
}

/// @return le Diagram auquel ce conducteur appartient, ou 0 si ce conducteur est independant
Diagram *Conductor::diagram() const
{
	return(qobject_cast<Diagram *>(scene()));
}

/**4
	@return le champ de texte associe a ce conducteur
*/
ConductorTextItem *Conductor::textItem() const
{
	return(m_text_item);
}

/**
	Methode de validation d'element XML
	@param e Un element XML sense represente un Conducteur
	@return true si l'element XML represente bien un Conducteur ; false sinon
*/
bool Conductor::valideXml(QDomElement &e){
	// verifie le nom du tag
	if (e.tagName() != "conductor") return(false);

	// verifie la presence des attributs minimaux
	if (!e.hasAttribute("terminal1")) return(false);
	if (!e.hasAttribute("terminal2")) return(false);

	bool conv_ok;
	// parse l'abscisse
	if (e.hasAttribute("element1")) {
		if (QUuid(e.attribute("element1")).isNull())
			return false;
		if (QUuid(e.attribute("terminal1")).isNull())
			return false;
	} else {
		e.attribute("terminal1").toInt(&conv_ok);
		if (!conv_ok) return(false);
	}

	// parse l'ordonnee
	if (e.hasAttribute("element2")) {
		if (QUuid(e.attribute("element2")).isNull())
			return false;
		if (QUuid(e.attribute("terminal2")).isNull())
			return false;
	} else {
		e.attribute("terminal2").toInt(&conv_ok);
		if (!conv_ok) return(false);
	}
	return(true);
}

/**
	@brief Conductor::mouseDoubleClickEvent
	Manage the mouse double click
	@param event
*/
void Conductor::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) {
	event->accept();
	editProperty();
}

/**
	@brief Conductor::mousePressEvent
	Manage the mouse press event
	@param event
*/
void Conductor::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	QGraphicsObject::mousePressEvent(event);

	if (event->modifiers() & Qt::ControlModifier)
		setSelected(!isSelected());
}

/**
	@brief Conductor::mouseReleaseEvent
	@param event
*/
void Conductor::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	if (!(event -> modifiers() & Qt::ControlModifier))
		QGraphicsObject::mouseReleaseEvent(event);
}

/**
	@brief Conductor::hoverEnterEvent
	Manage the hover enter event
	@param event
*/
void Conductor::hoverEnterEvent(QGraphicsSceneHoverEvent *event) {
	Q_UNUSED(event);
	m_mouse_over = true;
	update();
}

/**
	@brief Conductor::hoverLeaveEvent
	Manage the mouse leave event
	@param event
*/
void Conductor::hoverLeaveEvent(QGraphicsSceneHoverEvent *event) {
	Q_UNUSED(event);
	update();
	m_mouse_over = false;
}

/**
	@brief Conductor::itemChange
	@param change
	@param value
	@return
*/
QVariant Conductor::itemChange(GraphicsItemChange change, const QVariant &value)
{
	if (change == QGraphicsItem::ItemSelectedChange)
	{
		if (value.toBool())
		{
			m_previous_z_value = zValue();
			setZValue(qAbs(m_previous_z_value) + 10000);
			addHandler();
		}
		else
		{
			setZValue(m_previous_z_value);
			removeHandler();
		}
	}
	else if (change == QGraphicsItem::ItemSceneChange)
	{
			//The conductors it crossed on the folio it leaves
		scheduleHopRefresh(diagram());
	}
	else if (change == QGraphicsItem::ItemSceneHasChanged)
	{
		conductorGeometryChanged();
		scheduleHopRefresh(diagram());
		calculateTextItemPosition();

		if(!scene())
			removeHandler();
		else if (scene() && isSelected())
			addHandler();
	}
	else if (change == QGraphicsItem::ItemVisibleHasChanged) {
		calculateTextItemPosition();
	}
	else if (change == QGraphicsItem::ItemPositionHasChanged && isSelected()) {
		adjustHandlerPos();
	}
	else if (change == QGraphicsItem::ItemScenePositionHasChanged) {
		storeLayout();
		conductorGeometryChanged();
		scheduleHopRefresh(diagram());
	}

	return(QGraphicsObject::itemChange(change, value));
}

/**
	@brief Conductor::sceneEventFilter
	@param watched
	@param event
	@return
*/
bool Conductor::sceneEventFilter(QGraphicsItem *watched, QEvent *event)
{
		//Watched must be an handler
	if(watched->type() == QetGraphicsHandlerItem::Type)
	{
		QetGraphicsHandlerItem *qghi = qgraphicsitem_cast<QetGraphicsHandlerItem *>(watched);

		if(m_handler_vector.contains(qghi)) //Handler must be in m_vector_index, then we can start resize
		{
			m_vector_index = m_handler_vector.indexOf(qghi);
			if (m_vector_index != -1)
			{
				if(event->type() == QEvent::GraphicsSceneMousePress) //Click
				{
					handlerMousePressEvent(qghi, static_cast<QGraphicsSceneMouseEvent *>(event));
					return true;
				}
				else if(event->type() == QEvent::GraphicsSceneMouseMove) //Move
				{
					handlerMouseMoveEvent(qghi, static_cast<QGraphicsSceneMouseEvent *>(event));
					return true;
				}
				else if (event->type() == QEvent::GraphicsSceneMouseRelease) //Release
				{
					handlerMouseReleaseEvent(qghi, static_cast<QGraphicsSceneMouseEvent *>(event));
					return true;
				}
				else if (event->type() == QEvent::GraphicsSceneMouseDoubleClick) //Double click
				{
					editProperty();
					return true;
				}
			}
		}
	}

	return false;
}

/**
	@brief Conductor::adjustHandlerPos
	Adjust the position of the handler item
*/
void Conductor::adjustHandlerPos()
{
	if (m_handler_vector.isEmpty())
		return;

	if (m_handler_vector.size() == handlerPoints().size())
	{
		QVector <QPointF> points_vector = mapToScene(handlerPoints());
		for (int i = 0 ; i < points_vector.size() ; ++i)
			m_handler_vector.at(i)->setPos(points_vector.at(i));
	}
}

/**
	@brief Conductor::handlerMousePressEvent
	@param qghi
	@param event
*/
void Conductor::handlerMousePressEvent(QetGraphicsHandlerItem *qghi, QGraphicsSceneMouseEvent *event)
{
	Q_UNUSED(event);

		//we get the segment corresponding to the handler
	if (m_vector_index > -1)
	{
		qghi->setColor(Qt::cyan);
		m_moving_segment = true;
		m_moved_segment = segmentsList().at(m_vector_index+1);
		before_mov_text_pos_ = m_text_item -> pos();

		for(QetGraphicsHandlerItem *handler : m_handler_vector)
			if(handler != qghi)
				handler->hide();
	}
}

/**
	@brief Conductor::handlerMouseMoveEvent
	@param qghi
	@param event
*/
void Conductor::handlerMouseMoveEvent(QetGraphicsHandlerItem *qghi, QGraphicsSceneMouseEvent *event)
{
	if (m_moving_segment)
	{
			//Snap the mouse pos to grid
		QPointF pos_ = Diagram::snapToGrid(mapFromScene(event->scenePos()));

			//Position of the last point
		QPointF p = m_moved_segment -> middle();

			//Calculate the movement
		m_moved_segment -> moveX(pos_.x() - p.x());
		m_moved_segment -> moveY(pos_.y() - p.y());

			//Apply the movement
		modified_path = true;
		has_to_save_profile = true;
		segmentsToPath();
		calculateTextItemPosition();
		qghi->setPos(mapToScene(m_moved_segment->middle()));
	}
}

/**
	@brief Conductor::handlerMouseReleaseEvent
	@param qghi
	@param event
*/
void Conductor::handlerMouseReleaseEvent(QetGraphicsHandlerItem *qghi, QGraphicsSceneMouseEvent *event)
{
	Q_UNUSED(event);
	Q_UNUSED(qghi);

	m_vector_index = -1;

	m_moving_segment = false;
	if (has_to_save_profile)
	{
		saveProfile();
		has_to_save_profile = false;
	}
		//When handler is released, the conductor can have more segment than before the handler was moved
		//then we remove all handles and new ones are added
	removeHandler();
	addHandler();
}

/**
	@brief Conductor::addHandler
	Add handlers for this item
*/
void Conductor::addHandler()
{
	if (m_handler_vector.isEmpty() && scene())
	{
		m_handler_vector = QetGraphicsHandlerItem::handlerForPoint(mapToScene(handlerPoints()), QETUtils::graphicsHandlerSize(this));

		for(QetGraphicsHandlerItem *handler : m_handler_vector)
		{
			handler->setColor(Qt::blue);
			scene()->addItem(handler);
			handler->installSceneEventFilter(this);
			handler->setZValue(this->zValue()+1);
		}
	}
}

/**
	@brief Conductor::removeHandler
	Remove the handlers of this item
*/
void Conductor::removeHandler()
{
	if (!m_handler_vector.isEmpty())
	{
		qDeleteAll(m_handler_vector);
		m_handler_vector.clear();
	}
}

/**
	@brief Conductor::boundingRect
	@return
*/
QRectF Conductor::boundingRect() const
{
	QRectF br = shape().boundingRect();
	return br.adjusted(-10, -10, 10, 10);
}

/**
	@brief Conductor::shape
	@return the shape of conductor.
	The shape thickness is bigger when conductor is hovered
*/
QPainterPath Conductor::shape() const
{
		//Not drawn (see paint()), so not to be clicked either: a click
		//there goes to the symbols
	if (endsTouch())
		return QPainterPath();
	QPainterPathStroker pps;
	pps.setWidth(m_mouse_over? 5 : 1);
	pps.setJoinStyle(conductor_pen.joinStyle());

	QPainterPath shape_(pps.createStroke(path()));

	return shape_;
}

/**
	@brief Conductor::endsTouch
	@return true when the two terminals this conductor joins are on the
	same point, as when two symbols are placed against each other: the
	conductor connects them but is not drawn.
*/
bool Conductor::endsTouch() const
{
	return terminal1 && terminal2
			&& terminal1->dockConductor() == terminal2->dockConductor();
}

/**
	@brief Conductor::nearShape
	@return : An area in which it is considered a point is near this conductor.
*/
QPainterPath Conductor::nearShape() const
{
	QPainterPathStroker pps;
	pps.setWidth(1300);
	pps.setJoinStyle(conductor_pen.joinStyle());
	return pps.createStroke(path());
}

/**
	@param type Type de Segments
	@return Le nombre de segments composant le conducteur.
*/
uint Conductor::segmentsCount(QET::ConductorSegmentType type) const
{
	QList<ConductorSegment *> segments_list = segmentsList();
	if (type == QET::Both) return(segments_list.count());
	uint nb_seg = 0;
	foreach(ConductorSegment *conductor_segment, segments_list) {
		if (conductor_segment -> type() == type) ++ nb_seg;
	}
	return(nb_seg);
}

/**
	Genere une liste de points a partir des segments de ce conducteur
	@return La liste de points representant ce conducteur
*/
QList<QPointF> Conductor::segmentsToPoints() const
{
	// liste qui sera retournee
	QList<QPointF> points_list;

	// on retourne la liste tout de suite s'il n'y a pas de segments
	if (segments == nullptr) return(points_list);

	// recupere le premier point
	points_list << segments -> firstPoint();

	// parcourt les segments pour recuperer les autres points
	ConductorSegment *segment = segments;
	while(segment -> hasNextSegment()) {
		points_list << segment -> secondPoint();
		segment = segment -> nextSegment();
	}

	// recupere le dernier point
	points_list << segment -> secondPoint();

	//retourne la liste
	return(points_list);
}

/**
	Regenere les segments de ce conducteur a partir de la liste de points passee en parametre
	@param points_list Liste de points a utiliser pour generer les segments
*/
void Conductor::pointsToSegments(const QList<QPointF>& points_list) {
	// supprime les segments actuels
	deleteSegments();

	// cree les segments a partir de la liste de points
	ConductorSegment *last_segment = nullptr;
	for (int i = 0 ; i < points_list.size() - 1 ; ++ i) {
		last_segment = new ConductorSegment(points_list.at(i), points_list.at(i + 1), last_segment);
		if (!i) segments = last_segment;
	}
}

/**
	@brief Conductor::fromXml
	Load the conductor and its information from xml element
	@param dom_element
	@return true if loading succeeded else return false
*/
bool Conductor::fromXml(QDomElement &dom_element)
{
	const QUuid old_uuid = m_uuid;
		//Older project files have no conductor uuid attribute at all --
		//generate one on load, same treatment terminal uuids got when
		//that field was introduced (see terminal1/terminal2 handling in
		//toXml() below).
	m_uuid = QUuid(dom_element.attribute(QStringLiteral("uuid")));
	m_persist_uuid = !m_uuid.isNull();
	if (m_uuid.isNull()) {
			//Absent, empty or malformed: mint one. A null uuid is not a usable
			//identity -- every conductor carrying one would collide with every
			//other on the conductor table's primary key. It's runtime-only,
			//though: toXml() must not write it back out, or a legacy file
			//with no conductor uuids gets a freshly different one on every
			//single load-and-resave (see #754).
		m_uuid = QUuid::createUuid();
	}
	uuidChanged(old_uuid);

		//"nan" and "inf" parse as numbers; a non-finite position is kept at 0
	const qreal x = dom_element.attribute("x", nullptr).toDouble();
	const qreal y = dom_element.attribute("y", nullptr).toDouble();
	setPos(qIsFinite(x) ? x : 0, qIsFinite(y) ? y : 0);

	bool retval = pathFromXml(dom_element);

	m_text_item -> fromXml(dom_element);
	ConductorProperties pr;
	pr.fromXml(dom_element);

		//Load Sequential Values
	if (dom_element.hasAttribute("sequ_1") || dom_element.hasAttribute("sequf_1") || dom_element.hasAttribute("seqt_1") || dom_element.hasAttribute("seqtf_1") || dom_element.hasAttribute("seqh_1") || dom_element.hasAttribute("seqhf_1"))
		ConductorXmlRetroCompatibility::loadSequential(dom_element, this);
	else
		m_autoNum_seq.fromXml(dom_element.firstChildElement("sequentialNumbers"));

	m_freeze_label = dom_element.attribute("freezeLabel") == "true" ? true : false;
	m_automatic = dom_element.attribute(QStringLiteral("automatic")) == QLatin1String("true");

		//Changed through the project database while its folio was not
		//built (lazy folios): the change, not what the file says
	if (diagram() && diagram()->project())
		if (const auto edited = diagram()->project()->dataBase()->takeUnbuiltWireEdit(m_uuid))
			pr = *edited;
	setProperties(pr);
	storeLayout();
	storePath();
	storeSequence();

	return retval;
}

/**
	@brief Conductor::toXml
	Exporte les caracteristiques du conducteur sous forme d'une element XML.
	@param dom_document :
	Le document XML a utiliser pour creer l'element XML
	@param table_adr_id :
	Hash stockant les correspondances entre les ids des
	bornes dans le document XML et leur adresse en memoire
	@param shared_uuids : uuids carried by more than one symbol of the
	folio. An end on such a symbol is written by its terminal id, as for a
	terminal without uuid: by uuid it would reopen on the first symbol
	carrying it (#1408).
	@return Un element XML representant le conducteur
*/
QDomElement Conductor::toXml(QDomDocument &dom_document,
				 QHash<Terminal *,
				 int> &table_adr_id,
				 const QSet<QUuid> &shared_uuids) const
{
	QDomElement dom_element = dom_document.createElement("conductor");

	if (m_persist_uuid)
		dom_element.setAttribute("uuid", m_uuid.toString());
	dom_element.setAttribute("x", QString::number(pos().x()));
	dom_element.setAttribute("y", QString::number(pos().y()));
	
	// Terminal is uniquely identified by the uuid of the terminal and the element
	if (terminal1->uuid().isNull()
		|| shared_uuids.contains(terminal1->parentElement()->uuid())) {
		// legacy method to identify the terminal
		dom_element.setAttribute("terminal1", table_adr_id.value(terminal1)); // for backward compatibility
	} else {
		dom_element.setAttribute("element1", terminal1->parentElement()->uuid().toString());
		dom_element.setAttribute("element1_label", terminal1->parentElement()->actualLabel());
		if (terminal1->parentElement()->linkedElements().isEmpty()) {
			//
		} else {
			dom_element.setAttribute("element1_linked", terminal1->parentElement()->linkedElements().last()->actualLabel());
		}
		dom_element.setAttribute("element1_name", terminal1->parentElement()->englishName());
		dom_element.setAttribute("terminal1", terminal1->uuid().toString());
		dom_element.setAttribute("terminalname1", terminal1->fullName());
	}

	if (terminal2->uuid().isNull()
		|| shared_uuids.contains(terminal2->parentElement()->uuid())) {
		// legacy method to identify the terminal
		dom_element.setAttribute("terminal2", table_adr_id.value(terminal2)); // for backward compatibility
	} else {
		dom_element.setAttribute("element2", terminal2->parentElement()->uuid().toString());
		dom_element.setAttribute("element2_label", terminal2->parentElement()->actualLabel());
		if (terminal2->parentElement()->linkedElements().isEmpty()) {
			//
		} else {
			dom_element.setAttribute("element2_linked", terminal2->parentElement()->linkedElements().last()->actualLabel());
		}
		dom_element.setAttribute("element2_name", terminal2->parentElement()->englishName());
		dom_element.setAttribute("terminal2", terminal2->uuid().toString());
		dom_element.setAttribute("terminalname2", terminal2->fullName());
	}
	dom_element.setAttribute("freezeLabel", m_freeze_label? "true" : "false");
	if (m_automatic)
		dom_element.setAttribute(QStringLiteral("automatic"), QStringLiteral("true"));

	// on n'exporte les segments du conducteur que si ceux-ci ont
	// ete modifies par l'utilisateur
	if (modified_path)
	{
		// parcours et export des segments
		QDomElement current_segment;
		foreach(ConductorSegment *segment, segmentsList())
		{
			current_segment = dom_document.createElement("segment");
			current_segment.setAttribute("orientation", segment -> isHorizontal() ? "horizontal" : "vertical");
			current_segment.setAttribute("length", QString("%1").arg(segment -> length()));
			dom_element.appendChild(current_segment);
		}
	}

	QDomElement dom_seq = m_autoNum_seq.toXml(dom_document);
	dom_element.appendChild(dom_seq);

		// Export the properties and text
	ConductorProperties saved = properties();
		//The second text where it is now, after the wire changed
	if (saved.m_end_text_moved && m_end_text_item)
		saved.m_end_text_pos = m_end_text_item->pos();
	saved.toXml(dom_element);
	if(m_text_item->wasMovedByUser())
	{
		dom_element.setAttribute("userx", QString::number(m_text_item->pos().x()));
		dom_element.setAttribute("usery", QString::number(m_text_item->pos().y()));
	}
	if(m_text_item->wasRotatedByUser())
		dom_element.setAttribute("rotation", QString::number(m_text_item->rotation()));

	return(dom_element);
}

/**
	@brief Conductor::pathFromXml
	Generate the path (of the line) from xml file by checking the segments in the xml
	file
	@param e
	@return true if generate path success else return false
*/
bool Conductor::pathFromXml(const QDomElement &e) {
	// parcourt les elements XML "segment" et en extrait deux listes de longueurs
	// les segments non valides sont ignores
	QList<qreal> segments_x, segments_y;
	for (QDomNode node = e.firstChild() ; !node.isNull() ; node = node.nextSibling()) {
		// on s'interesse aux elements XML "segment"
		QDomElement current_segment = node.toElement();
		if (current_segment.isNull() || current_segment.tagName() != "segment") continue;

		// le segment doit avoir une longueur
		if (!current_segment.hasAttribute("length")) continue;

		// cette longueur doit etre un reel
		bool ok;
		qreal segment_length = current_segment.attribute("length").toDouble(&ok);
			// toDouble() accepts "nan" and "inf". A NaN length would also pass
			// the coherence check below (every comparison with NaN is false)
			// and turn the whole path into NaN.
		if (!ok || !qIsFinite(segment_length)) continue;

		if (current_segment.attribute("orientation") == "horizontal") {
			segments_x << segment_length;
			segments_y << 0.0;
		} else {
			segments_x << 0.0;
			segments_y << segment_length;
		}
	}

	// If there is no segment, we generate an automatic path and return true
	if (!segments_x.size()) {
		generateConductorPath(terminal1 -> dockConductor(), terminal1 -> orientation(), terminal2 -> dockConductor(), terminal2 -> orientation());
		return(true);
	}

	// les longueurs recueillies doivent etre coherentes avec les positions des bornes
	// The collected lengths must be consistent with the positions of the terminals  
	qreal width = 0.0, height = 0.0;
	foreach (qreal t, segments_x) width  += t;
	foreach (qreal t, segments_y) height += t;
	QPointF t1 = terminal1 -> dockConductor();
	QPointF t2 = terminal2 -> dockConductor();
	qreal expected_width  = t2.x() - t1.x();
	qreal expected_height = t2.y() - t1.y();

	// on considere que le trajet est incoherent a partir d'une unite de difference avec l'espacement entre les bornes
	if (
		qAbs(expected_width  - width)  > 1.0 ||
		qAbs(expected_height - height) > 1.0
	) {
		qDebug() << "Conductor::fromXml : les segments du conducteur ne semblent pas coherents - utilisation d'un trajet automatique";
		return(false);
	}

	/* on recree les segments a partir des donnes XML */
	// cree la liste de points
	QList<QPointF> points_list;
	points_list << mapFromScene(t1);
	for (int i = 0 ; i < segments_x.size() ; ++ i) {
		points_list << QPointF(
			points_list.last().x() + segments_x.at(i),
			points_list.last().y() + segments_y.at(i)
		);
	}

	pointsToSegments(points_list);

	// initialise divers parametres lies a la modification des conducteurs
	modified_path = true;
	saveProfile(false);

	segmentsToPath();
	return(true);
}

/**
	@brief Conductor::handlerPoints
	@return The points used to draw the handler square, used to modify
	the path of the conductor.
	The points stored in the QVector are the middle point of each segments that compose the conductor,
	at exception of the first and last segment because there just here to extend the terminal.
*/
QVector<QPointF> Conductor::handlerPoints() const
{
	QList <ConductorSegment *> sl = segmentsList();
	if (sl.size() >= 3)
	{
		sl.removeFirst();
		sl.removeLast();
	}

	QVector <QPointF> middle_points;

	foreach(ConductorSegment *segment, sl)
		middle_points.append(segment->middle());

	return middle_points;
}

/// @return les segments de ce conducteur
const QList<ConductorSegment *> Conductor::segmentsList() const
{
	if (segments == nullptr) return(QList<ConductorSegment *>());

	QList<ConductorSegment *> segments_vector;
	ConductorSegment *segment = segments;

	while (segment -> hasNextSegment()) {
		segments_vector << segment;
		segment = segment -> nextSegment();
	}
	segments_vector << segment;
	return(segments_vector);
}

/**
	@brief Conductor::moveSegment
	Move one segment of this conductor by (dx, dy), the same primitive
	handlerMouseMoveEvent()/handlerMouseReleaseEvent() apply on a manual
	drag -- moveX()/moveY() each silently no-op on the wrong axis or a
	static (terminal-anchored) segment, so both are always called and
	whichever applies takes effect. Unlike a drag this commits the whole
	move as a single undo step.
	@param index a segmentsList() index
	@param dx @param dy the movement, in the diagram's own coordinates
	@return false if index is out of range
*/
bool Conductor::moveSegment(int index, qreal dx, qreal dy)
{
	const QList<ConductorSegment *> segs = segmentsList();
	if (index < 0 || index >= segs.count()) return false;

	before_mov_text_pos_ = m_text_item->pos();
	ConductorSegment *seg = segs.at(index);
	seg->moveX(dx);
	seg->moveY(dy);
	modified_path = true;
	segmentsToPath();
	calculateTextItemPosition();
	saveProfile();
	return true;
}

/**
	@brief Conductor::setPathPoints
	Replace this conductor's path by the one through @p scene_points, and
	push one undo step for it -- the same ChangeConductorCommand a manual
	handle drag or moveSegment() pushes, so the path is saved as a
	modified one and survives a reload.
	@param scene_points in scene coordinates, from terminal1's docking
	point to terminal2's, every segment horizontal or vertical
	@return false, changing nothing, if the points do not make such a path
*/
bool Conductor::setPathPoints(const QList<QPointF> &scene_points)
{
	if (scene_points.size() < 2 || !terminal1 || !terminal2) return false;
	const auto isNear = [](const QPointF &a, const QPointF &b) {
		return qAbs(a.x() - b.x()) < 0.5 && qAbs(a.y() - b.y()) < 0.5;
	};
	if (!isNear(scene_points.first(), terminal1->dockConductor()) ||
		!isNear(scene_points.last(), terminal2->dockConductor()))
		return false;
	QList<QPointF> points;
	for (int i = 0; i < scene_points.size(); ++i) {
		const QPointF p = scene_points.at(i);
		if (i && qAbs(p.x() - scene_points.at(i - 1).x()) > 0.01
			  && qAbs(p.y() - scene_points.at(i - 1).y()) > 0.01)
			return false;
		points << mapFromScene(p);
	}
		// A two-point path has nothing to segment between: let the
		// application draw it, as for a conductor with no profile.
	if (points.size() < 3) return false;

	before_mov_text_pos_ = m_text_item->pos();
	pointsToSegments(points);
	modified_path = true;
	segmentsToPath();
	calculateTextItemPosition();
	saveProfile();
	return true;
}

/**
	@brief Conductor::length
	@return the length of this conductor
*/
qreal Conductor::length() const{
	return path().length();
}

/**
	@return Le segment qui contient le point au milieu du conducteur
*/
ConductorSegment *Conductor::middleSegment()
{
	if (segments == nullptr) return(nullptr);

	qreal half_length = length() / 2.0;

	ConductorSegment *s = segments;
	qreal l = 0;

	while (s -> hasNextSegment()) {
		l += qAbs(s -> length());
		if (l >= half_length) break;
		s = s -> nextSegment();
	}
	// s est le segment qui contient le point au milieu du conducteur
	return(s);
}

/**
	@brief Conductor::posForText
	Calculate and return the better pos for text.
	@param flag : flag is used to know if text pos is near of
	a vertical or horizontal conductor segment.
*/
QPointF Conductor::posForText(Qt::Orientations &flag)
{
	ConductorSegment *segment        = segments;
	bool all_segments_are_vertical   = true;
	bool all_segments_are_horizontal = true;

		//Go to first segment
	while (!segment->isFirstSegment()) {
		segment = segment->previousSegment();
	}

	QPointF p1 = segment -> firstPoint(); //<First point of conductor
	ConductorSegment *longest_segment = segment; //<the longest segment of conductor.

		// check if all segments are horizontal or vertical ... first segment:
	if (segment -> firstPoint().x() != segment -> secondPoint().x())
		all_segments_are_vertical   = false;
	if (segment -> firstPoint().y() != segment -> secondPoint().y())
		all_segments_are_horizontal = false;
		// find longest segment
	while (segment -> hasNextSegment())
	{
		segment = segment -> nextSegment();
		if (segment -> firstPoint().x() != segment -> secondPoint().x())
			all_segments_are_vertical   = false;
		if (segment -> firstPoint().y() != segment -> secondPoint().y())
			all_segments_are_horizontal = false;

		if (qAbs(segment->length()) > qAbs(longest_segment -> length()))
			longest_segment = segment;
	}

	QPointF p2 = segment -> secondPoint(); //<Last point of conductor

	//If the conductor is horizontal or vertical
	//Return the point at the middle of conductor
	if (all_segments_are_vertical) { //<Vertical
		flag = Qt::Vertical;
		if (p1.y() > p2.y()) {
			p1.setY(p1.y() - (length()/2));
		} else {
			p1.setY(p1.y() + (length()/2));
		}
	} else if (all_segments_are_horizontal) { //<Horizontal
		flag = Qt::Horizontal;
		if (p1.x() > p2.x()) {
			p1.setX(p1.x() - (length()/2));
		} else {
			p1.setX(p1.x() + (length()/2));
		}
	} else { //Return the point at the middle of longest segment.
		p1 = longest_segment->middle();
		flag = (longest_segment->isHorizontal())? Qt::Horizontal : Qt::Vertical;
	}
	return p1;
}

/**
	@brief Conductor::pointsOf
	@return the points of @p path, in the conductor's axes
*/
QList<QPointF> Conductor::pointsOf(const QPainterPath &path)
{
	QList<QPointF> points;
	for (int i = 0 ; i < path.elementCount() ; ++i) {
		const QPointF point = path.elementAt(i);
		if (points.isEmpty() || points.last() != point) points << point;
	}
	return points;
}

/**
	@brief Conductor::textPlace
	@return the position of the text for its middle to be beside the point
	@p on of @p segment, touching it, on the side @p side (1 is left of the
	way the segment goes, -1 right)
*/
QPointF Conductor::textPlace(const QLineF &segment, const QPointF &on, qreal side,
							 const QGraphicsItem *text) const
{
		//Each text with its own size and rotation: the second one may lie
		//across the wire where the first one stands along it
	const QGraphicsItem *item = text ? text : m_text_item;
	const QRectF rect = item->mapRectToParent(item->boundingRect());
	const QLineF unit = segment.unitVector();
	const QPointF normal(unit.dy(), -unit.dx());
	const qreal half = (qAbs(normal.x()) * rect.width() + qAbs(normal.y()) * rect.height()) / 2 + 1;
	const QPointF middle = on + normal * side * half;
	return item->pos() + middle - rect.center();
}

/**
	@brief Conductor::textAnchor
	@return where the text, were it at @p pos, is along the wire, and into
	@p away how far it is from standing beside it
*/
Conductor::TextAnchor Conductor::textAnchor(const QPointF &pos, qreal *away,
											const QGraphicsItem *text) const
{
	const QGraphicsItem *item = text ? text : m_text_item;
	TextAnchor best;
	qreal best_away = std::numeric_limits<qreal>::max();
	qreal before = 0, best_length = 0;
	const QList<QPointF> points = pointsOf(m_path);
	const QRectF rect = item->mapRectToParent(item->boundingRect());
	const QPointF middle = rect.center() + pos - item->pos();
	for (int i = 1 ; i < points.size() ; ++i)
	{
		const QLineF segment(points.at(i - 1), points.at(i));
		const qreal length = segment.length();
		const QPointF d(segment.dx() / length, segment.dy() / length);
		const QPointF v = middle - segment.p1();
		const qreal along = qBound(qreal(0), QPointF::dotProduct(v, d), length);
		qreal side = QPointF::dotProduct(v, QPointF(d.y(), -d.x()));
			//On the wire itself: above it, or left of it
		if (qAbs(side) < 0.01) side = (d.x() > 0.01 || (qAbs(d.x()) <= 0.01 && d.y() < 0)) ? 1 : -1;
		side = side > 0 ? 1 : -1;
		const qreal here = QLineF(pos, textPlace(segment, segment.p1() + d * along, side, item)).length();
		if (here < best_away) {
			best_away = here;
			best.segment = i - 1;
			best.part = along / length;
			best.side = side;
			best_length = before + along;
		}
		before += length;
	}
	best.count = int(points.size()) - 1;
	best.along = before > 0 ? best_length / before : 0;
	if (away) *away = best_away;
	return best;
}

/**
	@brief Conductor::textAt
	@return the position of the text beside the wire as it is now, at
	@p anchor: on the same segment, or as far along the wire when it no
	longer has the same segments
*/
QPointF Conductor::textAt(const TextAnchor &anchor, const QGraphicsItem *text) const
{
	const QGraphicsItem *item = text ? text : m_text_item;
	const QList<QPointF> points = pointsOf(m_path);
	if (points.size() < 2) return item->pos();
	int index = anchor.segment;
	qreal part = anchor.part;
	if (anchor.count != points.size() - 1)
	{
		qreal total = 0;
		for (int i = 1 ; i < points.size() ; ++i)
			total += QLineF(points.at(i - 1), points.at(i)).length();
		qreal left = total * anchor.along;
		for (index = 0 ; index < points.size() - 2 ; ++index) {
			const qreal length = QLineF(points.at(index), points.at(index + 1)).length();
			if (left <= length) break;
			left -= length;
		}
		part = qMin(qreal(1), left / QLineF(points.at(index), points.at(index + 1)).length());
	}
	const QLineF segment(points.at(index), points.at(index + 1));
	return textPlace(segment, segment.pointAt(part), anchor.side, item);
}

/**
	@brief Conductor::textBesideWire
	@return the position nearest to @p pos where the text stands beside the
	wire, touching it (Brandon, 2026-12-02)
*/
QPointF Conductor::textBesideWire(const QPointF &pos, const QGraphicsItem *text) const
{
	const TextAnchor anchor = textAnchor(pos, nullptr, text);
	return anchor.segment < 0 ? pos : textAt(anchor, text);
}

/**
	@brief Conductor::updateTextVisibility
	Show the text of this conductor if its properties ask for it and wire
	numbers are not hidden (View > Show). A core of a cable shows none: the
	cable names its cores. With "one text per potential",
	call calculateTextItemPosition() afterwards: it hides all texts of the
	potential but the longest conductor's.
*/
void Conductor::updateTextVisibility()
{
	ShownKinds::setVisible(m_text_item,
						   m_properties.type == ConductorProperties::Multi
						   && m_properties.m_show_text
						   && !hidesPlaceholder()
						   && !markReplacesText()
						   && !isCableCore());
	if (m_end_text_item) m_end_text_item->setVisible(m_text_item->isVisibleTo(this));
}

/**
	@brief Conductor::markReplacesText
	@return true when the stroke with colour and section is shown and its
	properties ask it to stand in for the conductor's text
*/
bool Conductor::markReplacesText() const
{
	return m_properties.m_definition_mark && m_properties.m_definition_mark_hides_text;
}

/**
	@brief Conductor::hidesPlaceholder
	@return true for an automatic wire whose text is only QElectroTech's
	placeholder "_" or nothing: it would stand beside every bridge and
	corner the automatic connections make (as a "|" on an upright wire).
	Such a wire shows no text; one given a text of its own shows it.
*/
bool Conductor::hidesPlaceholder() const
{
	if (!m_automatic)
		return false;
	const QString text = m_text_item->toPlainText().trimmed();
	return text.isEmpty() || text == QLatin1String("_");
}

/**
	@brief Conductor::calculateTextItemPosition
	Move the text at middle of conductor (if is vertical or horizontal)
	otherwise, move conductor at the middle of the longest segment of conductor.
	If text was moved by user, this function do nothing, except check if text is near conductor.
*/
void Conductor::calculateTextItemPosition()
{
	updateDefinitionMark();
	const TextAnchor anchor = m_text_anchor;
	m_text_anchor = TextAnchor();
	if (!m_text_item || !diagram() || m_properties.type != ConductorProperties::Multi) {
		if (m_end_text_item) m_end_text_item->setVisible(false);
		return;
	}
		//The text at both ends: one next to each terminal
	if (m_properties.m_text_at_both_ends) {
		placeTextAtBothEnds();
		return;
	}
	if (m_end_text_item) {
		delete m_end_text_item;
		m_end_text_item = nullptr;
	}

	if (diagram() -> defaultConductorProperties.m_one_text_per_folio == true &&
		relatedPotentialConductors(false).size() > 0)
	{

		Conductor *longest_conductor = longestConductorInPotential(this);

			//This conductor isn't the longest conductor?
			//We call calculateTextItemPosition for the longest conductor
		if(longest_conductor != this)
		{
			longest_conductor -> calculateTextItemPosition();
			return;
		}

			//At this point this conductor is the longest conductor we hide all text of conductor_list
		foreach (Conductor *c, relatedPotentialConductors(false)) {
					ShownKinds::setVisible(c -> textItem(), false);
		}
			//Make sure text item is visible, unless wire numbers are hidden
			//(View > Show)
		ShownKinds::setVisible(m_text_item, !hidesPlaceholder() && !markReplacesText() && !isCableCore());
	}

		//position
	if (m_text_item -> wasMovedByUser())
	{
		if (anchor.segment >= 0) {
			m_text_item->setPos(textAt(anchor));
			return;
		}
			//Text field was moved by user:
			//we check if text field is yet  near the conductor
		QPointF text_item_pos = m_text_item -> pos();
		QPainterPath near_shape = nearShape();
		if (!near_shape.contains(text_item_pos)) {
			m_text_item -> setPos(movePointIntoPolygon(text_item_pos, near_shape));
		}
	}
	else
	{
			//Position and rotation of text is calculated.
		Qt::Orientations rotation;
		QPointF text_pos = posForText(rotation);

		if (!m_text_item -> wasRotatedByUser())
		{
			rotation == Qt::Vertical ? m_text_item -> setRotation(m_properties.verti_rotate_text):
									   m_text_item -> setRotation(m_properties.horiz_rotate_text);
		}

			//Adjust the position of text if his rotation
			//is 0° or 270°, to be exactly centered to the conductor
		if (m_text_item -> rotation() == 0)
		{
			text_pos.rx() -= m_text_item -> boundingRect().width()/2;
			if(m_properties.m_horizontal_alignment == Qt::AlignTop)
				text_pos.ry() -= m_text_item->boundingRect().height();
		}
		else if (m_text_item -> rotation() == 270)
		{
			text_pos.ry() += m_text_item -> boundingRect().width()/2;
			if(m_properties.m_vertical_alignment == Qt::AlignLeft)
				text_pos.rx() -= m_text_item->boundingRect().height();
		}

		m_text_item -> setPos(text_pos);

			//Ensure text item does not collide with this conductor
		while (m_text_item->collidesWithItem(this))
		{
			if(rotation == Qt::Vertical)
			{
				if(m_properties.m_vertical_alignment == Qt::AlignRight)
					m_text_item->setX(m_text_item->x()+1);
				else if (m_properties.m_vertical_alignment == Qt::AlignLeft)
					m_text_item->setX(m_text_item->x()-1);
				else
					return; //avoid infinite loop
			}
			else if (rotation == Qt::Horizontal)
			{
				if(m_properties.m_horizontal_alignment == Qt::AlignTop)
					m_text_item->setY(m_text_item->y()-1);
				else if (m_properties.m_horizontal_alignment == Qt::AlignBottom)
					m_text_item->setY(m_text_item->y()+1);
				else
					return; //avoid infinite loop
			}
		}
	}
}

/**
	@brief Conductor::cornerChain
	@return this conductor and those joined to it through corners only,
	with the same colour and section: one run of wire, ending at a
	terminal of anything else (a T-junction, a device) or where the wire
	changes
*/
QList<Conductor *> Conductor::cornerChain()
{
	QList<Conductor *> chain {this};
	for (int i = 0 ; i < chain.size() ; ++i)
	{
		Conductor *c = chain.at(i);
		for (Terminal *end : {c->terminal1, c->terminal2})
		{
			if (!end || !end->parentElement() || !end->parentElement()->isCorner())
				continue;
			for (Terminal *other : end->parentElement()->terminals())
				for (Conductor *next : other->conductors())
					if (!chain.contains(next)
					    && next->m_properties.m_wire_color == c->m_properties.m_wire_color
					    && next->m_properties.m_wire_section == c->m_properties.m_wire_section)
						chain << next;
		}
	}
	return chain;
}

/**
	@brief Conductor::updateDefinitionMark
	Show, move or remove the stroke with this conductor's colour and
	section, as its properties ask. A run turned by corners shows one
	stroke, on its longest conductor that asks for one.
*/
void Conductor::updateDefinitionMark()
{
		//Taken off the folio: its terminals no longer list it, the run it
		//was part of shows its stroke on another conductor
	if (!scene()) {
		delete m_definition_mark;
		m_definition_mark = nullptr;
		const QList<Conductor *> run = cornerChain();
		for (Conductor *c : run)
			if (c != this && c->scene())
				c->updateDefinitionMark();
		return;
	}
	const auto wants = [](const Conductor *c) {
		return c->m_properties.m_definition_mark
			&& c->m_properties.type == ConductorProperties::Multi;
	};
	Conductor *shown = nullptr;
	const QList<Conductor *> chain = cornerChain();
	for (Conductor *c : chain)
		if (wants(c) && (!shown || c->length() > shown->length()))
			shown = c;

	for (Conductor *c : chain)
	{
		if (c != shown) {
			delete c->m_definition_mark;
			c->m_definition_mark = nullptr;
		} else if (!c->m_definition_mark) {
			c->m_definition_mark = new ConductorDefinitionMark(c);
		} else {
			c->m_definition_mark->refresh();
		}
	}
}

/**
	Sauvegarde le profil courant du conducteur pour l'utiliser ulterieurement
	dans priv_modifieConductor.
	Save the current conductors profile for later use in priv_modifieConductor.
*/
void Conductor::saveProfile(bool undo) {
	Qt::Corner current_path_type = currentPathType();
	ConductorProfile old_profile(conductor_profiles[current_path_type]);
	conductor_profiles[current_path_type].fromConductor(this);
	Diagram *dia = diagram();
	if (undo && dia) {
		ChangeConductorCommand *undo_object = new ChangeConductorCommand(
			this,
			old_profile,
			conductor_profiles[current_path_type],
			current_path_type
		);
		undo_object -> setConductorTextItemMove(before_mov_text_pos_, m_text_item -> pos());
		dia -> undoStack().push(undo_object);
	}
}

/**
	@param value1 Premiere valeur
	@param value2 Deuxieme valeur
	@return 1 si les deux valeurs sont de meme signe, -1 sinon
*/
int Conductor::getCoeff(const qreal &value1, const qreal &value2) {
	return(getSign(value1) * getSign(value2));
}

/**
	@param value valeur
	@return 1 si valeur est negatif, 1 s'il est positif ou nul
*/
int Conductor::getSign(const qreal &value) {
	return(value < 0 ? -1 : 1);
}

/**
	Applique un nouveau profil a ce conducteur
	@param cp Profil a appliquer a ce conducteur
	@param path_type Type de trajet pour lequel ce profil convient
*/
void Conductor::setProfile(const ConductorProfile &cp, Qt::Corner path_type) {
	conductor_profiles[path_type] = cp;
	// si le type de trajet correspond a l'actuel
	if (currentPathType() == path_type) {
		if (conductor_profiles[path_type].isNull()) {
			generateConductorPath(terminal1 -> dockConductor(), terminal1 -> orientation(), terminal2 -> dockConductor(), terminal2 -> orientation());
			modified_path = false;
			storePath();
		} else {
			updateConductorPath(terminal1 -> dockConductor(), terminal1 -> orientation(), terminal2 -> dockConductor(), terminal2 -> orientation());
			modified_path = true;
			storePath();
		}
		if (type() == ConductorProperties::Multi) {
			calculateTextItemPosition();
		}
	}
}

/// @return le profil de ce conducteur
ConductorProfile Conductor::profile(Qt::Corner path_type) const
{
	return(conductor_profiles[path_type]);
}

/**
	@brief Conductor::refreshText
	Refresh the text of this conductor.
	recalculate and set the text according to the formula.
*/
void Conductor::refreshText()
{
	if (m_freeze_label)
	{
		m_text_item->setPlainText(m_properties.text);
	}
	else
	{
		if (!m_properties.m_formula.isEmpty())
		{
			if (diagram())
			{
				autonum::sequentialNumbers numbers = m_autoNum_seq;
				QString text = autonum::AssignVariables::formulaToLabel(m_properties.m_formula, numbers, diagram(), nullptr, this);
				m_properties.text = text;
				m_text_item->setPlainText(text);
			}
			else
			{
				m_properties.text = m_properties.m_formula;
				m_text_item->setPlainText(m_properties.text);
			}
			storeProperties();
		}
		else
		{
			m_text_item->setPlainText(m_properties.text);
		}
	}
	if (m_end_text_item && m_properties.m_text_at_both_ends && m_properties.type == ConductorProperties::Multi)
		placeTextAtBothEnds();
}

void Conductor::setPath(const QPainterPath &path)
{
	if(path == m_path)
		return;

	prepareGeometryChange();
	m_path = path;
	conductorGeometryChanged();
	scheduleHopRefresh(diagram());
	update();
}

QPainterPath Conductor::path() const
{
	return m_path;
}

/**
	@brief Conductor::setPropertiesToPotential
	@param property
	@param only_text
	Set property to conductor and every conductors in
	the same potential of conductor.
	If only_text is true only formula, text,
	function and tension/protocol is set
	to other conductor in the same potential,
	the other values of property stay unmodified
*/
void Conductor::setPropertyToPotential(const ConductorProperties &property,
					   bool only_text)
{
	setProperties(property);
	QSet <Conductor *> potential_list = relatedPotentialConductors();

	foreach(Conductor *other_conductor, potential_list)
	{
			//A core of a cable takes section, colour and type from its
			//cable: no property of the potential is copied over it
		if (!other_conductor->properties().m_cable_uuid.isNull()) {
			continue;
		}
		if (only_text)
		{
			ConductorProperties other_properties = other_conductor->properties();
			other_properties.m_formula = m_properties.m_formula;
			other_properties.text = m_properties.text;
			other_properties.m_function = m_properties.m_function;
			other_properties.m_potential_type = m_properties.m_potential_type;
			other_properties.m_tension_protocol = m_properties.m_tension_protocol;
			other_properties.m_wire_color = m_properties.m_wire_color;
			other_properties.m_wire_section = m_properties.m_wire_section;
			other_conductor->setProperties(other_properties);
		}
		else
		{
				//The second text stays on the wire it was set on
			ConductorProperties other_properties = property;
			other_properties.keepOwnTexts(other_conductor->properties());
			other_conductor->setProperties(other_properties);
		}
	}
}

/**
	@brief Conductor::setProperties
	Set property as current property of conductor
	@param property : properties
*/
void Conductor::setProperties(const ConductorProperties &property)
{
	if (m_properties == property) return;

		//The run this conductor was part of, which may part now
	const QList<Conductor *> old_run = cornerChain();
	QString formula = m_properties.m_formula;
	m_properties = property;

	if (!m_properties.m_formula.isEmpty())
	{
		if (diagram())
		{
			autonum::sequentialNumbers numbers = m_autoNum_seq;
			QString text = autonum::AssignVariables::formulaToLabel(m_properties.m_formula, numbers, diagram(), nullptr, this);
			m_properties.text = text;
		}
		else if (m_properties.text.isEmpty())
		{
			m_properties.text = m_properties.m_formula;
		}

		setUpConnectionForFormula(formula, m_properties.m_formula);
	}

	m_text_item->setPlainText(m_properties.text);
	QFont font = m_text_item->font();
	font.setPointSize(m_properties.text_size);
	m_text_item->setFont(font);
	m_text_item->setColor(m_properties.text_color);

	updateTextVisibility();
	calculateTextItemPosition();
	for (Conductor *c : old_run)
		if (c != this)
			c->updateDefinitionMark();
	update();
	if (Terminal::takesConductorColor()) {
		if (terminal1) terminal1->update();
		if (terminal2) terminal2->update();
	}

	storeProperties();
	emit propertiesChange();
}

/**
	@brief Conductor::properties
	@return the properties of this Conductor
*/
ConductorProperties Conductor::properties() const
{
	if (projectDataBase *store = placedStore())
		return store->conductorProperties(m_uuid);
	return(m_properties);
}

/**
	@brief Conductor::placedStore
	@return the project database holding this wire's properties
	or nullptr if it is not placed in a
	project, or shares its uuid with another wire for the moment a copy
	takes to get its own
*/
projectDataBase *Conductor::placedStore() const
{
	Diagram *d = diagram();
	QETProject *project = d ? d->project() : nullptr;
	projectDataBase *store = project ? project->dataBase() : nullptr;
	return store && store->hasConductorProperties(m_uuid)
			&& store->placedConductorCount(m_uuid) == 1 ? store : nullptr;
}

/**
	@brief Conductor::storeProperties
	Write this wire's properties to its project's store, once it is placed:
	every change of a placed wire's properties comes through here.
*/
void Conductor::storeProperties()
{
	Diagram *d = diagram();
	QETProject *project = d ? d->project() : nullptr;
	if (project && project->dataBase() && project->dataBase()->hasConductorProperties(m_uuid))
		project->dataBase()->conductorPropertiesStored(this, m_properties);
}

/**
	@brief Conductor::ownLayout
	@return where this wire sits and how its text was placed, as toXml()
	writes them
*/
ConductorLayout Conductor::ownLayout() const
{
	ConductorLayout layout;
	layout.x = pos().x();
	layout.y = pos().y();
	layout.freeze_label = m_freeze_label;
	if (m_text_item) {
		if (m_text_item->wasMovedByUser())
			layout.text_pos = m_text_item->pos();
		if (m_text_item->wasRotatedByUser())
			layout.text_rotation = m_text_item->rotation();
	}
	return layout;
}

/**
	@brief Conductor::storeLayout
	Write this wire's layout to its project's store, once it is placed.
*/
void Conductor::storeLayout()
{
	Diagram *d = diagram();
	QETProject *project = d ? d->project() : nullptr;
	projectDataBase *store = project ? project->dataBase() : nullptr;
	if (store && store->hasConductorProperties(m_uuid) && store->placedConductorCount(m_uuid) == 1)
		store->storeConductorLayout(m_uuid, ownLayout());
}

/**
	@brief Conductor::ownPath
	@return the segments toXml() writes for this wire, with the lengths as
	written there (six significant digits); none if the user did not reshape it
*/
ConductorPath Conductor::ownPath() const
{
	ConductorPath path;
	if (!modified_path) return path;
	for (const ConductorSegment *segment = segments ; segment ; segment = segment -> hasNextSegment() ? segment -> nextSegment() : nullptr)
		path.append({segment -> isHorizontal(), savedSegmentLength(segment -> length())});
	return path;
}

/**
	@brief Conductor::storePath
	Write this wire's segments to its project's store, once it is placed.
	Called wherever the segments are rebuilt (segmentsToPath()) and wherever
	the wire stops being a reshaped one without that.
*/
void Conductor::storePath()
{
	Diagram *d = diagram();
	QETProject *project = d ? d->project() : nullptr;
	projectDataBase *store = project ? project->dataBase() : nullptr;
	if (store && store->hasConductorProperties(m_uuid) && store->placedConductorCount(m_uuid) == 1)
		store->storeConductorPath(m_uuid, ownPath());
}

/**
	@brief Conductor::newUuid
	Make a new uuid for this conductor; its stored properties and its row
	follow it.
*/
void Conductor::newUuid()
{
	setUuid(QUuid::createUuid());
}

/**
	@brief Conductor::setUuid
	@param uuid : the uuid of this conductor, saved from now on
*/
void Conductor::setUuid(const QUuid &uuid)
{
	const QUuid old_uuid = m_uuid;
	m_uuid = uuid;
	m_persist_uuid = true;
	uuidChanged(old_uuid);
}

/**
	@brief Conductor::uuidChanged
	Tell the project's store this placed wire's uuid changed from
	@p old_uuid (a paste renews it, a file gives it).
*/
void Conductor::uuidChanged(const QUuid &old_uuid)
{
	Diagram *d = diagram();
	QETProject *project = d ? d->project() : nullptr;
	if (project && project->dataBase())
		project->dataBase()->conductorUuidChanged(this, old_uuid);
}

/**
	@brief Conductor::setCableReference
	Record the cable core this conductor shows, together with the label
	that assignment generates. Called only by CableManager, which works
	the values out from the cable itself: the user never types them.
	@param label the generated cable field, e.g. "15W1:br", empty to
	detach the conductor from its cable
	@param cable_uuid the cable this conductor is a core of
	@param slot which core of that cable it shows, -1 when none
*/
void Conductor::setCableReference(const QString &label,
								  const QUuid &cable_uuid,
								  int slot)
{
	if (m_properties.m_cable == label
		&& m_properties.m_cable_uuid == cable_uuid
		&& m_properties.m_cable_slot == slot) {
		return;
	}

	const bool was_core = !m_properties.m_cable_uuid.isNull();
	m_properties.m_cable = label;
	m_properties.m_cable_uuid = cable_uuid;
	m_properties.m_cable_slot = slot;
		//Becoming a core: what the three fields showed until now was
		//the wire's own value -- the cable says what its cores are from
		//now on, so the fields show nothing rather than a wrong value
	if (!cable_uuid.isNull()) {
		m_properties.m_wire_color.clear();
		m_properties.m_wire_section.clear();
		m_properties.m_conductor_type.clear();
	}
		//A core is drawn as the cable's mark, not as a wire of its own:
		//its "Visible text" is off while it is a core, on again when the
		//cable leaves it (Brandon, 2026-12-14)
	if (was_core == cable_uuid.isNull()) {
		m_properties.m_show_text = cable_uuid.isNull();
	}
	updateTextVisibility();
	storeProperties();
	emit propertiesChange();
}

/**
	@return true si le conducteur est mis en evidence
*/
Conductor::Highlight Conductor::highlight() const
{
	return(must_highlight_);
}

/**
	@param hl true pour mettre le conducteur en evidence, false sinon
*/
void Conductor::setHighlighted(Conductor::Highlight hl) {
	must_highlight_ = hl;
	update();
}

/**
	@brief Conductor::displayedTextChanged
	Update the properties (text) of this conductor and other conductors
	at the same potential of this conductor.
*/
void Conductor::displayedTextChanged()
{
	QVariant old_value, new_value;
	old_value.setValue(m_properties);
	ConductorProperties new_properties(m_properties);
	new_properties.m_formula = m_text_item->toPlainText();
	new_properties.text = m_text_item->toPlainText();
	new_value.setValue(new_properties);


	QUndoCommand *undo = new QUndoCommand(tr("Edit conductor properties", "undo caption"));
	new QPropertyUndoCommand(this, "properties", old_value, new_value, undo);

	if (!relatedPotentialConductors().isEmpty())
	{
		undo->setText(tr("Edit the properties of several conductors", "undo caption"));

		foreach (Conductor *potential_conductor, relatedPotentialConductors())
		{
				//A core of a cable keeps what its cable says: the text
				//entered on one side of a terminal does not run over it
				//and write the cable's own field away
			if (!potential_conductor->properties().m_cable_uuid.isNull()) {
				continue;
			}
			old_value.setValue(potential_conductor->properties());
			ConductorProperties new_properties = potential_conductor->properties();
			new_properties.m_formula = m_text_item->toPlainText();
			new_properties.text = m_text_item->toPlainText();
			new_value.setValue(new_properties);
			new QPropertyUndoCommand (potential_conductor, "properties", old_value, new_value, undo);
		}
	}

	diagram()->undoStack().push(undo);
}


/**
	@brief Conductor::relatedPotentialConductors
	Return all conductors at the same potential of this conductor,
	this conductor isn't part of the returned QSet.
	@param all_diagram : if true search in all diagram of the project,
	false search only in the parent diagram of this conductor
	@param t_list : a list of terminal already found for this potential.
	@param ignore_function_separation : if true, a terminal element whose
	function separation is enabled does not stop the search, and the
	conductors of both its sides are returned as one potential -- but
	never those of another potential of its symbol (@see
	relatedPotentialTerminal). Only functionSeparatedConductors() passes
	true.
	@sa functionSeparatedConductors
	@return  a QSet of conductor at the same potential.
*/
QSet<Conductor *> Conductor::relatedPotentialConductors(const bool all_diagram,
							QList <Terminal *> *t_list,
							const bool ignore_function_separation)
{
	bool declar_t_list = false;
	if (t_list == nullptr)
	{
		declar_t_list = true;
		t_list = new QList <Terminal *>;
	}

	QSet <Conductor *> other_conductors;
	QList <Terminal *> this_terminal;
	this_terminal << terminal1 << terminal2;

		// Return all conductors of terminal 1 and 2
	for (Terminal *terminal : this_terminal)
	{
		if (!t_list->contains(terminal))
		{
			t_list->append(terminal);
			QList <Conductor *> other_conductors_list_t = terminal->conductors();

				//Get the other terminals of the parent element of @terminal, who share the same potential
				//This is use for element type "folio report" and "terminal element"
			for (Terminal *t : relatedPotentialTerminal(terminal, all_diagram,
								ignore_function_separation))
			{
				if (!t_list->contains(t))
				{
					t_list -> append(t);
					other_conductors_list_t += t->conductors();
				}
			}

			other_conductors_list_t.removeAll(this);
				//Get the conductors at the same potential for each conductors of other_conductors_list_t
			for (Conductor *c : other_conductors_list_t) {
				other_conductors += c->relatedPotentialConductors(all_diagram, t_list,
								  ignore_function_separation);
			}

			other_conductors += QSet<Conductor*>(other_conductors_list_t.begin(),other_conductors_list_t.end());
		}
	}

	other_conductors.remove(this);

	if (declar_t_list) delete t_list;
	return(other_conductors);
}

/**
	@brief Conductor::functionSeparatedConductors
	Return the conductors that belong to this conductor's potential only
	by crossing a function separated terminal element -- a terminal
	element whose function separation checkbox (element information
	potential_isolating) is enabled, the checkbox the user ticks to stop
	sharing a terminal's properties with the other side of the terminal.

	Those conductors are deliberately not part of
	relatedPotentialConductors(): no property may be copied over them
	by default. One does cross that separation, though: the voltage /
	protocol, which describes the electrical node itself. Callers that
	push it over the whole potential use this method to reach the other
	side (@see ConductorProperties::applyTensionProtocolChange). It goes
	from one side of a terminal to the other only, never from one
	potential of a symbol to another (@see TerminalData::m_potential).

	It is simply the potential computed with the separations ignored,
	minus the potential that respects them.
	@param all_diagram : if true search in all diagram of the project,
	false search only in the parent diagram of this conductor
	@return a QSet of conductor, this conductor excluded
*/
QSet<Conductor *> Conductor::functionSeparatedConductors(const bool all_diagram)
{
	QSet<Conductor *> separated = relatedPotentialConductors(all_diagram, nullptr, true);
	separated.subtract(relatedPotentialConductors(all_diagram));
	separated.remove(this);

	return separated;
}

/**
	@brief Conductor::diagramEditor
	@return The parent diagram editor or nullptr;
*/
QETDiagramEditor* Conductor::diagramEditor() const
{
	if (!diagram())                     return nullptr;
	if (diagram() -> views().isEmpty()) return nullptr;

	QWidget *w = const_cast<QGraphicsView *>(diagram() -> views().at(0));
	while (w -> parentWidget() && !w -> isWindow()) {
		w = w -> parentWidget();
	}
	return(qobject_cast<QETDiagramEditor *>(w));
}

/**
	@brief Conductor::editProperty
*/
void Conductor::editProperty()
{
	ConductorPropertiesDialog::PropertiesDialog(this, diagramEditor());
}

void Conductor::setSequenceNum(const autonum::sequentialNumbers& sn)
{
	replaceSequenceNum(sn);
	refreshText();
}

void Conductor::replaceSequenceNum(const autonum::sequentialNumbers& sn)
{
	m_autoNum_seq = sn;
	storeSequence();
}

/**
	@brief Conductor::storeSequence
	Write this wire's sequential numbers to its project's store, once it
	is placed.
*/
void Conductor::storeSequence()
{
	Diagram *d = diagram();
	QETProject *project = d ? d->project() : nullptr;
	projectDataBase *store = project ? project->dataBase() : nullptr;
	if (store && store->hasConductorProperties(m_uuid) && store->placedConductorCount(m_uuid) == 1)
		store->storeSequence(m_uuid, m_autoNum_seq);
}

/**
	@brief Conductor::setUpConnectionForFormula
	setup connection according to the variable of formula
	@param old_formula
	@param new_formula
*/
void Conductor::setUpConnectionForFormula(QString old_formula, QString new_formula)
{
	Diagram *diagram_ {diagram()};
	if (!diagram_) {
		diagram_ = terminal1->diagram();
	}
	if (diagram_)
	{
			//Because the variable %F is a reference to another text which can contain variables,
			//we must replace %F by the real text, to check if the real text contains the variable %id
		if (old_formula.contains("%F"))
			old_formula.replace("%F", diagram_->border_and_titleblock.folio());

		if (old_formula.contains("%id"))
			disconnect(diagram_->project(), &QETProject::projectDiagramsOrderChanged, this, &Conductor::refreshText);

			//Label is frozen, so we don't update it.
		if (m_freeze_label == true)
			return;

		if (new_formula.contains("%F"))
			new_formula.replace("%F", diagram_->border_and_titleblock.folio());

		if (new_formula.contains("%id"))
			connect(diagram_->project(), &QETProject::projectDiagramsOrderChanged, this, &Conductor::refreshText);
	}
}

/**
	@param a point
	@param b point
	@param c point
	@return true si le point a est contenu dans le rectangle delimite par les points b et c
*/
bool isContained(const QPointF &a, const QPointF &b, const QPointF &c) {
	return(
		isBetween(a.x(), b.x(), c.x()) &&
		isBetween(a.y(), b.y(), c.y())
	);
}

/**
	@brief Conductor::drawnColor
	@return the colour the conductor is drawn in: its potential type's when
	the project draws from them, else its own
*/
QColor Conductor::drawnColor() const
{
	PotentialType type;
	return potentialTypeFormat(&type) ? type.color : m_properties.color;
}

/**
	@brief Conductor::potentialTypeFormat
	The format the project gives the potential of this conductor.
	@param type : receives the type when there is one
	@return true when the project draws its conductors from potential
	types, and this conductor's type is one of them. False leaves the
	conductor drawn from its own stored style.
*/
bool Conductor::potentialTypeFormat(PotentialType *type) const
{
	if (m_properties.m_potential_type.isEmpty())
		return false;
	const Diagram *parent_diagram = diagram();
	const QETProject *project = parent_diagram ? parent_diagram->project() : nullptr;
	if (!project || !project->potentialTypes().isEnabled())
		return false;
	return project->potentialTypes().find(m_properties.m_potential_type, type);
}

/**
	@brief Conductor::paintedPath
	@return the path drawn for this conductor: path(), with a hop at each
	place it crosses another conductor when the project draws hops
	(issue #436, QETProject::wireHops()). Cached until a conductor changes
	shape, moves, or enters or leaves a folio, so a repaint costs nothing.
	A moved conductor still repaints the hops of the others: a crossing
	lies inside the bounding rect of both conductors, which Qt repaints
	when either moves.
*/
/**
	@brief Conductor::refreshHops
	Repaint, whole, each conductor of @p diagram whose hops are not the
	ones it was last painted with: a conductor drawn across another one
	gives that one a hop the view would otherwise show only where the new
	conductor is, or not at all.
*/
void Conductor::refreshHops(Diagram *diagram)
{
	if (!diagram) return;
	for (Conductor *conductor : diagram->conductors()) {
		if (conductor->m_painted_path.isEmpty()) continue;
		if (conductor->paintedPath() != conductor->m_painted_path)
			conductor->update();
	}
}

QPainterPath Conductor::paintedPath() const
{
	const Diagram *parent_diagram = diagram();
	if (!parent_diagram || !parent_diagram->project()) {
		return path();
	}
	const WireHops::Mode mode = parent_diagram->project()->wireHops();
	if (mode == WireHops::Mode::None) {
		return path();
	}
	if (m_hops_generation == s_conductor_geometry_generation
		&& m_hops_mode == int(mode)) {
		return m_hops_path;
	}

	if (s_hop_candidates_diagram != parent_diagram
		|| s_hop_candidates_generation != s_conductor_geometry_generation)
	{
		s_hop_candidates.clear();
		const QList<Conductor *> conductors = parent_diagram->conductors();
		for (const Conductor *conductor : conductors)
		{
			HopCandidate candidate;
			candidate.conductor = conductor;
			candidate.rect = conductor->mapRectToScene(conductor->path().boundingRect());
			for (const QPointF &point : conductor->segmentsToPoints()) {
				candidate.points.append(conductor->mapToScene(point));
			}
			s_hop_candidates.append(candidate);
		}
		s_hop_candidates_diagram = parent_diagram;
		s_hop_candidates_generation = s_conductor_geometry_generation;
	}

	m_hops_path = path();
	m_hops_generation = s_conductor_geometry_generation;
	m_hops_mode = int(mode);

	const QList<QPointF> points = segmentsToPoints();
	if (points.size() < 2) {
		return m_hops_path;
	}
	QVector<QPointF> wire;
	for (const QPointF &point : points) {
		wire.append(mapToScene(point));
	}

		//A conductor crossing this one has path bounds overlapping its own;
		//adjusted by 1 because a straight conductor's bounds have no width
	const QRectF rect = mapRectToScene(path().boundingRect()).adjusted(-1, -1, 1, 1);
	QList<QVector<QPointF>> others;
	for (const HopCandidate &candidate : std::as_const(s_hop_candidates))
	{
		if (candidate.conductor != this
			&& rect.intersects(candidate.rect.adjusted(-1, -1, 1, 1))) {
			others.append(candidate.points);
		}
	}

	const QList<QPointF> scene_hops = WireHops::crossings(wire, others, mode);
	if (!scene_hops.isEmpty())
	{
		QList<QPointF> hops;
		for (const QPointF &hop : scene_hops) {
			hops.append(mapFromScene(hop));
		}
		m_hops_path = WireHops::path(QVector<QPointF>(points.begin(), points.end()), hops, mode);
	}
	return m_hops_path;
}

/**
	@return true if \a scene_point, where this conductor bends with
	\a bend_type, lies on one of the segments of \a c and \a c does not
	bend the same way at the same point.
*/
bool Conductor::bendMakesJunction(const Conductor *c, const QPointF &scene_point,
								  Qt::Corner bend_type) const
{
		// exprime le point dans les coordonnees de l'autre conducteur
	const QPointF conductor_point = c -> mapFromScene(scene_point);
	bool on_conductor = false;
	for (ConductorSegment *segment : c -> segmentsList())
	{
		if (isContained(conductor_point, segment -> firstPoint(), segment -> secondPoint()))
		{
			on_conductor = true;
			break;
		}
	}
	if (!on_conductor)
		return false;

		// ce point commun ne doit pas etre une bifurcation identique a celle-ci
	for (const ConductorBend &cb : c -> bends())
	{
		if (cb.first == conductor_point && cb.second == bend_type)
			return false;
	}
	return true;
}

/**
	@return the positions, in this conductor's coordinates, of the junction
	dots this conductor draws: each of its bends that lies on another
	conductor of the same potential, unless that conductor bends the same
	way at the same point.
*/
QList<QPointF> Conductor::junctions() const
{
	QList<QPointF> junctions_list;

	QList<ConductorBend> bends_list = bends();
	if (bends_list.isEmpty()) {
		return(junctions_list);
	}

		// Every conductor of the potential on this folio, not only those on
		// this conductor's own terminals: a bend can lie on a conductor it
		// shares no terminal with, e.g. when the horizontal parts of a chain
		// of conductors are dragged over each other (issue #1280).
	const QList<Conductor *> other_conductors =
			const_cast<Conductor *>(this)->relatedPotentialConductors(false).values();
	if (other_conductors.isEmpty()) {
		return(junctions_list);
	}

	QList<QPointF> points = segmentsToPoints();
	for (int i = 1 ; i < (points.size() -1) ; ++ i) {
		QPointF point = points.at(i);

		// determine si le point est une bifurcation ou non
		bool is_bend = false;
		Qt::Corner current_bend_type = Qt::TopLeftCorner;
		foreach(ConductorBend cb, bends_list)
		{
			if (cb.first == point)
			{
				is_bend = true;
				current_bend_type = cb.second;
				break;
			}
		}
		// si le point n'est pas une bifurcation, il ne peut etre une jonction (enfin pas au niveau de ce conducteur)
		if (!is_bend) continue;

		QPointF scene_point = mapToScene(point);

		bool is_junction = false;
		for (Conductor *c : other_conductors)
		{
			if (bendMakesJunction(c, scene_point, current_bend_type))
			{
				is_junction = true;
				break;
			}
		}
		if (is_junction) junctions_list << point;
	}
	return(junctions_list);
}

/**
	@return la liste des bifurcations de ce conducteur ; ConductorBend est un
	typedef pour une QPair\<QPointF, Qt::Corner\>. Le point indique la position
	(en coordonnees locales) de la bifurcation tandis que le Corner indique le
	type de bifurcation.
*/
QList<ConductorBend> Conductor::bends() const
{
	QList<ConductorBend> points;
	if (!segments) return(points);

	// recupere la liste des segments de taille non nulle
	QList<ConductorSegment *> visible_segments;
	ConductorSegment *segment = segments;
	while (segment -> hasNextSegment()) {
		if (!segment -> isPoint()) visible_segments << segment;
		segment = segment -> nextSegment();
	}
	if (!segment  -> isPoint()) visible_segments << segment;

	ConductorSegment *next_segment;
	for (int i = 0 ; i < visible_segments.count() -1 ; ++ i) {
		segment = visible_segments[i];
		next_segment = visible_segments[i + 1];
		if (!segment -> isPoint() && !next_segment -> isPoint()) {
			// si les deux segments ne sont pas dans le meme sens, on a une bifurcation
			if (next_segment -> type() != segment -> type()) {
				Qt::Corner bend_type;
				qreal sl = segment -> length();
				qreal nsl = next_segment -> length();

				if (segment -> isHorizontal()) {
					if (sl < 0 && nsl < 0) {
						bend_type = Qt::BottomLeftCorner;
					} else if (sl < 0 && nsl > 0) {
						bend_type = Qt::TopLeftCorner;
					} else if (sl > 0 && nsl < 0) {
						bend_type = Qt::BottomRightCorner;
					} else {
						bend_type = Qt::TopRightCorner;
					}
				} else {
					if (sl < 0 && nsl < 0) {
						bend_type = Qt::TopRightCorner;
					} else if (sl < 0 && nsl > 0) {
						bend_type = Qt::TopLeftCorner;
					} else if (sl > 0 && nsl < 0) {
						bend_type = Qt::BottomRightCorner;
					} else {
						bend_type = Qt::BottomLeftCorner;
					}
				}
				points << qMakePair(segment -> secondPoint(), bend_type);
			}
		}
	}
	return(points);
}

/**
	@param start Point de depart
	@param end Point d'arrivee
	@return le coin vers lequel se dirige le trajet de start vers end
*/
Qt::Corner Conductor::movementType(const QPointF &start, const QPointF &end) {
	Qt::Corner result = Qt::BottomRightCorner;
	if (start.x() <= end.x()) {
		result = start.y() <= end.y() ? Qt::BottomRightCorner : Qt::TopRightCorner;
	} else {
		result = start.y() <= end.y() ? Qt::BottomLeftCorner : Qt::TopLeftCorner;
	}
	return(result);
}

/// @return le type de trajet actuel de ce conducteur
Qt::Corner Conductor::currentPathType() const
{
	return(movementType(terminal1 -> dockConductor(), terminal2 -> dockConductor()));
}

/// @return les profils de ce conducteur
ConductorProfilesGroup Conductor::profiles() const
{
	return(conductor_profiles);
}

/**
	@brief Conductor::setProfiles
	@param cpg : the new profils of conductor
*/
void Conductor::setProfiles(const ConductorProfilesGroup &cpg) {
	conductor_profiles = cpg;
	if (conductor_profiles[currentPathType()].isNull()) {
		generateConductorPath(terminal1 -> dockConductor(), terminal1 -> orientation(), terminal2 -> dockConductor(), terminal2 -> orientation());
		modified_path = false;
		storePath();
	} else {
		updateConductorPath(terminal1 -> dockConductor(), terminal1 -> orientation(), terminal2 -> dockConductor(), terminal2 -> orientation());
		modified_path = true;
		storePath();
	}
	if (properties().type == ConductorProperties::Multi) {
		calculateTextItemPosition();
	}
}

/// Supprime les segments
void Conductor::deleteSegments()
{
	if (segments != nullptr) {
		while (segments -> hasNextSegment()) delete segments -> nextSegment();
		delete segments;
		segments = nullptr;
	}
}

/**
 * @brief Conductor::movePointIntoPolygon
 * @param point : A point located outside the polygon
 * @param polygon : The polygon in which we want to move the point
 * @return the position of the point, once brought back into the polygon,
 * or more exactly on the edge of the polygon
 */
QPointF Conductor::movePointIntoPolygon(const QPointF &point, const QPainterPath &polygon)
{
		// decomposes the polygon into lines and points
	const QList<QPolygonF> polygons = polygon.simplified().toSubpathPolygons();
	QList<QLineF> lines;
	QList<QPointF> points;

	for (QPolygonF polygon : polygons)
	{
		if (polygon.count() <= 1)
			continue;

			// lines and points are counted
		for (int i = 1 ; i < polygon.count() ; ++ i) {
			lines << QLineF(polygon.at(i - 1), polygon.at(i));
			points << polygon.at(i -1);
		}
	}

		// we make orthogonal projections of the point on the different
		// segments of the polygon, sorting them by increasing length
	QMap<qreal, QPointF> intersections;
	for (QLineF line : lines)
	{
		QPointF intersection_point;
		if (QET::orthogonalProjection(point, line, &intersection_point)) {
			intersections.insert(QLineF(intersection_point, point).length(), intersection_point);
		}
	}

	if (intersections.count())
	{
			// the shortest length for an orthogonal project is determined
		QPointF the_point = intersections[intersections.keys().first()];
		return(the_point);
	}
	else
	{
			// determines the corner of the polygon closest to the outer point
		qreal minimum_length = -1;
		int point_index = -1;
		for (int i = 0 ; i < points.count() ; ++ i)
		{
			qreal length = qAbs(QLineF(points.at(i), point).length());
			if (minimum_length < 0 || length < minimum_length) {
				minimum_length = length;
				point_index    = i;
			}
		}
			// we now know the closest corner of the text


		if (point_index == -1 ||
			point_index+1 > points.size()) {
			return QPointF(0,0);
		}

			// no orthogonal projection gave anything, we put the text on one of the corners of the polygon
		return(points.at(point_index));
	}
}

namespace {
	/// The two ends of @p conductor on the folio, smaller first, compared
	/// by x then y.
	QPair<QPointF, QPointF> conductorEnds(const Conductor *conductor)
	{
		auto less = [](const QPointF &a, const QPointF &b) {
			return a.x() < b.x() || (a.x() == b.x() && a.y() < b.y());
		};
		QPointF a = conductor->terminal1 ? conductor->terminal1->dockConductor() : QPointF();
		QPointF b = conductor->terminal2 ? conductor->terminal2->dockConductor() : QPointF();
		if (less(b, a))
			std::swap(a, b);
		return qMakePair(a, b);
	}

	/// True if @p a comes before @p b in an order that is the same in every
	/// run: by where the conductor's ends are on the folio, then by uuid.
	/// Not by uuid first: a project generated again by a script gets new
	/// uuids each time, and a file with no conductor uuids gets new ones on
	/// every load, while the drawing is the same.
	bool stableConductorLess(const Conductor *a, const Conductor *b)
	{
		const auto ea = conductorEnds(a), eb = conductorEnds(b);
		const qreal ka[4] = {ea.first.x(), ea.first.y(), ea.second.x(), ea.second.y()};
		const qreal kb[4] = {eb.first.x(), eb.first.y(), eb.second.x(), eb.second.y()};
		for (int i = 0; i < 4; ++i)
			if (ka[i] != kb[i])
				return ka[i] < kb[i];
		return a->uuid() < b->uuid();
	}
}

/**
	@brief longestConductorInPotential
	@param conductor : a conductor in the potential to search
	@param all_diagram : true -> search in the whole project, false -> search only in the diagram of conductor
	@return the longest conductor in the same potential of conductor
*/
Conductor * longestConductorInPotential(Conductor *conductor, bool all_diagram) {
	Conductor *longest_conductor = conductor;
	qreal longest_length = conductor->length();
	//Search the longest conductor.
	//Conductors of equal length are common (a symmetrical layout), and the
	//set is iterated in pointer order, which changes from run to run: so a
	//tie is broken by an order that does not, or the potential's text lands
	//on a different conductor each time the same file is opened or exported.
	foreach (Conductor *c, conductor -> relatedPotentialConductors(all_diagram))
	{
		const qreal length = c->length();
		if (qAbs(length - longest_length) < 1e-6) {
			if (stableConductorLess(c, longest_conductor))
				longest_conductor = c;
		}
		else if (length > longest_length) {
			longest_conductor = c;
			longest_length = length;
		}
	}

	return longest_conductor;
}

/**
	@brief relatedConductors
	@param conductor
	@return return all conductors who share the same terminals
	of conductor given as parameter,
	except conductor itself.
*/
QList <Conductor *> relatedConductors(const Conductor *conductor) {
	QList<Conductor *> other_conductors_list = conductor -> terminal1 -> conductors();
	other_conductors_list << conductor -> terminal2->conductors();
	other_conductors_list.removeAll(const_cast<Conductor *> (conductor));
	return(other_conductors_list);
}

/**
	@brief Conductor::setFreezeLabel
	Freeze this conductor label if true
	Unfreeze this conductor label if false
	@param freeze
*/
void Conductor::setFreezeLabel(bool freeze)
{
	m_freeze_label = freeze;
	storeLayout();

	if (m_freeze_label != freeze)
	{
		m_freeze_label = freeze;
		QString f = m_properties.m_formula;
		setUpConnectionForFormula(f,f);
	}
}

/**
	@brief Conductor::placeTextAtBothEnds
	"Add a second conductor text" (Brandon, 2026-12-06): the text next to
	the first end, unless the user moved it, and a second text, in the
	same size, colour and rotation, next to the second end, unless the
	user moved that one (ConductorProperties::m_end_text_pos).
*/
void Conductor::placeTextAtBothEnds()
{
	if (!m_end_text_item) {
		m_end_text_item = new ConductorTextItem(this);
			//Edited through the first text only: both say the same
		m_end_text_item->setNoEditable(true);
	}
	if (m_end_text_item->toPlainText() != m_text_item->toPlainText())
		m_end_text_item->setPlainText(m_text_item->toPlainText());
	m_end_text_item->setFont(m_text_item->font());
	m_end_text_item->setColor(m_text_item->defaultTextColor());
	if (!m_text_item->wasMovedByUser())
		placeNextToEnd(m_text_item, true);
	placeNextToEnd(m_end_text_item, false);
	if (!m_properties.m_end_text_moved && m_properties.m_end_text_at >= 0)
		placeAlongFromEnd(m_end_text_item, m_properties.m_end_text_at);
	if (m_properties.m_end_text_moved) {
			//Where the user put it, then at the same place along the
			//wire when the wire changes, as the first text
		const QPointF wanted = m_properties.m_end_text_pos;
		if (m_end_text_anchor.segment < 0 || wanted != m_end_text_placed) {
			m_end_text_anchor = textAnchor(wanted, nullptr, m_end_text_item);
			m_end_text_placed = wanted;
			m_end_text_path = m_path;
			m_end_text_now = wanted;
		} else if (m_path != m_end_text_path) {
			m_end_text_path = m_path;
			m_end_text_now = textAt(m_end_text_anchor, m_end_text_item);
		}
		m_end_text_item->setPos(m_end_text_now);
	} else {
		m_end_text_anchor = TextAnchor();
	}
	m_end_text_item->setVisible(m_text_item->isVisibleTo(this));

		//The conductors placed after this one keep off its texts: place
		//those around again, once, in their order (only the first call
		//does it, so it never runs away)
	static bool placing_others = false;
	if (!diagram() || placing_others) return;
	const QRectF mine = m_text_item->sceneBoundingRect()
			.united(m_end_text_item->sceneBoundingRect());
	QList<Conductor *> after;
	for (QGraphicsItem *item : diagram()->items(mine.adjusted(-20, -20, 20, 20))) {
		auto *other = qgraphicsitem_cast<Conductor *>(item);
		if (other && other != this && uuid() < other->uuid()
				&& other->m_properties.m_text_at_both_ends
				&& other->m_end_text_item
				&& other->m_properties.type == ConductorProperties::Multi
				&& !after.contains(other))
			after << other;
	}
	std::sort(after.begin(), after.end(),
			  [](const Conductor *a, const Conductor *b) { return a->uuid() < b->uuid(); });
	placing_others = true;
	for (Conductor *other : after)
		other->placeTextAtBothEnds();
	placing_others = false;
}

/**
	@brief Conductor::placeAlongFromEnd
	Put @p text beside the conductor at @p share (0 to 1) of its length
	from its second end: above a horizontal stretch or left of a vertical
	one, as the alignment of the properties says, turned as the text of
	the conductor is ("Second text, from the end", Brandon 2026-12-12)
*/
void Conductor::placeAlongFromEnd(QGraphicsItem *text, qreal share) const
{
	QList<QPointF> points = segmentsToPoints();
	std::reverse(points.begin(), points.end());
	for (int i = points.size() - 1; i > 0; --i)
		if (points.at(i) == points.at(i - 1)) points.removeAt(i);
	if (points.size() < 2) return;
	qreal total = 0;
	for (int i = 1; i < points.size(); ++i)
		total += QLineF(points.at(i - 1), points.at(i)).length();
	qreal wanted = qBound<qreal>(0, share, 1) * total;
	QPointF from = points.at(0), to = points.at(1), at = from;
	for (int i = 1; i < points.size(); ++i) {
		from = points.at(i - 1);
		to = points.at(i);
		const qreal length = QLineF(from, to).length();
		if (wanted <= length || i == points.size() - 1) {
			at = QLineF(from, to).pointAt(length > 0 ? qMin<qreal>(1, wanted / length) : 0);
			break;
		}
		wanted -= length;
	}
	const bool vertical = qAbs(to.x() - from.x()) < qAbs(to.y() - from.y());
	text->setRotation(vertical ? m_properties.verti_rotate_text : m_properties.horiz_rotate_text);
	QTransform turn;
	turn.rotate(text->rotation());
	const QRectF shape = turn.mapRect(text->boundingRect());
	QPointF top_left;
	if (vertical) {
		const bool right = m_properties.m_vertical_alignment == Qt::AlignRight;
		top_left = QPointF(right ? at.x() + 1 : at.x() - shape.width() - 1,
						   at.y() - shape.height() / 2);
	} else {
		const bool below = m_properties.m_horizontal_alignment == Qt::AlignBottom;
		top_left = QPointF(at.x() - shape.width() / 2,
						   below ? at.y() + 1 : at.y() - shape.height() - 1);
	}
	text->setPos(top_left - shape.topLeft());
}

/**
	@brief Conductor::placeNextToEnd
	Put @p text beside the stretch of the conductor at its first end
	(@p first) or its last one, a little away from the terminal: above a
	horizontal stretch or left of a vertical one, as the alignment of the
	properties says, turned as the conductor's text is
*/
void Conductor::placeNextToEnd(QGraphicsItem *text, bool first) const
{
	QList<QPointF> points = segmentsToPoints();
	if (points.size() < 2) return;
	if (!first) std::reverse(points.begin(), points.end());
		//From the end: drop a point that repeats the one before it
	for (int i = points.size() - 1; i > 0; --i)
		if (points.at(i) == points.at(i - 1)) points.removeAt(i);
	if (points.size() < 2) return;
	const QPointF end = points.at(0);
	const QPointF next = points.at(1);
	const bool vertical = qAbs(next.x() - end.x()) < qAbs(next.y() - end.y());
	const bool user_turned = text == m_text_item && m_text_item->wasRotatedByUser();
	if (!user_turned)
		text->setRotation(vertical ? m_properties.verti_rotate_text : m_properties.horiz_rotate_text);
		//Where the turned text stands, around its own origin
	QTransform turn;
	turn.rotate(text->rotation());
	const QRectF shape = turn.mapRect(text->boundingRect());
	const qreal gap = 4;
		//How far along the conductor the text may go from its end: the
		//search for a free place, and what is looked at, stay near it
	const qreal reach = 150;

		//The symbol of the terminal at this end and its texts: the
		//text keeps off them
	QList<QRectF> obstacles;
	const Terminal *terminal = first ? terminal1 : terminal2;
	if (const Element *element = terminal ? terminal->parentElement() : nullptr) {
		obstacles << mapRectFromScene(element->mapRectToScene(element->drawingRect()));
		for (QGraphicsItem *child : element->childItems())
			if (child->isVisible() && !qgraphicsitem_cast<Terminal *>(child))
				obstacles << mapRectFromScene(child->sceneBoundingRect());
	}
		//The texts of the other conductors around: a text that does
		//not move to keep off others, and the texts at both ends of
		//a conductor placed before this one. "Before" is the order of
		//the uuids, kept in the project: the same at every opening,
		//whatever order the conductors are placed in.
	if (diagram()) {
		const qreal margin = reach + qMax(shape.width(), shape.height()) + gap;
		const QPointF at = mapToScene(end);
		const QRectF around(at.x() - margin, at.y() - margin, 2 * margin, 2 * margin);
		QSet<const Conductor *> seen;
		for (QGraphicsItem *item : diagram()->items(around)) {
			const Conductor *other = qgraphicsitem_cast<Conductor *>(item);
			if (!other && item->parentItem())
				other = qgraphicsitem_cast<Conductor *>(item->parentItem());
			if (!other || other == this || seen.contains(other)) continue;
			seen.insert(other);
			const bool both = other->m_properties.m_text_at_both_ends;
			if (both && !(other->uuid() < uuid())) continue;
			if (other->m_text_item && other->m_text_item->isVisible())
				obstacles << mapRectFromScene(other->m_text_item->sceneBoundingRect());
			if (both && other->m_end_text_item && other->m_end_text_item->isVisible())
				obstacles << mapRectFromScene(other->m_end_text_item->sceneBoundingRect());
		}
	}
		//The text at the other end of this conductor
	if (text == m_end_text_item && m_text_item->isVisible())
		obstacles << m_text_item->mapRectToParent(m_text_item->boundingRect());
	auto clear = [&obstacles](const QRectF &rect) {
		for (const QRectF &obstacle : obstacles)
			if (obstacle.adjusted(0.5, 0.5, -0.5, -0.5).intersects(rect)) return false;
		return true;
	};
		//The turned text on a vertical or a horizontal stretch
	auto shapeFor = [&](bool upright) {
		QTransform t;
		t.rotate(user_turned ? text->rotation()
							 : (upright ? m_properties.verti_rotate_text
										: m_properties.horiz_rotate_text));
		return t.mapRect(text->boundingRect());
	};
		//A place @p along the stretch from @p from to @p to, on the
		//side the alignment asks for or (@p other) on the other one
	auto place = [&](const QPointF &from, const QPointF &to, qreal along,
					 bool other, const QRectF &turned) {
		const bool upright = qAbs(to.x() - from.x()) < qAbs(to.y() - from.y());
		QRectF target(QPointF(), turned.size());
		if (upright) {
			const qreal way = to.y() > from.y() ? 1 : -1;
			const qreal middle = from.y() + way * (along + turned.height() / 2);
			const bool right = (m_properties.m_vertical_alignment == Qt::AlignRight) != other;
			const qreal x = right ? from.x() + 1 : from.x() - turned.width() - 1;
			target.moveTopLeft(QPointF(x, middle - turned.height() / 2));
		} else {
			const qreal way = to.x() > from.x() ? 1 : -1;
			const qreal middle = from.x() + way * (along + turned.width() / 2);
			const bool below = (m_properties.m_horizontal_alignment == Qt::AlignBottom) != other;
			const qreal y = below ? from.y() + 1 : from.y() - turned.height() - 1;
			target.moveTopLeft(QPointF(middle - turned.width() / 2, y));
		}
		return target;
	};
	QRectF target = place(end, next, gap, false, shape);
	QRectF target_shape = shape;
	if (!clear(target)) {
			//The other side, else further along the conductor, up to
			//reach from its end: past a short stub at the terminal and
			//round a corner, turned as a text on that stretch is
		bool found = false;
		qreal walked = 0;
		for (int i = 0; !found && i + 1 < points.size() && walked <= reach; ++i) {
			const QPointF from = points.at(i), to = points.at(i + 1);
			const bool upright = qAbs(to.x() - from.x()) < qAbs(to.y() - from.y());
			const QRectF turned = shapeFor(upright);
			const qreal size = upright ? turned.height() : turned.width();
			const qreal step = qMax<qreal>(2, size / 4);
			const qreal length = QLineF(from, to).length();
			for (qreal along = gap;
				 !found && along + size <= length && walked + along <= reach;
				 along += step)
				for (bool other : {false, true}) {
					const QRectF candidate = place(from, to, along, other, turned);
					if (clear(candidate)) {
						target = candidate;
						target_shape = turned;
						found = true;
						if (!user_turned)
							text->setRotation(upright ? m_properties.verti_rotate_text
													  : m_properties.horiz_rotate_text);
						break;
					}
				}
			walked += length;
		}
	}
	text->setPos(target.topLeft() - target_shape.topLeft());
}

/**
	@brief Conductor::endTextMovedByUser
	The user dragged the second text from @p from to @p to: one undo step
	keeps its new place in the properties of this conductor only, so it is
	saved with the project (end_text_x, end_text_y)
*/
void Conductor::endTextMovedByUser(const QPointF &from, const QPointF &to)
{
	if (from == to || !diagram()) return;
	ConductorProperties before = m_properties;
	ConductorProperties after = m_properties;
	after.m_end_text_moved = true;
	after.m_end_text_pos = to;
	QVariant old_value, new_value;
	old_value.setValue(before);
	new_value.setValue(after);
	auto *undo = new QPropertyUndoCommand(this, "properties", old_value, new_value);
	undo->setText(tr("Move the second conductor text", "undo caption"));
	diagram()->undoStack().push(undo);
}

namespace {
	/// The format copied by "Copy conductor format", for the session
	std::optional<ConductorProperties> &copiedConductorFormat()
	{
		static std::optional<ConductorProperties> format;
		return format;
	}
}

/**
	@brief Conductor::copyFormat
	Keep @p format for "Paste conductor format", for the rest of the session
*/
void Conductor::copyFormat(const ConductorProperties &format)
{
	copiedConductorFormat() = format;
}

/**
	@return true once "Copy conductor format" was used this session
*/
bool Conductor::hasCopiedFormat()
{
	return copiedConductorFormat().has_value();
}

/**
	@return the format kept by copyFormat(), default properties if none
*/
ConductorProperties Conductor::copiedFormat()
{
	return copiedConductorFormat().value_or(ConductorProperties());
}

/**
	@brief Conductor::pasteFormat
	"Paste conductor format": the copied format on each of @p conductors,
	each keeping its own text (ConductorProperties::withFormat())
	@return one undo step for all of them, to push on the diagram's undo
	stack, or nullptr when nothing was copied or nothing changes
*/
QUndoCommand *Conductor::pasteFormat(const QList<Conductor *> &conductors)
{
	if (!hasCopiedFormat()) return nullptr;
	const ConductorProperties format = copiedFormat();
	auto *undo = new QUndoCommand(tr("Paste conductor format", "undo caption"));
	int changed = 0;
	for (Conductor *conductor : conductors)
	{
		if (!conductor) continue;
		const ConductorProperties before = conductor->properties();
		const ConductorProperties after = before.withFormat(format);
		if (after == before) continue;
		QVariant old_value, new_value;
		old_value.setValue(before);
		new_value.setValue(after);
		new QPropertyUndoCommand(conductor, "properties", old_value, new_value, undo);
		++changed;
	}
	if (!changed) {
		delete undo;
		return nullptr;
	}
	return undo;
}
