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

/* Every drawing starts on twos: shot for two frames. */
#define DEFAULT_HOLD 2
#define MIN_HOLD 1
#define MAX_HOLD 99

typedef struct {
    GPtrArray *strokes; /* of Stroke*, owned */
    guint hold;         /* frames it is shot for, MIN_HOLD to MAX_HOLD */
} Drawing;

typedef struct {
    GPtrArray *drawings; /* of Drawing*, owned; never empty */
    guint current;

    /* Undo history, oldest first. Only shot_begin_stroke, shot_add_drawing,
     * shot_delete_drawing and shot_set_hold record edits, so anything else that changes drawings
     * must forget it. */
    GArray *undo_stack; /* of Edit (private to shot.c) */
    GArray *redo_stack; /* most recently undone last */
    guint64 last_edit_id;
} Shot;

Shot *shot_new(void);
void shot_free(Shot *shot);
guint shot_count(const Shot *shot);
Drawing *shot_current_drawing(const Shot *shot);

/* The drawing before the current one, or NULL on the first drawing. */
Drawing *shot_previous_drawing(const Shot *shot);

/* The drawing after the current one, or NULL on the last drawing. */
Drawing *shot_next_drawing(const Shot *shot);

/* Inserts a blank drawing right after the current one and makes it current.
 * Can be undone. */
Drawing *shot_add_drawing(Shot *shot);

/* Removes the current drawing; the one after it, or else the one before,
 * becomes current. Can be undone. Returns FALSE, doing nothing, when it is the
 * only drawing, since a shot always has at least one. */
gboolean shot_delete_drawing(Shot *shot);
gboolean shot_can_delete_drawing(const Shot *shot);

/* Sets how many frames the drawing at index is shot for, clamped to
 * MIN_HOLD..MAX_HOLD. Can be undone. Returns FALSE, doing nothing, if index is
 * out of range or the hold would not change. */
gboolean shot_set_hold(Shot *shot, guint index, int hold);
gboolean shot_adjust_hold(Shot *shot, guint index, int delta);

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
 * Returns TRUE if the current drawing changed. */
gboolean shot_step(Shot *shot, int delta);
gboolean shot_go_to(Shot *shot, guint index);

/* Adds a stroke without recording it for undo, as when reading a file. */
Stroke *drawing_begin_stroke(Drawing *drawing, double x, double y);
void stroke_add_point(Stroke *stroke, double x, double y);

#endif
