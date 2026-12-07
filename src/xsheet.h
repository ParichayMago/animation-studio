#ifndef ANIMATION_STUDIO_XSHEET_H
#define ANIMATION_STUDIO_XSHEET_H

#include <glib.h>

#include "shot.h"
#include "sound.h"

/* Layout of the exposure sheet down the right side of the window: one row per
 * frame, the frame number on the left and beside it a column for each level
 * with the drawing of that level shot on that frame, with one blank row after
 * the longest column for adding frames. A drawing's number is written on the
 * first frame of each run of frames it is shot for, and a line carries it down
 * the rest of the run. Only the column of the selected level is wide enough for
 * the buttons on the first row of each run, to hold the run for one frame fewer
 * or more; the others are as narrow as their drawing numbers. The sheet keeps the
 * same width whichever level is selected, so the paper beside it doesn't change
 * size: the selected column takes the room the narrow ones would otherwise leave
 * at the right, and the columns after it shift along. After the last level's
 * column is the sound's column, always there, as wide as XSHEET_SOUND_WIDTH: how loud the
 * shot's recording is at each part of each frame (blank if the shot has none), with the
 * label left on a frame, if any, beside it in the strip at the left, so the
 * frames a word falls on can be read along the rows beside the drawings. Then, at the
 * right edge of the sheet, is the camera's column: a mark on each
 * frame the camera has been given a position on, and a line between marks, where
 * the camera is travelling. Above the rows, outside the
 * scrolling part of the window, a header names the columns. */

#define XSHEET_ROW_HEIGHT 24
/* The header has the level's name on top and, below it, the eye and the lock. */
#define XSHEET_HEADER_LABEL_HEIGHT 20
#define XSHEET_HEADER_HEIGHT 40
#define XSHEET_EYE_WIDTH 12
#define XSHEET_LOCK_WIDTH 12
#define XSHEET_ICON_GAP 2
#define XSHEET_FRAME_WIDTH 32
#define XSHEET_DRAWING_WIDTH 30
#define XSHEET_BUTTON_WIDTH 18
#define XSHEET_BUTTON_GAP 2
#define XSHEET_PADDING 2
#define XSHEET_CAMERA_WIDTH 48
/* The sound's column has a strip at its left, as wide as this, for the label on a frame,
 * and the rest for how loud the recording is. */
#define XSHEET_SOUND_LABEL_WIDTH 28
#define XSHEET_SOUND_WIDTH (XSHEET_SOUND_LABEL_WIDTH + 56)
/* The sound's column shows how loud the recording is in this many slices to each frame. */
#define XSHEET_SOUND_SLICES 4

/* A level's column that isn't selected: its drawing numbers, and the line that
 * holds a drawing down its run. */
#define XSHEET_COLUMN_WIDTH XSHEET_DRAWING_WIDTH
/* The selected level's: the same, with the two buttons beside the number. */
#define XSHEET_SELECTED_COLUMN_WIDTH                                              \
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
    int level;   /* the column; the selected level for a click on the frame numbers or the camera's column; -1 for NONE */
    gboolean camera; /* in the camera's column */
    gboolean sound;  /* in the sound's column */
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

/* Width of the sheet with the given number of levels' columns, one of them
 * selected. */
int xsheet_width(guint levels);

/* The left edge of a level's column and its width, when level selected is the
 * selected one. For level equal to the number of levels, the first is the
 * right edge of the sheet. */
double xsheet_column_x(guint selected, guint level);
double xsheet_column_width(guint selected, guint level);

/* The left edge of the sound's column, which is XSHEET_SOUND_WIDTH wide and ends where the
 * camera's begins, whichever level is selected. */
double xsheet_sound_column_x(guint levels);

/* The left edge of the camera's column, which is as wide as XSHEET_CAMERA_WIDTH
 * and ends at the right edge of the sheet, whichever level is selected. */
double xsheet_camera_column_x(guint levels);

/* How loud the shot's sound is, from 0 to 1 (see sound_level), in a slice of a frame, from 0 to
 * XSHEET_SOUND_SLICES - 1: the slice lies that part of the way through the frame's
 * 1/XSHEET_FRAMES_PER_SECOND of a second. The sound begins on row start of the sheet, so
 * rows before it are silent. */
double xsheet_sound_level(const Sound *sound, guint start, guint frame, guint slice);

/* How many seconds into the sound y, a height on the sheet, is, when the sound begins on
 * row start: xsheet_time_at less the start. Negative before the sound begins. */
double xsheet_sound_time_at(guint start, double y);

/* The level whose column contains x, or -1 if x is on the frame numbers or past
 * the last column. */
int xsheet_level_at(guint levels, guint selected, double x);

/* How many seconds into the shot y, a height on the sheet, is: the top of a row is the
 * moment its frame begins, and the heights between are the moments inside it. Never
 * less than 0. */
double xsheet_time_at(double y);

/* Height of the sheet, with its blank row. */
int xsheet_height(guint frames);

/* The row containing y, from 0 to frames (the blank row), or -1 if there is
 * none. */
int xsheet_frame_at(guint frames, double y);

XSheetRect xsheet_row_rect(guint levels, guint frame);

/* The button on the row of the first frame of a run in the selected level's
 * column, level; part is XSHEET_PART_SHORTER or XSHEET_PART_LONGER. */
XSheetRect xsheet_button_rect(guint level, guint first_frame, XSheetPart part);

/* The eye in a level's header that hides and shows the level, and the lock
 * beside it that locks and unlocks it, in the header's own coordinates, which
 * start at its top left. */
XSheetRect xsheet_header_eye_rect(guint selected, guint level);
XSheetRect xsheet_header_lock_rect(guint selected, guint level);

/* The switch in the sound column's header that mutes the sound, in the header's own
 * coordinates: a bar across the column under its name. */
XSheetRect xsheet_header_mute_rect(guint levels);

typedef struct {
    int level;     /* the header x is over, or -1 if none */
    gboolean eye;  /* on that level's eye */
    gboolean lock; /* on that level's lock */
    gboolean mute; /* on the sound column's mute switch */
} XSheetHeaderHit;

XSheetHeaderHit xsheet_header_hit(guint levels, guint selected, double x, double y);

/* What is at x, y on the sheet (below the header). */
XSheetHit xsheet_hit(const Shot *shot, double x, double y);

#endif
