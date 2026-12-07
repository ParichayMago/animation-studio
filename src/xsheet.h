#ifndef ANIMATION_STUDIO_XSHEET_H
#define ANIMATION_STUDIO_XSHEET_H

#include <glib.h>

#include "shot.h"

/* Layout of the exposure sheet down the right side of the window: one row per
 * frame, the frame number on the left and beside it a column for each level
 * with the drawing of that level shot on that frame, with one blank row after
 * the longest column for adding frames. A drawing's number is written on the
 * first frame of each run of frames it is shot for, and a line carries it down
 * the rest of the run. Those first rows also have a button each to hold the run
 * for one frame fewer or more. Above the rows, outside the scrolling part of the
 * window, a header names the columns. */

#define XSHEET_ROW_HEIGHT 24
#define XSHEET_HEADER_HEIGHT 24
#define XSHEET_EYE_WIDTH 24
#define XSHEET_FRAME_WIDTH 36
#define XSHEET_DRAWING_WIDTH 52
#define XSHEET_BUTTON_WIDTH 22
#define XSHEET_BUTTON_GAP 2
#define XSHEET_PADDING 4
#define XSHEET_COLUMN_WIDTH                                                       \
    (XSHEET_DRAWING_WIDTH + XSHEET_PADDING + 2 * XSHEET_BUTTON_WIDTH +            \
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
    XSHEET_PART_NONE,    /* below the blank row */
    XSHEET_PART_ROW,     /* anywhere else on a row */
    XSHEET_PART_SHORTER, /* the button to hold the run one frame fewer */
    XSHEET_PART_LONGER,  /* the button to hold the run one frame more */
} XSheetPart;

typedef struct {
    XSheetPart part;
    int frame;   /* the row, which is the shot's frame count for the blank row; -1 for NONE */
    int level;   /* the column; the selected level for a click on the frame numbers; -1 for NONE */
    int drawing; /* the drawing of that level shot on that frame, or -1 if the column has none
                    there (the blank row, and past the column's end) and for NONE */
} XSheetHit;

/* Frames in the shot: the rows of the sheet, not counting the blank one. */
guint xsheet_frame_count(const Shot *shot);

/* The drawing of the selected level shot on frame, or -1 if its column has no
 * such frame; or the same for any level. */
int xsheet_drawing_at_frame(const Shot *shot, guint frame);
int xsheet_level_drawing_at_frame(const Shot *shot, guint level, guint frame);

/* The first frame on which drawing index is shot, or -1 if it is on none. */
int xsheet_first_frame(const Shot *shot, guint index);

/* The frame showing elapsed_us microseconds after playback of a shot of the
 * given number of frames began. Playback loops. */
guint xsheet_frame_at_time(gint64 elapsed_us, guint frames);

/* The frame showing elapsed_us microseconds after playback began, looping over
 * the frames from first to last. */
guint xsheet_frame_in_range(gint64 elapsed_us, guint first, guint last);

/* Width of the sheet with the given number of levels' columns. */
int xsheet_width(guint levels);

/* The left edge of a level's column. */
double xsheet_column_x(guint level);

/* The level whose column contains x, or -1 if x is on the frame numbers or past
 * the last column. */
int xsheet_level_at(guint levels, double x);

/* Height of the sheet, with its blank row. */
int xsheet_height(guint frames);

/* The row containing y, from 0 to frames (the blank row), or -1 if there is
 * none. */
int xsheet_frame_at(guint frames, double y);

XSheetRect xsheet_row_rect(guint levels, guint frame);

/* The button on the row of the first frame of a run in a level's column; part is
 * XSHEET_PART_SHORTER or XSHEET_PART_LONGER. */
XSheetRect xsheet_button_rect(guint level, guint first_frame, XSheetPart part);

/* The eye in the corner of a level's header that hides and shows the level, in
 * the header's own coordinates, which start at its top left. */
XSheetRect xsheet_header_eye_rect(guint level);

typedef struct {
    int level;    /* the header x is over, or -1 if none */
    gboolean eye; /* on that level's eye */
} XSheetHeaderHit;

XSheetHeaderHit xsheet_header_hit(guint levels, double x, double y);

/* What is at x, y on the sheet (below the header). */
XSheetHit xsheet_hit(const Shot *shot, double x, double y);

#endif
