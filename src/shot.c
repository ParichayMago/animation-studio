#include "shot.h"

typedef enum {
    EDIT_ADD_STROKE,
    EDIT_ADD_DRAWING,
    EDIT_DELETE_DRAWING,
    EDIT_SET_HOLD,
} EditKind;

typedef struct {
    EditKind kind;
    guint drawing; /* index of the drawing added or deleted, or given the stroke */
    guint64 id;
    /* The stroke or drawing that is out of the shot while it is in this state:
     * what undo took away for an add, what the delete took away for a delete.
     * Owned, and freed if the edit is dropped from history. */
    gpointer removed;
    /* For EDIT_SET_HOLD, the hold the drawing gets back when the edit is next
     * undone or redone; each swaps it with the drawing's current hold. */
    guint hold;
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
    drawing->hold = DEFAULT_HOLD;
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
    g_array_set_clear_func(shot->undo_stack, edit_clear);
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

static void record_edit(Shot *shot, EditKind kind, guint drawing, gpointer removed, guint hold)
{
    Edit edit = { kind, drawing, ++shot->last_edit_id, removed, hold };

    g_array_set_size(shot->redo_stack, 0);
    g_array_append_val(shot->undo_stack, edit);
}

Drawing *shot_add_drawing(Shot *shot)
{
    Drawing *drawing = drawing_new();
    g_ptr_array_insert(shot->drawings, (gint)shot->current + 1, drawing);
    shot->current++;
    record_edit(shot, EDIT_ADD_DRAWING, shot->current, NULL, 0);
    return drawing;
}

gboolean shot_can_delete_drawing(const Shot *shot)
{
    return shot_count(shot) > 1;
}

static Drawing *take_drawing(Shot *shot, guint index)
{
    Drawing *drawing = g_ptr_array_steal_index(shot->drawings, index);
    shot->current = MIN(index, shot_count(shot) - 1);
    return drawing;
}

gboolean shot_delete_drawing(Shot *shot)
{
    if (!shot_can_delete_drawing(shot))
        return FALSE;
    guint index = shot->current;
    Drawing *drawing = take_drawing(shot, index);
    record_edit(shot, EDIT_DELETE_DRAWING, index, drawing, 0);
    return TRUE;
}

gboolean shot_set_hold(Shot *shot, guint index, int hold)
{
    if (index >= shot_count(shot))
        return FALSE;
    Drawing *drawing = g_ptr_array_index(shot->drawings, index);
    guint new_hold = (guint)CLAMP(hold, MIN_HOLD, MAX_HOLD);

    if (new_hold == drawing->hold)
        return FALSE;
    record_edit(shot, EDIT_SET_HOLD, index, NULL, drawing->hold);
    drawing->hold = new_hold;
    return TRUE;
}

gboolean shot_adjust_hold(Shot *shot, guint index, int delta)
{
    if (index >= shot_count(shot))
        return FALSE;
    Drawing *drawing = g_ptr_array_index(shot->drawings, index);
    return shot_set_hold(shot, index, (int)drawing->hold + delta);
}

Stroke *shot_begin_stroke(Shot *shot, double x, double y)
{
    Stroke *stroke = drawing_begin_stroke(shot_current_drawing(shot), x, y);
    record_edit(shot, EDIT_ADD_STROKE, shot->current, NULL, 0);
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

/* Removes the newest edit from stack and returns it, taking ownership of what
 * it holds so shrinking the stack doesn't free it. */
static Edit pop_edit(GArray *stack)
{
    Edit *top = &g_array_index(stack, Edit, stack->len - 1);
    Edit edit = *top;
    top->removed = NULL;
    g_array_set_size(stack, stack->len - 1);
    return edit;
}

static void swap_hold(Shot *shot, Edit *edit)
{
    Drawing *drawing = g_ptr_array_index(shot->drawings, edit->drawing);
    guint hold = drawing->hold;

    drawing->hold = edit->hold;
    edit->hold = hold;
    shot->current = edit->drawing;
}

/* Edits are undone newest first, so everything is as it was just after the
 * edit: an added stroke is the last one on its drawing, and an added or
 * deleted drawing's index is where it was added or deleted. */
gboolean shot_undo(Shot *shot)
{
    if (!shot_can_undo(shot))
        return FALSE;

    Edit edit = pop_edit(shot->undo_stack);

    switch (edit.kind) {
    case EDIT_ADD_STROKE: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        edit.removed = g_ptr_array_steal_index(drawing->strokes, drawing->strokes->len - 1);
        shot->current = edit.drawing;
        break;
    }
    case EDIT_ADD_DRAWING:
        edit.removed = g_ptr_array_steal_index(shot->drawings, edit.drawing);
        shot->current = edit.drawing - 1; /* the drawing it was added after */
        break;
    case EDIT_DELETE_DRAWING:
        g_ptr_array_insert(shot->drawings, (gint)edit.drawing, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        break;
    case EDIT_SET_HOLD:
        swap_hold(shot, &edit);
        break;
    }
    g_array_append_val(shot->redo_stack, edit);
    return TRUE;
}

gboolean shot_redo(Shot *shot)
{
    if (!shot_can_redo(shot))
        return FALSE;

    Edit edit = pop_edit(shot->redo_stack);

    switch (edit.kind) {
    case EDIT_ADD_STROKE: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        g_ptr_array_add(drawing->strokes, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        break;
    }
    case EDIT_ADD_DRAWING:
        g_ptr_array_insert(shot->drawings, (gint)edit.drawing, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        break;
    case EDIT_DELETE_DRAWING:
        edit.removed = take_drawing(shot, edit.drawing);
        break;
    case EDIT_SET_HOLD:
        swap_hold(shot, &edit);
        break;
    }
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
