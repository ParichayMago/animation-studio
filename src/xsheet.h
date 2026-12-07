#ifndef ANIMATION_STUDIO_XSHEET_H
#define ANIMATION_STUDIO_XSHEET_H

#include <glib.h>

#include "shot.h"

/* Layout of the exposure sheet down the right side of the window: one row per
 * frame, the frame number on the left and beside it the drawing shot on that
 * frame. A drawing's number is written on the first frame it is shot for, and
 * a line carries it down the frames it is held. Those first rows also have a
 * button each to hold it for one frame fewer or one frame more. */

#define XSHEET_ROW_HEIGHT 24
#define XSHEET_FRAME_WIDTH 36
#define XSHEET_DRAWING_WIDTH 52
#define XSHEET_BUTTON_WIDTH 22
#define XSHEET_BUTTON_GAP 2
#define XSHEET_PADDING 4
#define XSHEET_WIDTH                                                              \
    (XSHEET_FRAME_WIDTH + XSHEET_DRAWING_WIDTH + XSHEET_PADDING + 2 * XSHEET_BUTTON_WIDTH + \
     XSHEET_BUTTON_GAP + XSHEET_PADDING)

/* Playback speed, and the sheet draws a heavier line after every this many
 * frames: one second of film. */
#define XSHEET_FRAMES_PER_SECOND 24

typedef struct {
    double x;
    double y;
    double width;
    double height;
} XSheetRect;

typedef enum {
    XSHEET_PART_NONE,    /* below the last frame */
    XSHEET_PART_ROW,     /* anywhere else on a frame's row */
    XSHEET_PART_SHORTER, /* the button to hold the drawing one frame fewer */
    XSHEET_PART_LONGER,  /* the button to hold the drawing one frame more */
} XSheetPart;

typedef struct {
    XSheetPart part;
    int drawing; /* the drawing shot on that frame, or -1 for XSHEET_PART_NONE */
} XSheetHit;

/* Frames in the shot: every drawing's hold added up. */
guint xsheet_frame_count(const Shot *shot);

/* The frame, counting from 0, on which drawing index is first shot. */
guint xsheet_first_frame(const Shot *shot, guint index);

/* The drawing shot on frame, or -1 if the shot has no such frame. */
int xsheet_drawing_at_frame(const Shot *shot, guint frame);

/* The frame showing elapsed_us microseconds after playback of a shot of the
 * given number of frames began. Playback loops. */
guint xsheet_frame_at_time(gint64 elapsed_us, guint frames);

int xsheet_height(guint frames);

/* The frame whose row contains y, or -1 if there is none. */
int xsheet_frame_at(guint frames, double y);

XSheetRect xsheet_row_rect(guint frame);

/* The button on the row of a drawing's first frame; part is
 * XSHEET_PART_SHORTER or XSHEET_PART_LONGER. */
XSheetRect xsheet_button_rect(guint first_frame, XSheetPart part);

/* What is at x, y on the sheet. */
XSheetHit xsheet_hit(const Shot *shot, double x, double y);

#endif
