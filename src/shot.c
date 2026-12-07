#include "shot.h"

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

Shot *shot_new(void)
{
    Shot *shot = g_new0(Shot, 1);
    shot->drawings = g_ptr_array_new_with_free_func(drawing_free);
    g_ptr_array_add(shot->drawings, drawing_new());
    shot->current = 0;
    return shot;
}

void shot_free(Shot *shot)
{
    if (shot == NULL)
        return;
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

Drawing *shot_add_drawing(Shot *shot)
{
    Drawing *drawing = drawing_new();
    g_ptr_array_insert(shot->drawings, (gint)shot->current + 1, drawing);
    shot->current++;
    return drawing;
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
