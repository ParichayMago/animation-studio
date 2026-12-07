#include "shot.h"

typedef enum {
    EDIT_ADD_STROKE,
    EDIT_ADD_DRAWING,
} EditKind;

typedef struct {
    EditKind kind;
    guint drawing; /* index of the drawing added, or that the stroke was added to */
    guint64 id;
    /* While the edit is undone, the stroke or drawing it took away. */
    gpointer removed;
} Edit;

static void stroke_free(gpointer data)
{
    Stroke *stroke = data;
    g_array_free(stroke->points, TRUE);
    g_free(stroke);
}

static Drawing *drawing_new(void)
{
    Drawing *drawing = g_new0(Drawing, 1);
    drawing->strokes = g_ptr_array_new_with_free_func(stroke_free);
    return drawing;
}

static void drawing_free(gpointer data)
{
    Drawing *drawing = data;
    g_ptr_array_free(drawing->strokes, TRUE);
    g_free(drawing);
}

static void edit_clear(gpointer data)
{
    Edit *edit = data;

    if (edit->removed == NULL)
        return;
    if (edit->kind == EDIT_ADD_STROKE)
        stroke_free(edit->removed);
    else
        drawing_free(edit->removed);
    edit->removed = NULL;
}

Shot *shot_new(void)
{
    Shot *shot = g_new0(Shot, 1);
    shot->drawings = g_ptr_array_new_with_free_func(drawing_free);
    g_ptr_array_add(shot->drawings, drawing_new());
    shot->current = 0;
    shot->undo_stack = g_array_new(FALSE, FALSE, sizeof(Edit));
    shot->redo_stack = g_array_new(FALSE, FALSE, sizeof(Edit));
    g_array_set_clear_func(shot->redo_stack, edit_clear);
    return shot;
}

void shot_free(Shot *shot)
{
    if (shot == NULL)
        return;
    g_array_free(shot->redo_stack, TRUE);
    g_array_free(shot->undo_stack, TRUE);
    g_ptr_array_free(shot->drawings, TRUE);
    g_free(shot);
}

guint shot_count(const Shot *shot)
{
    return shot->drawings->len;
}

Drawing *shot_current_drawing(const Shot *shot)
{
    return g_ptr_array_index(shot->drawings, shot->current);
}

Drawing *shot_previous_drawing(const Shot *shot)
{
    if (shot->current == 0)
        return NULL;
    return g_ptr_array_index(shot->drawings, shot->current - 1);
}

Drawing *shot_next_drawing(const Shot *shot)
{
    if (shot->current + 1 >= shot_count(shot))
        return NULL;
    return g_ptr_array_index(shot->drawings, shot->current + 1);
}

static void record_edit(Shot *shot, EditKind kind, guint drawing)
{
    Edit edit = { kind, drawing, ++shot->last_edit_id, NULL };

    g_array_set_size(shot->redo_stack, 0);
    g_array_append_val(shot->undo_stack, edit);
}

Drawing *shot_add_drawing(Shot *shot)
{
    Drawing *drawing = drawing_new();
    g_ptr_array_insert(shot->drawings, (gint)shot->current + 1, drawing);
    shot->current++;
    record_edit(shot, EDIT_ADD_DRAWING, shot->current);
    return drawing;
}

Stroke *shot_begin_stroke(Shot *shot, double x, double y)
{
    Stroke *stroke = drawing_begin_stroke(shot_current_drawing(shot), x, y);
    record_edit(shot, EDIT_ADD_STROKE, shot->current);
    return stroke;
}

gboolean shot_can_undo(const Shot *shot)
{
    return shot->undo_stack->len > 0;
}

gboolean shot_can_redo(const Shot *shot)
{
    return shot->redo_stack->len > 0;
}

/* Edits are undone newest first, so an added stroke is always the last one on
 * its drawing and an added drawing is still at the index it was added at. */
gboolean shot_undo(Shot *shot)
{
    if (!shot_can_undo(shot))
        return FALSE;

    Edit edit = g_array_index(shot->undo_stack, Edit, shot->undo_stack->len - 1);
    g_array_set_size(shot->undo_stack, shot->undo_stack->len - 1);

    if (edit.kind == EDIT_ADD_STROKE) {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        edit.removed = g_ptr_array_steal_index(drawing->strokes, drawing->strokes->len - 1);
        shot->current = edit.drawing;
    } else {
        edit.removed = g_ptr_array_steal_index(shot->drawings, edit.drawing);
        shot->current = edit.drawing - 1; /* the drawing it was added after */
    }
    g_array_append_val(shot->redo_stack, edit);
    return TRUE;
}

gboolean shot_redo(Shot *shot)
{
    if (!shot_can_redo(shot))
        return FALSE;

    Edit edit = g_array_index(shot->redo_stack, Edit, shot->redo_stack->len - 1);
    /* Take ownership back before shrinking, so the clear func doesn't free it. */
    g_array_index(shot->redo_stack, Edit, shot->redo_stack->len - 1).removed = NULL;
    g_array_set_size(shot->redo_stack, shot->redo_stack->len - 1);

    if (edit.kind == EDIT_ADD_STROKE) {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        g_ptr_array_add(drawing->strokes, edit.removed);
    } else {
        g_ptr_array_insert(shot->drawings, (gint)edit.drawing, edit.removed);
    }
    shot->current = edit.drawing;
    edit.removed = NULL;
    g_array_append_val(shot->undo_stack, edit);
    return TRUE;
}

guint64 shot_edit_state(const Shot *shot)
{
    if (shot->undo_stack->len == 0)
        return 0;
    return g_array_index(shot->undo_stack, Edit, shot->undo_stack->len - 1).id;
}

void shot_forget_history(Shot *shot)
{
    g_array_set_size(shot->undo_stack, 0);
    g_array_set_size(shot->redo_stack, 0);
}

gboolean shot_go_to(Shot *shot, guint index)
{
    if (index >= shot_count(shot) || index == shot->current)
        return FALSE;
    shot->current = index;
    return TRUE;
}

gboolean shot_step(Shot *shot, int delta)
{
    gint64 target = (gint64)shot->current + delta;
    target = CLAMP(target, 0, (gint64)shot_count(shot) - 1);
    return shot_go_to(shot, (guint)target);
}

Stroke *drawing_begin_stroke(Drawing *drawing, double x, double y)
{
    Stroke *stroke = g_new0(Stroke, 1);
    stroke->points = g_array_new(FALSE, FALSE, sizeof(Point));
    stroke_add_point(stroke, x, y);
    g_ptr_array_add(drawing->strokes, stroke);
    return stroke;
}

void stroke_add_point(Stroke *stroke, double x, double y)
{
    Point p = { x, y };
    g_array_append_val(stroke->points, p);
}
