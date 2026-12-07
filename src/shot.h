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

typedef struct {
    GPtrArray *strokes; /* of Stroke*, owned */
} Drawing;

typedef struct {
    GPtrArray *drawings; /* of Drawing*, owned; never empty */
    guint current;
} Shot;

Shot *shot_new(void);
void shot_free(Shot *shot);
guint shot_count(const Shot *shot);
Drawing *shot_current_drawing(const Shot *shot);

/* The drawing before the current one, or NULL on the first drawing. */
Drawing *shot_previous_drawing(const Shot *shot);

/* Inserts a blank drawing right after the current one and makes it current. */
Drawing *shot_add_drawing(Shot *shot);

/* Moves the current drawing by delta, stopping at the first and last.
 * Returns TRUE if the current drawing changed. */
gboolean shot_step(Shot *shot, int delta);
gboolean shot_go_to(Shot *shot, guint index);

Stroke *drawing_begin_stroke(Drawing *drawing, double x, double y);
void stroke_add_point(Stroke *stroke, double x, double y);

#endif
