#include "shot.h"

#include "fill.h"

#include <math.h>
#include <string.h>

typedef enum {
    EDIT_ADD_STROKE,
    EDIT_ADD_DRAWING,
    EDIT_DELETE_DRAWING,
    EDIT_SET_FRAME,
    EDIT_INSERT_FRAME,
    EDIT_REMOVE_FRAME,
    EDIT_ADD_LEVEL,
    EDIT_DELETE_LEVEL,
    EDIT_SET_BACKGROUND,
    EDIT_SET_SOUND,
    EDIT_SET_SOUND_LABEL,
    EDIT_SET_SOUND_START,
    EDIT_SET_LEVEL_HIDDEN,
    EDIT_SET_LEVEL_LOCKED,
    EDIT_ERASE,
    EDIT_ADD_FILL,
    EDIT_MOVE_LEVEL,
    EDIT_REMOVE_FILL,
    EDIT_SET_CAMERA,
} EditKind;

/* Edits to the shot as a whole rather than to the selected level. */
static gboolean edit_is_shot_wide(EditKind kind)
{
    return kind == EDIT_ADD_LEVEL || kind == EDIT_DELETE_LEVEL || kind == EDIT_SET_BACKGROUND ||
           kind == EDIT_SET_SOUND || kind == EDIT_SET_SOUND_LABEL ||
           kind == EDIT_SET_SOUND_START || kind == EDIT_SET_LEVEL_HIDDEN || kind == EDIT_SET_LEVEL_LOCKED ||
           kind == EDIT_MOVE_LEVEL || kind == EDIT_SET_CAMERA;
}

typedef struct {
    EditKind kind;
    /* The level the edit is to; for adding or deleting a level, the index of
     * the level added or deleted; for moving one, the index it moved from. */
    guint level;
    guint moved_to; /* for moving a level, the index it moved to */
    guint fill_index; /* for removing a fill, its place among the drawing's fills */
    guint drawing; /* index of the drawing added or deleted, or given the stroke */
    /* For setting or removing a camera position on `frame`: the position the frame
     * gets back when the edit is next undone or redone, each swapping it with the
     * shot's, as key if key_present, or none if not. */
    CameraKey key;
    gboolean key_present;
    guint64 id;
    /* The stroke, drawing or level that is out of the shot while it is in this
     * state: what undo took away for an add, what the delete took away for a
     * delete. For EDIT_ERASE, the drawing's strokes (a GPtrArray) as they are not
     * in the drawing right now, swapped in and out by undo and redo. Owned, and freed if the edit is dropped from history. */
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

static void loop_free(gpointer data)
{
    g_array_free(data, TRUE);
}

Fill *fill_new(guint32 rgb)
{
    Fill *fill = g_new0(Fill, 1);

    fill->rgb = rgb;
    fill->loops = g_ptr_array_new_with_free_func(loop_free);
    return fill;
}

void fill_free(gpointer data)
{
    Fill *fill = data;

    g_ptr_array_free(fill->loops, TRUE);
    g_free(fill);
}

static Drawing *drawing_new(void)
{
    Drawing *drawing = g_new0(Drawing, 1);
    drawing->strokes = g_ptr_array_new_with_free_func(stroke_free);
    drawing->fills = g_ptr_array_new_with_free_func(fill_free);
    return drawing;
}

static void drawing_free(gpointer data)
{
    Drawing *drawing = data;
    g_ptr_array_free(drawing->strokes, TRUE);
    g_ptr_array_free(drawing->fills, TRUE);
    g_free(drawing);
}

static Level *level_new(guint frames)
{
    Level *level = g_new0(Level, 1);
    Drawing *first = drawing_new();

    level->drawings = g_ptr_array_new_with_free_func(drawing_free);
    g_ptr_array_add(level->drawings, first);
    level->frames = g_ptr_array_new();
    for (guint i = 0; i < frames; i++)
        g_ptr_array_add(level->frames, first);
    return level;
}

static void level_free(gpointer data)
{
    Level *level = data;
    g_ptr_array_free(level->frames, TRUE);
    g_ptr_array_free(level->drawings, TRUE);
    g_free(level);
}

static void sound_label_clear(gpointer data)
{
    g_free(((SoundLabel *)data)->text);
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
    else if (edit->kind == EDIT_ERASE)
        g_ptr_array_free(edit->removed, TRUE);
    else if (edit->kind == EDIT_ADD_FILL || edit->kind == EDIT_REMOVE_FILL)
        fill_free(edit->removed);
    else if (edit->kind == EDIT_ADD_LEVEL || edit->kind == EDIT_DELETE_LEVEL)
        level_free(edit->removed);
    else if (edit->kind == EDIT_SET_BACKGROUND || edit->kind == EDIT_SET_SOUND ||
             edit->kind == EDIT_SET_SOUND_LABEL)
        g_free(edit->removed);
    else
        drawing_free(edit->removed);
    edit->removed = NULL;
}

/* Points the shot's view of the selected level at the level at index. */
static void view_level(Shot *shot, guint index)
{
    Level *level = g_ptr_array_index(shot->levels, index);

    shot->level = index;
    shot->drawings = level->drawings;
    shot->frames = level->frames;
    shot->current = level->current;
}

/* Keeps the current drawing with the selected level while it is out of view. */
static void save_view(Shot *shot)
{
    ((Level *)g_ptr_array_index(shot->levels, shot->level))->current = shot->current;
}

static void select_level(Shot *shot, guint index)
{
    if (index == shot->level)
        return;
    save_view(shot);
    view_level(shot, index);
}

double camera_height(const Camera *camera)
{
    return camera->width * PAPER_HEIGHT / PAPER_WIDTH;
}

Camera camera_whole_paper(void)
{
    return (Camera){ 0, 0, PAPER_WIDTH };
}

Camera camera_clamp(Camera camera)
{
    if (!isfinite(camera.x) || !isfinite(camera.y) || !isfinite(camera.width))
        return camera_whole_paper();
    camera.width = CLAMP(camera.width, CAMERA_MIN_WIDTH, PAPER_WIDTH);
    camera.x = CLAMP(camera.x, 0, PAPER_WIDTH - camera.width);
    camera.y = CLAMP(camera.y, 0, PAPER_HEIGHT - camera_height(&camera));
    return camera;
}

gboolean camera_equal(const Camera *a, const Camera *b)
{
    return a->x == b->x && a->y == b->y && a->width == b->width;
}

Camera camera_between(const Camera *a, const Camera *b, double t)
{
    Camera between = { a->x + (b->x - a->x) * t, a->y + (b->y - a->y) * t,
                       a->width + (b->width - a->width) * t };

    return camera_clamp(between);
}

double camera_ease(double t)
{
    t = CLAMP(t, 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

Shot *shot_new(void)
{
    Shot *shot = g_new0(Shot, 1);

    shot->levels = g_ptr_array_new_with_free_func(level_free);
    g_ptr_array_add(shot->levels, level_new(DEFAULT_HOLD));
    view_level(shot, 0);
    shot->frame = 0;
    shot->camera_keys = g_array_new(FALSE, FALSE, sizeof(CameraKey));
    shot->sound_labels = g_array_new(FALSE, FALSE, sizeof(SoundLabel));
    g_array_set_clear_func(shot->sound_labels, sound_label_clear);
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
    g_ptr_array_free(shot->levels, TRUE);
    g_free(shot->background);
    g_free(shot->sound);
    g_array_free(shot->camera_keys, TRUE);
    g_array_free(shot->sound_labels, TRUE);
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

guint shot_level_count(const Shot *shot)
{
    return shot->levels->len;
}

guint shot_frame_count(const Shot *shot)
{
    guint count = 0;

    for (guint i = 0; i < shot->levels->len; i++)
        count = MAX(count, ((const Level *)g_ptr_array_index(shot->levels, i))->frames->len);
    return count;
}

Drawing *shot_level_drawing_at(const Shot *shot, guint level, guint frame)
{
    if (level >= shot->levels->len)
        return NULL;
    const Level *l = g_ptr_array_index(shot->levels, level);

    return frame < l->frames->len ? g_ptr_array_index(l->frames, frame) : NULL;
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
    int count = (int)shot_frame_count(shot);

    if (shot->mark_first >= count)
        shot->mark_first = -1;
    if (shot->mark_last >= count)
        shot->mark_last = count - 1;
    if (shot->mark_first >= 0 && shot->mark_last >= 0 && shot->mark_last < shot->mark_first)
        shot->mark_first = shot->mark_last = -1;
}

/* Marks follow the frames of the selected level's column that edits move; a mark
 * on a row past the column's end isn't on one of them and stays put. */
static void frames_insert(Shot *shot, guint at, Drawing *drawing)
{
    int old_len = (int)shot->frames->len;

    g_ptr_array_insert(shot->frames, (gint)at, drawing);
    if (shot->mark_first >= (int)at && shot->mark_first < old_len)
        shot->mark_first++;
    if (shot->mark_last >= (int)at && shot->mark_last < old_len)
        shot->mark_last++;
    normalize_marks(shot);
}

static void frames_remove(Shot *shot, guint at)
{
    int old_len = (int)shot->frames->len;

    g_ptr_array_remove_index(shot->frames, at);
    if (shot->mark_first == (int)at && shot->mark_last == (int)at)
        shot->mark_first = shot->mark_last = -1; /* the only marked frame is gone */
    if (shot->mark_first > (int)at && shot->mark_first < old_len)
        shot->mark_first--;
    if (shot->mark_last >= (int)at && shot->mark_last < old_len)
        shot->mark_last--;
    normalize_marks(shot);
}

static Drawing *frame_drawing(const Shot *shot, guint frame)
{
    return g_ptr_array_index(shot->frames, frame);
}

guint shot_level_run_start(const Shot *shot, guint level, guint frame)
{
    if (level >= shot->levels->len)
        return frame;
    const Level *l = g_ptr_array_index(shot->levels, level);

    if (frame >= l->frames->len)
        return frame;
    while (frame > 0 && g_ptr_array_index(l->frames, frame - 1) == g_ptr_array_index(l->frames, frame))
        frame--;
    return frame;
}

guint shot_level_run_end(const Shot *shot, guint level, guint frame)
{
    if (level >= shot->levels->len)
        return frame + 1;
    const Level *l = g_ptr_array_index(shot->levels, level);

    if (frame >= l->frames->len)
        return frame + 1;
    while (frame + 1 < l->frames->len &&
           g_ptr_array_index(l->frames, frame + 1) == g_ptr_array_index(l->frames, frame))
        frame++;
    return frame + 1;
}

guint shot_run_start(const Shot *shot, guint frame)
{
    return shot_level_run_start(shot, shot->level, frame);
}

guint shot_run_end(const Shot *shot, guint frame)
{
    return shot_level_run_end(shot, shot->level, frame);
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
    shot->frame = MIN(shot->frame, shot_frame_count(shot));
}

/* Puts the sheet on frame, or on the blank row if frame is past the end, and
 * makes the drawing there current, if the selected level has one there. */
static void land_on_frame(Shot *shot, guint frame)
{
    shot->by_sheet = TRUE;
    shot->frame = MIN(frame, shot_frame_count(shot));
    if (shot->frame < shot->frames->len)
        shot->current = drawing_index(shot, frame_drawing(shot, shot->frame));
}

gboolean shot_select_frame(Shot *shot, guint frame)
{
    guint before_frame = shot->frame;
    guint before_current = shot->current;
    gboolean was_by_sheet = shot->by_sheet;

    if (frame > shot_frame_count(shot))
        return FALSE;
    land_on_frame(shot, frame);
    return shot->frame != before_frame || shot->current != before_current || !was_by_sheet;
}

gboolean shot_select_level(Shot *shot, guint level)
{
    if (level >= shot->levels->len || level == shot->level)
        return FALSE;
    select_level(shot, level);
    if (shot->frame < shot->frames->len)
        shot->current = drawing_index(shot, frame_drawing(shot, shot->frame));
    return TRUE;
}

gboolean shot_mark_first(Shot *shot, guint frame)
{
    if (frame >= shot_frame_count(shot))
        return FALSE;
    shot->mark_first = (int)frame;
    if (shot->mark_last >= 0 && shot->mark_last < shot->mark_first)
        shot->mark_last = -1;
    return TRUE;
}

gboolean shot_mark_last(Shot *shot, guint frame)
{
    if (frame >= shot_frame_count(shot))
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

/* The frames between the marks, within the first `count` frames. */
static gboolean range_within(const Shot *shot, guint count, guint *first, guint *last)
{
    if (count == 0)
        return FALSE;
    *first = shot->mark_first >= 0 ? (guint)shot->mark_first : 0;
    *last = shot->mark_last >= 0 ? MIN((guint)shot->mark_last, count - 1) : count - 1;
    return *first <= *last;
}

gboolean shot_mark_range(const Shot *shot, guint *first, guint *last)
{
    return range_within(shot, shot_frame_count(shot), first, last);
}

gboolean shot_play_range(const Shot *shot, guint *first, guint *last)
{
    guint count = 0;
    gboolean any_shown = FALSE;

    for (guint i = 0; i < shot->levels->len; i++) {
        const Level *level = g_ptr_array_index(shot->levels, i);

        if (!level->hidden) {
            any_shown = TRUE;
            count = MAX(count, level->frames->len);
        }
    }
    if (!any_shown)
        count = shot_frame_count(shot);
    return range_within(shot, count, first, last);
}

void shot_reset_view(Shot *shot)
{
    for (guint i = 0; i < shot->levels->len; i++)
        ((Level *)g_ptr_array_index(shot->levels, i))->current = 0;
    view_level(shot, 0);
    shot->frame = 0;
    follow_current(shot);
}

static void record_edit(Shot *shot, Edit edit)
{
    if (!edit_is_shot_wide(edit.kind))
        edit.level = shot->level;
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

gboolean shot_is_locked(const Shot *shot)
{
    return ((const Level *)g_ptr_array_index(shot->levels, shot->level))->locked;
}

Drawing *shot_add_drawing(Shot *shot)
{
    if (shot_is_locked(shot))
        return NULL;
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
    return shot_count(shot) > 1 && !shot_is_locked(shot);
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

/* The selected level's current drawing is the one shot on the sheet's row, if
 * its column reaches that far. */
static void follow_row(Shot *shot)
{
    if (shot->frame < shot->frames->len)
        shot->current = drawing_index(shot, frame_drawing(shot, shot->frame));
}

/* Takes the level at index out of the shot and selects the one at `after` once
 * it has gone (or the last, if there is none there). */
static Level *take_level(Shot *shot, guint index, guint after)
{
    save_view(shot);
    Level *level = g_ptr_array_steal_index(shot->levels, index);

    view_level(shot, MIN(after, shot->levels->len - 1));
    shot->frame = MIN(shot->frame, shot_frame_count(shot));
    normalize_marks(shot);
    follow_row(shot);
    return level;
}

/* Puts level in at index and selects it. */
static void put_level(Shot *shot, guint index, Level *level)
{
    save_view(shot);
    g_ptr_array_insert(shot->levels, (gint)index, level);
    view_level(shot, index);
    follow_row(shot);
}

/* Moves the level at from to index to, keeping it selected, on the same row of
 * the sheet. */
static void move_level(Shot *shot, guint from, guint to)
{
    save_view(shot);
    Level *level = g_ptr_array_steal_index(shot->levels, from);

    g_ptr_array_insert(shot->levels, (gint)to, level);
    view_level(shot, to);
    follow_row(shot);
}

gboolean shot_can_move_level(const Shot *shot, int delta)
{
    gint64 to = (gint64)shot->level + delta;

    return delta != 0 && to >= 0 && to < (gint64)shot->levels->len;
}

gboolean shot_move_level(Shot *shot, int delta)
{
    if (!shot_can_move_level(shot, delta))
        return FALSE;
    guint from = shot->level;
    guint to = (guint)((gint64)from + delta);

    move_level(shot, from, to);
    record_edit(shot, (Edit){ .kind = EDIT_MOVE_LEVEL, .level = from, .moved_to = to });
    return TRUE;
}

Level *shot_add_level(Shot *shot)
{
    guint frames = shot_frame_count(shot);
    Level *level = level_new(frames > 0 ? frames : DEFAULT_HOLD);
    guint index = shot->level + 1;

    put_level(shot, index, level);
    record_edit(shot, (Edit){ .kind = EDIT_ADD_LEVEL, .level = index });
    return level;
}

gboolean shot_set_background(Shot *shot, const char *path)
{
    if (path != NULL && (path[0] == '\0' || strpbrk(path, "\r\n") != NULL))
        return FALSE;
    if (g_strcmp0(path, shot->background) == 0)
        return FALSE;
    char *old = shot->background;

    shot->background = g_strdup(path);
    record_edit(shot, (Edit){ .kind = EDIT_SET_BACKGROUND, .removed = old });
    return TRUE;
}

/* Moves every label on by delta frames, which the caller has made sure leaves none before
 * the first row. */
static void shift_sound_labels(Shot *shot, gint64 delta)
{
    for (guint i = 0; i < shot->sound_labels->len; i++) {
        SoundLabel *label = &g_array_index(shot->sound_labels, SoundLabel, i);

        label->frame = (guint)((gint64)label->frame + delta);
    }
}

gboolean shot_set_sound(Shot *shot, const char *path)
{
    if (path != NULL && (path[0] == '\0' || strpbrk(path, "\r\n") != NULL))
        return FALSE;
    if (g_strcmp0(path, shot->sound) == 0)
        return FALSE;
    char *old = shot->sound;
    guint old_start = shot->sound_start;

    shot->sound = g_strdup(path);
    if (path == NULL)
        shot->sound_start = 0;
    record_edit(shot, (Edit){ .kind = EDIT_SET_SOUND, .removed = old, .frame = old_start });
    return TRUE;
}

gboolean shot_can_move_sound_to(const Shot *shot, guint frame)
{
    if (shot->sound == NULL || frame >= shot_frame_count(shot))
        return FALSE;
    for (guint i = 0; i < shot->sound_labels->len; i++)
        if ((gint64)g_array_index(shot->sound_labels, SoundLabel, i).frame +
                (gint64)frame - (gint64)shot->sound_start < 0)
            return FALSE;
    return TRUE;
}

gboolean shot_set_sound_start(Shot *shot, guint frame)
{
    if (frame == shot->sound_start || !shot_can_move_sound_to(shot, frame))
        return FALSE;
    record_edit(shot, (Edit){ .kind = EDIT_SET_SOUND_START, .frame = shot->sound_start });
    shift_sound_labels(shot, (gint64)frame - (gint64)shot->sound_start);
    shot->sound_start = frame;
    return TRUE;
}

gboolean shot_sound_label_valid(const char *text)
{
    if (text == NULL || text[0] == '\0' || !g_utf8_validate(text, -1, NULL) ||
        g_utf8_strlen(text, -1) > SOUND_LABEL_MAX_CHARS)
        return FALSE;
    for (const char *p = text; *p != '\0'; p = g_utf8_next_char(p))
        if (g_unichar_iscntrl(g_utf8_get_char(p)))
            return FALSE;
    return !g_unichar_isspace(g_utf8_get_char(text)) &&
           !g_unichar_isspace(g_utf8_get_char(g_utf8_prev_char(text + strlen(text))));
}

/* The index of the first label on frame or after it: where the label on frame is, if
 * there is one, or would go. */
static guint sound_label_index(const Shot *shot, guint frame)
{
    guint i = 0;

    while (i < shot->sound_labels->len &&
           g_array_index(shot->sound_labels, SoundLabel, i).frame < frame)
        i++;
    return i;
}

const char *shot_sound_label_at(const Shot *shot, guint frame)
{
    guint i = sound_label_index(shot, frame);

    if (i < shot->sound_labels->len && g_array_index(shot->sound_labels, SoundLabel, i).frame == frame)
        return g_array_index(shot->sound_labels, SoundLabel, i).text;
    return NULL;
}

/* Puts text, which the shot takes, on frame (or with NULL takes the label off) and
 * returns the label that was there, for the caller to free, or NULL. */
static char *put_sound_label(Shot *shot, guint frame, char *text)
{
    guint i = sound_label_index(shot, frame);
    gboolean had = i < shot->sound_labels->len &&
                   g_array_index(shot->sound_labels, SoundLabel, i).frame == frame;
    char *old = NULL;

    if (had) {
        SoundLabel *label = &g_array_index(shot->sound_labels, SoundLabel, i);

        old = label->text;
        if (text != NULL) {
            label->text = text;
        } else {
            label->text = NULL;
            g_array_remove_index(shot->sound_labels, i);
        }
    } else if (text != NULL) {
        SoundLabel label = { frame, text };

        g_array_insert_val(shot->sound_labels, i, label);
    }
    return old;
}

gboolean shot_set_sound_label(Shot *shot, guint frame, const char *text)
{
    char *clean = text != NULL ? g_strstrip(g_strdup(text)) : NULL;

    if (frame >= shot_frame_count(shot) ||
        (clean != NULL && clean[0] != '\0' && !shot_sound_label_valid(clean))) {
        g_free(clean);
        return FALSE;
    }
    if (clean != NULL && clean[0] == '\0')
        g_clear_pointer(&clean, g_free);
    if (g_strcmp0(clean, shot_sound_label_at(shot, frame)) == 0) {
        g_free(clean);
        return FALSE;
    }
    char *old = put_sound_label(shot, frame, clean);

    record_edit(shot, (Edit){ .kind = EDIT_SET_SOUND_LABEL, .frame = frame, .removed = old });
    return TRUE;
}

/* The index of the first key on frame or after it: where a key on frame is, if
 * there is one, or would go. */
static guint camera_key_index(const Shot *shot, guint frame)
{
    guint i = 0;

    while (i < shot->camera_keys->len && g_array_index(shot->camera_keys, CameraKey, i).frame < frame)
        i++;
    return i;
}

const CameraKey *shot_camera_key_at(const Shot *shot, guint frame)
{
    guint i = camera_key_index(shot, frame);

    if (i < shot->camera_keys->len && g_array_index(shot->camera_keys, CameraKey, i).frame == frame)
        return &g_array_index(shot->camera_keys, CameraKey, i);
    return NULL;
}

guint shot_camera_key_count(const Shot *shot)
{
    guint frames = shot_frame_count(shot);
    guint count = 0;

    while (count < shot->camera_keys->len &&
           g_array_index(shot->camera_keys, CameraKey, count).frame < frames)
        count++;
    return count;
}

/* How fast one part of the camera's field (the x, the y or the width) is changing
 * as it goes through key k of the first n, in paper units a frame: none at the
 * ends of the sequence or at a stop, and at a passing position a speed that keeps it
 * going the way it was and never makes it overshoot either neighbour (the monotone
 * cubic interpolation of Fritsch and Butland), or none if it turns round there. */
static double camera_speed(const Shot *shot, guint n, guint k, double part(const Camera *))
{
    const GArray *keys = shot->camera_keys;
    const CameraKey *key = &g_array_index(keys, CameraKey, k);

    if (k == 0 || k + 1 >= n || !key->passing)
        return 0;
    const CameraKey *before = &g_array_index(keys, CameraKey, k - 1);
    const CameraKey *after = &g_array_index(keys, CameraKey, k + 1);
    double h_before = key->frame - before->frame;
    double h_after = after->frame - key->frame;
    double slope_before = (part(&key->camera) - part(&before->camera)) / h_before;
    double slope_after = (part(&after->camera) - part(&key->camera)) / h_after;

    if (slope_before * slope_after <= 0)
        return 0;
    double w1 = 2 * h_after + h_before;
    double w2 = h_after + 2 * h_before;

    return (w1 + w2) / (w1 / slope_before + w2 / slope_after);
}

static double part_x(const Camera *c) { return c->x; }
static double part_y(const Camera *c) { return c->y; }
static double part_width(const Camera *c) { return c->width; }

/* One part of the field a fraction t of the way from key k - 1 to key k (of the
 * first n), along the cubic that leaves the one at its speed and arrives at the
 * other at its. */
static double camera_part_between(const Shot *shot, guint n, guint k, double t,
                                  double part(const Camera *))
{
    const CameraKey *from = &g_array_index(shot->camera_keys, CameraKey, k - 1);
    const CameraKey *to = &g_array_index(shot->camera_keys, CameraKey, k);
    double frames = to->frame - from->frame;
    double m0 = camera_speed(shot, n, k - 1, part) * frames;
    double m1 = camera_speed(shot, n, k, part) * frames;
    double t2 = t * t;
    double t3 = t2 * t;

    return (2 * t3 - 3 * t2 + 1) * part(&from->camera) + (t3 - 2 * t2 + t) * m0 +
           (3 * t2 - 2 * t3) * part(&to->camera) + (t3 - t2) * m1;
}

Camera shot_camera_at(const Shot *shot, guint frame)
{
    guint n = shot_camera_key_count(shot);
    guint after = camera_key_index(shot, frame);

    if (n == 0)
        return camera_whole_paper();
    if (after >= n)
        return g_array_index(shot->camera_keys, CameraKey, n - 1).camera;
    if (g_array_index(shot->camera_keys, CameraKey, after).frame == frame || after == 0)
        return g_array_index(shot->camera_keys, CameraKey, after).camera;

    const CameraKey *from = &g_array_index(shot->camera_keys, CameraKey, after - 1);
    const CameraKey *to = &g_array_index(shot->camera_keys, CameraKey, after);
    double t = (double)(frame - from->frame) / (double)(to->frame - from->frame);

    if (camera_speed(shot, n, after - 1, part_x) == 0 && camera_speed(shot, n, after, part_x) == 0 &&
        camera_speed(shot, n, after - 1, part_y) == 0 && camera_speed(shot, n, after, part_y) == 0 &&
        camera_speed(shot, n, after - 1, part_width) == 0 &&
        camera_speed(shot, n, after, part_width) == 0)
        return camera_between(&from->camera, &to->camera, camera_ease(t));

    Camera camera = { camera_part_between(shot, n, after, t, part_x),
                      camera_part_between(shot, n, after, t, part_y),
                      camera_part_between(shot, n, after, t, part_width) };

    return camera_clamp(camera);
}

gboolean shot_next_camera_key(const Shot *shot, guint frame, guint *found)
{
    guint frames = shot_frame_count(shot);

    for (guint i = 0; i < shot->camera_keys->len; i++) {
        guint key = g_array_index(shot->camera_keys, CameraKey, i).frame;

        if (key > frame && key < frames) {
            *found = key;
            return TRUE;
        }
    }
    return FALSE;
}

gboolean shot_previous_camera_key(const Shot *shot, guint frame, guint *found)
{
    guint frames = shot_frame_count(shot);

    for (guint i = shot->camera_keys->len; i > 0; i--) {
        guint key = g_array_index(shot->camera_keys, CameraKey, i - 1).frame;

        if (key < frame && key < frames) {
            *found = key;
            return TRUE;
        }
    }
    return FALSE;
}

void shot_begin_camera(Shot *shot)
{
    shot->camera_id = 0;
}

/* Gives frame the position key (whose frame is ignored), or with present FALSE
 * none, and returns whether it had one, and what, so the edit can put it back. */
static gboolean put_camera_key(Shot *shot, guint frame, gboolean present, CameraKey key,
                               CameraKey *old)
{
    guint i = camera_key_index(shot, frame);
    gboolean had = i < shot->camera_keys->len &&
                   g_array_index(shot->camera_keys, CameraKey, i).frame == frame;

    *old = (CameraKey){ frame, camera_whole_paper(), FALSE };
    if (had)
        *old = g_array_index(shot->camera_keys, CameraKey, i);
    key.frame = frame;
    if (had && present)
        g_array_index(shot->camera_keys, CameraKey, i) = key;
    else if (had)
        g_array_remove_index(shot->camera_keys, i);
    else if (present)
        g_array_insert_val(shot->camera_keys, i, key);
    return had;
}

/* Changes the position on frame to key, as one edit: a new one, or with dragging a
 * part of the drag's edit if the last one was. Nothing if key is what is there. */
static gboolean change_camera_key(Shot *shot, guint frame, CameraKey key, gboolean dragging)
{
    const CameraKey *had = shot_camera_key_at(shot, frame);

    if (had != NULL && camera_equal(&had->camera, &key.camera) && had->passing == key.passing)
        return FALSE;

    gboolean continues = dragging && shot->undo_stack->len > 0 && shot->camera_id != 0 &&
                         shot_edit_state(shot) == shot->camera_id && shot->camera_frame == frame;
    CameraKey old;

    if (!continues) {
        record_edit(shot, (Edit){ .kind = EDIT_SET_CAMERA, .frame = frame,
                                  .key = had != NULL ? *had : (CameraKey){ frame, camera_whole_paper(), FALSE },
                                  .key_present = had != NULL });
        shot->camera_id = dragging ? shot->last_edit_id : 0;
        shot->camera_frame = frame;
    }
    put_camera_key(shot, frame, TRUE, key, &old);
    return TRUE;
}

static gboolean set_camera(Shot *shot, guint frame, Camera camera, gboolean dragging)
{
    if (frame >= shot_frame_count(shot))
        return FALSE;

    const CameraKey *had = shot_camera_key_at(shot, frame);
    CameraKey key = { frame, camera_clamp(camera), had != NULL && had->passing };

    return change_camera_key(shot, frame, key, dragging);
}

gboolean shot_set_camera(Shot *shot, guint frame, Camera camera)
{
    return set_camera(shot, frame, camera, FALSE);
}

gboolean shot_drag_camera(Shot *shot, guint frame, Camera camera)
{
    return set_camera(shot, frame, camera, TRUE);
}

gboolean shot_set_camera_passing(Shot *shot, guint frame, gboolean passing)
{
    if (frame >= shot_frame_count(shot))
        return FALSE;

    const CameraKey *had = shot_camera_key_at(shot, frame);
    CameraKey key = { frame, had != NULL ? had->camera : shot_camera_at(shot, frame),
                      passing != FALSE };

    return change_camera_key(shot, frame, key, FALSE);
}

gboolean shot_remove_camera_key(Shot *shot, guint frame)
{
    const CameraKey *key = shot_camera_key_at(shot, frame);
    CameraKey old;

    if (key == NULL)
        return FALSE;
    record_edit(shot, (Edit){ .kind = EDIT_SET_CAMERA, .frame = frame, .key = *key,
                              .key_present = TRUE });
    put_camera_key(shot, frame, FALSE, *key, &old);
    return TRUE;
}

gboolean shot_set_level_hidden(Shot *shot, guint level, gboolean hidden)
{
    if (level >= shot->levels->len)
        return FALSE;
    Level *l = g_ptr_array_index(shot->levels, level);

    if (l->hidden == (hidden != FALSE))
        return FALSE;
    l->hidden = hidden != FALSE;
    record_edit(shot, (Edit){ .kind = EDIT_SET_LEVEL_HIDDEN, .level = level });
    return TRUE;
}

gboolean shot_set_level_locked(Shot *shot, guint level, gboolean locked)
{
    if (level >= shot->levels->len)
        return FALSE;
    Level *l = g_ptr_array_index(shot->levels, level);

    if (l->locked == (locked != FALSE))
        return FALSE;
    l->locked = locked != FALSE;
    record_edit(shot, (Edit){ .kind = EDIT_SET_LEVEL_LOCKED, .level = level });
    return TRUE;
}

gboolean shot_can_delete_level(const Shot *shot)
{
    return shot->levels->len > 1 && !shot_is_locked(shot);
}

gboolean shot_delete_level(Shot *shot)
{
    if (!shot_can_delete_level(shot))
        return FALSE;
    guint index = shot->level;
    Level *level = take_level(shot, index, index);

    record_edit(shot, (Edit){ .kind = EDIT_DELETE_LEVEL, .level = index, .removed = level });
    return TRUE;
}

static gboolean set_frame_drawing(Shot *shot, guint frame, guint index, gboolean chain)
{
    if (shot_is_locked(shot) || index >= shot_count(shot) || frame > shot_frame_count(shot))
        return FALSE;
    Drawing *drawing = g_ptr_array_index(shot->drawings, index);

    if (frame >= shot->frames->len) {
        guint end = shot->frames->len;
        Drawing *hold = end > 0 ? frame_drawing(shot, end - 1) : drawing;

        for (guint at = end; at < frame; at++) {
            frames_insert(shot, at, hold);
            record_edit(shot, (Edit){ .kind = EDIT_INSERT_FRAME, .frame = at,
                                      .frame_drawing = hold, .chain = chain });
            chain = TRUE;
        }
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
    if (shot_is_locked(shot) || frame >= shot->frames->len)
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
    if (shot_is_locked(shot) || frame >= shot->frames->len)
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
    if (shot_is_locked(shot) || frame >= shot->frames->len)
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
    if (shot_is_locked(shot) || frame >= shot->frames->len)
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
    if (shot_is_locked(shot))
        return NULL;
    Stroke *stroke = drawing_begin_stroke(shot_current_drawing(shot), x, y);
    record_edit(shot, (Edit){ .kind = EDIT_ADD_STROKE, .drawing = shot->current });
    return stroke;
}

/* The eraser is a disc of the given radius dragged from c to d: a capsule. */
typedef struct {
    Point c;
    Point d;
    double radius;
    double length; /* of c to d */
    Point along;   /* unit vector from c to d, when length > 0 */
} Eraser;

static double dot(Point a, Point b)
{
    return a.x * b.x + a.y * b.y;
}

static Point minus(Point a, Point b)
{
    return (Point){ a.x - b.x, a.y - b.y };
}

static Point lerp(Point a, Point b, double t)
{
    return (Point){ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
}

static Eraser eraser_new(Point c, Point d, double radius)
{
    Eraser e = { .c = c, .d = d, .radius = radius };
    Point delta = minus(d, c);

    e.length = sqrt(dot(delta, delta));
    if (e.length > 0)
        e.along = (Point){ delta.x / e.length, delta.y / e.length };
    return e;
}

static gboolean eraser_covers(const Eraser *e, Point p)
{
    Point rel = minus(p, e->c);
    double s = e->length > 0 ? CLAMP(dot(rel, e->along), 0, e->length) : 0;
    Point nearest = { e->along.x * s, e->along.y * s };
    Point off = minus(rel, nearest);

    return dot(off, off) <= e->radius * e->radius;
}

/* Narrows the span of t to where f0 + f1 * t is between lo and hi. */
static gboolean clip_linear(double f0, double f1, double lo, double hi, double *t0, double *t1)
{
    if (fabs(f1) < 1e-12)
        return f0 >= lo && f0 <= hi;
    double ta = (lo - f0) / f1;
    double tb = (hi - f0) / f1;

    *t0 = MAX(*t0, MIN(ta, tb));
    *t1 = MIN(*t1, MAX(ta, tb));
    return *t0 <= *t1;
}

/* Where the segment a to b is within the eraser, as a span of t from 0 (at a)
 * to 1 (at b). The capsule is convex, so the span is one stretch: the union of
 * what lies in the rectangle along c to d and in the discs at either end. */
static gboolean eraser_span(const Eraser *e, Point a, Point b, double *from, double *to)
{
    Point ab = minus(b, a);
    gboolean found = FALSE;

    if (e->length > 0) {
        Point rel = minus(a, e->c);
        Point across = { -e->along.y, e->along.x };
        double t0 = 0, t1 = 1;

        if (clip_linear(dot(rel, e->along), dot(ab, e->along), 0, e->length, &t0, &t1) &&
            clip_linear(dot(rel, across), dot(ab, across), -e->radius, e->radius, &t0, &t1)) {
            *from = t0;
            *to = t1;
            found = TRUE;
        }
    }
    for (int end = 0; end < (e->length > 0 ? 2 : 1); end++) {
        Point rel = minus(a, end == 0 ? e->c : e->d);
        double qa = dot(ab, ab);
        double qb = dot(rel, ab);
        double qc = dot(rel, rel) - e->radius * e->radius;
        double disc = qb * qb - qa * qc;

        if (qa < 1e-12 || disc < 0)
            continue;
        double root = sqrt(disc);
        double t0 = MAX((-qb - root) / qa, 0);
        double t1 = MIN((-qb + root) / qa, 1);

        if (t0 > t1)
            continue;
        *from = found ? MIN(*from, t0) : t0;
        *to = found ? MAX(*to, t1) : t1;
        found = TRUE;
    }
    return found;
}

static gboolean stroke_touched(const Stroke *stroke, const Eraser *e)
{
    for (guint i = 0; i < stroke->points->len; i++) {
        Point a = g_array_index(stroke->points, Point, i);
        double t0, t1;

        if (eraser_covers(e, a))
            return TRUE;
        if (i + 1 < stroke->points->len &&
            eraser_span(e, a, g_array_index(stroke->points, Point, i + 1), &t0, &t1))
            return TRUE;
    }
    return FALSE;
}

static void add_piece(GPtrArray *pieces, GArray **points, guint32 rgb)
{
    if ((*points)->len < 2) {
        g_array_free(*points, TRUE);
    } else {
        Stroke *piece = g_new0(Stroke, 1);

        piece->points = *points;
        piece->rgb = rgb;
        g_ptr_array_add(pieces, piece);
    }
    *points = NULL;
}

static GArray *new_piece(Point first)
{
    GArray *points = g_array_new(FALSE, FALSE, sizeof(Point));

    g_array_append_val(points, first);
    return points;
}

/* What is left of a stroke the eraser touches: the stretches of line it didn't
 * rub out, each as a stroke of its own, cut where the eraser's edge crosses the
 * line. Adds them to pieces; there may be none. */
static void stroke_erase(const Stroke *stroke, const Eraser *e, GPtrArray *pieces)
{
    const GArray *pts = stroke->points;
    Point first = g_array_index(pts, Point, 0);
    gboolean a_covered = eraser_covers(e, first);
    GArray *cur = a_covered ? NULL : new_piece(first);

    for (guint i = 0; i + 1 < pts->len; i++) {
        Point a = g_array_index(pts, Point, i);
        Point b = g_array_index(pts, Point, i + 1);
        gboolean b_covered = eraser_covers(e, b);
        double t0 = 0, t1 = 1;
        gboolean cut = eraser_span(e, a, b, &t0, &t1);

        if (a_covered && b_covered) {
            /* all rubbed out */
        } else if (a_covered) {
            cur = new_piece(cut ? lerp(a, b, t1) : b);
            if (cut)
                g_array_append_val(cur, b);
        } else if (b_covered) {
            if (cut) {
                Point edge = lerp(a, b, t0);
                g_array_append_val(cur, edge);
            }
            add_piece(pieces, &cur, stroke->rgb);
        } else if (cut) {
            Point in = lerp(a, b, t0);
            g_array_append_val(cur, in);
            add_piece(pieces, &cur, stroke->rgb);
            cur = new_piece(lerp(a, b, t1));
            g_array_append_val(cur, b);
        } else {
            g_array_append_val(cur, b);
        }
        a_covered = b_covered;
    }
    if (cur != NULL)
        add_piece(pieces, &cur, stroke->rgb);
}

static Stroke *stroke_copy(const Stroke *stroke)
{
    Stroke *copy = g_new0(Stroke, 1);

    copy->rgb = stroke->rgb;
    copy->points = g_array_sized_new(FALSE, FALSE, sizeof(Point), stroke->points->len);
    g_array_append_vals(copy->points, stroke->points->data, stroke->points->len);
    return copy;
}

gboolean shot_begin_erase(Shot *shot)
{
    if (shot_is_locked(shot))
        return FALSE;
    shot->erase_id = 0;
    return TRUE;
}

gboolean shot_erase(Shot *shot, Point from, Point to, double radius)
{
    if (shot_is_locked(shot))
        return FALSE;
    Drawing *drawing = shot_current_drawing(shot);
    Eraser e = eraser_new(from, to, radius);
    gboolean touched = FALSE;

    for (guint i = 0; i < drawing->strokes->len && !touched; i++)
        touched = stroke_touched(g_ptr_array_index(drawing->strokes, i), &e);
    if (!touched)
        return FALSE;

    gboolean continues = shot->undo_stack->len > 0 && shot->erase_id != 0 &&
                         shot_edit_state(shot) == shot->erase_id &&
                         shot->erase_drawing == drawing;

    if (!continues) {
        GPtrArray *before = g_ptr_array_new_with_free_func(stroke_free);

        for (guint i = 0; i < drawing->strokes->len; i++)
            g_ptr_array_add(before, stroke_copy(g_ptr_array_index(drawing->strokes, i)));
        record_edit(shot, (Edit){ .kind = EDIT_ERASE, .drawing = shot->current,
                                  .removed = before });
        shot->erase_id = shot->last_edit_id;
        shot->erase_drawing = drawing;
    }

    GPtrArray *after = g_ptr_array_new_with_free_func(stroke_free);

    for (guint i = 0; i < drawing->strokes->len; i++) {
        Stroke *stroke = g_ptr_array_index(drawing->strokes, i);

        if (stroke_touched(stroke, &e)) {
            GPtrArray *pieces = g_ptr_array_new();

            stroke_erase(stroke, &e, pieces);
            for (guint p = 0; p < pieces->len; p++)
                g_ptr_array_add(after, g_ptr_array_index(pieces, p));
            g_ptr_array_free(pieces, TRUE);
            stroke_free(stroke);
        } else {
            g_ptr_array_add(after, stroke);
        }
    }
    g_ptr_array_set_free_func(drawing->strokes, NULL);
    g_ptr_array_free(drawing->strokes, TRUE);
    drawing->strokes = after;
    return TRUE;
}

gboolean shot_fill(Shot *shot, Point seed, guint32 rgb, double gap)
{
    if (shot_is_locked(shot))
        return FALSE;
    Fill *fill = fill_trace(shot_current_drawing(shot), seed, rgb, gap);

    if (fill == NULL)
        return FALSE;
    g_ptr_array_add(shot_current_drawing(shot)->fills, fill);
    record_edit(shot, (Edit){ .kind = EDIT_ADD_FILL, .drawing = shot->current });
    return TRUE;
}

/* Whether the fill paints the point, by the even-odd rule it is painted with. */
static gboolean fill_paints_point(const Fill *fill, Point at)
{
    gboolean inside = FALSE;

    for (guint l = 0; l < fill->loops->len; l++) {
        const GArray *loop = g_ptr_array_index(fill->loops, l);

        for (guint i = 0, j = loop->len - 1; i < loop->len; j = i++) {
            Point a = g_array_index(loop, Point, i);
            Point b = g_array_index(loop, Point, j);

            if ((a.y > at.y) != (b.y > at.y) &&
                at.x < (b.x - a.x) * (at.y - a.y) / (b.y - a.y) + a.x)
                inside = !inside;
        }
    }
    return inside;
}

gboolean shot_remove_fill(Shot *shot, Point at)
{
    if (shot_is_locked(shot))
        return FALSE;
    Drawing *drawing = shot_current_drawing(shot);

    for (guint i = drawing->fills->len; i > 0; i--) {
        if (fill_paints_point(g_ptr_array_index(drawing->fills, i - 1), at)) {
            Fill *fill = g_ptr_array_steal_index(drawing->fills, i - 1);

            record_edit(shot, (Edit){ .kind = EDIT_REMOVE_FILL, .drawing = shot->current,
                                      .fill_index = i - 1, .removed = fill });
            return TRUE;
        }
    }
    return FALSE;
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

/* The edit holds the path the shot doesn't have right now; undo and redo each
 * swap it with the shot's. */
static void swap_background(Shot *shot, Edit *edit)
{
    char *shown = shot->background;

    shot->background = edit->removed;
    edit->removed = shown;
}

/* The same for the sound's path. */
static void swap_sound(Shot *shot, Edit *edit)
{
    char *shown = shot->sound;
    guint start = shot->sound_start;

    shot->sound = edit->removed;
    edit->removed = shown;
    shot->sound_start = edit->frame;
    edit->frame = start;
}

/* The edit holds the row the sound starts on that it doesn't have right now; undo and
 * redo each swap it with the shot's, with the labels moving along. */
static void swap_sound_start(Shot *shot, Edit *edit)
{
    guint start = shot->sound_start;

    shift_sound_labels(shot, (gint64)edit->frame - (gint64)start);
    shot->sound_start = edit->frame;
    edit->frame = start;
    land_on_frame(shot, shot->sound_start);
}

/* The edit holds the label the frame doesn't have right now (or NULL if it has one
 * and would have none); undo and redo each swap it with the shot's. The sheet goes to
 * the frame, so the change is on show. */
static void swap_sound_label(Shot *shot, Edit *edit)
{
    edit->removed = put_sound_label(shot, edit->frame, edit->removed);
    land_on_frame(shot, edit->frame);
}

/* The edit holds the position the frame doesn't have right now (or that it has
 * none); undo and redo each swap it with the shot's. The sheet goes to the frame,
 * so the change is on show. */
static void swap_camera(Shot *shot, Edit *edit)
{
    CameraKey shown;
    gboolean had = put_camera_key(shot, edit->frame, edit->key_present, edit->key, &shown);

    edit->key_present = had;
    edit->key = shown;
    land_on_frame(shot, edit->frame);
}

/* Undoing or redoing an erase makes that drawing current, with the strokes it
 * had on the other side of the edit. */
static void swap_strokes(Shot *shot, Edit *edit)
{
    Drawing *drawing = g_ptr_array_index(shot->drawings, edit->drawing);
    GPtrArray *shown = drawing->strokes;

    drawing->strokes = edit->removed;
    edit->removed = shown;
    shot->current = edit->drawing;
    follow_current(shot);
}

static void flip_flag(Shot *shot, const Edit *edit)
{
    Level *level = g_ptr_array_index(shot->levels, edit->level);

    if (edit->kind == EDIT_SET_LEVEL_HIDDEN)
        level->hidden = !level->hidden;
    else
        level->locked = !level->locked;
}

/* Edits are undone newest first, so everything is as it was just after the
 * edit: an added stroke is the last one on its drawing, an added or deleted
 * drawing's index is where it was added or deleted, and frames are where the
 * edit left them. */
static gboolean undo_one(Shot *shot)
{
    Edit edit = pop_edit(shot->undo_stack);

    if (!edit_is_shot_wide(edit.kind))
        select_level(shot, edit.level);
    switch (edit.kind) {
    case EDIT_ADD_STROKE: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        edit.removed = g_ptr_array_steal_index(drawing->strokes, drawing->strokes->len - 1);
        shot->current = edit.drawing;
        follow_current(shot);
        break;
    }
    case EDIT_ERASE:
        swap_strokes(shot, &edit);
        break;
    case EDIT_ADD_FILL: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        edit.removed = g_ptr_array_steal_index(drawing->fills, drawing->fills->len - 1);
        shot->current = edit.drawing;
        follow_current(shot);
        break;
    }
    case EDIT_REMOVE_FILL: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        g_ptr_array_insert(drawing->fills, (gint)edit.fill_index, edit.removed);
        edit.removed = NULL;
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
    case EDIT_SET_BACKGROUND:
        swap_background(shot, &edit);
        break;
    case EDIT_SET_SOUND:
        swap_sound(shot, &edit);
        break;
    case EDIT_SET_SOUND_LABEL:
        swap_sound_label(shot, &edit);
        break;
    case EDIT_SET_SOUND_START:
        swap_sound_start(shot, &edit);
        break;
    case EDIT_SET_LEVEL_HIDDEN:
    case EDIT_SET_LEVEL_LOCKED:
        flip_flag(shot, &edit);
        break;
    case EDIT_SET_CAMERA:
        swap_camera(shot, &edit);
        break;
    case EDIT_MOVE_LEVEL:
        move_level(shot, edit.moved_to, edit.level);
        break;
    case EDIT_ADD_LEVEL:
        edit.removed = take_level(shot, edit.level, edit.level - 1);
        break;
    case EDIT_DELETE_LEVEL:
        put_level(shot, edit.level, edit.removed);
        edit.removed = NULL;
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

    if (!edit_is_shot_wide(edit.kind))
        select_level(shot, edit.level);
    switch (edit.kind) {
    case EDIT_ADD_STROKE: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        g_ptr_array_add(drawing->strokes, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        follow_current(shot);
        break;
    }
    case EDIT_ERASE:
        swap_strokes(shot, &edit);
        break;
    case EDIT_ADD_FILL: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        g_ptr_array_add(drawing->fills, edit.removed);
        edit.removed = NULL;
        shot->current = edit.drawing;
        follow_current(shot);
        break;
    }
    case EDIT_REMOVE_FILL: {
        Drawing *drawing = g_ptr_array_index(shot->drawings, edit.drawing);
        edit.removed = g_ptr_array_steal_index(drawing->fills, edit.fill_index);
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
    case EDIT_SET_BACKGROUND:
        swap_background(shot, &edit);
        break;
    case EDIT_SET_SOUND:
        swap_sound(shot, &edit);
        break;
    case EDIT_SET_SOUND_LABEL:
        swap_sound_label(shot, &edit);
        break;
    case EDIT_SET_SOUND_START:
        swap_sound_start(shot, &edit);
        break;
    case EDIT_SET_LEVEL_HIDDEN:
    case EDIT_SET_LEVEL_LOCKED:
        flip_flag(shot, &edit);
        break;
    case EDIT_SET_CAMERA:
        swap_camera(shot, &edit);
        break;
    case EDIT_MOVE_LEVEL:
        move_level(shot, edit.level, edit.moved_to);
        break;
    case EDIT_ADD_LEVEL:
        put_level(shot, edit.level, edit.removed);
        edit.removed = NULL;
        break;
    case EDIT_DELETE_LEVEL:
        edit.removed = take_level(shot, edit.level, edit.level);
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
    stroke->rgb = PENCIL_RGB;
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

Fill *drawing_begin_fill(Drawing *drawing, guint32 rgb)
{
    Fill *fill = fill_new(rgb);

    g_ptr_array_add(drawing->fills, fill);
    return fill;
}

GArray *fill_begin_loop(Fill *fill)
{
    GArray *loop = g_array_new(FALSE, FALSE, sizeof(Point));

    g_ptr_array_add(fill->loops, loop);
    return loop;
}
