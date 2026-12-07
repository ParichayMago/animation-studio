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

static void set_pencil(cairo_t *cr)
{
    cairo_set_source_rgb(cr, 0.24, 0.24, 0.27);
    cairo_set_line_width(cr, PENCIL_WIDTH);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
}

static void render_stroke(cairo_t *cr, const Stroke *stroke)
{
    const Point *pts = (const Point *)stroke->points->data;
    guint n = stroke->points->len;

    if (n == 0)
        return;
    cairo_move_to(cr, pts[0].x, pts[0].y);
    if (n == 1)
        cairo_line_to(cr, pts[0].x, pts[0].y); /* a round-capped dot */
    for (guint i = 1; i < n; i++)
        cairo_line_to(cr, pts[i].x, pts[i].y);
    cairo_stroke(cr);
}

static void render_strokes(cairo_t *cr, const Drawing *drawing)
{
    for (guint i = 0; i < drawing->strokes->len; i++)
        render_stroke(cr, g_ptr_array_index(drawing->strokes, i));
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
    render_strokes(cr, drawing);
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

void render_sheet(cairo_t *cr, const PaperRect *rect, const Drawing *drawing,
                  const Drawing *before, const Drawing *after)
{
    cairo_save(cr);

    cairo_set_source_rgb(cr, DESK_RGB);
    cairo_paint(cr);
    paint_paper(cr, rect);

    enter_paper(cr, rect);
    render_light_box_drawing(cr, before, BEFORE_TINT);
    render_light_box_drawing(cr, after, AFTER_TINT);
    set_pencil(cr);
    render_strokes(cr, drawing);

    cairo_restore(cr);
}

void render_thumbnail(cairo_t *cr, const PaperRect *rect, const Drawing *drawing)
{
    cairo_save(cr);
    paint_paper(cr, rect);
    enter_paper(cr, rect);
    set_pencil(cr);
    /* At this size a true-to-scale pencil line would be too thin to see. */
    cairo_set_line_width(cr, MAX(PENCIL_WIDTH, THUMBNAIL_MIN_LINE / rect->scale));
    render_strokes(cr, drawing);
    cairo_restore(cr);
}

void render_pencil_segment(cairo_t *cr, const PaperRect *rect, Point from, Point to)
{
    cairo_save(cr);
    enter_paper(cr, rect);
    set_pencil(cr);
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
