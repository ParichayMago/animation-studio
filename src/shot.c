#include "shot.h"

typedef enum {
    EDIT_ADD_STROKE,
    EDIT_ADD_DRAWING,
    EDIT_DELETE_DRAWING,
    EDIT_SET_FRAME,
    EDIT_INSERT_FRAME,
    EDIT_REMOVE_FRAME,
} EditKind;

typedef struct {
    EditKind kind;
    guint drawing; /* index of the drawing added or deleted, or given the stroke */
    guint64 id;
    /* The stroke or drawing that is out of the shot while it is in this state:
     * what undo took away for an add, what the delete took away for a delete.
     * Owned, and freed if the edit is dropped from history. */
    gpointer removed;
    /* For adding or deleting a drawing: the frames it is on, in order, as a
     * GArray of guint. Owned. */
    GArray *drawing_frames;
    /* For changing frames: which frame, and the drawing involved. For
     * EDIT_SET_FRAME that is the drawing the frame gets back when the edit is
     * next undone or redone, each swapping it with the frame's current one.
     * Otherwise it is the drawing in the frame inserted or removed. */
    guint frame;
    Drawing *frame_drawing;
    /* The edit goes with the one before it: undo and redo take both together. */
    gboolean chain;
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

    if (edit->drawing_frames != NULL)
        g_array_free(edit->drawing_frames, TRUE);
    edit->drawing_frames = NULL;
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
    Drawing *first = drawing_new();

    shot->drawings = g_ptr_array_new_with_free_func(drawing_free);
    g_ptr_array_add(shot->drawings, first);
    shot->frames = g_ptr_array_new();
    for (int i = 0; i < DEFAULT_HOLD; i++)
        g_ptr_array_add(shot->frames, first);
    shot->current = 0;
    shot->frame = 0;
    shot->mark_first = -1;
    shot->mark_last = -1;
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
    g_ptr_array_free(shot->frames, TRUE);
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

static Drawing *frame_drawing(const Shot *shot, guint frame);

/* The nearest drawing other than the current one on a frame before the sheet's,
 * or on the last frame when the sheet is on the blank row. */
static Drawing *drawing_before_frame(const Shot *shot)
{
    const Drawing *current = shot_current_drawing(shot);

    for (guint f = MIN(shot->frame, shot->frames->len); f > 0; f--)
        if (frame_drawing(shot, f - 1) != current)
            return frame_drawing(shot, f - 1);
    return NULL;
}

static Drawing *drawing_after_frame(const Shot *shot)
{
    const Drawing *current = shot_current_drawing(shot);

    for (guint f = shot->frame + 1; f < shot->frames->len; f++)
        if (frame_drawing(shot, f) != current)
            return frame_drawing(shot, f);
    return NULL;
}

Drawing *shot_previous_drawing(const Shot *shot)
{
    if (shot->by_sheet)
        return drawing_before_frame(shot);
    if (shot->current == 0)
        return NULL;
    return g_ptr_array_index(shot->drawings, shot->current - 1);
}

Drawing *shot_next_drawing(const Shot *shot)
{
    if (shot->by_sheet)
        return drawing_after_frame(shot);
    if (shot->current + 1 >= shot_count(shot))
        return NULL;
    return g_ptr_array_index(shot->drawings, shot->current + 1);
}

static guint drawing_index(const Shot *shot, const Drawing *drawing)
{
    guint index = 0;

    g_ptr_array_find(shot->drawings, drawing, &index);
    return index;
}

/* Keeps marks on the frames they were put on as frames come and go. */
static void normalize_marks(Shot *shot)
{
    int count = (int)shot->frames->len;

    if (shot->mark_first >= count)
        shot->mark_first = -1;
    if (shot->mark_last >= count)
        shot->mark_last = count - 1;
    if (shot->mark_first >= 0 && shot->mark_last >= 0 && shot->mark_last < shot->mark_first)
        shot->mark_first = shot->mark_last = -1;
}

static void frames_insert(Shot *shot, guint at, Drawing *drawing)
{
    g_ptr_array_insert(shot->frames, (gint)at, drawing);
    if (shot->mark_first >= (int)at)
        shot->mark_first++;
    if (shot->mark_last >= (int)at)
        shot->mark_last++;
    normalize_marks(shot);
}

static void frames_remove(Shot *shot, guint at)
{
    g_ptr_array_remove_index(shot->frames, at);
    if (shot->mark_first == (int)at && shot->mark_last == (int)at)
        shot->mark_first = shot->mark_last = -1; /* the only marked frame is gone */
    if (shot->mark_first > (int)at)
        shot->mark_first--;
    if (shot->mark_last >= (int)at)
        shot->mark_last--;
    normalize_marks(shot);
}

static Drawing *frame_drawing(const Shot *shot, guint frame)
{
    return g_ptr_array_index(shot->frames, frame);
}

guint shot_run_start(const Shot *shot, guint frame)
{
    while (frame > 0 && frame_drawing(shot, frame - 1) == frame_drawing(shot, frame))
        frame--;
    return frame;
}

guint shot_run_end(const Shot *shot, guint frame)
{
    while (frame + 1 < shot->frames->len && frame_drawing(shot, frame + 1) == frame_drawing(shot, frame))
        frame++;
    return frame + 1;
}

/* Keeps the sheet on a frame showing the current drawing: stays where it is if
 * that already does, otherwise goes to the drawing's first frame. A drawing on
 * no frame leaves the sheet where it was. */
static void follow_current(Shot *shot)
{
    const Drawing *current = shot_current_drawing(shot);

    shot->by_sheet = FALSE;

    if (shot->frame < shot->frames->len && frame_drawing(shot, shot->frame) == current)
        return;
    for (guint f = 0; f < shot->frames->len; f++) {
        if (frame_drawing(shot, f) == current) {
            shot->frame = f;
            return;
        }
    }
    shot->frame = MIN(shot->frame, shot->frames->len);
}

/* Puts the sheet on frame, or on the blank row if frame is past the end, and
 * makes the drawing there current. */
static void land_on_frame(Shot *shot, guint frame)
{
    shot->by_sheet = TRUE;
    shot->frame = MIN(frame, shot->frames->len);
    if (shot->frame < shot->frames->len)
        shot->current = drawing_index(shot, frame_drawing(shot, shot->frame));
}

gboolean shot_select_frame(Shot *shot, guint frame)
{
    guint before_frame = shot->frame;
    guint before_current = shot->current;
    gboolean was_by_sheet = shot->by_sheet;

    if (frame > shot->frames->len)
        return FALSE;
    land_on_frame(shot, frame);
    return shot->frame != before_frame || shot->current != before_current || !was_by_sheet;
}

gboolean shot_mark_first(Shot *shot, guint frame)
{
    if (frame >= shot->frames->len)
        return FALSE;
    shot->mark_first = (int)frame;
    if (shot->mark_last >= 0 && shot->mark_last < shot->mark_first)
        shot->mark_last = -1;
    return TRUE;
}

gboolean shot_mark_last(Shot *shot, guint frame)
{
    if (frame >= shot->frames->len)
        return FALSE;
    shot->mark_last = (int)frame;
    if (shot->mark_first > shot->mark_last)
        shot->mark_first = -1;
    return TRUE;
}

gboolean shot_clear_marks(Shot *shot)
{
    gboolean marked = shot->mark_first >= 0 || shot->mark_last >= 0;

    shot->mark_first = shot->mark_last = -1;
    return marked;
}

gboolean shot_play_range(const Shot *shot, guint *first, guint *last)
{
    if (shot->frames->len == 0)
        return FALSE;
    *first = shot->mark_first >= 0 ? (guint)shot->mark_first : 0;
    *last = shot->mark_last >= 0 ? (guint)shot->mark_last : shot->frames->len - 1;
    return TRUE;
}

void shot_reset_view(Shot *shot)
{
    shot->current = 0;
    shot->frame = 0;
    follow_current(shot);
}

static void record_edit(Shot *shot, Edit edit)
{
    edit.id = ++shot->last_edit_id;
    g_array_set_size(shot->redo_stack, 0);
    g_array_append_val(shot->undo_stack, edit);
}

static GArray *frames_of(const Shot *shot, const Drawing *drawing)
{
    GArray *frames = g_array_new(FALSE, FALSE, sizeof(guint));

    for (guint f = 0; f < shot->frames->len; f++)
        if (frame_drawing(shot, f) == drawing)
            g_array_append_val(frames, f);
    return frames;
}

/* Frames are removed last first, and put back first first, so each index is
 * where the frame was when the edit was made. */
static void remove_frames(Shot *shot, const GArray *frames)
{
    for (guint i = frames->len; i > 0; i--)
        frames_remove(shot, g_array_index(frames, guint, i - 1));
}

static void insert_frames(Shot *shot, const GArray *frames, Drawing *drawing)
{
    for (guint i = 0; i < frames->len; i++)
        frames_insert(shot, g_array_index(frames, guint, i), drawing);
}

Drawing *shot_add_drawing(Shot *shot)
{
    Drawing *drawing = drawing_new();
    guint at = shot->frame < shot->frames->len ? shot_run_end(shot, shot->frame)
                                                : shot->frames->len;
    GArray *frames = g_array_new(FALSE, FALSE, sizeof(guint));

    for (guint i = 0; i < DEFAULT_HOLD; i++) {
        guint f = at + i;
        g_array_append_val(frames, f);
    }
    g_ptr_array_insert(shot->drawings, (gint)shot->current + 1, drawing);
    shot->current++;
    insert_frames(shot, frames, drawing);
    shot->frame = at;
    shot->by_sheet = FALSE;
    record_edit(shot, (Edit){ .kind = EDIT_ADD_DRAWING, .drawing = shot->current,
                              .drawing_frames = frames });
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
    GArray *frames = frames_of(shot, shot_current_drawing(shot));

    remove_frames(shot, frames);
    Drawing *drawing = take_drawing(shot, index);
    follow_current(shot);
    record_edit(shot, (Edit){ .kind = EDIT_DELETE_DRAWING, .drawing = index, .removed = drawing,
                              .drawing_frames = frames });
    return TRUE;
}

static gboolean set_frame_drawing(Shot *shot, guint frame, guint index, gboolean chain)
{
    if (index >= shot_count(shot) || frame > shot->frames->len)
        return FALSE;
    Drawing *drawing = g_ptr_array_index(shot->drawings, index);

    if (frame == shot->frames->len) {
        frames_insert(shot, frame, drawing);
        record_edit(shot, (Edit){ .kind = EDIT_INSERT_FRAME, .frame = frame,
                                  .frame_drawing = drawing, .chain = chain });
    } else {
        Drawing *old = frame_drawing(shot, frame);

        if (old == drawing)
            return FALSE;
        shot->frames->pdata[frame] = drawing;
        record_edit(shot, (Edit){ .kind = EDIT_SET_FRAME, .frame = frame, .frame_drawing = old,
                                  .chain = chain });
    }
    land_on_frame(shot, frame);
    return TRUE;
}

gboolean shot_set_frame_drawing(Shot *shot, guint frame, guint index)
{
    return set_frame_drawing(shot, frame, index, FALSE);
}

gboolean shot_shoot_drawing(Shot *shot, guint frame, guint index, guint frames)
{
    gboolean changed = FALSE;

    for (guint i = 0; i < frames; i++)
        if (set_frame_drawing(shot, frame + i, index, changed))
            changed = TRUE;
    return changed;
}

gboolean shot_hold_more(Shot *shot, guint frame)
{
    if (frame >= shot->frames->len)
        return FALSE;
    Drawing *drawing = frame_drawing(shot, frame);
    guint end = shot_run_end(shot, frame);

    frames_insert(shot, end, drawing);
    record_edit(shot, (Edit){ .kind = EDIT_INSERT_FRAME, .frame = end, .frame_drawing = drawing });
    shot->frame = frame;
    return TRUE;
}

gboolean shot_hold_less(Shot *shot, guint frame)
{
    if (frame >= shot->frames->len)
        return FALSE;
    guint start = shot_run_start(shot, frame);
    guint end = shot_run_end(shot, frame);

    if (end - start < 2)
        return FALSE;
    Drawing *drawing = frame_drawing(shot, frame);
    frames_remove(shot, end - 1);
    record_edit(shot, (Edit){ .kind = EDIT_REMOVE_FRAME, .frame = end - 1,
                              .frame_drawing = drawing });
    shot->frame = MIN(frame, end - 2);
    return TRUE;
}

gboolean shot_delete_frame(Shot *shot, guint frame)
{
    if (frame >= shot->frames->len)
        return FALSE;
    Drawing *drawing = frame_drawing(shot, frame);

    frames_remove(shot, frame);
    record_edit(shot, (Edit){ .kind = EDIT_REMOVE_FRAME, .frame = frame,
                              .frame_drawing = drawing });
    land_on_frame(shot, frame);
    return TRUE;
}

gboolean shot_insert_frame(Shot *shot, guint frame)
{
    if (frame >= shot->frames->len)
        return FALSE;
    Drawing *drawing = frame_drawing(shot, frame);

    frames_insert(shot, frame, drawing);
    record_edit(shot, (Edit){ .kind = EDIT_INSERT_FRAME, .frame = frame,
                              .frame_drawing = drawing });
    land_on_frame(shot, frame);
    return TRUE;
}

Stroke *shot_begin_stroke(Shot *shot, double x, double y)
{
    Stroke *stroke = drawing_begin_stroke(shot_current_drawing(shot), x, y);
    record_edit(shot, (Edit){ .kind = EDIT_ADD_STROKE, .drawing = shot->current });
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
    top->drawing_frames = NULL;
    g_array_set_size(stack, stack->len - 1);
    return edit;
}

static void swap_frame(Shot *shot, Edit *edit)
{
    Drawing *drawing = frame_drawing(shot, edit->frame);

    shot->frames->pdata[edit->frame] = edit->frame_drawing;
    edit->frame_drawing = drawing;
    land_on_frame(shot, edit->frame);
}

static void insert_frame(Shot *shot, const Edit *edit)
{
    frames_insert(shot, edit->frame, edit->frame_drawing);
    land_on_frame(shot, edit->frame);
}

static void remove_frame(Shot *shot, const Edit *edit)
{
    frames_remove(shot, edit->frame);
    land_on_frame(shot, edit->frame);
}

/* Edits are undone newest first, so everything is as it was just after the
 * edit: an added stroke is the last one on its drawing, an added or deleted
 * drawing's index is where it was added or deleted, and frames are where the
 * edit left them. */
static gboolean undo_one(Shot *shot)
{
    Edit edit = pop_edit(shot->undo_stack);

    switch (edit.kind) {
    case EDIT_ADD_STROKE: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        edit.removed = g_ptr_array_steal_index(drawing->strokes, drawing->strokes->len - 1);
        shot->current = edit.drawing;
        follow_current(shot);
        break;
    }
    case EDIT_ADD_DRAWING:
        remove_frames(shot, edit.drawing_frames);
        edit.removed = g_ptr_array_steal_index(shot->drawings, edit.drawing);
        shot->current = edit.drawing - 1; /* the drawing it was added after */
        follow_current(shot);
        break;
    case EDIT_DELETE_DRAWING:
        g_ptr_array_insert(shot->drawings, (gint)edit.drawing, edit.removed);
        insert_frames(shot, edit.drawing_frames, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        follow_current(shot);
        break;
    case EDIT_SET_FRAME:
        swap_frame(shot, &edit);
        break;
    case EDIT_INSERT_FRAME:
        remove_frame(shot, &edit);
        break;
    case EDIT_REMOVE_FRAME:
        insert_frame(shot, &edit);
        break;
    }
    g_array_append_val(shot->redo_stack, edit);
    return edit.chain;
}

gboolean shot_undo(Shot *shot)
{
    if (!shot_can_undo(shot))
        return FALSE;
    while (undo_one(shot) && shot_can_undo(shot))
        ;
    return TRUE;
}

static void redo_one(Shot *shot)
{
    Edit edit = pop_edit(shot->redo_stack);

    switch (edit.kind) {
    case EDIT_ADD_STROKE: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        g_ptr_array_add(drawing->strokes, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        follow_current(shot);
        break;
    }
    case EDIT_ADD_DRAWING:
        g_ptr_array_insert(shot->drawings, (gint)edit.drawing, edit.removed);
        insert_frames(shot, edit.drawing_frames, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        shot->frame = g_array_index(edit.drawing_frames, guint, 0);
        shot->by_sheet = FALSE;
        break;
    case EDIT_DELETE_DRAWING:
        remove_frames(shot, edit.drawing_frames);
        edit.removed = take_drawing(shot, edit.drawing);
        follow_current(shot);
        break;
    case EDIT_SET_FRAME:
        swap_frame(shot, &edit);
        break;
    case EDIT_INSERT_FRAME:
        insert_frame(shot, &edit);
        break;
    case EDIT_REMOVE_FRAME:
        remove_frame(shot, &edit);
        break;
    }
    g_array_append_val(shot->undo_stack, edit);
}

gboolean shot_redo(Shot *shot)
{
    if (!shot_can_redo(shot))
        return FALSE;
    do {
        redo_one(shot);
    } while (shot_can_redo(shot) &&
             g_array_index(shot->redo_stack, Edit, shot->redo_stack->len - 1).chain);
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
    if (index >= shot_count(shot))
        return FALSE;
    if (index == shot->current) {
        gboolean was_by_sheet = shot->by_sheet;

        shot->by_sheet = FALSE;
        return was_by_sheet;
    }
    shot->current = index;
    follow_current(shot);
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
