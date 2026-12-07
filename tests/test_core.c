#include <math.h>

#include "render.h"
#include "shot.h"

static void test_new_shot_has_one_blank_drawing(void)
{
    Shot *shot = shot_new();
    g_assert_cmpuint(shot_count(shot), ==, 1);
    g_assert_cmpuint(shot->current, ==, 0);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 0);
    shot_free(shot);
}

static void test_add_drawing_goes_after_current(void)
{
    Shot *shot = shot_new();
    Drawing *first = shot_current_drawing(shot);
    Drawing *third = shot_add_drawing(shot);

    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_true(shot_current_drawing(shot) == third);

    g_assert_true(shot_step(shot, -1));
    Drawing *second = shot_add_drawing(shot);
    g_assert_cmpuint(shot_count(shot), ==, 3);
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_true(g_ptr_array_index(shot->drawings, 0) == first);
    g_assert_true(g_ptr_array_index(shot->drawings, 1) == second);
    g_assert_true(g_ptr_array_index(shot->drawings, 2) == third);
    shot_free(shot);
}

static void test_step_stops_at_ends(void)
{
    Shot *shot = shot_new();
    shot_add_drawing(shot);
    shot_add_drawing(shot);

    g_assert_false(shot_step(shot, +1));
    g_assert_cmpuint(shot->current, ==, 2);
    g_assert_true(shot_step(shot, -1));
    g_assert_true(shot_step(shot, -1));
    g_assert_false(shot_step(shot, -1));
    g_assert_cmpuint(shot->current, ==, 0);
    g_assert_true(shot_step(shot, +5));
    g_assert_cmpuint(shot->current, ==, 2);
    g_assert_false(shot_go_to(shot, 3));
    g_assert_true(shot_go_to(shot, 0));
    shot_free(shot);
}

static void test_strokes_belong_to_their_drawing(void)
{
    Shot *shot = shot_new();
    Stroke *stroke = drawing_begin_stroke(shot_current_drawing(shot), 10, 20);
    stroke_add_point(stroke, 30, 40);
    shot_add_drawing(shot);

    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 0);
    shot_step(shot, -1);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);
    g_assert_cmpuint(stroke->points->len, ==, 2);
    g_assert_cmpfloat(g_array_index(stroke->points, Point, 1).y, ==, 40);
    shot_free(shot);
}

static void test_paper_fits_at_four_by_three(void)
{
    PaperRect wide = paper_rect_fit(2000, 600);
    g_assert_cmpfloat_with_epsilon(wide.width / wide.height, 4.0 / 3.0, 1e-9);
    g_assert_cmpfloat(wide.height, <=, 600);
    g_assert_cmpfloat_with_epsilon(wide.x * 2 + wide.width, 2000, 1.0);

    PaperRect tall = paper_rect_fit(600, 2000);
    g_assert_cmpfloat_with_epsilon(tall.width / tall.height, 4.0 / 3.0, 1e-9);
    g_assert_cmpfloat(tall.width, <=, 600);

    double ax, ay, px, py;
    paper_to_area(&wide, PAPER_WIDTH, PAPER_HEIGHT, &ax, &ay);
    g_assert_cmpfloat_with_epsilon(ax, wide.x + wide.width, 1e-9);
    g_assert_cmpfloat_with_epsilon(ay, wide.y + wide.height, 1e-9);
    area_to_paper(&wide, 700, 300, &px, &py);
    paper_to_area(&wide, px, py, &ax, &ay);
    g_assert_cmpfloat_with_epsilon(ax, 700, 1e-9);
    g_assert_cmpfloat_with_epsilon(ay, 300, 1e-9);
}

static guint32 pixel_at(cairo_surface_t *surface, int x, int y)
{
    unsigned char *data = cairo_image_surface_get_data(surface);
    int stride = cairo_image_surface_get_stride(surface);
    return ((guint32 *)(data + y * stride))[x] & 0xffffff;
}

static int brightness(guint32 rgb)
{
    return (int)(((rgb >> 16) & 0xff) + ((rgb >> 8) & 0xff) + (rgb & 0xff)) / 3;
}

static void test_render_draws_pencil_on_paper(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248); /* one pixel per paper unit */
    Shot *shot = shot_new();
    Stroke *stroke = drawing_begin_stroke(shot_current_drawing(shot), 0, PAPER_HEIGHT / 2);
    stroke_add_point(stroke, PAPER_WIDTH, PAPER_HEIGHT / 2);

    cairo_t *cr = cairo_create(surface);
    render_sheet(cr, &rect, shot_current_drawing(shot));
    cairo_destroy(cr);
    cairo_surface_flush(surface);

    int mid_x = (int)(rect.x + rect.width / 2);
    int mid_y = (int)(rect.y + rect.height / 2);
    g_assert_cmpint(brightness(pixel_at(surface, mid_x, mid_y)), <, 160);
    g_assert_cmpint(brightness(pixel_at(surface, mid_x, (int)rect.y + 10)), >, 230);
    g_assert_cmpint(brightness(pixel_at(surface, 2, 2)), <, 120);

    /* A segment painted afterwards lands where the full render would put it. */
    Point a = { PAPER_WIDTH / 2, 0 }, b = { PAPER_WIDTH / 2, PAPER_HEIGHT };
    cr = cairo_create(surface);
    render_pencil_segment(cr, &rect, a, b);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, mid_x, (int)rect.y + 10)), <, 160);

    int x, y, w, h;
    pencil_segment_extent(&rect, a, b, &x, &y, &w, &h);
    g_assert_cmpint(x, <=, mid_x - 1);
    g_assert_cmpint(x + w, >=, mid_x + 1);
    g_assert_cmpint(y, <=, (int)rect.y);
    g_assert_cmpint(y + h, >=, (int)(rect.y + rect.height));

    shot_free(shot);
    cairo_surface_destroy(surface);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/shot/new", test_new_shot_has_one_blank_drawing);
    g_test_add_func("/shot/add-after-current", test_add_drawing_goes_after_current);
    g_test_add_func("/shot/step-stops-at-ends", test_step_stops_at_ends);
    g_test_add_func("/shot/strokes-per-drawing", test_strokes_belong_to_their_drawing);
    g_test_add_func("/render/paper-fit", test_paper_fits_at_four_by_three);
    g_test_add_func("/render/pencil", test_render_draws_pencil_on_paper);
    return g_test_run();
}
