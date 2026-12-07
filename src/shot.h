#ifndef ANIMATION_STUDIO_SHOT_H
#define ANIMATION_STUDIO_SHOT_H

#include <glib.h>

/* Paper is 4:3. Stroke points are stored in paper units, so drawings keep
 * their shape whatever size the window is. */
#define PAPER_WIDTH 1600.0
#define PAPER_HEIGHT 1200.0

typedef struct {
    double x;
    double y;
} Point;

typedef struct {
    GArray *points; /* of Point */
} Stroke;

/* Every drawing is shot for two frames when it is added: on twos. */
#define DEFAULT_HOLD 2

typedef struct {
    GPtrArray *strokes; /* of Stroke*, owned */
} Drawing;

typedef struct {
    GPtrArray *drawings; /* of Drawing*, owned; never empty */
    guint current;

    /* The exposure sheet: the drawing shot on each frame, in order. A drawing
     * may be on any number of frames, or none. Frames point at drawings in
     * `drawings`, so drawings keep their place on the sheet as they are
     * renumbered. */
    GPtrArray *frames; /* of Drawing*, not owned */
    guint frame;       /* the frame the sheet is on, or frames->len for the blank row after it */

    /* The first and last frame marked for playback to loop over, or -1 for
     * none. Marks follow their frames as frames are added and taken away, and
     * aren't edits: they are not undone, saved, or counted as changes. */
    int mark_first;
    int mark_last;

    /* Whether the sheet or the strip was last used to move about, which decides
     * what the light box shows either side: the drawings on the frames either
     * side along the sheet, or the drawings either side in the strip. */
    gboolean by_sheet;

    /* Undo history, oldest first. Only the shot_ functions below that say they
     * can be undone record edits, so anything else that changes drawings or
     * frames must forget it. */
    GArray *undo_stack; /* of Edit (private to shot.c) */
    GArray *redo_stack; /* most recently undone last */
    guint64 last_edit_id;
} Shot;

Shot *shot_new(void);
void shot_free(Shot *shot);
guint shot_count(const Shot *shot);
Drawing *shot_current_drawing(const Shot *shot);

/* The drawing before the current one, or NULL on the first drawing; and the
 * drawing after it, or NULL on the last. After moving along the sheet (see
 * shot_select_frame and the edits to frames) they are instead the nearest
 * different drawings on the frames before and after the frame the sheet is on,
 * so a drawing shot on the way back has the one it follows before it, and NULL
 * if there is none. Moving by drawing again, as with shot_go_to, goes back to
 * the strip's order. */
Drawing *shot_previous_drawing(const Shot *shot);
Drawing *shot_next_drawing(const Shot *shot);

/* Inserts a blank drawing right after the current one and makes it current.
 * It is shot for DEFAULT_HOLD frames, put on the sheet after the run of frames
 * the sheet is on, or at its end if the sheet is on the blank row. Can be
 * undone. */
Drawing *shot_add_drawing(Shot *shot);

/* Removes the current drawing and the frames it is on; the one after it, or
 * else the one before, becomes current. Can be undone. Returns FALSE, doing
 * nothing, when it is the only drawing, since a shot always has at least one. */
gboolean shot_delete_drawing(Shot *shot);
gboolean shot_can_delete_drawing(const Shot *shot);

/* The drawing's number on the sheet is its index plus one. These work on the
 * sheet, whose frames count from 0. */

/* The run of consecutive frames showing the same drawing that frame is in:
 * its first frame, and the frame after its last. */
guint shot_run_start(const Shot *shot, guint frame);
guint shot_run_end(const Shot *shot, guint frame);

/* Puts the sheet on frame, or the blank row after the last frame, and makes
 * the drawing shot on that frame current. Returns TRUE if either changed. */
gboolean shot_select_frame(Shot *shot, guint frame);

/* Shoots the drawing at index on frame; on the blank row after the last frame
 * that adds a frame. Can be undone. Returns FALSE, doing nothing, if index or
 * frame is out of range or the frame already shows that drawing. */
gboolean shot_set_frame_drawing(Shot *shot, guint frame, guint index);

/* Shoots the drawing at index on the given number of consecutive frames
 * starting at frame, changing the frames that exist and adding frames past the
 * end. Undone and redone as one edit. The sheet ends on the last of the frames.
 * Returns FALSE if index or frame is out of range or no frame changed. */
gboolean shot_shoot_drawing(Shot *shot, guint frame, guint index, guint frames);

/* Holds the run frame is in for one frame more, pushing the frames after it
 * down, or one fewer, which a run of a single frame can't do. Can be undone. */
gboolean shot_hold_more(Shot *shot, guint frame);
gboolean shot_hold_less(Shot *shot, guint frame);

/* Takes frame off the sheet, closing the gap so the frames after it move up,
 * or opens a frame at frame showing the same drawing as it did, pushing it and
 * the frames after it down. Neither touches the drawings, and the sheet stays
 * on frame. Can be undone. Return FALSE, doing nothing, on the blank row or past
 * it, which has no frame. */
gboolean shot_delete_frame(Shot *shot, guint frame);
gboolean shot_insert_frame(Shot *shot, guint frame);

/* Marks frame as where playback starts or where it ends, or removes the marks.
 * Marking a first frame after the last mark, or a last frame before the first,
 * removes the other mark. Return FALSE, doing nothing, on the blank row or past
 * it, or when there are no marks to clear. */
gboolean shot_mark_first(Shot *shot, guint frame);
gboolean shot_mark_last(Shot *shot, guint frame);
gboolean shot_clear_marks(Shot *shot);

/* The frames playback loops over: those between the marks, counting a missing
 * mark as the start or end of the sheet. Returns FALSE if the sheet has no
 * frames. */
gboolean shot_play_range(const Shot *shot, guint *first, guint *last);

/* Goes to the first drawing and the first frame showing it, as when a shot is
 * opened. */
void shot_reset_view(Shot *shot);

/* Starts a stroke on the current drawing. Can be undone; points added to the
 * stroke later are undone with it. */
Stroke *shot_begin_stroke(Shot *shot, double x, double y);

gboolean shot_can_undo(const Shot *shot);
gboolean shot_can_redo(const Shot *shot);

/* Undo or redo the latest edit and make the drawing it changed current.
 * Return FALSE if there was nothing to undo or redo. */
gboolean shot_undo(Shot *shot);
gboolean shot_redo(Shot *shot);

/* Identifies how far through its history the shot is. Comparing it with the
 * value from when the shot was saved tells whether it has changed since. */
guint64 shot_edit_state(const Shot *shot);

void shot_forget_history(Shot *shot);

/* Moves the current drawing by delta, stopping at the first and last.
 * Returns TRUE if the current drawing changed, or the light box went back to
 * the strip's order. The sheet moves to the new
 * drawing's first frame, unless it is already on a frame showing that drawing
 * or the drawing is on no frame. */
gboolean shot_step(Shot *shot, int delta);
gboolean shot_go_to(Shot *shot, guint index);

/* Adds a stroke without recording it for undo, as when reading a file. */
Stroke *drawing_begin_stroke(Drawing *drawing, double x, double y);
void stroke_add_point(Stroke *stroke, double x, double y);

#endif
