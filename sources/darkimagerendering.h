// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef DARK_IMAGE_RENDERING_H
#define DARK_IMAGE_RENDERING_H

#include <QPainter>
#include <QPixmap>
#include <functional>

namespace DarkImageRendering {
// View-local raster composition boundary. Qt still paints the scene in
// its native order, with its own transforms, clipping and opacity.
// A different painter (printing, export, another view or an item cache)
// cannot consume this display-only context.
struct Context {
	QPainter *painter;
	bool invertScene;
	std::function<void(bool, const QRect &)> flush;
};
inline thread_local Context *current = nullptr;
class Scope {
	Context *previous;
public:
	explicit Scope(Context *context) : previous(current) { current = context; }
	~Scope() { current = previous; }
	Scope(const Scope &) = delete;
	Scope &operator=(const Scope &) = delete;
};
inline void paintPixmap(QPainter *painter, const QPixmap &pixmap, bool adapt)
{
	Context *context = current;
	const bool boundary = context && context->painter == painter && adapt != context->invertScene;
	if (boundary) context->flush(context->invertScene, QRect());
	painter->drawPixmap(pixmap.rect(), pixmap);
	if (boundary) {
		// Only the raster was drawn since the preceding flush. Avoid a
		// whole-viewport copy for a small logo; include filtering/AA edges.
		const QRect area = painter->worldTransform().mapRect(QRectF(pixmap.rect())).toAlignedRect().adjusted(-2,-2,2,2);
		context->flush(adapt, area);
	}
}

/**
	Draw with @p draw, in the coordinates of @p painter, what must keep its
	own colours in a dark view: what was drawn before is laid on the sheet
	inverted as usual, and what @p draw paints inside @p rect is laid on as
	it is, like a picture not adapted to the dark theme (the colours of the
	terminals, Brandon 2026-12-06). Outside a dark view only @p draw runs.
*/
inline void paintAsIs(QPainter *painter, const QRectF &rect, const std::function<void()> &draw)
{
	Context *context = current;
	const bool boundary = context && context->painter == painter && context->invertScene;
	const QRect area = boundary
			? painter->worldTransform().mapRect(rect).toAlignedRect().adjusted(-2, -2, 2, 2)
			: QRect();
	if (boundary) context->flush(true, area);
	draw();
	if (boundary) context->flush(false, area);
}
}
#endif
