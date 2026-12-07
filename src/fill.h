#ifndef ANIMATION_STUDIO_FILL_H
#define ANIMATION_STUDIO_FILL_H

#include "shot.h"

/* How thick the pencil lines are drawn, and how thick they are taken to be when
 * looking for a closed shape, in paper units. A little more, so lines that are
 * hardly apart count as touching. */
#define FILL_LINE_WIDTH 3.0
#define FILL_WALL_WIDTH 4.0

/* The colour rgb poured into the shape around seed, as an outline: the part of
 * the paper reachable from seed without crossing a pencil line of drawing, grown
 * to the middle of the lines around it so that no paper shows between the colour
 * and the lines painted over it. Returns NULL if seed is off the paper or on a
 * line. Free the result with fill_free.
 *
 * A line that ends less than gap (paper units, from the edge of one line to the
 * edge of the other) short of another line counts as joining it, so the colour
 * doesn't get out there; nothing is drawn. 0 closes only gaps no wider than the
 * lines. */
Fill *fill_trace(const Drawing *drawing, Point seed, guint32 rgb, double gap);

#endif
