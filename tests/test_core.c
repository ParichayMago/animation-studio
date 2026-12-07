#include <math.h>

#include "render.h"
#include "strip.h"
#include "xsheet.h"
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

static void test_next_drawing(void)
{
    Shot *shot = shot_new();
    g_assert_null(shot_next_drawing(shot));

    shot_add_drawing(shot);
    Drawing *third = shot_add_drawing(shot);
    g_assert_null(shot_next_drawing(shot));
    shot_go_to(shot, 1);
    g_assert_true(shot_next_drawing(shot) == third);

    /* An inbetween added after drawing 1 has drawing 2 after it. */
    Drawing *second = g_ptr_array_index(shot->drawings, 1);
    shot_go_to(shot, 0);
    shot_add_drawing(shot);
    g_assert_true(shot_next_drawing(shot) == second);
    shot_free(shot);
}

static void test_previous_drawing(void)
{
    Shot *shot = shot_new();
    Drawing *first = shot_current_drawing(shot);
    g_assert_null(shot_previous_drawing(shot));

    Drawing *second = shot_add_drawing(shot);
    g_assert_true(shot_previous_drawing(shot) == first);

    shot_add_drawing(shot);
    g_assert_true(shot_previous_drawing(shot) == second);
    shot_go_to(shot, 0);
    g_assert_null(shot_previous_drawing(shot));
    shot_free(shot);
}

static guint stroke_count(const Shot *shot, guint drawing)
{
    return ((Drawing *)g_ptr_array_index(shot->drawings, drawing))->strokes->len;
}

static void test_undo_redo_stroke(void)
{
    Shot *shot = shot_new();
    g_assert_false(shot_can_undo(shot));
    g_assert_false(shot_undo(shot));

    Stroke *keep = shot_begin_stroke(shot, 1, 1);
    Stroke *stray = shot_begin_stroke(shot, 2, 2);
    stroke_add_point(stray, 3, 3);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_true(g_ptr_array_index(shot_current_drawing(shot)->strokes, 0) == keep);
    g_assert_true(shot_can_redo(shot));

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    g_assert_true(g_ptr_array_index(shot_current_drawing(shot)->strokes, 1) == stray);
    g_assert_cmpuint(stray->points->len, ==, 2);
    g_assert_false(shot_can_redo(shot));
    g_assert_false(shot_redo(shot));
    shot_free(shot);
}

static void test_undo_redo_add_drawing(void)
{
    Shot *shot = shot_new();
    shot_begin_stroke(shot, 1, 1);
    shot_add_drawing(shot);
    shot_add_drawing(shot);
    shot_step(shot, -1);
    Drawing *unwanted = shot_add_drawing(shot); /* between drawings 2 and 3 */
    g_assert_cmpuint(shot_count(shot), ==, 4);
    g_assert_cmpuint(shot->current, ==, 2);
    shot_step(shot, 1);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot_count(shot), ==, 3);
    g_assert_cmpuint(shot->current, ==, 1); /* back on the drawing it was added after */

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot_count(shot), ==, 4);
    g_assert_cmpuint(shot->current, ==, 2);
    g_assert_true(shot_current_drawing(shot) == unwanted);
    shot_free(shot);
}

static void test_undo_goes_to_the_drawing_changed(void)
{
    Shot *shot = shot_new();
    shot_add_drawing(shot);
    shot_add_drawing(shot);
    shot_add_drawing(shot);
    shot_go_to(shot, 1);
    shot_begin_stroke(shot, 5, 5); /* stray line on drawing 2 */
    shot_go_to(shot, 3);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_cmpuint(stroke_count(shot, 1), ==, 0);

    shot_go_to(shot, 0);
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_cmpuint(stroke_count(shot, 1), ==, 1);
    shot_free(shot);
}

static void test_undo_everything_in_order(void)
{
    Shot *shot = shot_new();
    shot_begin_stroke(shot, 1, 1);
    shot_add_drawing(shot);
    shot_begin_stroke(shot, 2, 2);
    shot_begin_stroke(shot, 3, 3);
    shot_add_drawing(shot);
    shot_begin_stroke(shot, 4, 4);

    int undone = 0;
    while (shot_undo(shot))
        undone++;
    g_assert_cmpint(undone, ==, 6);
    g_assert_cmpuint(shot_count(shot), ==, 1);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 0);

    while (shot_redo(shot))
        undone--;
    g_assert_cmpint(undone, ==, 0);
    g_assert_cmpuint(shot_count(shot), ==, 3);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_cmpuint(stroke_count(shot, 1), ==, 2);
    g_assert_cmpuint(stroke_count(shot, 2), ==, 1);
    g_assert_cmpfloat(g_array_index(((Stroke *)g_ptr_array_index(
                                         shot_current_drawing(shot)->strokes, 0))->points,
                                    Point, 0).x,
                      ==, 4);
    shot_free(shot);
}

static void test_new_edit_clears_redo(void)
{
    Shot *shot = shot_new();
    shot_begin_stroke(shot, 1, 1);
    shot_add_drawing(shot);
    shot_undo(shot);
    shot_undo(shot);
    g_assert_true(shot_can_redo(shot));

    shot_begin_stroke(shot, 2, 2);
    g_assert_false(shot_can_redo(shot));
    g_assert_cmpuint(shot_count(shot), ==, 1);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    shot_free(shot); /* the undone drawing and stroke were freed, not leaked */
}

static void test_edit_state_tracks_saved_point(void)
{
    Shot *shot = shot_new();
    guint64 blank = shot_edit_state(shot);
    shot_begin_stroke(shot, 1, 1);
    guint64 saved = shot_edit_state(shot);
    g_assert_cmpuint(saved, !=, blank);

    shot_add_drawing(shot);
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);
    shot_undo(shot);
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    shot_undo(shot);
    g_assert_cmpuint(shot_edit_state(shot), ==, blank);
    shot_redo(shot);
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);

    /* A different edit from the same point is a different state. */
    shot_undo(shot);
    shot_begin_stroke(shot, 9, 9);
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);
    g_assert_cmpuint(shot_edit_state(shot), !=, blank);

    shot_forget_history(shot);
    g_assert_false(shot_can_undo(shot));
    g_assert_false(shot_can_redo(shot));
    shot_free(shot);
}

/* Shot with n drawings, drawing i holding i strokes so they can be told apart. */
static Shot *numbered_shot(guint n)
{
    Shot *shot = shot_new();
    for (guint i = 1; i < n; i++) {
        shot_add_drawing(shot);
        for (guint s = 0; s < i; s++)
            drawing_begin_stroke(shot_current_drawing(shot), s, s);
    }
    shot_forget_history(shot);
    return shot;
}

static void assert_drawing_order(const Shot *shot, const guint *strokes, guint n)
{
    g_assert_cmpuint(shot_count(shot), ==, n);
    for (guint i = 0; i < n; i++)
        g_assert_cmpuint(stroke_count(shot, i), ==, strokes[i]);
}

static void test_delete_drawing_and_undo(void)
{
    Shot *shot = numbered_shot(4);
    Drawing *doomed = g_ptr_array_index(shot->drawings, 1);
    shot_go_to(shot, 1);
    guint64 before = shot_edit_state(shot);

    g_assert_true(shot_delete_drawing(shot));
    assert_drawing_order(shot, (guint[]){ 0, 2, 3 }, 3);
    g_assert_cmpuint(shot->current, ==, 1); /* the one after took its place */
    g_assert_cmpuint(shot_edit_state(shot), !=, before);

    shot_go_to(shot, 2);
    g_assert_true(shot_undo(shot));
    assert_drawing_order(shot, (guint[]){ 0, 1, 2, 3 }, 4);
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_true(shot_current_drawing(shot) == doomed);
    g_assert_cmpuint(shot_edit_state(shot), ==, before);

    g_assert_true(shot_redo(shot));
    assert_drawing_order(shot, (guint[]){ 0, 2, 3 }, 3);
    g_assert_cmpuint(shot->current, ==, 1);
    shot_free(shot); /* frees the deleted drawing held for undo */
}

static void test_delete_last_drawing(void)
{
    Shot *shot = numbered_shot(10);
    shot_go_to(shot, 9);

    g_assert_true(shot_delete_drawing(shot));
    g_assert_cmpuint(shot_count(shot), ==, 9);
    g_assert_cmpuint(shot->current, ==, 8);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot_count(shot), ==, 10);
    g_assert_cmpuint(shot->current, ==, 9);
    g_assert_cmpuint(stroke_count(shot, 9), ==, 9);

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot->current, ==, 8);
    shot_free(shot);
}

static void test_cannot_delete_only_drawing(void)
{
    Shot *shot = shot_new();
    shot_begin_stroke(shot, 1, 1);
    g_assert_false(shot_can_delete_drawing(shot));
    g_assert_false(shot_delete_drawing(shot));
    g_assert_cmpuint(shot_count(shot), ==, 1);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    shot_undo(shot);
    g_assert_false(shot_can_undo(shot)); /* nothing recorded for the refused delete */

    shot_add_drawing(shot);
    g_assert_true(shot_can_delete_drawing(shot));
    shot_free(shot);
}

static void test_delete_mixed_with_other_edits(void)
{
    Shot *shot = numbered_shot(3);
    shot_go_to(shot, 2);
    shot_begin_stroke(shot, 9, 9);    /* drawing 3 now has 3 strokes */
    shot_go_to(shot, 0);
    shot_delete_drawing(shot);        /* old drawing 3 is now index 1 */
    shot_begin_stroke(shot, 8, 8);    /* onto old drawing 2, now current */
    shot_go_to(shot, 1);
    shot_delete_drawing(shot);        /* delete old drawing 3 */
    assert_drawing_order(shot, (guint[]){ 2 }, 1);
    g_assert_false(shot_can_delete_drawing(shot));

    int undone = 0;
    while (shot_undo(shot))
        undone++;
    g_assert_cmpint(undone, ==, 4);
    assert_drawing_order(shot, (guint[]){ 0, 1, 2 }, 3);

    while (shot_redo(shot))
        undone--;
    g_assert_cmpint(undone, ==, 0);
    assert_drawing_order(shot, (guint[]){ 2 }, 1);

    /* Undo a delete, then a new edit: the redo of that delete is dropped and
     * the drawing stays. */
    shot_undo(shot);
    shot_begin_stroke(shot, 7, 7);
    g_assert_false(shot_can_redo(shot));
    g_assert_cmpuint(shot_count(shot), ==, 2);
    shot_free(shot);
}

static void test_delete_after_opening(void)
{
    /* A drawing saved by mistake can be deleted after reopening, and the
     * delete undone, though nothing before opening can be. */
    Shot *shot = numbered_shot(10);
    shot_go_to(shot, 9);
    g_assert_false(shot_can_undo(shot));
    g_assert_true(shot_delete_drawing(shot));
    g_assert_true(shot_undo(shot));
    g_assert_false(shot_can_undo(shot));
    g_assert_cmpuint(shot_count(shot), ==, 10);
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
    render_sheet(cr, &rect, shot_current_drawing(shot), NULL, NULL);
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

static int red(guint32 rgb)
{
    return (rgb >> 16) & 0xff;
}

static int green(guint32 rgb)
{
    return (rgb >> 8) & 0xff;
}

static void test_light_box_shows_drawings_either_side(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    Shot *shot = shot_new();

    Drawing *before = shot_current_drawing(shot);
    Stroke *across = drawing_begin_stroke(before, 0, PAPER_HEIGHT / 2);
    stroke_add_point(across, PAPER_WIDTH, PAPER_HEIGHT / 2);
    /* A second stroke crossing the first, to check crossings stay faint. */
    Stroke *down = drawing_begin_stroke(before, PAPER_WIDTH / 4, 0);
    stroke_add_point(down, PAPER_WIDTH / 4, PAPER_HEIGHT);

    Drawing *current = shot_add_drawing(shot);
    Stroke *mine = drawing_begin_stroke(current, PAPER_WIDTH / 2, 0);
    stroke_add_point(mine, PAPER_WIDTH / 2, PAPER_HEIGHT);

    Drawing *after = shot_add_drawing(shot);
    Stroke *later = drawing_begin_stroke(after, 0, PAPER_HEIGHT / 4);
    stroke_add_point(later, PAPER_WIDTH, PAPER_HEIGHT / 4);

    int before_y = (int)(rect.y + PAPER_HEIGHT / 2);
    int after_y = (int)(rect.y + PAPER_HEIGHT / 4);
    int faint_x = (int)(rect.x + PAPER_WIDTH * 3 / 4);
    int crossing_x = (int)(rect.x + PAPER_WIDTH / 4);
    int mine_x = (int)(rect.x + PAPER_WIDTH / 2);
    int paper_y = (int)rect.y + 10;

    cairo_t *cr = cairo_create(surface);
    render_sheet(cr, &rect, current, before, after);
    cairo_destroy(cr);
    cairo_surface_flush(surface);

    guint32 paper_px = pixel_at(surface, faint_x, paper_y);
    guint32 before_px = pixel_at(surface, faint_x, before_y);
    guint32 after_px = pixel_at(surface, faint_x, after_y);
    int paper = brightness(paper_px);
    int pencil = brightness(pixel_at(surface, mine_x, paper_y));

    /* Both show, faintly. */
    g_assert_cmpint(brightness(before_px), <, paper - 20);
    g_assert_cmpint(brightness(before_px), >, pencil + 80);
    g_assert_cmpint(brightness(after_px), <, paper - 20);
    g_assert_cmpint(brightness(after_px), >, pencil + 80);
    /* In different tints: the one before red, the one after green. */
    g_assert_cmpint(red(before_px), >, green(before_px) + 40);
    g_assert_cmpint(green(after_px), >, red(after_px) + 40);
    g_assert_cmpint(pixel_at(surface, crossing_x, before_y), ==, before_px);
    /* Lines on the current drawing stay full strength where they cross them. */
    g_assert_cmpint(brightness(pixel_at(surface, mine_x, before_y)), ==, pencil);
    g_assert_cmpint(brightness(pixel_at(surface, mine_x, after_y)), ==, pencil);

    /* Each side shows only when given. */
    cr = cairo_create(surface);
    render_sheet(cr, &rect, current, NULL, after);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(pixel_at(surface, faint_x, before_y), ==, paper_px);
    g_assert_cmpint(pixel_at(surface, faint_x, after_y), ==, after_px);

    cr = cairo_create(surface);
    render_sheet(cr, &rect, current, before, NULL);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(pixel_at(surface, faint_x, before_y), ==, before_px);
    g_assert_cmpint(pixel_at(surface, faint_x, after_y), ==, paper_px);

    shot_free(shot);
    cairo_surface_destroy(surface);
}

static void test_strip_layout(void)
{
    g_assert_cmpint(STRIP_THUMB_WIDTH * 3, ==, STRIP_THUMB_HEIGHT * 4);
    g_assert_cmpint(strip_height(0), ==, STRIP_GAP);
    g_assert_cmpint(strip_height(9), ==, STRIP_GAP + 9 * (STRIP_THUMB_HEIGHT + STRIP_GAP));

    PaperRect first = strip_thumb_rect(0);
    PaperRect ninth = strip_thumb_rect(8);
    g_assert_cmpfloat(first.y, ==, STRIP_GAP);
    g_assert_cmpfloat(first.x, ==, STRIP_GAP + STRIP_NUMBER_WIDTH);
    g_assert_cmpfloat(first.x + first.width + STRIP_GAP, ==, STRIP_WIDTH);
    g_assert_cmpfloat(first.height, ==, STRIP_THUMB_HEIGHT);
    g_assert_cmpfloat(ninth.y + ninth.height + STRIP_GAP, ==, strip_height(9));
}

static void test_strip_click_finds_drawing(void)
{
    for (guint i = 0; i < 9; i++) {
        PaperRect thumb = strip_thumb_rect(i);
        g_assert_cmpint(strip_index_at(9, thumb.y), ==, (int)i);
        g_assert_cmpint(strip_index_at(9, thumb.y + thumb.height / 2), ==, (int)i);
        g_assert_cmpint(strip_index_at(9, thumb.y + thumb.height - 1), ==, (int)i);
        /* Just inside the gap below still belongs to this row. */
        g_assert_cmpint(strip_index_at(9, thumb.y + thumb.height + 1), ==, (int)i);
    }
    g_assert_cmpint(strip_index_at(9, 0), ==, -1);
    g_assert_cmpint(strip_index_at(9, strip_height(9) + 50), ==, -1);
    g_assert_cmpint(strip_index_at(3, strip_thumb_rect(3).y + 5), ==, -1);
    g_assert_cmpint(strip_index_at(0, 50), ==, -1);
}

static void test_thumbnail_shows_lines(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 200, 140);
    PaperRect thumb = paper_rect_place(10, 10, STRIP_THUMB_WIDTH);
    Shot *shot = shot_new();
    Stroke *across = drawing_begin_stroke(shot_current_drawing(shot), 0, PAPER_HEIGHT / 2);
    stroke_add_point(across, PAPER_WIDTH, PAPER_HEIGHT / 2);

    cairo_t *cr = cairo_create(surface);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_paint(cr);
    render_thumbnail(cr, &thumb, shot_current_drawing(shot));
    cairo_destroy(cr);
    cairo_surface_flush(surface);

    int mid_x = (int)(thumb.x + thumb.width / 2);
    int line_y = (int)(thumb.y + thumb.height / 2);
    int paper = brightness(pixel_at(surface, mid_x, (int)thumb.y + 5));
    /* The line darkens its row of pixels clearly, though true to scale it would
     * be a fifth of a pixel wide. */
    int darkest = MIN(brightness(pixel_at(surface, mid_x, line_y - 1)),
                      brightness(pixel_at(surface, mid_x, line_y)));
    g_assert_cmpint(paper, >, 230);
    g_assert_cmpint(darkest, <, paper - 60);
    /* Nothing painted outside the sheet and its shadow. */
    g_assert_cmpint(brightness(pixel_at(surface, 5, 5)), ==, 0);
    g_assert_cmpint(brightness(pixel_at(surface, (int)(thumb.x + thumb.width + 4), line_y)), ==,
                    0);

    shot_free(shot);
    cairo_surface_destroy(surface);
}

/* The drawing number, from 1, on each frame, as a string such as "1 1 2 2". */
static char *sheet(const Shot *shot)
{
    GString *out = g_string_new(NULL);

    for (guint f = 0; f < xsheet_frame_count(shot); f++)
        g_string_append_printf(out, "%s%d", f > 0 ? " " : "", xsheet_drawing_at_frame(shot, f) + 1);
    return g_string_free(out, FALSE);
}

static void assert_sheet(const Shot *shot, const char *expected)
{
    char *actual = sheet(shot);

    g_assert_cmpstr(actual, ==, expected);
    g_free(actual);
}

/* Drawings 1 to count on twos. Starts on the first drawing's first frame. */
static Shot *shot_on_twos(guint count)
{
    Shot *shot = numbered_shot(count);

    shot_go_to(shot, 0);
    shot_forget_history(shot);
    return shot;
}

static void test_drawings_start_on_twos(void)
{
    Shot *shot = shot_new();
    assert_sheet(shot, "1 1");
    shot_add_drawing(shot);
    shot_add_drawing(shot);

    assert_sheet(shot, "1 1 2 2 3 3");
    g_assert_cmpuint(shot->current, ==, 2);
    g_assert_cmpuint(shot->frame, ==, 4); /* on the new drawing's first frame */
    shot_free(shot);
}

static void test_inbetween_goes_after_the_run_it_follows(void)
{
    Shot *shot = shot_on_twos(2);

    assert_sheet(shot, "1 1 2 2");
    g_assert_cmpuint(shot->current, ==, 0);
    shot_add_drawing(shot);
    /* The old drawing 2 is now drawing 3, wherever it is shot. */
    assert_sheet(shot, "1 1 2 2 3 3");
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_cmpuint(shot->frame, ==, 2);
    shot_free(shot);
}

static void test_add_drawing_from_the_blank_row_goes_last(void)
{
    Shot *shot = shot_on_twos(3);

    g_assert_true(shot_select_frame(shot, xsheet_frame_count(shot)));
    g_assert_cmpuint(shot->current, ==, 0); /* the blank row leaves the drawing as it was */
    shot_add_drawing(shot);
    g_assert_cmpuint(shot_count(shot), ==, 4);
    g_assert_cmpuint(shot->current, ==, 1);
    /* The new drawing is numbered after the one that was current, and is shot
     * at the end of the sheet; the others keep their places under new numbers. */
    assert_sheet(shot, "1 1 3 3 4 4 2 2");
    shot_free(shot);
}

static void test_runs(void)
{
    Shot *shot = shot_on_twos(2);

    shot_set_frame_drawing(shot, 3, 0);
    assert_sheet(shot, "1 1 2 1");
    g_assert_cmpuint(shot_run_start(shot, 1), ==, 0);
    g_assert_cmpuint(shot_run_end(shot, 0), ==, 2);
    g_assert_cmpuint(shot_run_start(shot, 2), ==, 2);
    g_assert_cmpuint(shot_run_end(shot, 2), ==, 3);
    g_assert_cmpuint(shot_run_start(shot, 3), ==, 3);
    g_assert_cmpuint(shot_run_end(shot, 3), ==, 4);
    shot_free(shot);
}

static void test_select_frame_makes_its_drawing_current(void)
{
    Shot *shot = shot_on_twos(3);

    g_assert_true(shot_select_frame(shot, 3));
    g_assert_cmpuint(shot->frame, ==, 3);
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_false(shot_select_frame(shot, 3));
    g_assert_true(shot_select_frame(shot, 4));
    g_assert_cmpuint(shot->current, ==, 2);
    g_assert_false(shot_select_frame(shot, 7)); /* past the blank row */
    g_assert_cmpuint(shot->frame, ==, 4);
    shot_free(shot);
}

static void test_going_to_a_drawing_goes_to_its_first_frame(void)
{
    Shot *shot = shot_on_twos(3);

    shot_set_frame_drawing(shot, 5, 0);
    assert_sheet(shot, "1 1 2 2 3 1");
    shot_select_frame(shot, 5);
    g_assert_cmpuint(shot->current, ==, 0);
    /* Already on a frame showing drawing 1, so going to it again stays put; going
     * away and back lands on its first frame. */
    g_assert_false(shot_go_to(shot, 0));
    g_assert_cmpuint(shot->frame, ==, 5);
    g_assert_true(shot_go_to(shot, 2));
    g_assert_cmpuint(shot->frame, ==, 4);
    g_assert_true(shot_go_to(shot, 0));
    g_assert_cmpuint(shot->frame, ==, 0);
    shot_free(shot);
}

static void test_shoot_drawings_back_down_again(void)
{
    Shot *shot = shot_on_twos(3);

    /* The ball goes out and comes back: 3 on twos, then 2 and 1 once each. */
    guint blank = xsheet_frame_count(shot);
    g_assert_true(shot_select_frame(shot, blank));
    g_assert_true(shot_set_frame_drawing(shot, blank, 1));
    g_assert_true(shot_set_frame_drawing(shot, blank + 1, 0));
    assert_sheet(shot, "1 1 2 2 3 3 2 1");
    g_assert_cmpuint(shot_count(shot), ==, 3);
    g_assert_cmpuint(shot->frame, ==, blank + 1);
    g_assert_cmpuint(shot->current, ==, 0);
    shot_free(shot);
}

static void test_set_frame_drawing_changes_one_frame(void)
{
    Shot *shot = shot_on_twos(2);

    g_assert_true(shot_set_frame_drawing(shot, 1, 1));
    assert_sheet(shot, "1 2 2 2");
    g_assert_false(shot_set_frame_drawing(shot, 1, 1)); /* already shows it */
    g_assert_false(shot_set_frame_drawing(shot, 0, 2)); /* no such drawing */
    g_assert_false(shot_set_frame_drawing(shot, 5, 0)); /* beyond the blank row */
    assert_sheet(shot, "1 2 2 2");
    g_assert_cmpuint(shot->frame, ==, 1);
    g_assert_cmpuint(shot->current, ==, 1);
    shot_free(shot);
}

static void test_drawings_can_be_on_no_frame(void)
{
    Shot *shot = shot_on_twos(2);

    shot_set_frame_drawing(shot, 2, 0);
    shot_set_frame_drawing(shot, 3, 0);
    assert_sheet(shot, "1 1 1 1");
    g_assert_cmpint(xsheet_first_frame(shot, 0), ==, 0);
    g_assert_cmpint(xsheet_first_frame(shot, 1), ==, -1);
    shot_free(shot);
}

static void test_hold_more_and_less(void)
{
    Shot *shot = shot_on_twos(3);

    g_assert_true(shot_hold_more(shot, 2));
    assert_sheet(shot, "1 1 2 2 2 3 3");
    g_assert_cmpuint(shot->frame, ==, 2); /* the sheet stays where it was */
    g_assert_true(shot_hold_less(shot, 2));
    g_assert_true(shot_hold_less(shot, 2));
    assert_sheet(shot, "1 1 2 3 3");
    g_assert_false(shot_hold_less(shot, 2)); /* a run keeps at least one frame */
    g_assert_false(shot_hold_more(shot, 5)); /* the blank row has nothing to hold */

    /* A frame anywhere in the run works, and the sheet stays on a frame it has. */
    shot_select_frame(shot, 1);
    g_assert_true(shot_hold_less(shot, 1));
    assert_sheet(shot, "1 2 3 3");
    g_assert_cmpuint(shot->frame, ==, 0);
    shot_free(shot);
}

static void test_a_run_in_the_middle_of_another_is_its_own(void)
{
    Shot *shot = shot_on_twos(2);

    shot_set_frame_drawing(shot, 0, 1);
    shot_set_frame_drawing(shot, 3, 0);
    assert_sheet(shot, "2 1 2 1");
    /* Holding the second 2 pushes the last 1 down rather than touching the first. */
    g_assert_true(shot_hold_more(shot, 2));
    assert_sheet(shot, "2 1 2 2 1");
    shot_free(shot);
}

static void test_undo_redo_frame_edits(void)
{
    Shot *shot = shot_on_twos(2);
    guint64 before = shot_edit_state(shot);

    shot_set_frame_drawing(shot, 1, 1);        /* 1 2 2 2 */
    shot_hold_more(shot, 2);                   /* 1 2 2 2 2 */
    shot_set_frame_drawing(shot, 5, 0);        /* 1 2 2 2 2 1 */
    shot_hold_less(shot, 1);                   /* 1 2 2 2 1 */
    assert_sheet(shot, "1 2 2 2 1");
    g_assert_cmpuint(shot_edit_state(shot), !=, before);

    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 2 2 2 2 1");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 2 2 2 2");
    g_assert_cmpuint(shot->frame, ==, 5); /* the sheet is on the blank row again */
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 2 2 2");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2");
    g_assert_cmpuint(shot->frame, ==, 1);
    g_assert_cmpuint(shot->current, ==, 0);
    g_assert_cmpuint(shot_edit_state(shot), ==, before);
    g_assert_false(shot_can_undo(shot));

    for (const char *expected[] = { "1 2 2 2", "1 2 2 2 2", "1 2 2 2 2 1", "1 2 2 2 1" },
         **e = expected; e < expected + 4; e++) {
        g_assert_true(shot_redo(shot));
        assert_sheet(shot, *e);
    }
    g_assert_false(shot_can_redo(shot));
    shot_free(shot);
}

static void test_undo_add_drawing_takes_its_frames_back(void)
{
    Shot *shot = shot_on_twos(2);

    shot_go_to(shot, 0);
    shot_add_drawing(shot);
    shot_set_frame_drawing(shot, 6, 1); /* shoot the new drawing at the end too */
    assert_sheet(shot, "1 1 2 2 3 3 2");

    g_assert_true(shot_undo(shot));
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2");
    g_assert_cmpuint(shot_count(shot), ==, 2);
    g_assert_cmpuint(shot->current, ==, 0);

    g_assert_true(shot_redo(shot));
    assert_sheet(shot, "1 1 2 2 3 3");
    g_assert_cmpuint(shot->frame, ==, 2);
    g_assert_true(shot_redo(shot));
    assert_sheet(shot, "1 1 2 2 3 3 2");
    shot_free(shot);
}

static void test_delete_drawing_removes_its_frames_and_undo_puts_them_back(void)
{
    Shot *shot = shot_on_twos(3);

    /* Drawing 2 on frames 3, 4 and 7. */
    shot_set_frame_drawing(shot, 2, 1);
    shot_set_frame_drawing(shot, 6, 1);
    assert_sheet(shot, "1 1 2 2 3 3 2");
    shot_go_to(shot, 1);
    shot_forget_history(shot);

    g_assert_true(shot_delete_drawing(shot));
    assert_sheet(shot, "1 1 2 2"); /* drawing 3 is drawing 2 now */
    g_assert_cmpuint(shot->current, ==, 1);

    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2 3 3 2");
    g_assert_cmpuint(shot_count(shot), ==, 3);
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_cmpuint(shot->frame, ==, 2);

    g_assert_true(shot_redo(shot));
    assert_sheet(shot, "1 1 2 2");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2 3 3 2");
    shot_free(shot);
}

static void test_deleting_every_frame_leaves_an_empty_sheet(void)
{
    Shot *shot = shot_on_twos(2);

    shot_set_frame_drawing(shot, 0, 0);
    shot_set_frame_drawing(shot, 2, 0);
    shot_set_frame_drawing(shot, 3, 0);
    shot_go_to(shot, 1);
    shot_forget_history(shot);
    g_assert_true(shot_delete_drawing(shot));
    assert_sheet(shot, "1 1 1 1");

    shot_go_to(shot, 0);
    g_assert_true(shot_delete_drawing(shot) == FALSE);
    g_assert_cmpuint(shot_count(shot), ==, 1);
    shot_free(shot);

    shot = shot_on_twos(2);
    shot_set_frame_drawing(shot, 0, 1);
    shot_set_frame_drawing(shot, 1, 1);
    shot_forget_history(shot);
    shot_go_to(shot, 0);
    g_assert_true(shot_delete_drawing(shot)); /* drawing 1 was on no frame */
    assert_sheet(shot, "1 1 1 1");
    shot_free(shot);
}

static void test_hold_and_frames_survive_other_edits(void)
{
    Shot *shot = shot_on_twos(2);

    shot_begin_stroke(shot, 1, 1);
    shot_hold_more(shot, 0);
    shot_add_drawing(shot);
    shot_begin_stroke(shot, 2, 2);
    assert_sheet(shot, "1 1 1 2 2 3 3"); /* the new drawing is shot after drawing 1's run */
    while (shot_undo(shot)) {
    }
    assert_sheet(shot, "1 1 2 2");
    while (shot_redo(shot)) {
    }
    assert_sheet(shot, "1 1 1 2 2 3 3");
    shot_free(shot);
}

static void test_delete_frame_closes_the_gap_and_keeps_the_drawings(void)
{
    /* Drawing 2 is shot on frames 3, 4 and 7, as when it has been typed back in. */
    Shot *shot = shot_on_twos(3);
    shot_set_frame_drawing(shot, 6, 1);
    shot_forget_history(shot);
    assert_sheet(shot, "1 1 2 2 3 3 2");

    g_assert_cmpuint(shot->frame, ==, 6);
    g_assert_true(shot_delete_frame(shot, 6));
    assert_sheet(shot, "1 1 2 2 3 3");
    g_assert_cmpuint(shot_count(shot), ==, 3);
    for (guint d = 0; d < 3; d++)
        g_assert_cmpuint(stroke_count(shot, d), ==, d); /* no drawing is touched */
    g_assert_cmpuint(shot->frame, ==, 6); /* now the blank row */

    g_assert_true(shot_delete_frame(shot, 0)); /* later frames move up */
    assert_sheet(shot, "1 2 2 3 3");
    g_assert_cmpuint(shot->frame, ==, 0);
    g_assert_cmpuint(shot->current, ==, 0);
    g_assert_cmpuint(shot_count(shot), ==, 3);

    g_assert_true(shot_delete_frame(shot, 2));
    assert_sheet(shot, "1 2 3 3");
    g_assert_cmpuint(shot->current, ==, 2); /* the sheet is on the frame that moved up */
    g_assert_false(shot_delete_frame(shot, 4)); /* the blank row has no frame */
    g_assert_false(shot_delete_frame(shot, 9));
    shot_free(shot);
}

static void test_delete_frame_undo_redo(void)
{
    Shot *shot = shot_on_twos(3);

    shot_set_frame_drawing(shot, 6, 1);
    shot_select_frame(shot, 3);
    shot_forget_history(shot);
    g_assert_true(shot_delete_frame(shot, 3));
    assert_sheet(shot, "1 1 2 3 3 2");

    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2 3 3 2");
    g_assert_cmpuint(shot->frame, ==, 3);
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_true(shot_redo(shot));
    assert_sheet(shot, "1 1 2 3 3 2");
    shot_free(shot);
}

static void test_deleting_the_last_frame_of_a_drawing_keeps_the_drawing(void)
{
    Shot *shot = shot_on_twos(2);

    g_assert_true(shot_delete_frame(shot, 3));
    g_assert_true(shot_delete_frame(shot, 2));
    assert_sheet(shot, "1 1");
    g_assert_cmpuint(shot_count(shot), ==, 2);
    g_assert_cmpint(xsheet_first_frame(shot, 1), ==, -1);
    g_assert_true(shot_delete_frame(shot, 0));
    g_assert_true(shot_delete_frame(shot, 0));
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 0);
    g_assert_cmpuint(shot->frame, ==, 0);
    g_assert_false(shot_delete_frame(shot, 0));
    shot_free(shot);
}

static void test_insert_frame_opens_a_frame_showing_the_same_drawing(void)
{
    Shot *shot = shot_on_twos(3);

    g_assert_true(shot_select_frame(shot, 2));
    g_assert_true(shot_insert_frame(shot, 2));
    assert_sheet(shot, "1 1 2 2 2 3 3");
    g_assert_cmpuint(shot->frame, ==, 2);
    g_assert_cmpuint(shot->current, ==, 1);

    /* Typing a number then changes just the frame that was opened. */
    g_assert_true(shot_set_frame_drawing(shot, 2, 0));
    assert_sheet(shot, "1 1 1 2 2 3 3");
    g_assert_cmpuint(shot_count(shot), ==, 3);

    g_assert_false(shot_insert_frame(shot, 7)); /* nothing to open on the blank row */
    g_assert_true(shot_undo(shot));
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2 3 3");
    g_assert_true(shot_redo(shot));
    assert_sheet(shot, "1 1 2 2 2 3 3");
    shot_free(shot);
}

/* Drawing 1 on frames 1 to 3, drawing 2 on 4, drawing 3 on 5 and 6. */
static Shot *make_timed_shot(void)
{
    Shot *shot = shot_on_twos(3);

    shot_hold_more(shot, 0);
    shot_hold_less(shot, 3);
    shot_forget_history(shot);
    return shot;
}

static void test_xsheet_maps_frames_to_drawings(void)
{
    Shot *shot = make_timed_shot();

    assert_sheet(shot, "1 1 1 2 3 3");
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 6);
    g_assert_cmpint(xsheet_drawing_at_frame(shot, 6), ==, -1);
    g_assert_cmpint(xsheet_first_frame(shot, 0), ==, 0);
    g_assert_cmpint(xsheet_first_frame(shot, 1), ==, 3);
    g_assert_cmpint(xsheet_first_frame(shot, 2), ==, 4);
    g_assert_cmpint(xsheet_first_frame(shot, 3), ==, -1);
    shot_free(shot);
}

static void test_playback_frame_follows_the_clock(void)
{
    /* 24 frames a second: each frame lasts 1/24 s, about 41667 us. */
    g_assert_cmpuint(xsheet_frame_at_time(0, 6), ==, 0);
    g_assert_cmpuint(xsheet_frame_at_time(41666, 6), ==, 0);
    g_assert_cmpuint(xsheet_frame_at_time(41667, 6), ==, 1);
    g_assert_cmpuint(xsheet_frame_at_time(250000, 6), ==, 0); /* 6 frames in: looped */
    g_assert_cmpuint(xsheet_frame_at_time(G_USEC_PER_SEC, 48), ==, 24);
    g_assert_cmpuint(xsheet_frame_at_time(G_USEC_PER_SEC, 24), ==, 0);
    g_assert_cmpuint(xsheet_frame_at_time(-5, 6), ==, 0);
    g_assert_cmpuint(xsheet_frame_at_time(123456789, 1), ==, 0);
    g_assert_cmpuint(xsheet_frame_at_time(123456789, 0), ==, 0);
}

static void test_xsheet_layout(void)
{
    /* Room for the blank row after the 6 frames. */
    g_assert_cmpint(xsheet_height(6), ==, 7 * XSHEET_ROW_HEIGHT);
    g_assert_cmpint(xsheet_frame_at(6, 0), ==, 0);
    g_assert_cmpint(xsheet_frame_at(6, XSHEET_ROW_HEIGHT - 0.5), ==, 0);
    g_assert_cmpint(xsheet_frame_at(6, XSHEET_ROW_HEIGHT), ==, 1);
    g_assert_cmpint(xsheet_frame_at(6, 6 * XSHEET_ROW_HEIGHT - 1), ==, 5);
    g_assert_cmpint(xsheet_frame_at(6, 6 * XSHEET_ROW_HEIGHT), ==, 6);
    g_assert_cmpint(xsheet_frame_at(6, 7 * XSHEET_ROW_HEIGHT), ==, -1);
    g_assert_cmpint(xsheet_frame_at(6, -1), ==, -1);

    XSheetRect shorter = xsheet_button_rect(3, XSHEET_PART_SHORTER);
    XSheetRect longer = xsheet_button_rect(3, XSHEET_PART_LONGER);
    g_assert_cmpfloat(shorter.x + shorter.width, <=, longer.x);
    g_assert_cmpfloat(longer.x + longer.width, <=, XSHEET_WIDTH);
    g_assert_cmpfloat(shorter.y, >=, xsheet_row_rect(3).y);
    g_assert_cmpfloat(shorter.y + shorter.height, <=, xsheet_row_rect(4).y);
}

static void test_xsheet_click_finds_row_and_buttons(void)
{
    Shot *shot = make_timed_shot(); /* 1 1 1 2 3 3 */
    XSheetRect shorter = xsheet_button_rect(0, XSHEET_PART_SHORTER);
    XSheetRect longer = xsheet_button_rect(0, XSHEET_PART_LONGER);
    double mid_row = XSHEET_ROW_HEIGHT / 2.0;

    /* A held frame is part of its drawing, and its row has no buttons. */
    XSheetHit hit = xsheet_hit(shot, 5, 2 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);
    g_assert_cmpint(hit.frame, ==, 2);
    g_assert_cmpint(hit.drawing, ==, 0);
    hit = xsheet_hit(shot, longer.x + 2, 2 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);

    hit = xsheet_hit(shot, shorter.x + 2, mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_SHORTER);
    g_assert_cmpint(hit.frame, ==, 0);
    g_assert_cmpint(hit.drawing, ==, 0);
    hit = xsheet_hit(shot, longer.x + 2, mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_LONGER);

    /* Drawing 3's run starts on frame 5, which is row 4. */
    longer = xsheet_button_rect(4, XSHEET_PART_LONGER);
    hit = xsheet_hit(shot, longer.x + 2, 4 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_LONGER);
    g_assert_cmpint(hit.frame, ==, 4);
    g_assert_cmpint(hit.drawing, ==, 2);

    /* The blank row can be clicked to type a drawing onto, but has no buttons. */
    hit = xsheet_hit(shot, longer.x + 2, 6 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);
    g_assert_cmpint(hit.frame, ==, 6);
    g_assert_cmpint(hit.drawing, ==, -1);

    hit = xsheet_hit(shot, 5, 7 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_NONE);
    g_assert_cmpint(hit.frame, ==, -1);
    shot_free(shot);
}

/* A run of the same drawing twice, with something between, is two runs, each
 * with its own buttons. */
static void test_a_drawing_repeated_has_a_run_each_time(void)
{
    Shot *shot = shot_on_twos(2);

    shot_set_frame_drawing(shot, 2, 0);
    shot_set_frame_drawing(shot, 3, 0); /* 1 1 1 1: one run */
    XSheetHit hit = xsheet_hit(shot, xsheet_button_rect(2, XSHEET_PART_LONGER).x + 2,
                               2 * XSHEET_ROW_HEIGHT + XSHEET_ROW_HEIGHT / 2.0);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);

    shot_set_frame_drawing(shot, 2, 1); /* 1 1 2 1 */
    hit = xsheet_hit(shot, xsheet_button_rect(3, XSHEET_PART_LONGER).x + 2,
                     3 * XSHEET_ROW_HEIGHT + XSHEET_ROW_HEIGHT / 2.0);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_LONGER);
    g_assert_cmpint(hit.drawing, ==, 0);
    shot_free(shot);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/shot/new", test_new_shot_has_one_blank_drawing);
    g_test_add_func("/shot/add-after-current", test_add_drawing_goes_after_current);
    g_test_add_func("/shot/step-stops-at-ends", test_step_stops_at_ends);
    g_test_add_func("/shot/strokes-per-drawing", test_strokes_belong_to_their_drawing);
    g_test_add_func("/shot/previous-drawing", test_previous_drawing);
    g_test_add_func("/shot/next-drawing", test_next_drawing);
    g_test_add_func("/undo/stroke", test_undo_redo_stroke);
    g_test_add_func("/undo/add-drawing", test_undo_redo_add_drawing);
    g_test_add_func("/undo/goes-to-drawing", test_undo_goes_to_the_drawing_changed);
    g_test_add_func("/undo/everything", test_undo_everything_in_order);
    g_test_add_func("/undo/new-edit-clears-redo", test_new_edit_clears_redo);
    g_test_add_func("/undo/edit-state", test_edit_state_tracks_saved_point);
    g_test_add_func("/render/paper-fit", test_paper_fits_at_four_by_three);
    g_test_add_func("/render/pencil", test_render_draws_pencil_on_paper);
    g_test_add_func("/delete/and-undo", test_delete_drawing_and_undo);
    g_test_add_func("/delete/last", test_delete_last_drawing);
    g_test_add_func("/delete/only-drawing", test_cannot_delete_only_drawing);
    g_test_add_func("/delete/mixed", test_delete_mixed_with_other_edits);
    g_test_add_func("/delete/after-opening", test_delete_after_opening);
    g_test_add_func("/strip/layout", test_strip_layout);
    g_test_add_func("/strip/click", test_strip_click_finds_drawing);
    g_test_add_func("/render/thumbnail", test_thumbnail_shows_lines);
    g_test_add_func("/render/light-box", test_light_box_shows_drawings_either_side);
    g_test_add_func("/sheet/start-on-twos", test_drawings_start_on_twos);
    g_test_add_func("/sheet/inbetween", test_inbetween_goes_after_the_run_it_follows);
    g_test_add_func("/sheet/add-from-blank-row", test_add_drawing_from_the_blank_row_goes_last);
    g_test_add_func("/sheet/runs", test_runs);
    g_test_add_func("/sheet/select-frame", test_select_frame_makes_its_drawing_current);
    g_test_add_func("/sheet/go-to-drawing", test_going_to_a_drawing_goes_to_its_first_frame);
    g_test_add_func("/sheet/shoot-back-down", test_shoot_drawings_back_down_again);
    g_test_add_func("/sheet/set-frame", test_set_frame_drawing_changes_one_frame);
    g_test_add_func("/sheet/drawing-on-no-frame", test_drawings_can_be_on_no_frame);
    g_test_add_func("/sheet/hold-more-less", test_hold_more_and_less);
    g_test_add_func("/sheet/runs-are-separate", test_a_run_in_the_middle_of_another_is_its_own);
    g_test_add_func("/sheet/undo-redo", test_undo_redo_frame_edits);
    g_test_add_func("/sheet/undo-add-drawing", test_undo_add_drawing_takes_its_frames_back);
    g_test_add_func("/sheet/delete-drawing", test_delete_drawing_removes_its_frames_and_undo_puts_them_back);
    g_test_add_func("/sheet/delete-empties", test_deleting_every_frame_leaves_an_empty_sheet);
    g_test_add_func("/sheet/other-edits", test_hold_and_frames_survive_other_edits);
    g_test_add_func("/sheet/delete-frame", test_delete_frame_closes_the_gap_and_keeps_the_drawings);
    g_test_add_func("/sheet/delete-frame-undo", test_delete_frame_undo_redo);
    g_test_add_func("/sheet/delete-last-frame-of-drawing", test_deleting_the_last_frame_of_a_drawing_keeps_the_drawing);
    g_test_add_func("/sheet/insert-frame", test_insert_frame_opens_a_frame_showing_the_same_drawing);
    g_test_add_func("/xsheet/frames-to-drawings", test_xsheet_maps_frames_to_drawings);
    g_test_add_func("/xsheet/playback-clock", test_playback_frame_follows_the_clock);
    g_test_add_func("/xsheet/layout", test_xsheet_layout);
    g_test_add_func("/xsheet/click", test_xsheet_click_finds_row_and_buttons);
    g_test_add_func("/xsheet/repeated-drawing", test_a_drawing_repeated_has_a_run_each_time);
    return g_test_run();
}
