#ifndef ANIMATION_STUDIO_FILL_H
#define ANIMATION_STUDIO_FILL_H

#include "shot.h"

/* How thick the pencil lines are taken to be when looking for a closed shape, in
 * paper units. A little more than they are drawn, so that a hand-drawn line that
 * doesn't quite meet its other end still closes the shape. */
#define FILL_WALL_WIDTH 4.0

/* The colour rgb poured into the shape around seed, as an outline: the part of
 * the paper reachable from seed without crossing a pencil line of drawing, grown
 * to the middle of the lines around it so that no paper shows between the colour
 * and the lines painted over it. Returns NULL if seed is off the paper or on a
 * line. Free the result with fill_free. */
Fill *fill_trace(const Drawing *drawing, Point seed, guint32 rgb);

#endif
