#ifndef ANIMATION_STUDIO_STRIP_H
#define ANIMATION_STUDIO_STRIP_H

#include <glib.h>

#include "render.h"

/* Layout of the strip of numbered thumbnails down the side of the window:
 * one row per drawing, the number on the left and the picture beside it. */

#define STRIP_GAP 10
#define STRIP_NUMBER_WIDTH 30
#define STRIP_THUMB_WIDTH 128
#define STRIP_THUMB_HEIGHT 96
#define STRIP_WIDTH (STRIP_GAP + STRIP_NUMBER_WIDTH + STRIP_THUMB_WIDTH + STRIP_GAP)

int strip_height(guint count);

/* Where the picture of drawing index sits. */
PaperRect strip_thumb_rect(guint index);

/* The drawing whose row contains y, or -1 if there is none. Rows include half
 * the gap on each side, so a click between two pictures picks the nearer. */
int strip_index_at(guint count, double y);

#endif
