#include "fill.h"

#include <cairo.h>
#include <math.h>
#include <string.h>

/* The paper is looked at as a grid of one-unit squares: lines are drawn onto it
 * as walls, the colour floods out from the seed to the walls, and the outline of
 * what it reached is traced back into loops of points. */
#define GRID_W ((int)PAPER_WIDTH)
#define GRID_H ((int)PAPER_HEIGHT)

/* How far the colour is grown into the walls around it. The walls are a little
 * wider than the pencil line, so this reaches the line's middle, and no paper
 * shows between the colour and the line drawn over it. */
#define GROW_STEPS 2

/* How far a simplified outline may stray from the traced one, in paper units;
 * well inside the half-width of a pencil line, which hides it. */
#define SIMPLIFY_TOLERANCE 0.75

/* Directions along grid edges, clockwise on screen: right, down, left, up. */
enum { EAST, SOUTH, WEST, NORTH };
static const int STEP_X[4] = { 1, 0, -1, 0 };
static const int STEP_Y[4] = { 0, 1, 0, -1 };

static double distance_to_segment(Point p, Point a, Point b, Point *nearest)
{
    double dx = b.x - a.x;
    double dy = b.y - a.y;
    double length2 = dx * dx + dy * dy;
    double t = length2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / length2 : 0;

    t = CLAMP(t, 0, 1);
    nearest->x = a.x + dx * t;
    nearest->y = a.y + dy * t;
    return hypot(p.x - nearest->x, p.y - nearest->y);
}

/* Draws a wall from each free end of a stroke to the nearest line within reach, so
 * a line that stops a little short of another counts as joining it, and to each
 * edge of the paper within reach, so a line that stops just short of the edge
 * counts as reaching it. Reach is the
 * gap left between the lines as they are drawn, plus their width. A stroke's own
 * line only counts further back than a few reaches, so a bend or a wobble near its
 * end isn't taken for something to join, but a loop that nearly closes is. */
static void bridge_gaps(cairo_t *cr, const Drawing *drawing, double gap)
{
    double reach = gap + FILL_LINE_WIDTH;
    double own_skip = 4 * reach;

    for (guint s = 0; s < drawing->strokes->len; s++) {
        const Stroke *stroke = g_ptr_array_index(drawing->strokes, s);
        const Point *pts = (const Point *)stroke->points->data;
        guint n = stroke->points->len;

        if (n < 2)
            continue;
        double *along = g_new(double, n); /* length of the line up to each point */

        along[0] = 0;
        for (guint i = 1; i < n; i++)
            along[i] = along[i - 1] + hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);

        for (int end = 0; end < 2; end++) {
            Point from = end == 0 ? pts[0] : pts[n - 1];
            Point best = { 0, 0 };
            double best_distance = reach;
            gboolean found = FALSE;

            for (guint t = 0; t < drawing->strokes->len; t++) {
                const Stroke *other = g_ptr_array_index(drawing->strokes, t);
                const Point *q = (const Point *)other->points->data;
                guint m = other->points->len;

                for (guint i = 0; i < (m > 1 ? m - 1 : m); i++) {
                    if (t == s) {
                        double back = end == 0 ? along[i] : along[n - 1] - along[i + 1];

                        if (back < own_skip)
                            continue;
                    }
                    Point at;
                    double d = distance_to_segment(from, q[i], q[m > 1 ? i + 1 : i], &at);

                    if (d < best_distance) {
                        best_distance = d;
                        best = at;
                        found = TRUE;
                    }
                }
            }
            /* Lines already this close run together without help. */
            if (found && best_distance > FILL_LINE_WIDTH) {
                cairo_move_to(cr, from.x, from.y);
                cairo_line_to(cr, best.x, best.y);
                cairo_stroke(cr);
            }
            /* The edge of the paper is as good as a line: colour can't get round
             * the end of a line that stops just short of it. */
            const Point edges[4] = { { 0, from.y }, { PAPER_WIDTH, from.y },
                                     { from.x, 0 }, { from.x, PAPER_HEIGHT } };

            for (int e = 0; e < 4; e++) {
                if (hypot(edges[e].x - from.x, edges[e].y - from.y) <= reach &&
                    from.x >= 0 && from.x <= PAPER_WIDTH && from.y >= 0 && from.y <= PAPER_HEIGHT) {
                    cairo_move_to(cr, from.x, from.y);
                    cairo_line_to(cr, edges[e].x, edges[e].y);
                    cairo_stroke(cr);
                }
            }
        }
        g_free(along);
    }
}

static guint8 *draw_walls(const Drawing *drawing, double gap)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_A8, GRID_W, GRID_H);
    cairo_t *cr = cairo_create(surface);
    guint8 *walls = g_new0(guint8, (gsize)GRID_W * GRID_H);

    cairo_set_source_rgba(cr, 0, 0, 0, 1);
    cairo_set_line_width(cr, FILL_WALL_WIDTH);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (guint s = 0; s < drawing->strokes->len; s++) {
        const Stroke *stroke = g_ptr_array_index(drawing->strokes, s);
        const Point *pts = (const Point *)stroke->points->data;

        if (stroke->points->len == 0)
            continue;
        cairo_move_to(cr, pts[0].x, pts[0].y);
        if (stroke->points->len == 1)
            cairo_line_to(cr, pts[0].x, pts[0].y);
        for (guint i = 1; i < stroke->points->len; i++)
            cairo_line_to(cr, pts[i].x, pts[i].y);
        cairo_stroke(cr);
    }
    bridge_gaps(cr, drawing, gap);
    cairo_destroy(cr);
    cairo_surface_flush(surface);

    int stride = cairo_image_surface_get_stride(surface);
    const guint8 *data = cairo_image_surface_get_data(surface);

    for (int y = 0; y < GRID_H; y++)
        for (int x = 0; x < GRID_W; x++)
            walls[(gsize)y * GRID_W + x] = data[(gsize)y * stride + x] > 0;
    cairo_surface_destroy(surface);
    return walls;
}

/* Marks with 1 every square reachable from the seed square without crossing a wall. */
static void flood(const guint8 *walls, guint8 *mask, int seed_x, int seed_y)
{
    GArray *stack = g_array_new(FALSE, FALSE, sizeof(int));
    int seed = seed_y * GRID_W + seed_x;

    g_array_append_val(stack, seed);
    while (stack->len > 0) {
        int at = g_array_index(stack, int, stack->len - 1);
        int y = at / GRID_W;
        int x = at % GRID_W;
        int row = y * GRID_W;

        g_array_set_size(stack, stack->len - 1);
        if (walls[at] || mask[at])
            continue;

        int left = x;
        int right = x;

        while (left > 0 && !walls[row + left - 1] && !mask[row + left - 1])
            left--;
        while (right < GRID_W - 1 && !walls[row + right + 1] && !mask[row + right + 1])
            right++;
        memset(mask + row + left, 1, (gsize)(right - left + 1));

        for (int ny = y - 1; ny <= y + 1; ny += 2) {
            if (ny < 0 || ny >= GRID_H)
                continue;
            gboolean in_span = FALSE;

            for (int i = left; i <= right; i++) {
                int next = ny * GRID_W + i;
                gboolean open = !walls[next] && !mask[next];

                if (open && !in_span)
                    g_array_append_val(stack, next);
                in_span = open;
            }
        }
    }
    g_array_free(stack, TRUE);
}

/* Grows the marked squares one square into the walls beside them, diagonally
 * too, so the colour reaches into the corners of the lines. */
static void grow_into_walls(const guint8 *walls, guint8 *mask)
{
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            int at = y * GRID_W + x;

            if (!walls[at] || mask[at])
                continue;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int nx = x + dx;
                    int ny = y + dy;

                    if (nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H &&
                        mask[ny * GRID_W + nx] == 1)
                        mask[at] = 2;
                }
            }
        }
    }
    for (gsize i = 0; i < (gsize)GRID_W * GRID_H; i++)
        if (mask[i] == 2)
            mask[i] = 1;
}

typedef struct {
    int x;
    int y;
    int out; /* direction of the edge that leaves this corner */
} Corner;

typedef struct {
    guint lo;
    guint hi;
} Range;

static double distance_from_line(Point p, Point a, Point b)
{
    double dx = b.x - a.x;
    double dy = b.y - a.y;
    double length = sqrt(dx * dx + dy * dy);

    if (length == 0)
        return hypot(p.x - a.x, p.y - a.y);
    return fabs(dx * (p.y - a.y) - dy * (p.x - a.x)) / length;
}

/* Drops the corners of a closed loop that lie within tolerance of the line
 * between their neighbours that are kept (Douglas-Peucker, from the corner
 * farthest from the first one). */
static GArray *simplify_loop(const GArray *corners)
{
    guint n = corners->len;
    const Point *p = (const Point *)corners->data;
    gboolean *keep = g_new0(gboolean, n);
    GArray *ranges = g_array_new(FALSE, FALSE, sizeof(Range));
    guint far = 0;
    double far_distance = -1;

    for (guint i = 1; i < n; i++) {
        double d = hypot(p[i].x - p[0].x, p[i].y - p[0].y);

        if (d > far_distance) {
            far_distance = d;
            far = i;
        }
    }
    keep[0] = TRUE;
    keep[far] = TRUE;
    Range first = { 0, far };
    Range second = { far, n };

    g_array_append_val(ranges, first);
    g_array_append_val(ranges, second);
    while (ranges->len > 0) {
        Range range = g_array_index(ranges, Range, ranges->len - 1);
        guint lo = range.lo;
        guint hi = range.hi;
        Point a = p[lo];
        Point b = p[hi % n];
        guint worst = 0;
        double worst_distance = 0;

        g_array_set_size(ranges, ranges->len - 1);
        for (guint i = lo + 1; i < hi; i++) {
            double d = distance_from_line(p[i], a, b);

            if (d > worst_distance) {
                worst_distance = d;
                worst = i;
            }
        }
        if (worst_distance > SIMPLIFY_TOLERANCE) {
            Range below = { lo, worst };
            Range above = { worst, hi };

            keep[worst] = TRUE;
            g_array_append_val(ranges, below);
            g_array_append_val(ranges, above);
        }
    }

    GArray *loop = g_array_new(FALSE, FALSE, sizeof(Point));

    for (guint i = 0; i < n; i++)
        if (keep[i])
            g_array_append_val(loop, p[i]);
    g_array_free(ranges, TRUE);
    g_free(keep);
    return loop;
}

/* Follows the edges of the grid between marked squares and unmarked ones,
 * keeping the marked squares on the right, and turns each closed run of them
 * into a loop. */
static void trace_outline(const guint8 *mask, Fill *fill)
{
    int stride = GRID_W + 1;
    guint8 *edges = g_new0(guint8, (gsize)stride * (GRID_H + 1));

    /* edges[corner] has bit d set for an edge leaving that corner in direction d. */
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            int at = y * GRID_W + x;

            if (!mask[at])
                continue;
            if (y == 0 || !mask[at - GRID_W])
                edges[y * stride + x] |= 1 << EAST;
            if (x == GRID_W - 1 || !mask[at + 1])
                edges[y * stride + x + 1] |= 1 << SOUTH;
            if (y == GRID_H - 1 || !mask[at + GRID_W])
                edges[(y + 1) * stride + x + 1] |= 1 << WEST;
            if (x == 0 || !mask[at - 1])
                edges[(y + 1) * stride + x] |= 1 << NORTH;
        }
    }

    GArray *walk = g_array_new(FALSE, FALSE, sizeof(Corner));

    for (int sy = 0; sy <= GRID_H; sy++) {
        for (int sx = 0; sx <= GRID_W; sx++) {
            while (edges[sy * stride + sx]) {
                int x = sx;
                int y = sy;
                int dir = 0;

                while (!(edges[y * stride + x] & (1 << dir)))
                    dir++;
                g_array_set_size(walk, 0);
                for (;;) {
                    Corner corner = { x, y, dir };

                    edges[y * stride + x] &= (guint8)~(1 << dir);
                    g_array_append_val(walk, corner);
                    x += STEP_X[dir];
                    y += STEP_Y[dir];

                    /* Prefer turning left, so squares that only touch at a corner
                     * stay one loop rather than each becoming a loop of its own. */
                    static const int TURNS[3] = { 3, 0, 1 };
                    int next = -1;

                    for (int t = 0; t < 3 && next < 0; t++)
                        if (edges[y * stride + x] & (1 << ((dir + TURNS[t]) % 4)))
                            next = (dir + TURNS[t]) % 4;
                    if (next < 0)
                        break;
                    dir = next;
                }

                GArray *corners = g_array_new(FALSE, FALSE, sizeof(Point));

                for (guint i = 0; i < walk->len; i++) {
                    const Corner *c = &g_array_index(walk, Corner, i);
                    const Corner *before = &g_array_index(walk, Corner,
                                                          (i + walk->len - 1) % walk->len);

                    if (before->out != c->out) {
                        Point p = { c->x, c->y };
                        g_array_append_val(corners, p);
                    }
                }
                if (corners->len >= 3) {
                    GArray *loop = corners->len >= 8 ? simplify_loop(corners) : NULL;

                    if (loop == NULL || loop->len < 3) {
                        if (loop != NULL)
                            g_array_free(loop, TRUE);
                        loop = corners;
                    } else {
                        g_array_free(corners, TRUE);
                    }
                    g_ptr_array_add(fill->loops, loop);
                } else {
                    g_array_free(corners, TRUE);
                }
            }
        }
    }
    g_array_free(walk, TRUE);
    g_free(edges);
}

Fill *fill_trace(const Drawing *drawing, Point seed, guint32 rgb, double gap)
{
    if (!(seed.x >= 0 && seed.y >= 0 && seed.x < GRID_W && seed.y < GRID_H))
        return NULL;
    int seed_x = (int)seed.x;
    int seed_y = (int)seed.y;
    guint8 *walls = draw_walls(drawing, gap);

    if (walls[seed_y * GRID_W + seed_x]) {
        g_free(walls);
        return NULL;
    }
    guint8 *mask = g_new0(guint8, (gsize)GRID_W * GRID_H);
    Fill *fill = fill_new(rgb);

    flood(walls, mask, seed_x, seed_y);
    for (int i = 0; i < GROW_STEPS; i++)
        grow_into_walls(walls, mask);
    trace_outline(mask, fill);
    g_free(mask);
    g_free(walls);
    if (fill->loops->len == 0) {
        fill_free(fill);
        return NULL;
    }
    return fill;
}
