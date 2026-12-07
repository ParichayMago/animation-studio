#include "render.h"

#include <math.h>

#define DESK_MARGIN 24.0
#define PENCIL_WIDTH 3.0 /* paper units */
#define LIGHT_BOX_ALPHA 0.35
#define THUMBNAIL_MIN_LINE 1.0 /* pixels */

/* Light-box tints: the usual onion-skin colours, red behind and green ahead. */
static const double BEFORE_TINT[3] = { 0.85, 0.15, 0.10 };
static const double AFTER_TINT[3] = { 0.05, 0.60, 0.20 };

PaperRect paper_rect_place(double x, double y, double width)
{
    PaperRect rect = { x, y, width, width * PAPER_HEIGHT / PAPER_WIDTH, width / PAPER_WIDTH };
    return rect;
}

PaperRect paper_rect_fit(double area_width, double area_height)
{
    double avail_w = MAX(area_width - 2 * DESK_MARGIN, 1.0);
    double avail_h = MAX(area_height - 2 * DESK_MARGIN, 1.0);
    double scale = MIN(avail_w / PAPER_WIDTH, avail_h / PAPER_HEIGHT);
    PaperRect rect;

    rect.scale = scale;
    rect.width = PAPER_WIDTH * scale;
    rect.height = PAPER_HEIGHT * scale;
    rect.x = floor((area_width - rect.width) / 2);
    rect.y = floor((area_height - rect.height) / 2);
    return rect;
}

void paper_to_area(const PaperRect *rect, double px, double py, double *ax, double *ay)
{
    *ax = rect->x + px * rect->scale;
    *ay = rect->y + py * rect->scale;
}

void area_to_paper(const PaperRect *rect, double ax, double ay, double *px, double *py)
{
    *px = (ax - rect->x) / rect->scale;
    *py = (ay - rect->y) / rect->scale;
}

static void enter_paper(cairo_t *cr, const PaperRect *rect)
{
    cairo_rectangle(cr, rect->x, rect->y, rect->width, rect->height);
    cairo_clip(cr);
    cairo_translate(cr, rect->x, rect->y);
    cairo_scale(cr, rect->scale, rect->scale);
}

static void set_colour(cairo_t *cr, guint32 rgb)
{
    cairo_set_source_rgb(cr, ((rgb >> 16) & 0xff) / 255.0, ((rgb >> 8) & 0xff) / 255.0,
                         (rgb & 0xff) / 255.0);
}

static void set_pencil(cairo_t *cr)
{
    set_colour(cr, PENCIL_RGB);
    cairo_set_line_width(cr, PENCIL_WIDTH);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
}

/* With own_colour each stroke is painted in its colour, otherwise in whatever the
 * source is. */
static void render_stroke(cairo_t *cr, const Stroke *stroke, gboolean own_colour)
{
    const Point *pts = (const Point *)stroke->points->data;
    guint n = stroke->points->len;

    if (n == 0)
        return;
    if (own_colour)
        set_colour(cr, stroke->rgb);
    cairo_move_to(cr, pts[0].x, pts[0].y);
    if (n == 1)
        cairo_line_to(cr, pts[0].x, pts[0].y); /* a round-capped dot */
    for (guint i = 1; i < n; i++)
        cairo_line_to(cr, pts[i].x, pts[i].y);
    cairo_stroke(cr);
}

static void render_strokes(cairo_t *cr, const Drawing *drawing, gboolean own_colour)
{
    for (guint i = 0; i < drawing->strokes->len; i++)
        render_stroke(cr, g_ptr_array_index(drawing->strokes, i), own_colour);
}

static void render_fills(cairo_t *cr, const Drawing *drawing)
{
    cairo_save(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    for (guint f = 0; f < drawing->fills->len; f++) {
        const Fill *fill = g_ptr_array_index(drawing->fills, f);

        set_colour(cr, fill->rgb);
        for (guint l = 0; l < fill->loops->len; l++) {
            const GArray *loop = g_ptr_array_index(fill->loops, l);
            const Point *pts = (const Point *)loop->data;

            cairo_move_to(cr, pts[0].x, pts[0].y);
            for (guint i = 1; i < loop->len; i++)
                cairo_line_to(cr, pts[i].x, pts[i].y);
            cairo_close_path(cr);
        }
        cairo_fill(cr);
    }
    cairo_restore(cr);
}

/* Paints a drawing faintly in one colour. The drawing is faded as a whole so
 * that where its lines cross they don't darken. */
static void render_light_box_drawing(cairo_t *cr, const Drawing *drawing, const double tint[3])
{
    if (drawing == NULL || drawing->strokes->len == 0)
        return;
    cairo_push_group(cr);
    set_pencil(cr);
    cairo_set_source_rgb(cr, tint[0], tint[1], tint[2]);
    render_strokes(cr, drawing, FALSE);
    cairo_pop_group_to_source(cr);
    cairo_paint_with_alpha(cr, LIGHT_BOX_ALPHA);
}

static void paint_paper(cairo_t *cr, const PaperRect *rect)
{
    double shadow = MIN(rect->width / 300, 1.0);

    cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
    cairo_rectangle(cr, rect->x + 3 * shadow, rect->y + 4 * shadow, rect->width, rect->height);
    cairo_fill(cr);

    cairo_set_source_rgb(cr, 0.98, 0.97, 0.94);
    cairo_rectangle(cr, rect->x, rect->y, rect->width, rect->height);
    cairo_fill(cr);
}

/* One level's drawing, with its light-box neighbours showing faintly behind its
 * pencil lines and over its colour. */
static void render_level(cairo_t *cr, const Drawing *drawing, const Drawing *before,
                         const Drawing *after)
{
    if (drawing != NULL)
        render_fills(cr, drawing);
    render_light_box_drawing(cr, before, BEFORE_TINT);
    render_light_box_drawing(cr, after, AFTER_TINT);
    set_pencil(cr);
    if (drawing != NULL)
        render_strokes(cr, drawing, TRUE);
}

void render_sheet(cairo_t *cr, const PaperRect *rect, const Drawing *drawing,
                  const Drawing *before, const Drawing *after)
{
    cairo_save(cr);

    cairo_set_source_rgb(cr, DESK_RGB);
    cairo_paint(cr);
    paint_paper(cr, rect);

    enter_paper(cr, rect);
    render_level(cr, drawing, before, after);

    cairo_restore(cr);
}

/* Paints the picture as large as fits on the paper, centred, keeping its shape. */
static void render_background(cairo_t *cr, cairo_surface_t *picture, double strength)
{
    double width = cairo_image_surface_get_width(picture);
    double height = cairo_image_surface_get_height(picture);

    if (width < 1 || height < 1)
        return;
    double scale = MIN(PAPER_WIDTH / width, PAPER_HEIGHT / height);

    cairo_save(cr);
    cairo_translate(cr, (PAPER_WIDTH - width * scale) / 2, (PAPER_HEIGHT - height * scale) / 2);
    cairo_scale(cr, scale, scale);
    cairo_set_source_surface(cr, picture, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    cairo_paint_with_alpha(cr, CLAMP(strength, 0.0, 1.0));
    cairo_restore(cr);
}

/* Paints the background and every level that is shown, in paper units, onto
 * whatever is already on the paper. */
static void render_levels(cairo_t *cr, const Shot *shot, gboolean light_box,
                          cairo_surface_t *background, double background_strength)
{
    if (background != NULL)
        render_background(cr, background, background_strength);
    for (guint level = 0; level < shot_level_count(shot); level++) {
        if (((const Level *)g_ptr_array_index(shot->levels, level))->hidden)
            continue;
        if (level == shot->level)
            render_level(cr, shot_current_drawing(shot),
                         light_box ? shot_previous_drawing(shot) : NULL,
                         light_box ? shot_next_drawing(shot) : NULL);
        else
            render_level(cr, shot_level_drawing_at(shot, level, shot->frame), NULL, NULL);
    }
}

void render_shot(cairo_t *cr, const PaperRect *rect, const Shot *shot, gboolean light_box,
                 cairo_surface_t *background, double background_strength)
{
    cairo_save(cr);

    cairo_set_source_rgb(cr, DESK_RGB);
    cairo_paint(cr);
    paint_paper(cr, rect);

    enter_paper(cr, rect);
    render_levels(cr, shot, light_box, background, background_strength);

    cairo_restore(cr);
}

void render_shot_through_camera(cairo_t *cr, const PaperRect *rect, const Shot *shot,
                                const Camera *camera, cairo_surface_t *background)
{
    cairo_save(cr);

    cairo_set_source_rgb(cr, DESK_RGB);
    cairo_paint(cr);
    paint_paper(cr, rect);

    enter_paper(cr, rect);
    /* Paper units now run so that the camera's field is the whole of the rect. */
    double zoom = PAPER_WIDTH / camera->width;

    cairo_scale(cr, zoom, zoom);
    cairo_translate(cr, -camera->x, -camera->y);
    render_levels(cr, shot, FALSE, background, 1.0);

    cairo_restore(cr);
}

void render_thumbnail(cairo_t *cr, const PaperRect *rect, const Drawing *drawing)
{
    cairo_save(cr);
    paint_paper(cr, rect);
    enter_paper(cr, rect);
    render_fills(cr, drawing);
    set_pencil(cr);
    /* At this size a true-to-scale pencil line would be too thin to see. */
    cairo_set_line_width(cr, MAX(PENCIL_WIDTH, THUMBNAIL_MIN_LINE / rect->scale));
    render_strokes(cr, drawing, TRUE);
    cairo_restore(cr);
}

void render_pencil_segment(cairo_t *cr, const PaperRect *rect, Point from, Point to,
                           guint32 rgb)
{
    cairo_save(cr);
    enter_paper(cr, rect);
    set_pencil(cr);
    set_colour(cr, rgb);
    cairo_move_to(cr, from.x, from.y);
    cairo_line_to(cr, to.x, to.y);
    cairo_stroke(cr);
    cairo_restore(cr);
}

void pencil_segment_extent(const PaperRect *rect, Point from, Point to,
                           int *x, int *y, int *width, int *height)
{
    double pad = PENCIL_WIDTH * rect->scale / 2 + 2;
    double x0, y0, x1, y1;

    paper_to_area(rect, MIN(from.x, to.x), MIN(from.y, to.y), &x0, &y0);
    paper_to_area(rect, MAX(from.x, to.x), MAX(from.y, to.y), &x1, &y1);
    *x = (int)floor(x0 - pad);
    *y = (int)floor(y0 - pad);
    *width = (int)ceil(x1 + pad) - *x;
    *height = (int)ceil(y1 + pad) - *y;
}

void render_camera(cairo_t *cr, const PaperRect *rect, const Camera *camera, gboolean handles)
{
    const Camera whole = camera_whole_paper();
    gboolean is_whole = camera_equal(camera, &whole);

    if (is_whole && !handles)
        return;

    double x, y, x2, y2;

    paper_to_area(rect, camera->x, camera->y, &x, &y);
    paper_to_area(rect, camera->x + camera->width, camera->y + camera_height(camera), &x2, &y2);

    if (!is_whole) {
        cairo_save(cr);
        cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
        cairo_rectangle(cr, rect->x, rect->y, rect->width, rect->height);
        cairo_rectangle(cr, x, y, x2 - x, y2 - y);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.28);
        cairo_fill(cr);
        cairo_restore(cr);
    }

    cairo_rectangle(cr, x, y, x2 - x, y2 - y);
    cairo_set_line_width(cr, 3);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
    cairo_stroke_preserve(cr);
    cairo_set_line_width(cr, 1.5);
    cairo_set_source_rgb(cr, 0.10, 0.50, 0.90);
    cairo_stroke(cr);

    if (!handles)
        return;
    const double corners[4][2] = { { x, y }, { x2, y }, { x, y2 }, { x2, y2 } };

    for (int i = 0; i < 4; i++) {
        cairo_rectangle(cr, corners[i][0] - CAMERA_HANDLE_SIZE / 2,
                        corners[i][1] - CAMERA_HANDLE_SIZE / 2, CAMERA_HANDLE_SIZE,
                        CAMERA_HANDLE_SIZE);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, 1.5);
        cairo_set_source_rgb(cr, 0.10, 0.50, 0.90);
        cairo_stroke(cr);
    }
}
