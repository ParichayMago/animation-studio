#include <math.h>

#include "camera.h"
#include "fill.h"
#include "render.h"
#include "strip.h"
#include "xsheet.h"
#include "shot.h"
#include "sound.h"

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
    render_pencil_segment(cr, &rect, a, b, PENCIL_RGB);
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
    g_assert_true(shot_go_to(shot, 0)); /* the light box goes back to the strip's order */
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

static void test_shoot_on_twos_fills_two_frames_each(void)
{
    Shot *shot = shot_on_twos(3);
    guint at = xsheet_frame_count(shot); /* the blank row */

    /* 8 and 7 and 6 typed back down on twos: the ball returns. */
    g_assert_true(shot_shoot_drawing(shot, at, 1, 2));
    g_assert_cmpuint(shot->frame, ==, at + 1);
    g_assert_true(shot_shoot_drawing(shot, at + 2, 0, 2));
    assert_sheet(shot, "1 1 2 2 3 3 2 2 1 1");
    g_assert_cmpuint(shot_count(shot), ==, 3);
    g_assert_cmpuint(shot->current, ==, 0);

    /* Over frames that exist it replaces them, and a number can run off the end. */
    g_assert_true(shot_shoot_drawing(shot, 3, 2, 2));
    assert_sheet(shot, "1 1 2 3 3 3 2 2 1 1");
    g_assert_true(shot_shoot_drawing(shot, 9, 2, 2));
    assert_sheet(shot, "1 1 2 3 3 3 2 2 1 3 3");
    shot_free(shot);
}

static void test_shoot_one_frame_is_a_plain_set(void)
{
    Shot *shot = shot_on_twos(2);

    g_assert_true(shot_shoot_drawing(shot, 1, 1, 1));
    assert_sheet(shot, "1 2 2 2");
    g_assert_cmpuint(shot->frame, ==, 1);
    g_assert_false(shot_shoot_drawing(shot, 1, 1, 1));
    g_assert_false(shot_shoot_drawing(shot, 1, 5, 2)); /* no such drawing */
    g_assert_false(shot_shoot_drawing(shot, 9, 0, 2)); /* past the blank row */
    assert_sheet(shot, "1 2 2 2");
    shot_free(shot);
}

static void test_a_shot_of_two_frames_is_one_undo(void)
{
    Shot *shot = shot_on_twos(3);
    guint64 before = shot_edit_state(shot);

    shot_shoot_drawing(shot, 6, 1, 2);
    shot_shoot_drawing(shot, 8, 0, 2);
    assert_sheet(shot, "1 1 2 2 3 3 2 2 1 1");

    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2 3 3 2 2");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 2 3 3");
    g_assert_false(shot_can_undo(shot));
    g_assert_cmpuint(shot_edit_state(shot), ==, before);

    g_assert_true(shot_redo(shot));
    assert_sheet(shot, "1 1 2 2 3 3 2 2");
    g_assert_true(shot_redo(shot));
    assert_sheet(shot, "1 1 2 2 3 3 2 2 1 1");
    g_assert_false(shot_can_redo(shot));
    shot_free(shot);
}

static void test_a_shot_that_changes_one_frame_still_undoes_cleanly(void)
{
    Shot *shot = shot_on_twos(2);

    /* Frame 2 already shows drawing 2, so only frame 3 changes. */
    shot_set_frame_drawing(shot, 3, 0);
    shot_forget_history(shot);
    g_assert_true(shot_shoot_drawing(shot, 2, 1, 2));
    assert_sheet(shot, "1 1 2 2");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 1");
    g_assert_false(shot_can_undo(shot)); /* the edit before the history was cleared */

    shot_set_frame_drawing(shot, 0, 1);       /* 2 1 2 1 */
    shot_shoot_drawing(shot, 1, 1, 2);         /* 2 2 2 1: one frame changed, one already was */
    shot_shoot_drawing(shot, 3, 1, 2);         /* 2 2 2 2 2: one changed, one added */
    assert_sheet(shot, "2 2 2 2 2");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "2 2 2 1");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "2 1 2 1");
    g_assert_true(shot_undo(shot));
    assert_sheet(shot, "1 1 2 1");
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

/* 1 1 2 2 3 3 2 1: out on twos to drawing 3, then back down the same way. */
static Shot *shot_there_and_back(void)
{
    Shot *shot = shot_on_twos(3);

    shot_set_frame_drawing(shot, 6, 1);
    shot_set_frame_drawing(shot, 7, 0);
    shot_forget_history(shot);
    return shot;
}

static void assert_light_box(const Shot *shot, int before, int after)
{
    Drawing *previous = shot_previous_drawing(shot);
    Drawing *next = shot_next_drawing(shot);

    if (before < 0)
        g_assert_null(previous);
    else
        g_assert_true(previous == g_ptr_array_index(shot->drawings, (guint)before));
    if (after < 0)
        g_assert_null(next);
    else
        g_assert_true(next == g_ptr_array_index(shot->drawings, (guint)after));
}

static void test_light_box_follows_the_sheet_when_moving_along_it(void)
{
    Shot *shot = shot_there_and_back();

    /* Drawing 2 on the way back, between 3 before it and 1 after: the strip
     * would say 1 before and 3 after. */
    g_assert_true(shot_select_frame(shot, 6));
    g_assert_cmpuint(shot->current, ==, 1);
    assert_light_box(shot, 2, 0);

    shot_select_frame(shot, 7);
    assert_light_box(shot, 1, -1);
    shot_select_frame(shot, 0);
    assert_light_box(shot, -1, 1);

    /* On the way out the sheet and the strip agree. */
    shot_select_frame(shot, 3);
    assert_light_box(shot, 0, 2);

    /* Either frame of a held drawing sees the drawings on either side of it. */
    shot_select_frame(shot, 5);
    assert_light_box(shot, 1, 1);
    shot_select_frame(shot, 4);
    assert_light_box(shot, 1, 1);
    shot_free(shot);
}

static void test_light_box_from_the_blank_row_looks_back_along_the_sheet(void)
{
    Shot *shot = shot_there_and_back();

    shot_select_frame(shot, 6);
    shot_select_frame(shot, 8);
    g_assert_cmpuint(shot->current, ==, 1);
    assert_light_box(shot, 0, -1);

    shot_select_frame(shot, 7);
    shot_select_frame(shot, 8);
    assert_light_box(shot, 1, -1);
    shot_free(shot);
}

static void test_light_box_follows_the_strip_when_moving_along_it(void)
{
    Shot *shot = shot_there_and_back();

    shot_select_frame(shot, 6);
    assert_light_box(shot, 2, 0);
    g_assert_true(shot_step(shot, +1)); /* drawing 3 */
    assert_light_box(shot, 1, -1);
    g_assert_true(shot_step(shot, -1));
    assert_light_box(shot, 0, 2);

    /* Back to the sheet, and typing a number on it is moving along the sheet too. */
    shot_select_frame(shot, 7);
    assert_light_box(shot, 1, -1);
    shot_set_frame_drawing(shot, 7, 2);
    assert_light_box(shot, 1, -1);
    g_assert_true(shot_go_to(shot, 2)); /* it was already the current drawing */
    assert_light_box(shot, 1, -1);
    shot_go_to(shot, 0);
    assert_light_box(shot, -1, 1);

    /* Adding a drawing and undoing things are moves by drawing. */
    shot_select_frame(shot, 6);
    shot_add_drawing(shot); /* the new drawing 3, between 2 and the old 3 */
    assert_light_box(shot, 1, 3);
    shot_free(shot);
}

static void test_light_box_sheet_neighbours_follow_edits(void)
{
    Shot *shot = shot_there_and_back();

    shot_select_frame(shot, 6);
    shot_set_frame_drawing(shot, 7, 2); /* 1 1 2 2 3 3 2 3 */
    shot_select_frame(shot, 6);
    assert_light_box(shot, 2, 2);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->frame, ==, 7);
    shot_select_frame(shot, 6);
    assert_light_box(shot, 2, 0);
    shot_free(shot);
}

static void assert_range(const Shot *shot, guint first, guint last)
{
    guint f = 99, l = 99;

    g_assert_true(shot_play_range(shot, &f, &l));
    g_assert_cmpuint(f, ==, first);
    g_assert_cmpuint(l, ==, last);
}

static void assert_marks(const Shot *shot, int first, int last)
{
    g_assert_cmpint(shot->mark_first, ==, first);
    g_assert_cmpint(shot->mark_last, ==, last);
}

static void test_play_range_is_the_whole_shot_until_marked(void)
{
    Shot *shot = shot_on_twos(8); /* 16 frames */

    assert_range(shot, 0, 15);
    assert_marks(shot, -1, -1);
    g_assert_false(shot_clear_marks(shot));

    g_assert_true(shot_mark_first(shot, 7));
    assert_range(shot, 7, 15);
    g_assert_true(shot_mark_last(shot, 13));
    assert_range(shot, 7, 13);
    g_assert_true(shot_clear_marks(shot));
    assert_range(shot, 0, 15);
    g_assert_true(shot_mark_last(shot, 3));
    assert_range(shot, 0, 3);

    g_assert_false(shot_mark_first(shot, 16)); /* the blank row can't be marked */
    g_assert_false(shot_mark_last(shot, 40));
    assert_marks(shot, -1, 3);
    shot_free(shot);
}

static void test_marks_are_not_edits(void)
{
    Shot *shot = shot_on_twos(3);
    guint64 before = shot_edit_state(shot);

    shot_mark_first(shot, 1);
    shot_mark_last(shot, 4);
    g_assert_cmpuint(shot_edit_state(shot), ==, before);
    g_assert_false(shot_can_undo(shot));
    shot_clear_marks(shot);
    shot_free(shot);
}

static void test_marking_past_the_other_mark_removes_it(void)
{
    Shot *shot = shot_on_twos(8);

    shot_mark_first(shot, 4);
    shot_mark_last(shot, 9);
    shot_mark_first(shot, 11); /* after the last mark */
    assert_marks(shot, 11, -1);
    shot_mark_last(shot, 6); /* before the first mark */
    assert_marks(shot, -1, 6);
    shot_mark_first(shot, 6); /* a single frame is a fine range */
    assert_marks(shot, 6, 6);
    assert_range(shot, 6, 6);
    shot_free(shot);
}

static void test_marks_follow_their_frames(void)
{
    Shot *shot = shot_on_twos(8);

    shot_mark_first(shot, 7);
    shot_mark_last(shot, 13);

    shot_insert_frame(shot, 2);
    assert_marks(shot, 8, 14);
    shot_delete_frame(shot, 0);
    assert_marks(shot, 7, 13);
    shot_insert_frame(shot, 7); /* opened at the first mark: it moves down with its frame */
    assert_marks(shot, 8, 14);
    shot_insert_frame(shot, 15); /* after the last mark: no change */
    assert_marks(shot, 8, 14);
    shot_delete_frame(shot, 15);
    shot_delete_frame(shot, 10); /* inside the range: it shrinks */
    assert_marks(shot, 8, 13);

    /* The marks aren't undone, but they move as the frames do. */
    g_assert_true(shot_undo(shot));
    assert_marks(shot, 8, 14);
    g_assert_true(shot_redo(shot));
    assert_marks(shot, 8, 13);
    shot_free(shot);
}

static void test_marks_go_when_their_frames_do(void)
{
    Shot *shot = shot_on_twos(6); /* 12 frames */

    shot_mark_first(shot, 3);
    shot_mark_last(shot, 3);
    shot_delete_frame(shot, 3);
    assert_marks(shot, -1, -1);

    shot_mark_first(shot, 5);
    shot_mark_last(shot, 6);
    shot_delete_frame(shot, 6); /* the last frame marked: the one before is the end now */
    assert_marks(shot, 5, 5);
    shot_delete_frame(shot, 5);
    assert_marks(shot, -1, -1);

    shot_mark_first(shot, 4);
    shot_delete_frame(shot, 4); /* the first mark stays on the frame that moved up */
    assert_marks(shot, 4, -1);
    shot_mark_first(shot, 7); /* 8 frames are left, 0 to 7 */
    shot_delete_frame(shot, 7);
    assert_marks(shot, -1, -1); /* nothing left to start from */

    shot_mark_last(shot, 0);
    shot_delete_frame(shot, 0);
    assert_marks(shot, -1, -1);
    shot_free(shot);
}

static void test_marks_follow_added_and_deleted_drawings(void)
{
    Shot *shot = shot_on_twos(3); /* 1 1 2 2 3 3 */

    shot_mark_first(shot, 4);
    shot_mark_last(shot, 5);
    shot_go_to(shot, 0);
    shot_select_frame(shot, 0);
    shot_add_drawing(shot); /* two frames after drawing 1's run */
    assert_marks(shot, 6, 7);
    g_assert_true(shot_undo(shot));
    assert_marks(shot, 4, 5);
    g_assert_true(shot_redo(shot));
    assert_marks(shot, 6, 7);

    shot_go_to(shot, 1);
    shot_delete_drawing(shot); /* drops frames 2 and 3 */
    assert_marks(shot, 4, 5);
    assert_range(shot, 4, 5);
    shot_free(shot);
}

static void test_playback_loops_over_a_range(void)
{
    /* Frames 8 to 14 (counting from 0, 7 to 13): 7 frames, then round again. */
    g_assert_cmpuint(xsheet_frame_in_range(0, 7, 13), ==, 7);
    g_assert_cmpuint(xsheet_frame_in_range(41667, 7, 13), ==, 8);
    g_assert_cmpuint(xsheet_frame_in_range(6 * 41667, 7, 13), ==, 13);
    g_assert_cmpuint(xsheet_frame_in_range(7 * 41667, 7, 13), ==, 7);
    g_assert_cmpuint(xsheet_frame_in_range(15 * 41667, 7, 13), ==, 8);
    g_assert_cmpuint(xsheet_frame_in_range(123456, 5, 5), ==, 5);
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

    XSheetRect shorter = xsheet_button_rect(0, 3, XSHEET_PART_SHORTER);
    XSheetRect longer = xsheet_button_rect(0, 3, XSHEET_PART_LONGER);
    g_assert_cmpfloat(shorter.x + shorter.width, <=, longer.x);
    g_assert_cmpfloat(longer.x + longer.width, <=, xsheet_width(1));
    g_assert_cmpfloat(shorter.y, >=, xsheet_row_rect(1, 3).y);
    g_assert_cmpfloat(shorter.y + shorter.height, <=, xsheet_row_rect(1, 4).y);
}

static void test_xsheet_click_finds_row_and_buttons(void)
{
    Shot *shot = make_timed_shot(); /* 1 1 1 2 3 3 */
    XSheetRect shorter = xsheet_button_rect(0, 0, XSHEET_PART_SHORTER);
    XSheetRect longer = xsheet_button_rect(0, 0, XSHEET_PART_LONGER);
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
    longer = xsheet_button_rect(0, 4, XSHEET_PART_LONGER);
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
    XSheetHit hit = xsheet_hit(shot, xsheet_button_rect(0, 2, XSHEET_PART_LONGER).x + 2,
                               2 * XSHEET_ROW_HEIGHT + XSHEET_ROW_HEIGHT / 2.0);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);

    shot_set_frame_drawing(shot, 2, 1); /* 1 1 2 1 */
    hit = xsheet_hit(shot, xsheet_button_rect(0, 3, XSHEET_PART_LONGER).x + 2,
                     3 * XSHEET_ROW_HEIGHT + XSHEET_ROW_HEIGHT / 2.0);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_LONGER);
    g_assert_cmpint(hit.drawing, ==, 0);
    shot_free(shot);
}

/* Levels */

static guint column_len(const Shot *shot, guint level)
{
    return ((Level *)g_ptr_array_index(shot->levels, level))->frames->len;
}

static guint level_drawings(const Shot *shot, guint level)
{
    return ((Level *)g_ptr_array_index(shot->levels, level))->drawings->len;
}

/* The drawing numbers shot in a level's column, such as "1 1 2". */
static char *column(const Shot *shot, guint level)
{
    GString *out = g_string_new(NULL);

    for (guint f = 0; f < column_len(shot, level); f++)
        g_string_append_printf(out, "%s%d", f > 0 ? " " : "",
                               xsheet_level_drawing_at_frame(shot, level, f) + 1);
    return g_string_free(out, FALSE);
}

static void assert_column(const Shot *shot, guint level, const char *expected)
{
    char *actual = column(shot, level);

    g_assert_cmpstr(actual, ==, expected);
    g_free(actual);
}

static void test_a_new_shot_has_one_level(void)
{
    Shot *shot = shot_new();

    g_assert_cmpuint(shot_level_count(shot), ==, 1);
    g_assert_cmpuint(shot->level, ==, 0);
    g_assert_false(shot_can_delete_level(shot));
    g_assert_false(shot_delete_level(shot));
    g_assert_cmpuint(shot_level_count(shot), ==, 1);
    shot_free(shot);
}

static void test_a_new_level_holds_its_first_drawing_through_the_shot(void)
{
    Shot *shot = shot_on_twos(4); /* 8 frames */

    shot_add_level(shot);
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(shot_count(shot), ==, 1);
    g_assert_cmpuint(shot->current, ==, 0);
    assert_column(shot, 1, "1 1 1 1 1 1 1 1");
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 8);
    g_assert_cmpuint(shot->frame, ==, 0);

    /* The first level is as it was. */
    assert_column(shot, 0, "1 1 2 2 3 3 4 4");
    g_assert_cmpuint(level_drawings(shot, 0), ==, 4);
    shot_free(shot);
}

static void test_a_level_added_to_an_empty_sheet_gets_a_default_hold(void)
{
    Shot *shot = shot_new();

    shot_delete_frame(shot, 0);
    shot_delete_frame(shot, 0);
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 0);
    shot_add_level(shot);
    assert_column(shot, 1, "1 1");
    shot_free(shot);
}

static void test_levels_stack_above_the_selected_one(void)
{
    Shot *shot = shot_new();
    Level *first = g_ptr_array_index(shot->levels, 0);
    Level *top = shot_add_level(shot);

    shot_select_level(shot, 0);
    Level *middle = shot_add_level(shot);
    g_assert_cmpuint(shot_level_count(shot), ==, 3);
    g_assert_true(g_ptr_array_index(shot->levels, 0) == first);
    g_assert_true(g_ptr_array_index(shot->levels, 1) == middle);
    g_assert_true(g_ptr_array_index(shot->levels, 2) == top);
    g_assert_cmpuint(shot->level, ==, 1);
    shot_free(shot);
}

static void test_drawings_and_columns_belong_to_their_level(void)
{
    Shot *shot = shot_on_twos(3); /* level 1: 1 1 2 2 3 3 */

    shot_add_level(shot);
    shot_add_drawing(shot); /* level 2: a second drawing, after the first one's run */
    g_assert_cmpuint(shot_count(shot), ==, 2);
    assert_column(shot, 1, "1 1 1 1 1 1 2 2");
    assert_column(shot, 0, "1 1 2 2 3 3");
    g_assert_cmpuint(level_drawings(shot, 0), ==, 3);
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 8);

    shot_select_level(shot, 0);
    g_assert_cmpuint(shot_count(shot), ==, 3);
    assert_column(shot, 0, "1 1 2 2 3 3");
    shot_free(shot);
}

static void test_strokes_go_on_the_selected_level(void)
{
    Shot *shot = shot_on_twos(2);
    Drawing *ball = shot_current_drawing(shot);

    shot_add_level(shot);
    Drawing *ground = shot_current_drawing(shot);
    g_assert_true(ground != ball);
    shot_begin_stroke(shot, 1, 1);
    g_assert_cmpuint(ground->strokes->len, ==, 1);
    g_assert_cmpuint(ball->strokes->len, ==, 0);

    shot_select_level(shot, 0);
    g_assert_true(shot_current_drawing(shot) == ball);
    shot_begin_stroke(shot, 2, 2);
    g_assert_cmpuint(ground->strokes->len, ==, 1);
    g_assert_cmpuint(ball->strokes->len, ==, 1);
    shot_free(shot);
}

static void test_selecting_a_level_stays_on_the_row(void)
{
    Shot *shot = shot_on_twos(3); /* 1 1 2 2 3 3 */

    shot_add_level(shot);
    shot_add_drawing(shot); /* level 2: 1 1 1 1 1 1 2 2 */
    shot_select_level(shot, 0);
    shot_select_frame(shot, 3);
    g_assert_cmpuint(shot->current, ==, 1);

    g_assert_true(shot_select_level(shot, 1));
    g_assert_cmpuint(shot->frame, ==, 3);
    g_assert_cmpuint(shot->current, ==, 0); /* the ground's drawing 1 is on row 4 */
    shot_select_frame(shot, 7);
    g_assert_cmpuint(shot->current, ==, 1);

    shot_select_level(shot, 0);
    g_assert_cmpuint(shot->frame, ==, 7);
    g_assert_cmpuint(shot->current, ==, 1); /* level 1 ended at frame 6: it remembers */
    g_assert_false(shot_select_level(shot, 0));
    g_assert_false(shot_select_level(shot, 2));
    shot_free(shot);
}

static void test_a_short_column_ends_while_the_shot_goes_on(void)
{
    Shot *shot = shot_on_twos(3);

    shot_add_level(shot);
    shot_select_level(shot, 0);
    shot_hold_more(shot, 0);
    shot_hold_more(shot, 0); /* level 1: 1 1 1 1 2 2 3 3, level 2 still 6 frames */
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 8);
    g_assert_cmpuint(column_len(shot, 1), ==, 6);
    g_assert_cmpint(xsheet_level_drawing_at_frame(shot, 1, 5), ==, 0);
    g_assert_cmpint(xsheet_level_drawing_at_frame(shot, 1, 6), ==, -1);
    g_assert_null(shot_level_drawing_at(shot, 1, 6));
    g_assert_nonnull(shot_level_drawing_at(shot, 1, 5));
    g_assert_null(shot_level_drawing_at(shot, 2, 0));

    /* The sheet can go to rows only another column has. */
    shot_select_level(shot, 1);
    g_assert_true(shot_select_frame(shot, 7));
    g_assert_cmpuint(shot->frame, ==, 7);
    g_assert_cmpuint(shot->current, ==, 0);
    g_assert_true(shot_select_frame(shot, 8));
    g_assert_false(shot_select_frame(shot, 9));
    shot_free(shot);
}

static void test_shooting_past_a_columns_end_holds_its_last_drawing(void)
{
    Shot *shot = shot_on_twos(3);

    shot_add_level(shot);
    shot_add_drawing(shot);  /* level 2: 1 1 1 1 1 1 2 2 */
    shot_select_level(shot, 0);
    shot_set_frame_drawing(shot, 5, 0);
    shot_select_level(shot, 1);
    shot_forget_history(shot);

    /* Level 1 is 6 frames, level 2 is 8. Shoot level 1's drawing 3 on frame 8. */
    shot_select_level(shot, 0);
    g_assert_true(shot_shoot_drawing(shot, 7, 2, 1));
    assert_column(shot, 0, "1 1 2 2 3 1 1 3");
    g_assert_true(shot_undo(shot));
    assert_column(shot, 0, "1 1 2 2 3 1");
    g_assert_true(shot_redo(shot));
    assert_column(shot, 0, "1 1 2 2 3 1 1 3");
    shot_free(shot);
}

static void test_shooting_beyond_the_sheet_is_refused(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    g_assert_false(shot_set_frame_drawing(shot, 5, 0));
    g_assert_cmpuint(column_len(shot, 1), ==, 4);
    shot_free(shot);
}

static void test_padding_an_empty_column_holds_the_new_drawing(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_add_drawing(shot);
    shot_select_frame(shot, 0);
    for (int i = 0; i < 6; i++)
        shot_delete_frame(shot, 0);
    g_assert_cmpuint(column_len(shot, 1), ==, 0);
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 4);
    shot_forget_history(shot);

    g_assert_true(shot_shoot_drawing(shot, 3, 1, 1));
    assert_column(shot, 1, "2 2 2 2");
    g_assert_true(shot_undo(shot));
    assert_column(shot, 1, "");
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

static void test_run_buttons_and_frame_edits_work_on_the_selected_column(void)
{
    Shot *shot = shot_on_twos(2); /* 1 1 2 2 */

    shot_add_level(shot);
    shot_hold_more(shot, 0);
    assert_column(shot, 1, "1 1 1 1 1");
    assert_column(shot, 0, "1 1 2 2");
    g_assert_cmpuint(shot_level_run_start(shot, 1, 3), ==, 0);
    g_assert_cmpuint(shot_level_run_end(shot, 1, 3), ==, 5);
    g_assert_cmpuint(shot_level_run_end(shot, 0, 3), ==, 4);
    g_assert_cmpuint(shot_level_run_start(shot, 0, 3), ==, 2);

    shot_delete_frame(shot, 1);
    assert_column(shot, 1, "1 1 1 1");
    assert_column(shot, 0, "1 1 2 2");
    shot_free(shot);
}

static void test_undo_and_redo_adding_a_level(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_begin_stroke(shot, 5, 5);
    g_assert_true(shot_undo(shot)); /* the stroke */
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 0);
    g_assert_true(shot_undo(shot)); /* the level */
    g_assert_cmpuint(shot_level_count(shot), ==, 1);
    g_assert_cmpuint(shot->level, ==, 0);
    assert_column(shot, 0, "1 1 2 2");
    g_assert_false(shot_can_undo(shot));

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_cmpuint(shot->level, ==, 1);
    assert_column(shot, 1, "1 1 1 1");
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);
    shot_free(shot);
}

static void test_deleting_a_level_and_undoing_it(void)
{
    Shot *shot = shot_on_twos(2);
    Drawing *ball = shot_current_drawing(shot);

    shot_add_level(shot);
    Drawing *ground = shot_current_drawing(shot);
    drawing_begin_stroke(ground, 1, 2);
    shot_add_drawing(shot);
    shot_add_level(shot); /* three levels, the top selected */
    shot_select_level(shot, 1);
    shot_forget_history(shot);

    g_assert_true(shot_delete_level(shot));
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_cmpuint(shot->level, ==, 1); /* the level that was above */
    g_assert_true(shot_current_drawing(shot) != ground);
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 6);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot_level_count(shot), ==, 3);
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(shot_count(shot), ==, 2);
    g_assert_true(g_ptr_array_index(shot->drawings, 0) == ground);
    g_assert_cmpuint(ground->strokes->len, ==, 1);
    assert_column(shot, 1, "1 1 1 1 2 2");
    g_assert_true(shot_level_drawing_at(shot, 0, 0) == ball);

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_true(shot_undo(shot));
    shot_free(shot);
}

static void test_deleting_the_top_level_selects_the_one_below(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_forget_history(shot);
    g_assert_true(shot_delete_level(shot));
    g_assert_cmpuint(shot->level, ==, 0);
    assert_column(shot, 0, "1 1 2 2");
    g_assert_false(shot_delete_level(shot));
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->level, ==, 1);
    shot_free(shot);
}

static void test_deleting_a_level_that_made_the_sheet_longer_shortens_it(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_hold_more(shot, 0);
    shot_hold_more(shot, 0); /* level 2 is 6 frames, level 1 is 4 */
    shot_select_frame(shot, 6);
    g_assert_cmpuint(shot->frame, ==, 6);
    shot_forget_history(shot);

    g_assert_true(shot_delete_level(shot));
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 4);
    g_assert_cmpuint(shot->frame, ==, 4); /* the blank row of what is left */
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 6);
    shot_free(shot);
}

static void test_undo_goes_to_the_level_it_changed(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_begin_stroke(shot, 1, 1);
    shot_select_level(shot, 0);
    shot_begin_stroke(shot, 2, 2);
    shot_select_level(shot, 1);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->level, ==, 0);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 0);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 0);
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot->level, ==, 0);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);
    shot_free(shot);
}

static void test_edits_to_a_level_undo_after_other_levels_were_added(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_drawing(shot); /* level 1, drawing 3 */
    shot_add_level(shot);
    shot_add_drawing(shot);
    shot_select_level(shot, 0);

    while (shot_undo(shot))
        ;
    g_assert_cmpuint(shot_level_count(shot), ==, 1);
    g_assert_cmpuint(shot_count(shot), ==, 2);
    assert_column(shot, 0, "1 1 2 2");
    while (shot_redo(shot))
        ;
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    assert_column(shot, 0, "1 1 2 2 3 3");
    assert_column(shot, 1, "1 1 1 1 1 1 2 2");
    shot_free(shot);
}

static void test_level_edits_count_as_changes(void)
{
    Shot *shot = shot_new();
    guint64 saved = shot_edit_state(shot);

    shot_add_level(shot);
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);
    shot_undo(shot);
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    shot_free(shot);
}

static void test_deleting_a_drawing_leaves_the_other_levels_alone(void)
{
    Shot *shot = shot_on_twos(3);

    shot_add_level(shot);
    shot_add_drawing(shot);
    shot_go_to(shot, 1);
    g_assert_true(shot_delete_drawing(shot));
    assert_column(shot, 1, "1 1 1 1 1 1");
    assert_column(shot, 0, "1 1 2 2 3 3");
    shot_select_level(shot, 0);
    g_assert_cmpuint(shot_count(shot), ==, 3);
    shot_free(shot);
}

static void test_playback_covers_the_longest_column(void)
{
    Shot *shot = shot_on_twos(2);
    guint first, last;

    shot_add_level(shot);
    shot_hold_more(shot, 0);
    shot_hold_more(shot, 0);
    shot_select_level(shot, 0);
    g_assert_true(shot_play_range(shot, &first, &last));
    g_assert_cmpuint(first, ==, 0);
    g_assert_cmpuint(last, ==, 5);
    g_assert_true(shot_mark_last(shot, 5));
    g_assert_false(shot_mark_last(shot, 6));
    shot_free(shot);
}

static void test_marks_stay_on_rows_past_the_edited_column(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_hold_more(shot, 0);
    shot_hold_more(shot, 0);
    shot_hold_more(shot, 0); /* level 2 has 7 frames, level 1 has 4 */
    shot_select_level(shot, 0);
    shot_mark_first(shot, 5);
    shot_mark_last(shot, 6);

    shot_insert_frame(shot, 0);
    g_assert_cmpint(shot->mark_first, ==, 5);
    g_assert_cmpint(shot->mark_last, ==, 6);
    shot_delete_frame(shot, 0);
    g_assert_cmpint(shot->mark_first, ==, 5);
    g_assert_cmpint(shot->mark_last, ==, 6);

    /* Marks on frames the edited column does have follow them. */
    shot_clear_marks(shot);
    shot_mark_first(shot, 2);
    shot_insert_frame(shot, 0);
    g_assert_cmpint(shot->mark_first, ==, 3);
    shot_free(shot);
}

static void test_the_light_box_looks_along_the_selected_level_only(void)
{
    Shot *shot = shot_on_twos(3);
    Drawing *second = g_ptr_array_index(shot->drawings, 1);

    shot_add_level(shot);
    shot_add_drawing(shot);
    Drawing *ground_two = shot_current_drawing(shot);
    shot_go_to(shot, 0);
    g_assert_null(shot_previous_drawing(shot));
    g_assert_true(shot_next_drawing(shot) == ground_two);

    shot_select_level(shot, 0);
    shot_go_to(shot, 1);
    g_assert_true(shot_previous_drawing(shot) == g_ptr_array_index(shot->drawings, 0));
    g_assert_true(shot_current_drawing(shot) == second);
    shot_free(shot);
}

static void draw_line(Drawing *drawing, double x0, double y0, double x1, double y1)
{
    Stroke *stroke = drawing_begin_stroke(drawing, x0, y0);
    stroke_add_point(stroke, x1, y1);
}

static void test_every_level_shows_on_the_paper(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248); /* one pixel per paper unit */
    Shot *shot = shot_on_twos(2);

    /* The ball: a vertical line on drawing 1, a different one on drawing 2. */
    draw_line(g_ptr_array_index(shot->drawings, 0), 400, 0, 400, PAPER_HEIGHT);
    draw_line(g_ptr_array_index(shot->drawings, 1), 800, 0, 800, PAPER_HEIGHT);
    /* The ground: one horizontal line, shot on every frame. */
    shot_add_level(shot);
    draw_line(shot_current_drawing(shot), 0, 1000, PAPER_WIDTH, 1000);

    int ground_y = (int)(rect.y + 1000);
    int ball_one_x = (int)(rect.x + 400);
    int ball_two_x = (int)(rect.x + 800);
    int paper_y = (int)rect.y + 10;
    int free_x = (int)(rect.x + 1200);

    cairo_t *cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    int paper = brightness(pixel_at(surface, free_x, paper_y));
    g_assert_cmpint(paper, >, 230);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), <, 120);
    g_assert_cmpint(brightness(pixel_at(surface, ball_one_x, paper_y)), <, 120);
    g_assert_cmpint(brightness(pixel_at(surface, ball_two_x, paper_y)), ==, paper);

    /* On the next drawing of the ball, the ground is still there. */
    shot_select_frame(shot, 2);
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), <, 120);
    g_assert_cmpint(brightness(pixel_at(surface, ball_two_x, paper_y)), <, 120);
    g_assert_cmpint(brightness(pixel_at(surface, ball_one_x, paper_y)), ==, paper);

    /* Drawing on the ball again: the ground is not a light-box drawing, so it
     * keeps full strength, while the ball's own neighbour shows faintly. */
    shot_select_level(shot, 0);
    shot_select_frame(shot, 2);
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), <, 120);
    int faint = pixel_at(surface, ball_one_x, paper_y);
    g_assert_cmpint(brightness(faint), <, paper - 20);
    g_assert_cmpint(brightness(faint), >, 120);

    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, ball_one_x, paper_y)), ==, paper);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), <, 120);

    /* Past the end of the ground's column it is gone, while the ball goes on. */
    shot_select_level(shot, 1);
    shot_delete_frame(shot, 3);
    shot_delete_frame(shot, 2);
    shot_select_level(shot, 0);
    shot_hold_more(shot, 2);
    shot_hold_more(shot, 2);
    shot_select_frame(shot, 3);
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 6);
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, ball_two_x, paper_y)), <, 120);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), ==, paper);
    shot_select_frame(shot, 1);
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), <, 120);

    shot_free(shot);
    cairo_surface_destroy(surface);
}

static void test_xsheet_columns_for_each_level(void)
{
    /* Narrow columns, with room in the sheet for the selected one to be wider. */
    g_assert_cmpint(XSHEET_COLUMN_WIDTH, <, XSHEET_SELECTED_COLUMN_WIDTH);
    g_assert_cmpint(xsheet_width(1), ==,
                    XSHEET_FRAME_WIDTH + XSHEET_SELECTED_COLUMN_WIDTH + XSHEET_SOUND_WIDTH +
                        XSHEET_CAMERA_WIDTH);
    g_assert_cmpint(xsheet_width(4), ==,
                    XSHEET_FRAME_WIDTH + 3 * XSHEET_COLUMN_WIDTH + XSHEET_SELECTED_COLUMN_WIDTH +
                        XSHEET_SOUND_WIDTH + XSHEET_CAMERA_WIDTH);
    g_assert_cmpint(xsheet_width(4), <, XSHEET_FRAME_WIDTH + 4 * 80);

    for (guint selected = 0; selected < 3; selected++) {
        /* The columns follow each other, end to end, and fill the sheet. */
        double edge = XSHEET_FRAME_WIDTH;

        for (guint level = 0; level < 3; level++) {
            g_assert_cmpfloat(xsheet_column_x(selected, level), ==, edge);
            g_assert_cmpfloat(xsheet_column_width(selected, level), ==,
                              level == selected ? XSHEET_SELECTED_COLUMN_WIDTH
                                                : XSHEET_COLUMN_WIDTH);
            edge += xsheet_column_width(selected, level);
        }
        /* The sound's column and then the camera's take the rest of the sheet, whichever
         * level is selected. */
        g_assert_cmpfloat(edge, ==, xsheet_sound_column_x(3));
        g_assert_cmpfloat(edge + XSHEET_SOUND_WIDTH, ==, xsheet_camera_column_x(3));
        g_assert_cmpfloat(edge + XSHEET_SOUND_WIDTH + XSHEET_CAMERA_WIDTH, ==, xsheet_width(3));
        g_assert_cmpfloat(xsheet_column_x(selected, 3), ==, edge);
        g_assert_cmpint(xsheet_level_at(3, selected, edge), ==, -1);

        g_assert_cmpint(xsheet_level_at(3, selected, 5), ==, -1);
        g_assert_cmpint(xsheet_level_at(3, selected, XSHEET_FRAME_WIDTH), ==, 0);
        for (guint level = 0; level < 3; level++) {
            double x = xsheet_column_x(selected, level);

            g_assert_cmpint(xsheet_level_at(3, selected, x), ==, (int)level);
            g_assert_cmpint(xsheet_level_at(3, selected, x + xsheet_column_width(selected, level) - 0.5),
                            ==, (int)level);
        }
        g_assert_cmpint(xsheet_level_at(3, selected, xsheet_width(3)), ==, -1);

        /* Buttons, which only the selected level's column has room for. */
        XSheetRect shorter = xsheet_button_rect(selected, 2, XSHEET_PART_SHORTER);
        XSheetRect longer = xsheet_button_rect(selected, 2, XSHEET_PART_LONGER);

        g_assert_cmpfloat(shorter.x, >=, xsheet_column_x(selected, selected) + XSHEET_DRAWING_WIDTH);
        g_assert_cmpfloat(shorter.x + shorter.width, <=, longer.x);
        g_assert_cmpfloat(longer.x + longer.width, <=, xsheet_column_x(selected, selected + 1));
    }
    g_assert_cmpfloat(xsheet_row_rect(3, 2).width, ==, xsheet_width(3));
}

static void test_xsheet_click_finds_the_level(void)
{
    Shot *shot = shot_on_twos(3); /* level 1: 1 1 2 2 3 3 */
    double mid_row = XSHEET_ROW_HEIGHT / 2.0;

    shot_add_level(shot);
    shot_select_level(shot, 0);
    shot_add_level(shot); /* three levels: 1 1 2 2 3 3 / 1 1 1 1 1 1 / 1 1 1 1 1 1 */
    shot_select_level(shot, 0);

    XSheetHit hit = xsheet_hit(shot, xsheet_column_x(0, 0) + 5, 2 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.level, ==, 0);
    g_assert_cmpint(hit.drawing, ==, 1);
    hit = xsheet_hit(shot, xsheet_column_x(0, 2) + 5, 2 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);
    g_assert_cmpint(hit.level, ==, 2);
    g_assert_cmpint(hit.drawing, ==, 0);
    g_assert_cmpint(hit.frame, ==, 2);

    /* Only the selected level's column has buttons, on the first row of its runs. */
    XSheetRect longer = xsheet_button_rect(0, 2, XSHEET_PART_LONGER);
    hit = xsheet_hit(shot, longer.x + 2, 2 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_LONGER);
    g_assert_cmpint(hit.level, ==, 0);
    hit = xsheet_hit(shot, xsheet_button_rect(0, 2, XSHEET_PART_SHORTER).x + 2,
                     3 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);

    /* Where the buttons are, another level's column is under the pointer instead. */
    shot_select_level(shot, 1);
    longer = xsheet_button_rect(1, 0, XSHEET_PART_LONGER);
    hit = xsheet_hit(shot, longer.x + 2, mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_LONGER);
    g_assert_cmpint(hit.level, ==, 1);
    shot_select_level(shot, 0);
    hit = xsheet_hit(shot, xsheet_column_x(0, 1) + 5, mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);
    g_assert_cmpint(hit.level, ==, 1);
    hit = xsheet_hit(shot, xsheet_column_x(0, 1) + XSHEET_DRAWING_WIDTH - 1, mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);

    /* The frame numbers belong to the selected level. */
    hit = xsheet_hit(shot, 5, 2 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);
    g_assert_cmpint(hit.level, ==, 0);
    g_assert_cmpint(hit.drawing, ==, 1);

    /* A row past a short column's end has no drawing there, and no buttons. */
    shot_select_level(shot, 1);
    shot_hold_more(shot, 0);
    shot_select_level(shot, 0);
    hit = xsheet_hit(shot, xsheet_button_rect(0, 6, XSHEET_PART_LONGER).x + 2,
                     6 * XSHEET_ROW_HEIGHT + mid_row);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);
    g_assert_cmpint(hit.level, ==, 0);
    g_assert_cmpint(hit.drawing, ==, -1);
    shot_free(shot);
}

/* Background picture */

static void test_a_shot_starts_with_no_background(void)
{
    Shot *shot = shot_new();

    g_assert_null(shot->background);
    g_assert_false(shot_set_background(shot, NULL));
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

static void test_setting_the_background_can_be_undone(void)
{
    Shot *shot = shot_on_twos(2);
    guint64 saved = shot_edit_state(shot);

    g_assert_true(shot_set_background(shot, "/art/field.png"));
    g_assert_cmpstr(shot->background, ==, "/art/field.png");
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);
    g_assert_false(shot_set_background(shot, "/art/field.png"));

    g_assert_true(shot_set_background(shot, "/art/night.png"));
    g_assert_cmpstr(shot->background, ==, "/art/night.png");
    g_assert_true(shot_undo(shot));
    g_assert_cmpstr(shot->background, ==, "/art/field.png");
    g_assert_true(shot_undo(shot));
    g_assert_null(shot->background);
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_redo(shot));
    g_assert_cmpstr(shot->background, ==, "/art/night.png");

    g_assert_true(shot_set_background(shot, NULL));
    g_assert_null(shot->background);
    g_assert_true(shot_undo(shot));
    g_assert_cmpstr(shot->background, ==, "/art/night.png");
    shot_free(shot);
}

static void test_a_background_is_not_tied_to_a_level(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_set_background(shot, "/art/field.png");
    shot_select_level(shot, 0);
    shot_begin_stroke(shot, 1, 1);
    shot_select_level(shot, 1);

    g_assert_true(shot_undo(shot)); /* the stroke, which goes to level 1 */
    g_assert_cmpuint(shot->level, ==, 0);
    g_assert_cmpstr(shot->background, ==, "/art/field.png");
    shot_select_level(shot, 1);
    shot_redo(shot);
    shot_undo(shot);
    shot_undo(shot);
    g_assert_cmpuint(shot->level, ==, 0);
    g_assert_null(shot->background);
    shot_free(shot);
}

static void test_a_background_path_must_fit_on_a_line(void)
{
    Shot *shot = shot_new();

    g_assert_false(shot_set_background(shot, ""));
    g_assert_false(shot_set_background(shot, "a\nb.png"));
    g_assert_false(shot_set_background(shot, "a\rb.png"));
    g_assert_null(shot->background);
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

static void test_the_background_lies_under_every_level_and_fits_the_paper(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248); /* one pixel per paper unit */
    /* A wide picture, half as tall as it is wide: bluish, with a red middle. */
    cairo_surface_t *picture = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 400, 200);
    cairo_t *cr = cairo_create(picture);
    cairo_set_source_rgb(cr, 0.2, 0.3, 0.9);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, 0.9, 0.1, 0.1);
    cairo_rectangle(cr, 150, 0, 100, 200);
    cairo_fill(cr);
    cairo_destroy(cr);

    Shot *shot = shot_on_twos(1);
    draw_line(shot_current_drawing(shot), 0, 600, PAPER_WIDTH, 600);
    shot_add_level(shot);
    draw_line(shot_current_drawing(shot), 800, 0, 800, PAPER_HEIGHT);

    int paper_x = (int)(rect.x);
    int left_x = (int)(rect.x + 100);
    int middle_x = (int)(rect.x + 700);
    int top_y = (int)(rect.y + 100);   /* above the picture: it is 800 tall, centred in 1200 */
    int picture_y = (int)(rect.y + 300);
    int ground_y = (int)(rect.y + 600);

    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    int blank = brightness(pixel_at(surface, left_x, picture_y));
    g_assert_cmpint(blank, >, 230);

    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, picture, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    guint32 sky = pixel_at(surface, left_x, picture_y);
    guint32 stripe = pixel_at(surface, middle_x, picture_y);
    g_assert_cmpint(red(sky), <, 80);
    g_assert_cmpint(sky & 0xff, >, 200);           /* blue */
    g_assert_cmpint(red(stripe), >, 200);          /* the picture's red middle, at paper x 600..1000 */
    g_assert_cmpint(green(stripe), <, 60);
    /* The whole picture shows, its shape kept: paper above and below it stays blank. */
    g_assert_cmpint(brightness(pixel_at(surface, left_x, top_y)), ==, blank);
    g_assert_cmpint(brightness(pixel_at(surface, left_x, (int)(rect.y + 1100))), ==, blank);
    g_assert_cmpint(brightness(pixel_at(surface, paper_x + 1, picture_y)), <, blank - 40);
    /* Every level's lines are drawn over it at full strength. */
    g_assert_cmpint(brightness(pixel_at(surface, left_x, ground_y)), <, 120);
    g_assert_cmpint(brightness(pixel_at(surface, (int)(rect.x + 800), top_y)), <, 120);

    shot_free(shot);
    cairo_surface_destroy(picture);
    cairo_surface_destroy(surface);
}

/* Hidden levels */

static void test_hiding_a_level_can_be_undone(void)
{
    Shot *shot = shot_on_twos(2);
    guint64 saved = shot_edit_state(shot);

    shot_add_level(shot);
    shot_forget_history(shot);
    saved = shot_edit_state(shot);
    g_assert_false(((Level *)g_ptr_array_index(shot->levels, 1))->hidden);
    g_assert_false(shot_set_level_hidden(shot, 1, FALSE));
    g_assert_false(shot_set_level_hidden(shot, 2, TRUE));

    g_assert_true(shot_set_level_hidden(shot, 0, TRUE));
    g_assert_true(((Level *)g_ptr_array_index(shot->levels, 0))->hidden);
    g_assert_cmpuint(shot->level, ==, 1); /* the selection stays */
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);
    g_assert_false(shot_set_level_hidden(shot, 0, TRUE));

    g_assert_true(shot_undo(shot));
    g_assert_false(((Level *)g_ptr_array_index(shot->levels, 0))->hidden);
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    g_assert_true(shot_redo(shot));
    g_assert_true(((Level *)g_ptr_array_index(shot->levels, 0))->hidden);
    g_assert_true(shot_set_level_hidden(shot, 0, FALSE));
    g_assert_false(((Level *)g_ptr_array_index(shot->levels, 0))->hidden);
    shot_free(shot);
}

static void test_a_hidden_level_keeps_its_drawings_and_column(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    draw_line(shot_current_drawing(shot), 0, 0, 1, 1);
    shot_set_level_hidden(shot, 1, TRUE);
    assert_column(shot, 1, "1 1 1 1");
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);

    /* Deleting the level and undoing brings it back hidden. */
    g_assert_true(shot_delete_level(shot));
    g_assert_true(shot_undo(shot));
    g_assert_true(((Level *)g_ptr_array_index(shot->levels, 1))->hidden);
    g_assert_true(shot_undo(shot)); /* shows it again */
    g_assert_false(((Level *)g_ptr_array_index(shot->levels, 1))->hidden);
    shot_free(shot);
}

static void test_playback_leaves_out_what_only_a_hidden_level_adds(void)
{
    Shot *shot = shot_on_twos(2); /* 4 frames */
    guint first, last;

    shot_add_level(shot);
    shot_hold_more(shot, 0);
    shot_hold_more(shot, 0); /* level 2 has 6 frames */
    g_assert_true(shot_play_range(shot, &first, &last));
    g_assert_cmpuint(last, ==, 5);

    shot_set_level_hidden(shot, 1, TRUE);
    g_assert_true(shot_play_range(shot, &first, &last));
    g_assert_cmpuint(first, ==, 0);
    g_assert_cmpuint(last, ==, 3);
    /* The marks still span the whole sheet, for showing. */
    g_assert_true(shot_mark_range(shot, &first, &last));
    g_assert_cmpuint(last, ==, 5);
    g_assert_cmpuint(xsheet_frame_count(shot), ==, 6);

    /* Marks past the played frames are cut off; if none are left, nothing plays. */
    shot_mark_last(shot, 5);
    g_assert_true(shot_play_range(shot, &first, &last));
    g_assert_cmpuint(last, ==, 3);
    shot_clear_marks(shot);
    shot_mark_first(shot, 4);
    g_assert_false(shot_play_range(shot, &first, &last));
    g_assert_true(shot_mark_range(shot, &first, &last));
    g_assert_cmpuint(first, ==, 4);

    shot_clear_marks(shot);
    shot_set_level_hidden(shot, 1, FALSE);
    shot_set_level_hidden(shot, 0, TRUE);
    g_assert_true(shot_play_range(shot, &first, &last));
    g_assert_cmpuint(last, ==, 5);
    shot_free(shot);
}

static void test_playing_with_every_level_hidden_still_has_the_whole_sheet(void)
{
    Shot *shot = shot_on_twos(2);
    guint first, last;

    shot_add_level(shot);
    shot_set_level_hidden(shot, 0, TRUE);
    shot_set_level_hidden(shot, 1, TRUE);
    g_assert_true(shot_play_range(shot, &first, &last));
    g_assert_cmpuint(first, ==, 0);
    g_assert_cmpuint(last, ==, 3);
    shot_free(shot);
}

static void test_hidden_levels_are_left_off_the_paper(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    Shot *shot = shot_on_twos(2);

    draw_line(g_ptr_array_index(shot->drawings, 0), 400, 0, 400, PAPER_HEIGHT);
    draw_line(g_ptr_array_index(shot->drawings, 1), 400, 0, 400, PAPER_HEIGHT);
    shot_add_level(shot);
    draw_line(shot_current_drawing(shot), 0, 1000, PAPER_WIDTH, 1000);

    int ground_y = (int)(rect.y + 1000);
    int free_x = (int)(rect.x + 1200);
    int ball_x = (int)(rect.x + 400);
    int paper_y = (int)rect.y + 10;

    cairo_t *cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    int paper = brightness(pixel_at(surface, free_x, paper_y));
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), <, 120);

    /* Hiding the level that is not selected takes its lines away. */
    shot_set_level_hidden(shot, 1, TRUE);
    shot_select_level(shot, 0);
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), ==, paper);
    g_assert_cmpint(brightness(pixel_at(surface, ball_x, paper_y)), <, 120);

    /* So does hiding the selected one, light box and all. */
    shot_set_level_hidden(shot, 1, FALSE);
    shot_set_level_hidden(shot, 0, TRUE);
    shot_select_frame(shot, 2);
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, ball_x, paper_y)), ==, paper);
    g_assert_cmpint(brightness(pixel_at(surface, free_x, ground_y)), <, 120);

    shot_free(shot);
    cairo_surface_destroy(surface);
}

static void test_each_levels_header_has_an_eye(void)
{
    for (guint selected = 0; selected < 3; selected++) {
        for (guint level = 0; level < 3; level++) {
            XSheetRect eye = xsheet_header_eye_rect(selected, level);
            double left = xsheet_column_x(selected, level);

            g_assert_cmpfloat(eye.x, >=, left);
            g_assert_cmpfloat(eye.x + eye.width, <=, left + xsheet_column_width(selected, level));
            g_assert_cmpfloat(eye.y, >=, 0);
            g_assert_cmpfloat(eye.y + eye.height, <=, XSHEET_HEADER_HEIGHT);

            XSheetHeaderHit hit = xsheet_header_hit(3, selected, eye.x + 2, eye.y + 2);
            g_assert_cmpint(hit.level, ==, (int)level);
            g_assert_true(hit.eye);
            hit = xsheet_header_hit(3, selected, left + 1, eye.y + 2);
            g_assert_cmpint(hit.level, ==, (int)level);
            g_assert_false(hit.eye);
        }
    }
    XSheetRect eye = xsheet_header_eye_rect(0, 1);
    XSheetHeaderHit hit = xsheet_header_hit(3, 0, 5, 5);
    g_assert_cmpint(hit.level, ==, -1);
    hit = xsheet_header_hit(3, 0, eye.x + 2, XSHEET_HEADER_HEIGHT + 1);
    g_assert_cmpint(hit.level, ==, -1);
    g_assert_false(hit.eye);
    hit = xsheet_header_hit(2, 0, xsheet_width(2) + 5, 5);
    g_assert_cmpint(hit.level, ==, -1);
}

static void test_the_background_can_be_washed_out_under_the_pencil(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    cairo_surface_t *picture = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 400, 300);
    cairo_t *cr = cairo_create(picture);
    cairo_set_source_rgb(cr, 0.2, 0.3, 0.9);
    cairo_paint(cr);
    cairo_destroy(cr);

    Shot *shot = shot_on_twos(1);
    draw_line(shot_current_drawing(shot), 0, 600, PAPER_WIDTH, 600);
    int x = (int)(rect.x + 400);
    int sky_y = (int)(rect.y + 300);
    int line_y = (int)(rect.y + 600);

    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    guint32 paper = pixel_at(surface, x, sky_y);
    int pencil = brightness(pixel_at(surface, x, line_y));

    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, picture, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    guint32 full = pixel_at(surface, x, sky_y);
    g_assert_cmpint(red(full), <, 60);

    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, picture, BACKGROUND_WASHED_OUT);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    guint32 washed = pixel_at(surface, x, sky_y);
    /* A third of the picture's red over two thirds of the paper's. */
    int expected = (int)(BACKGROUND_WASHED_OUT * red(full) + (1 - BACKGROUND_WASHED_OUT) * red(paper));
    g_assert_cmpint(red(washed), >=, expected - 3);
    g_assert_cmpint(red(washed), <=, expected + 3);
    g_assert_cmpint(red(washed), >, red(full) + 100);
    g_assert_cmpint(washed & 0xff, <, (paper & 0xff));
    /* The pencil is as strong as ever. */
    g_assert_cmpint(brightness(pixel_at(surface, x, line_y)), ==, pencil);

    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, FALSE, picture, 0.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(pixel_at(surface, x, sky_y), ==, paper);

    shot_free(shot);
    cairo_surface_destroy(picture);
    cairo_surface_destroy(surface);
}

/* Locked levels */

static Shot *shot_with_a_locked_ground(void)
{
    Shot *shot = shot_on_twos(3); /* level 1: 1 1 2 2 3 3 */

    shot_add_level(shot);
    draw_line(shot_current_drawing(shot), 0, 1000, PAPER_WIDTH, 1000);
    shot_add_drawing(shot); /* level 2: 1 1 1 1 1 1 2 2 */
    shot_go_to(shot, 0);
    shot_forget_history(shot);
    shot_set_level_locked(shot, 1, TRUE);
    return shot;
}

static void test_a_locked_level_refuses_every_change(void)
{
    Shot *shot = shot_with_a_locked_ground();
    guint64 state = shot_edit_state(shot);
    Drawing *ground = shot_current_drawing(shot);

    g_assert_true(shot_is_locked(shot));
    g_assert_null(shot_begin_stroke(shot, 5, 5));
    g_assert_cmpuint(ground->strokes->len, ==, 1);
    g_assert_null(shot_add_drawing(shot));
    g_assert_cmpuint(shot_count(shot), ==, 2);
    g_assert_false(shot_can_delete_drawing(shot));
    g_assert_false(shot_delete_drawing(shot));
    g_assert_false(shot_set_frame_drawing(shot, 0, 1));
    g_assert_false(shot_set_frame_drawing(shot, 8, 1)); /* the row after its column */
    g_assert_false(shot_shoot_drawing(shot, 0, 1, 2));
    g_assert_false(shot_hold_more(shot, 0));
    g_assert_false(shot_hold_less(shot, 0));
    g_assert_false(shot_delete_frame(shot, 0));
    g_assert_false(shot_insert_frame(shot, 0));
    g_assert_false(shot_can_delete_level(shot));
    g_assert_false(shot_delete_level(shot));

    assert_column(shot, 1, "1 1 1 1 1 1 2 2");
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_cmpuint(shot_edit_state(shot), ==, state);
    shot_free(shot);
}

static void test_a_locked_level_can_still_be_looked_at_and_played(void)
{
    Shot *shot = shot_with_a_locked_ground();
    guint first, last;

    g_assert_true(shot_go_to(shot, 1));
    g_assert_true(shot_select_frame(shot, 3));
    g_assert_true(shot_play_range(shot, &first, &last));
    g_assert_cmpuint(last, ==, 7);
    g_assert_true(shot_mark_first(shot, 2));
    g_assert_true(shot_set_level_hidden(shot, 1, TRUE));
    g_assert_true(shot_set_level_hidden(shot, 1, FALSE));
    shot_select_level(shot, 0);
    g_assert_true(shot_select_level(shot, 1));
    g_assert_true(shot_step(shot, +1)); /* moving between its drawings is no change */
    g_assert_true(shot_step(shot, -1));
    shot_free(shot);
}

static void test_other_levels_are_still_free_to_change_beside_a_locked_one(void)
{
    Shot *shot = shot_with_a_locked_ground();

    g_assert_true(shot_select_level(shot, 0));
    g_assert_false(shot_is_locked(shot));
    g_assert_nonnull(shot_begin_stroke(shot, 1, 1));
    g_assert_nonnull(shot_add_drawing(shot));
    g_assert_true(shot_hold_more(shot, 0));
    g_assert_true(shot_delete_frame(shot, 0));
    g_assert_true(shot_can_delete_drawing(shot));
    g_assert_true(shot_delete_drawing(shot));

    /* A new level can go in over a locked one. */
    g_assert_true(shot_select_level(shot, 1));
    g_assert_nonnull(shot_add_level(shot));
    g_assert_false(shot_is_locked(shot));
    g_assert_cmpuint(shot_level_count(shot), ==, 3);
    assert_column(shot, 1, "1 1 1 1 1 1 2 2");
    shot_free(shot);
}

static void test_unlocking_a_level_lets_it_be_changed_again(void)
{
    Shot *shot = shot_with_a_locked_ground();

    g_assert_false(shot_set_level_locked(shot, 1, TRUE));
    g_assert_false(shot_set_level_locked(shot, 2, TRUE));
    g_assert_true(shot_set_level_locked(shot, 1, FALSE));
    g_assert_false(shot_is_locked(shot));
    g_assert_nonnull(shot_begin_stroke(shot, 5, 5));
    g_assert_true(shot_set_level_locked(shot, 1, TRUE));
    g_assert_null(shot_begin_stroke(shot, 6, 6));
    shot_free(shot);
}

static void test_locking_can_be_undone_and_keeps_the_selection(void)
{
    Shot *shot = shot_on_twos(2);
    guint64 saved = shot_edit_state(shot);

    shot_add_level(shot);
    shot_forget_history(shot);
    saved = shot_edit_state(shot);
    g_assert_true(shot_set_level_locked(shot, 0, TRUE));
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);

    g_assert_true(shot_undo(shot));
    g_assert_false(((Level *)g_ptr_array_index(shot->levels, 0))->locked);
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    g_assert_true(shot_redo(shot));
    g_assert_true(((Level *)g_ptr_array_index(shot->levels, 0))->locked);
    shot_free(shot);
}

static void test_undoing_past_a_lock_unlocks_before_it_changes_the_level(void)
{
    Shot *shot = shot_on_twos(2);
    Drawing *ball = shot_current_drawing(shot);

    shot_begin_stroke(shot, 1, 1);
    shot_set_level_locked(shot, 0, TRUE);
    g_assert_null(shot_begin_stroke(shot, 2, 2));

    /* The stroke is undone only after the lock is, so a locked level never changes. */
    g_assert_true(shot_undo(shot));
    g_assert_false(shot_is_locked(shot));
    g_assert_cmpuint(ball->strokes->len, ==, 1);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(ball->strokes->len, ==, 0);

    g_assert_true(shot_redo(shot));
    g_assert_false(shot_is_locked(shot));
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_is_locked(shot));
    g_assert_cmpuint(ball->strokes->len, ==, 1);
    shot_free(shot);
}

static void test_a_locked_level_stays_locked_when_deleted_and_brought_back(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_set_level_locked(shot, 1, TRUE);
    shot_select_level(shot, 0);
    shot_set_level_locked(shot, 1, FALSE);
    shot_select_level(shot, 1);
    g_assert_true(shot_delete_level(shot));
    g_assert_true(shot_undo(shot));
    g_assert_false(shot_is_locked(shot));
    g_assert_true(shot_undo(shot));
    g_assert_true(shot_is_locked(shot));
    g_assert_cmpuint(shot->level, ==, 1);
    shot_free(shot);
}

static void test_each_levels_header_has_a_lock_beside_its_eye(void)
{
    for (guint selected = 0; selected < 3; selected++) {
        for (guint level = 0; level < 3; level++) {
            XSheetRect eye = xsheet_header_eye_rect(selected, level);
            XSheetRect lock = xsheet_header_lock_rect(selected, level);
            double left = xsheet_column_x(selected, level);

            g_assert_cmpfloat(eye.x + eye.width, <=, lock.x);
            g_assert_cmpfloat(lock.x, >=, left);
            g_assert_cmpfloat(lock.x + lock.width, <=, left + xsheet_column_width(selected, level));
            g_assert_cmpfloat(lock.y, >=, XSHEET_HEADER_LABEL_HEIGHT);
            g_assert_cmpfloat(lock.y + lock.height, <=, XSHEET_HEADER_HEIGHT);
            g_assert_cmpfloat(lock.y, ==, eye.y);

            XSheetHeaderHit hit = xsheet_header_hit(3, selected, lock.x + 2, lock.y + 2);
            g_assert_cmpint(hit.level, ==, (int)level);
            g_assert_true(hit.lock);
            g_assert_false(hit.eye);
            hit = xsheet_header_hit(3, selected, eye.x + 2, eye.y + 2);
            g_assert_true(hit.eye);
            g_assert_false(hit.lock);
            hit = xsheet_header_hit(3, selected, left + 2, 3);
            g_assert_cmpint(hit.level, ==, (int)level);
            g_assert_false(hit.eye);
            g_assert_false(hit.lock);
        }
    }
}

/* A horizontal line along y = 0 from x = 0 to x = 100, with a point every 10. */
static Stroke *add_ruled_line(Shot *shot)
{
    Stroke *line = shot_begin_stroke(shot, 0, 0);

    for (int x = 10; x <= 100; x += 10)
        stroke_add_point(line, x, 0);
    return line;
}

static Stroke *stroke_at(const Shot *shot, guint index)
{
    return g_ptr_array_index(shot_current_drawing(shot)->strokes, index);
}

static Point stroke_point(const Stroke *stroke, guint index)
{
    return g_array_index(stroke->points, Point, index);
}

static void test_erase_cuts_a_line_in_two(void)
{
    Shot *shot = shot_new();
    add_ruled_line(shot);

    g_assert_true(shot_begin_erase(shot));
    g_assert_true(shot_erase(shot, (Point){ 50, 3 }, (Point){ 50, 3 }, 5));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);

    const Stroke *left = stroke_at(shot, 0);
    const Stroke *right = stroke_at(shot, 1);

    g_assert_cmpfloat(stroke_point(left, 0).x, ==, 0);
    g_assert_cmpfloat(stroke_point(left, left->points->len - 1).x, ==, 46);
    g_assert_cmpfloat(stroke_point(right, 0).x, ==, 54);
    g_assert_cmpfloat(stroke_point(right, right->points->len - 1).x, ==, 100);
    shot_free(shot);
}

static void test_erase_that_misses_changes_nothing(void)
{
    Shot *shot = shot_new();
    add_ruled_line(shot);
    guint64 state = shot_edit_state(shot);

    shot_begin_erase(shot);
    g_assert_false(shot_erase(shot, (Point){ 50, 30 }, (Point){ 60, 30 }, 5));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_cmpuint(stroke_at(shot, 0)->points->len, ==, 11);
    g_assert_cmpuint(shot_edit_state(shot), ==, state);
    shot_free(shot);
}

static void test_erase_takes_off_the_end_of_a_line(void)
{
    Shot *shot = shot_new();
    add_ruled_line(shot);

    shot_begin_erase(shot);
    g_assert_true(shot_erase(shot, (Point){ 100, 0 }, (Point){ 100, 0 }, 25));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);

    const Stroke *line = stroke_at(shot, 0);

    g_assert_cmpfloat(stroke_point(line, line->points->len - 1).x, ==, 75);
    shot_free(shot);
}

static void test_erase_cuts_where_the_eraser_edge_crosses_between_points(void)
{
    Shot *shot = shot_new();
    Stroke *line = shot_begin_stroke(shot, 0, 0);

    stroke_add_point(line, 100, 0); /* no point near the middle to hit */
    shot_begin_erase(shot);
    g_assert_true(shot_erase(shot, (Point){ 50, 0 }, (Point){ 50, 0 }, 10));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    g_assert_cmpfloat(stroke_point(stroke_at(shot, 0), 1).x, ==, 40);
    g_assert_cmpfloat(stroke_point(stroke_at(shot, 1), 0).x, ==, 60);
    shot_free(shot);
}

static void test_erase_rubs_out_a_whole_line_and_a_dot(void)
{
    Shot *shot = shot_new();
    Stroke *small = shot_begin_stroke(shot, 0, 0);
    stroke_add_point(small, 4, 0);
    shot_begin_stroke(shot, 200, 200); /* a dot far away */
    shot_begin_stroke(shot, 2, 2);     /* a dot under the eraser */

    shot_begin_erase(shot);
    g_assert_true(shot_erase(shot, (Point){ 2, 0 }, (Point){ 2, 0 }, 10));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_cmpfloat(stroke_point(stroke_at(shot, 0), 0).x, ==, 200);
    shot_free(shot);
}

static void test_erase_follows_the_drag_between_events(void)
{
    Shot *shot = shot_new();
    Stroke *line = shot_begin_stroke(shot, 50, -20);

    stroke_add_point(line, 50, 20); /* crosses y = 0 at x = 50 */
    shot_begin_erase(shot);
    g_assert_false(shot_erase(shot, (Point){ 0, 0 }, (Point){ 30, 0 }, 5));
    g_assert_true(shot_erase(shot, (Point){ 30, 0 }, (Point){ 70, 0 }, 5));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    shot_free(shot);
}

static void test_erase_leaves_other_lines_and_keeps_their_order(void)
{
    Shot *shot = shot_new();
    Stroke *first = shot_begin_stroke(shot, 0, 100);
    stroke_add_point(first, 10, 100);
    add_ruled_line(shot);
    Stroke *last = shot_begin_stroke(shot, 0, 200);
    stroke_add_point(last, 10, 200);

    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 50, 0 }, (Point){ 50, 0 }, 5);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 4);
    g_assert_true(stroke_at(shot, 0) == first);
    g_assert_true(stroke_at(shot, 3) == last);
    g_assert_cmpfloat(stroke_point(stroke_at(shot, 1), 0).x, ==, 0);
    g_assert_cmpfloat(stroke_point(stroke_at(shot, 2), 0).x, ==, 55);
    shot_free(shot);
}

static void test_a_drag_of_the_eraser_is_one_undo(void)
{
    Shot *shot = shot_new();
    add_ruled_line(shot);
    guint64 before = shot_edit_state(shot);

    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 20, 0 }, (Point){ 20, 0 }, 5);
    shot_erase(shot, (Point){ 20, 0 }, (Point){ 60, 0 }, 5);
    shot_erase(shot, (Point){ 60, 0 }, (Point){ 80, 0 }, 5);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    g_assert_cmpuint(shot_edit_state(shot), !=, before);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_cmpuint(stroke_at(shot, 0)->points->len, ==, 11);
    g_assert_cmpfloat(stroke_point(stroke_at(shot, 0), 9).x, ==, 90);
    g_assert_cmpuint(shot_edit_state(shot), ==, before);

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    g_assert_true(shot_undo(shot));
    shot_free(shot);
}

static void test_each_drag_of_the_eraser_is_its_own_undo(void)
{
    Shot *shot = shot_new();
    add_ruled_line(shot);

    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 20, 0 }, (Point){ 20, 0 }, 5);
    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 70, 0 }, (Point){ 70, 0 }, 5);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 3);

    shot_undo(shot);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    shot_undo(shot);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_cmpuint(stroke_at(shot, 0)->points->len, ==, 11);
    shot_free(shot);
}

static void test_erasing_after_undo_starts_a_new_edit(void)
{
    Shot *shot = shot_new();
    add_ruled_line(shot);

    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 20, 0 }, (Point){ 20, 0 }, 5);
    shot_undo(shot);
    g_assert_true(shot_erase(shot, (Point){ 70, 0 }, (Point){ 70, 0 }, 5));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    shot_free(shot);
}

static void test_erase_undoes_in_order_with_strokes(void)
{
    Shot *shot = shot_new();

    add_ruled_line(shot);
    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 50, 0 }, (Point){ 50, 0 }, 5);
    shot_begin_stroke(shot, 5, 5);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 3);

    shot_undo(shot);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    shot_undo(shot);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    shot_undo(shot);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 0);
    shot_redo(shot);
    shot_redo(shot);
    shot_redo(shot);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 3);
    shot_free(shot);
}

static void test_erase_only_touches_the_drawing_it_is_on(void)
{
    Shot *shot = shot_new();

    add_ruled_line(shot);
    shot_add_drawing(shot);
    add_ruled_line(shot);
    shot_go_to(shot, 0);
    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 50, 0 }, (Point){ 50, 0 }, 5);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    g_assert_cmpuint(stroke_count(shot, 1), ==, 1);
    g_assert_cmpuint(((Stroke *)g_ptr_array_index(((Drawing *)g_ptr_array_index(shot->drawings, 1))->strokes, 0))->points->len, ==, 11);

    shot_undo(shot);
    g_assert_cmpuint(shot->current, ==, 0);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    shot_free(shot);
}

static void test_erase_only_touches_the_level_it_is_on(void)
{
    Shot *shot = shot_new();

    add_ruled_line(shot);
    shot_add_level(shot);
    add_ruled_line(shot);
    shot_select_level(shot, 0);
    shot_begin_erase(shot);
    shot_erase(shot, (Point){ 50, 0 }, (Point){ 50, 0 }, 5);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 2);
    shot_select_level(shot, 1);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);

    shot_undo(shot);
    g_assert_cmpuint(shot->level, ==, 0);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);
    shot_free(shot);
}

static void test_a_locked_level_cannot_be_erased(void)
{
    Shot *shot = shot_new();

    add_ruled_line(shot);
    shot_set_level_locked(shot, 0, TRUE);
    g_assert_false(shot_begin_erase(shot));
    g_assert_false(shot_erase(shot, (Point){ 50, 0 }, (Point){ 50, 0 }, 5));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_cmpuint(stroke_at(shot, 0)->points->len, ==, 11);
    shot_free(shot);
}


/* A square of pencil line, corner to corner, on the current drawing. */
static void draw_square(Shot *shot, double x0, double y0, double x1, double y1)
{
    Stroke *edge = shot_begin_stroke(shot, x0, y0);

    stroke_add_point(edge, x1, y0);
    stroke_add_point(edge, x1, y1);
    stroke_add_point(edge, x0, y1);
    stroke_add_point(edge, x0, y0);
}

/* Whether the fill paints the point, by the even-odd rule it is rendered with. */
static gboolean fill_paints(const Fill *fill, double x, double y)
{
    gboolean inside = FALSE;

    for (guint l = 0; l < fill->loops->len; l++) {
        const GArray *loop = g_ptr_array_index(fill->loops, l);

        for (guint i = 0, j = loop->len - 1; i < loop->len; j = i++) {
            Point a = g_array_index(loop, Point, i);
            Point b = g_array_index(loop, Point, j);

            if ((a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x)
                inside = !inside;
        }
    }
    return inside;
}

static const Fill *last_fill(const Shot *shot)
{
    const GPtrArray *fills = shot_current_drawing(shot)->fills;

    return fills->len > 0 ? g_ptr_array_index(fills, fills->len - 1) : NULL;
}

static void test_fill_pours_colour_into_a_closed_shape(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    g_assert_true(shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);

    const Fill *fill = last_fill(shot);

    g_assert_cmpuint(fill->rgb, ==, 0xe53935);
    g_assert_cmpuint(fill->loops->len, ==, 1);
    g_assert_true(fill_paints(fill, 600, 500));
    g_assert_true(fill_paints(fill, 405, 305));
    g_assert_true(fill_paints(fill, 795, 695));
    g_assert_false(fill_paints(fill, 380, 500));
    g_assert_false(fill_paints(fill, 820, 500));
    g_assert_false(fill_paints(fill, 600, 280));
    g_assert_false(fill_paints(fill, 100, 100));
    /* Corners, not every square along the edge: it is a handful of points. */
    g_assert_cmpuint(((GArray *)g_ptr_array_index(fill->loops, 0))->len, <, 20);
    shot_free(shot);
}

static void test_fill_reaches_the_middle_of_the_line_so_no_paper_shows(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0);

    for (guint l = 0; l < last_fill(shot)->loops->len; l++) {
        const GArray *loop = g_ptr_array_index(last_fill(shot)->loops, l);

        for (guint i = 0; i < loop->len; i++) {
            Point p = g_array_index(loop, Point, i);

            g_assert_cmpfloat(p.x, >=, 398);
            g_assert_cmpfloat(p.x, <=, 802);
            g_assert_cmpfloat(p.y, >=, 298);
            g_assert_cmpfloat(p.y, <=, 702);
            g_assert_true(fabs(p.x - 400) <= 0.01 || fabs(p.x - 800) <= 0.01);
            g_assert_true(fabs(p.y - 300) <= 0.01 || fabs(p.y - 700) <= 0.01);
        }
    }
    shot_free(shot);
}

static void test_fill_on_a_line_or_off_the_paper_does_nothing(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    guint64 state = shot_edit_state(shot);

    g_assert_false(shot_fill(shot, (Point){ 400, 500 }, 0xe53935, 0));
    g_assert_false(shot_fill(shot, (Point){ -5, 500 }, 0xe53935, 0));
    g_assert_false(shot_fill(shot, (Point){ 500, PAPER_HEIGHT + 1 }, 0xe53935, 0));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 0);
    g_assert_cmpuint(shot_edit_state(shot), ==, state);
    shot_free(shot);
}

static void test_fill_outside_a_shape_goes_round_it(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    g_assert_true(shot_fill(shot, (Point){ 100, 100 }, 0x1e88e5, 0));

    const Fill *fill = last_fill(shot);

    g_assert_true(fill_paints(fill, 100, 100));
    g_assert_true(fill_paints(fill, 1500, 1100));
    g_assert_true(fill_paints(fill, 395, 500));
    g_assert_false(fill_paints(fill, 600, 500)); /* a hole where the shape is */
    g_assert_cmpuint(fill->loops->len, ==, 2);
    shot_free(shot);
}

static void test_fill_between_two_shapes_leaves_the_inner_one_alone(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 300, 200, 900, 800);
    draw_square(shot, 500, 400, 700, 600);
    g_assert_true(shot_fill(shot, (Point){ 350, 250 }, 0x43a047, 0));

    const Fill *fill = last_fill(shot);

    g_assert_true(fill_paints(fill, 350, 250));
    g_assert_true(fill_paints(fill, 600, 300));
    g_assert_false(fill_paints(fill, 600, 500));
    g_assert_false(fill_paints(fill, 100, 100));
    shot_free(shot);
}

static void test_fill_closes_small_gaps_but_leaks_through_big_ones(void)
{
    Shot *shot = shot_new();

    /* A square with a 2 unit gap in its left side. */
    Stroke *edge = shot_begin_stroke(shot, 400, 499);
    stroke_add_point(edge, 400, 300);
    stroke_add_point(edge, 800, 300);
    stroke_add_point(edge, 800, 700);
    stroke_add_point(edge, 400, 700);
    stroke_add_point(edge, 400, 501);
    g_assert_true(shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0));
    g_assert_false(fill_paints(last_fill(shot), 100, 500));

    /* The same with a 60 unit gap: the colour gets out. */
    Shot *open = shot_new();

    edge = shot_begin_stroke(open, 400, 470);
    stroke_add_point(edge, 400, 300);
    stroke_add_point(edge, 800, 300);
    stroke_add_point(edge, 800, 700);
    stroke_add_point(edge, 400, 700);
    stroke_add_point(edge, 400, 530);
    g_assert_true(shot_fill(open, (Point){ 600, 500 }, 0xe53935, 0));
    g_assert_true(fill_paints(last_fill(open), 100, 500));
    shot_free(open);
    shot_free(shot);
}

static void test_fill_follows_a_curve_in_one_piece(void)
{
    Shot *shot = shot_new();
    Stroke *ring = shot_begin_stroke(shot, 1100, 600);

    for (int i = 1; i <= 120; i++) {
        double angle = i * 2 * G_PI / 120;

        stroke_add_point(ring, 800 + 300 * cos(angle), 600 + 240 * sin(angle));
    }
    g_assert_true(shot_fill(shot, (Point){ 800, 600 }, 0x8e24aa, 0));

    const Fill *fill = last_fill(shot);

    g_assert_cmpuint(fill->loops->len, ==, 1);
    g_assert_cmpuint(((GArray *)g_ptr_array_index(fill->loops, 0))->len, <, 1000);
    g_assert_true(fill_paints(fill, 800, 600));
    g_assert_true(fill_paints(fill, 1095, 600));
    g_assert_true(fill_paints(fill, 800, 365));
    g_assert_false(fill_paints(fill, 1106, 600));
    g_assert_false(fill_paints(fill, 800, 355));
    g_assert_false(fill_paints(fill, 1000, 400));
    shot_free(shot);
}

/* A house on a ground line: walls and roof in one stroke that stops short of the
 * ground by the given gap, which is what a hand does. */
static void draw_house(Shot *shot, double gap)
{
    Stroke *ground = shot_begin_stroke(shot, 100, 800);

    stroke_add_point(ground, 1500, 800);
    Stroke *house = shot_begin_stroke(shot, 500, 800 - gap);
    stroke_add_point(house, 500, 500);
    stroke_add_point(house, 700, 350);
    stroke_add_point(house, 900, 500);
    stroke_add_point(house, 900, 800 - gap);
}

static void test_fill_closes_a_house_that_stops_short_of_the_ground(void)
{
    /* About ten screen pixels at the size the paper is usually shown, and the
     * 2 or 3 the house was drawn short by. */
    for (int gap = 3; gap <= 23; gap += 10) {
        Shot *shot = shot_new();

        draw_house(shot, gap);
        g_assert_true(shot_fill(shot, (Point){ 700, 600 }, 0x6d4c41, 24));

        const Fill *fill = last_fill(shot);

        g_assert_true(fill_paints(fill, 700, 600));
        g_assert_true(fill_paints(fill, 520, 790));
        g_assert_true(fill_paints(fill, 700, 380));
        g_assert_false(fill_paints(fill, 100, 100));  /* sky */
        g_assert_false(fill_paints(fill, 300, 600));
        g_assert_false(fill_paints(fill, 700, 900));  /* ground */
        g_assert_false(fill_paints(fill, 1000, 700));
        /* The colour stops at the ground line, and doesn't run out of the gap. */
        g_assert_false(fill_paints(fill, 700, 806));
        g_assert_false(fill_paints(fill, 480, 790));
        g_assert_false(fill_paints(fill, 920, 790));
        shot_free(shot);
    }
}

static void test_a_gap_wider_than_the_reach_still_lets_the_colour_out(void)
{
    Shot *shot = shot_new();

    draw_house(shot, 40);
    g_assert_true(shot_fill(shot, (Point){ 700, 600 }, 0x6d4c41, 24));
    g_assert_true(fill_paints(last_fill(shot), 100, 100));

    /* And without any reach only the width of the lines is forgiven. */
    Shot *tight = shot_new();

    draw_house(tight, 8);
    g_assert_true(shot_fill(tight, (Point){ 700, 600 }, 0x6d4c41, 0));
    g_assert_true(fill_paints(last_fill(tight), 100, 100));
    shot_free(tight);
    shot_free(shot);
}

static void test_a_line_joins_the_middle_of_another_and_the_end_of_another(void)
{
    Shot *shot = shot_new();

    /* Three sides in one stroke, the fourth a separate stroke that stops short of
     * the first side's end and of the third's. */
    Stroke *sides = shot_begin_stroke(shot, 400, 700);
    stroke_add_point(sides, 400, 300);
    stroke_add_point(sides, 800, 300);
    stroke_add_point(sides, 800, 700);
    Stroke *bottom = shot_begin_stroke(shot, 408, 706);
    stroke_add_point(bottom, 792, 706);
    g_assert_true(shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 12));
    g_assert_false(fill_paints(last_fill(shot), 100, 100));
    g_assert_true(fill_paints(last_fill(shot), 600, 650));
    shot_free(shot);
}

static void test_a_loop_that_nearly_closes_counts_as_closed_but_a_hook_does_not_join_itself(void)
{
    Shot *shot = shot_new();
    Stroke *ring = shot_begin_stroke(shot, 800, 300);

    /* A ring of radius 200 that stops about 12 units short of where it began. */
    for (int i = 1; i <= 99; i++) {
        double angle = -G_PI / 2 + i * 2 * G_PI / 100;

        stroke_add_point(ring, 800 + 200 * cos(angle), 500 + 200 * sin(angle));
    }
    g_assert_true(shot_fill(shot, (Point){ 800, 500 }, 0x1e88e5, 0));
    g_assert_true(fill_paints(last_fill(shot), 100, 100));
    shot_undo(shot);

    g_assert_true(shot_fill(shot, (Point){ 800, 500 }, 0x1e88e5, 12));
    g_assert_false(fill_paints(last_fill(shot), 100, 100));
    g_assert_true(fill_paints(last_fill(shot), 800, 500));
    shot_free(shot);

    /* A hook back along its own line, where the end is near the line a moment
     * before, doesn't join it up into a shape. */
    Shot *hook = shot_new();
    Stroke *line = shot_begin_stroke(hook, 400, 500);

    stroke_add_point(line, 800, 500);
    stroke_add_point(line, 800, 520);
    stroke_add_point(line, 700, 520);
    g_assert_true(shot_fill(hook, (Point){ 600, 600 }, 0x1e88e5, 12));
    g_assert_true(fill_paints(last_fill(hook), 100, 100));
    shot_free(hook);
}

static void test_filling_with_reach_changes_no_lines(void)
{
    Shot *shot = shot_new();

    draw_house(shot, 3);
    guint strokes = shot_current_drawing(shot)->strokes->len;
    Stroke *house = g_ptr_array_index(shot_current_drawing(shot)->strokes, 1);
    guint points = house->points->len;

    shot_fill(shot, (Point){ 700, 600 }, 0x6d4c41, 24);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, strokes);
    g_assert_cmpuint(house->points->len, ==, points);
    shot_free(shot);
}

static void test_a_line_that_stops_just_short_of_the_paper_edge_reaches_it(void)
{
    /* A ground line three screen pixels in from each side, at the paper size that
     * shows a paper unit as 0.43 of a pixel: a reach of 24 units. */
    Shot *shot = shot_new();
    Stroke *ground = shot_begin_stroke(shot, 7, 800);

    stroke_add_point(ground, PAPER_WIDTH - 7, 800);
    g_assert_true(shot_fill(shot, (Point){ 800, 1000 }, 0x43a047, 24));

    const Fill *fill = last_fill(shot);

    g_assert_true(fill_paints(fill, 800, 1000));
    g_assert_true(fill_paints(fill, 3, 1000));
    g_assert_true(fill_paints(fill, 800, 1190));
    g_assert_false(fill_paints(fill, 800, 600)); /* sky */
    g_assert_false(fill_paints(fill, 3, 700));
    g_assert_false(fill_paints(fill, PAPER_WIDTH - 3, 700));
    g_assert_false(fill_paints(fill, 800, 100));
    shot_undo(shot);

    /* The sky from the other side. */
    g_assert_true(shot_fill(shot, (Point){ 800, 300 }, 0x1e88e5, 24));
    g_assert_true(fill_paints(last_fill(shot), 800, 100));
    g_assert_true(fill_paints(last_fill(shot), 3, 700));
    g_assert_false(fill_paints(last_fill(shot), 800, 1000));
    g_assert_false(fill_paints(last_fill(shot), 3, 1000));
    shot_undo(shot);

    /* Without the reach the colour gets round both ends. */
    g_assert_true(shot_fill(shot, (Point){ 800, 1000 }, 0x43a047, 0));
    g_assert_true(fill_paints(last_fill(shot), 800, 600));
    shot_free(shot);

    /* Likewise the top and bottom edges, and a line that is too far in. */
    Shot *wall = shot_new();
    Stroke *post = shot_begin_stroke(wall, 800, 10);

    stroke_add_point(post, 800, PAPER_HEIGHT - 10);
    g_assert_true(shot_fill(wall, (Point){ 400, 600 }, 0xe53935, 24));
    g_assert_false(fill_paints(last_fill(wall), 1200, 600));
    g_assert_false(fill_paints(last_fill(wall), 1200, 3));
    g_assert_true(fill_paints(last_fill(wall), 400, 3));
    shot_undo(wall);

    Shot *short_line = shot_new();
    Stroke *far = shot_begin_stroke(short_line, 60, 800);

    stroke_add_point(far, PAPER_WIDTH - 60, 800);
    g_assert_true(shot_fill(short_line, (Point){ 800, 1000 }, 0x43a047, 24));
    g_assert_true(fill_paints(last_fill(short_line), 800, 600));
    shot_free(short_line);
    shot_free(wall);
}

static void test_fill_is_one_undo(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    guint64 before = shot_edit_state(shot);

    shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0);
    g_assert_cmpuint(shot_edit_state(shot), !=, before);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 0);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 1);
    g_assert_cmpuint(shot_edit_state(shot), ==, before);

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);
    g_assert_true(fill_paints(last_fill(shot), 600, 500));
    g_assert_true(shot_undo(shot));
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 0);
    shot_free(shot); /* the undone fill is freed, not leaked */
}

static void test_a_new_edit_after_undoing_a_fill_forgets_it(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0);
    shot_undo(shot);
    shot_begin_stroke(shot, 1, 1);
    g_assert_false(shot_can_redo(shot));
    shot_free(shot);
}

static void test_refilling_paints_a_new_colour_over_the_old(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0);
    shot_fill(shot, (Point){ 600, 500 }, 0x1e88e5, 0);

    GPtrArray *fills = shot_current_drawing(shot)->fills;

    g_assert_cmpuint(fills->len, ==, 2);
    g_assert_cmpuint(((Fill *)g_ptr_array_index(fills, 1))->rgb, ==, 0x1e88e5);
    shot_undo(shot);
    g_assert_cmpuint(last_fill(shot)->rgb, ==, 0xe53935);
    shot_free(shot);
}

static void test_fill_only_counts_and_changes_the_drawing_it_is_on(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_add_drawing(shot); /* a blank one: nothing to stop the colour spreading */
    g_assert_true(shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0));
    g_assert_true(fill_paints(last_fill(shot), 100, 100));
    g_assert_true(fill_paints(last_fill(shot), 600, 500));
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(shot->drawings, 0))->fills->len, ==, 0);

    shot_undo(shot);
    g_assert_cmpuint(shot->current, ==, 1);
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 0);

    /* Lines on another level don't hold the colour in either. */
    shot_add_level(shot);
    draw_square(shot, 400, 300, 800, 700);
    shot_select_level(shot, 0);
    g_assert_true(shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0));
    g_assert_true(fill_paints(last_fill(shot), 100, 100));
    shot_free(shot);
}

static void test_a_locked_level_cannot_be_filled(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_set_level_locked(shot, 0, TRUE);
    g_assert_false(shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 0);
    shot_free(shot);
}

static void test_the_eraser_leaves_fills_alone(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0);
    shot_begin_erase(shot);
    g_assert_true(shot_erase(shot, (Point){ 400, 500 }, (Point){ 400, 500 }, 20));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);
    shot_undo(shot);
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);
    shot_free(shot);
}

static void test_fill_is_painted_under_the_pencil(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248); /* one pixel per paper unit */
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0);

    cairo_t *cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);

    int y = (int)(rect.y + 500);
    guint32 paper = pixel_at(surface, (int)(rect.x + 100), y);
    guint32 red = pixel_at(surface, (int)(rect.x + 600), y);

    g_assert_cmpuint(red, ==, 0xe53935);
    g_assert_cmpuint(paper, !=, red);
    /* The line is over the colour, and walking in from the paper there is never
     * paper again before the colour. */
    g_assert_cmpint(brightness(pixel_at(surface, (int)(rect.x + 400), y)), <, 120);
    gboolean met_line = FALSE;

    for (int x = (int)(rect.x + 390); x < (int)(rect.x + 420); x++) {
        guint32 p = pixel_at(surface, x, y);

        if (p != paper)
            met_line = TRUE;
        else
            g_assert_false(met_line);
    }
    g_assert_true(met_line);
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 800), y) , !=, red);

    /* It is in the strip's little picture too. */
    PaperRect thumb = paper_rect_place(0, 0, 160);
    cairo_surface_t *small = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 160, 120);

    cr = cairo_create(small);
    render_thumbnail(cr, &thumb, shot_current_drawing(shot));
    cairo_destroy(cr);
    cairo_surface_flush(small);
    g_assert_cmpuint(pixel_at(small, 60, 50), ==, 0xe53935);
    cairo_surface_destroy(small);
    cairo_surface_destroy(surface);
    shot_free(shot);
}

static void test_light_box_shows_over_the_colour_but_not_its_colours(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    Shot *shot = shot_on_twos(2);

    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0xe53935, 0);
    shot_go_to(shot, 1);
    draw_square(shot, 900, 300, 1300, 700);

    cairo_t *cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);

    /* Drawing 1's colour doesn't come through on the light box of drawing 2. */
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 600), (int)(rect.y + 500)), !=, 0xe53935);
    cairo_surface_destroy(surface);
    shot_free(shot);
}


/* The level at index's first drawing has this many strokes: how the levels are told apart. */
static guint level_tag(const Shot *shot, guint index)
{
    const Level *level = g_ptr_array_index(shot->levels, index);

    return ((const Drawing *)g_ptr_array_index(level->drawings, 0))->strokes->len;
}

/* A shot of three levels, tagged 1, 2 and 3 from the bottom, with the middle one
 * selected, two drawings in the top level and a different length of column in each. */
static Shot *three_tagged_levels(void)
{
    Shot *shot = shot_new();

    shot_begin_stroke(shot, 1, 1);
    shot_add_level(shot);
    shot_begin_stroke(shot, 2, 2);
    shot_begin_stroke(shot, 2, 2);
    shot_add_level(shot);
    for (int i = 0; i < 3; i++)
        shot_begin_stroke(shot, 3, 3);
    shot_add_drawing(shot);
    shot_select_level(shot, 1);
    return shot;
}

static void test_a_level_moves_up_and_down_the_stack_with_its_column(void)
{
    Shot *shot = three_tagged_levels();
    Level *middle = g_ptr_array_index(shot->levels, 1);
    guint middle_frames = middle->frames->len;

    g_assert_true(shot_can_move_level(shot, 1));
    g_assert_true(shot_move_level(shot, 1));
    g_assert_cmpuint(level_tag(shot, 0), ==, 1);
    g_assert_cmpuint(level_tag(shot, 1), ==, 3);
    g_assert_cmpuint(level_tag(shot, 2), ==, 2);
    g_assert_true(g_ptr_array_index(shot->levels, 2) == middle);
    g_assert_cmpuint(shot->level, ==, 2);
    g_assert_true(shot->frames == middle->frames);
    g_assert_cmpuint(shot->frames->len, ==, middle_frames);
    g_assert_true(shot->drawings == middle->drawings);
    g_assert_cmpuint(shot_level_count(shot), ==, 3);

    /* It is at the top now. */
    g_assert_false(shot_can_move_level(shot, 1));
    g_assert_false(shot_move_level(shot, 1));
    g_assert_cmpuint(level_tag(shot, 2), ==, 2);

    g_assert_true(shot_move_level(shot, -1));
    g_assert_true(shot_move_level(shot, -1));
    g_assert_cmpuint(level_tag(shot, 0), ==, 2);
    g_assert_cmpuint(level_tag(shot, 1), ==, 1);
    g_assert_cmpuint(level_tag(shot, 2), ==, 3);
    g_assert_cmpuint(shot->level, ==, 0);
    g_assert_false(shot_can_move_level(shot, -1));
    g_assert_false(shot_move_level(shot, -1));
    g_assert_false(shot_move_level(shot, 0));
    shot_free(shot);
}

static void test_moving_a_level_keeps_the_row_the_drawing_and_everything_on_it(void)
{
    Shot *shot = three_tagged_levels();

    shot_select_level(shot, 2);
    shot_select_frame(shot, 3);
    shot_set_frame_drawing(shot, 3, 1);
    shot_select_level(shot, 1);
    shot_select_frame(shot, 1);
    shot_mark_first(shot, 1);
    shot_set_level_hidden(shot, 1, TRUE);
    shot_set_level_locked(shot, 1, TRUE);
    Level *moved = g_ptr_array_index(shot->levels, 1);

    g_assert_true(shot_move_level(shot, 1)); /* locked and hidden can still be moved */
    g_assert_true(moved->hidden);
    g_assert_true(moved->locked);
    g_assert_cmpuint(shot->frame, ==, 1);
    g_assert_cmpint(shot->mark_first, ==, 1);
    g_assert_cmpuint(level_tag(shot, 1), ==, 3);

    /* The level it passed keeps its own drawings and column, and its own drawing 2. */
    Level *top = g_ptr_array_index(shot->levels, 1);

    g_assert_cmpuint(top->drawings->len, ==, 2);
    g_assert_true(g_ptr_array_index(top->frames, 3) == g_ptr_array_index(top->drawings, 1));
    shot_free(shot);
}

static void test_moving_a_level_can_be_undone_and_redone(void)
{
    Shot *shot = three_tagged_levels();
    guint64 before = shot_edit_state(shot);

    shot_move_level(shot, 1);
    g_assert_cmpuint(shot_edit_state(shot), !=, before);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot_edit_state(shot), ==, before);
    g_assert_cmpuint(level_tag(shot, 1), ==, 2);
    g_assert_cmpuint(level_tag(shot, 2), ==, 3);
    g_assert_cmpuint(shot->level, ==, 1);

    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(level_tag(shot, 1), ==, 3);
    g_assert_cmpuint(level_tag(shot, 2), ==, 2);
    g_assert_cmpuint(shot->level, ==, 2);

    /* Undone while another level is selected, it still takes the moved one back
     * and selects it. */
    shot_select_level(shot, 0);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(level_tag(shot, 1), ==, 2);
    g_assert_cmpuint(level_tag(shot, 2), ==, 3);
    g_assert_cmpuint(shot->level, ==, 1);
    shot_free(shot);
}

static void test_moving_levels_undoes_in_order_with_other_edits(void)
{
    Shot *shot = three_tagged_levels();

    shot_move_level(shot, 1);           /* tags 1 3 2, on the top */
    shot_begin_stroke(shot, 9, 9);      /* tag 2 becomes 3 */
    shot_move_level(shot, -1);          /* tags 1 3 3 with the first changed */
    g_assert_cmpuint(level_tag(shot, 1), ==, 3);
    g_assert_cmpuint(level_tag(shot, 2), ==, 3);
    g_assert_cmpuint(shot->level, ==, 1);

    shot_undo(shot);
    g_assert_cmpuint(shot->level, ==, 2);
    shot_undo(shot);
    g_assert_cmpuint(level_tag(shot, 2), ==, 2);
    shot_undo(shot);
    g_assert_cmpuint(level_tag(shot, 1), ==, 2);
    g_assert_cmpuint(level_tag(shot, 2), ==, 3);
    while (shot_redo(shot))
        ;
    g_assert_cmpuint(shot->level, ==, 1);
    g_assert_cmpuint(level_tag(shot, 2), ==, 3);
    shot_free(shot);
}

static void test_a_level_moved_in_front_is_painted_over_the_other(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    Shot *shot = shot_new();

    /* The ball, a vertical line, on level 1; the tree, painted green, on level 2. */
    draw_line(shot_current_drawing(shot), 600, 0, 600, PAPER_HEIGHT);
    shot_add_level(shot);
    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 500, 500 }, 0x43a047, 0);

    int x = (int)(rect.x + 600);
    int y = (int)(rect.y + 500);
    cairo_t *cr = cairo_create(surface);

    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpuint(pixel_at(surface, x, y), ==, 0x43a047); /* behind the tree */

    shot_select_level(shot, 0);
    g_assert_true(shot_move_level(shot, 1));
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpint(brightness(pixel_at(surface, x, y)), <, 120); /* in front now */
    g_assert_cmpuint(pixel_at(surface, x + 50, y), ==, 0x43a047);

    shot_undo(shot);
    cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpuint(pixel_at(surface, x, y), ==, 0x43a047);
    cairo_surface_destroy(surface);
    shot_free(shot);
}

static void test_strokes_start_in_the_usual_pencil_colour(void)
{
    Shot *shot = shot_new();

    g_assert_cmpuint(shot_begin_stroke(shot, 1, 1)->rgb, ==, PENCIL_RGB);
    g_assert_cmpuint(drawing_begin_stroke(shot_current_drawing(shot), 2, 2)->rgb, ==, PENCIL_RGB);
    shot_free(shot);
}

static void test_each_stroke_is_painted_in_its_own_colour(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    Shot *shot = shot_new();
    Stroke *blue = shot_begin_stroke(shot, 200, 300);

    blue->rgb = 0x1e88e5;
    stroke_add_point(blue, 1400, 300);
    Stroke *black = shot_begin_stroke(shot, 200, 305); /* over the top, a little lower */

    black->rgb = 0x000000;
    stroke_add_point(black, 1400, 305);
    draw_line(shot_current_drawing(shot), 200, 900, 1400, 900);

    cairo_t *cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 800), (int)(rect.y + 299)), ==, 0x1e88e5);
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 800), (int)(rect.y + 304)), ==, 0x000000);
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 800), (int)(rect.y + 900)), ==, PENCIL_RGB);

    /* The strip's little picture keeps the colours. */
    PaperRect thumb = paper_rect_place(0, 0, 400);
    cairo_surface_t *small = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 400, 300);

    Shot *lone = shot_new();
    Stroke *line = shot_begin_stroke(lone, 200, 602);

    line->rgb = 0x1e88e5;
    stroke_add_point(line, 1400, 602);
    cr = cairo_create(small);
    render_thumbnail(cr, &thumb, shot_current_drawing(lone));
    cairo_destroy(cr);
    cairo_surface_flush(small);
    g_assert_cmpuint(pixel_at(small, 200, 150), ==, 0x1e88e5);
    cairo_surface_destroy(small);
    shot_free(lone);

    /* Drawn as it is being dragged. */
    cr = cairo_create(surface);
    render_pencil_segment(cr, &rect, (Point){ 200, 600 }, (Point){ 1400, 600 }, 0x8e24aa);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 800), (int)(rect.y + 600)), ==, 0x8e24aa);
    cairo_surface_destroy(surface);
    shot_free(shot);
}

static void test_the_light_box_tints_strokes_whatever_their_colour(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    Shot *shot = shot_on_twos(2);
    Stroke *blue = shot_begin_stroke(shot, 200, 300);

    blue->rgb = 0x1e88e5;
    stroke_add_point(blue, 1400, 300);
    shot_go_to(shot, 1);

    cairo_t *cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);

    guint32 ghost = pixel_at(surface, (int)(rect.x + 800), (int)(rect.y + 300));

    g_assert_cmpuint(ghost, !=, 0x1e88e5);
    g_assert_cmpint((int)((ghost >> 16) & 0xff), >, (int)(ghost & 0xff)); /* red, not blue */
    cairo_surface_destroy(surface);
    shot_free(shot);
}

static void test_the_eraser_keeps_the_colour_of_what_is_left(void)
{
    Shot *shot = shot_new();
    Stroke *line = shot_begin_stroke(shot, 0, 0);

    line->rgb = 0x1e88e5;
    for (int x = 10; x <= 100; x += 10)
        stroke_add_point(line, x, 0);
    shot_begin_stroke(shot, 0, 50); /* a usual pencil line beside it */
    shot_begin_erase(shot);
    g_assert_true(shot_erase(shot, (Point){ 50, 0 }, (Point){ 50, 0 }, 5));
    g_assert_cmpuint(stroke_count(shot, 0), ==, 3);
    g_assert_cmpuint(stroke_at(shot, 0)->rgb, ==, 0x1e88e5);
    g_assert_cmpuint(stroke_at(shot, 1)->rgb, ==, 0x1e88e5);
    g_assert_cmpuint(stroke_at(shot, 2)->rgb, ==, PENCIL_RGB);

    shot_undo(shot);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2);
    g_assert_cmpuint(stroke_at(shot, 0)->rgb, ==, 0x1e88e5);
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(stroke_at(shot, 1)->rgb, ==, 0x1e88e5);
    shot_free(shot);
}

static void test_colour_can_be_taken_back_out_of_a_shape(void)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1648, 1248);
    PaperRect rect = paper_rect_fit(1648, 1248);
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    draw_square(shot, 1000, 300, 1400, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0x6d4c41, 0);
    shot_fill(shot, (Point){ 1200, 500 }, 0x43a047, 0);
    guint64 before = shot_edit_state(shot);

    g_assert_true(shot_remove_fill(shot, (Point){ 600, 500 }));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);
    g_assert_cmpuint(last_fill(shot)->rgb, ==, 0x43a047);
    g_assert_cmpuint(stroke_count(shot, 0), ==, 2); /* the lines stay */
    g_assert_cmpuint(shot_edit_state(shot), !=, before);

    cairo_t *cr = cairo_create(surface);
    render_shot(cr, &rect, shot, TRUE, NULL, 1.0);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 600), (int)(rect.y + 500)), ==,
                     pixel_at(surface, (int)(rect.x + 100), (int)(rect.y + 100)));
    g_assert_cmpuint(pixel_at(surface, (int)(rect.x + 1200), (int)(rect.y + 500)), ==, 0x43a047);
    g_assert_cmpint(brightness(pixel_at(surface, (int)(rect.x + 400), (int)(rect.y + 500))), <, 120);

    /* Nothing painted there any more. */
    g_assert_false(shot_remove_fill(shot, (Point){ 600, 500 }));
    g_assert_false(shot_remove_fill(shot, (Point){ 100, 100 }));
    cairo_surface_destroy(surface);
    shot_free(shot);
}

static void test_taking_colour_out_is_one_undo_and_it_comes_back_in_place(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 400, 300, 800, 700);
    shot_fill(shot, (Point){ 600, 500 }, 0x6d4c41, 0);
    shot_fill(shot, (Point){ 600, 500 }, 0x1e88e5, 0);   /* poured over it */
    shot_fill(shot, (Point){ 100, 100 }, 0xfdd835, 0);
    GPtrArray *fills = shot_current_drawing(shot)->fills;
    Fill *brown = g_ptr_array_index(fills, 0);

    /* The newest colour there comes off first, then the one under it. */
    g_assert_true(shot_remove_fill(shot, (Point){ 600, 500 }));
    g_assert_cmpuint(fills->len, ==, 2);
    g_assert_true(g_ptr_array_index(fills, 0) == brown);
    g_assert_true(shot_remove_fill(shot, (Point){ 600, 500 }));
    g_assert_cmpuint(fills->len, ==, 1);
    g_assert_cmpuint(last_fill(shot)->rgb, ==, 0xfdd835);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(fills->len, ==, 2);
    g_assert_true(g_ptr_array_index(fills, 0) == brown);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(fills->len, ==, 3);
    g_assert_cmpuint(((Fill *)g_ptr_array_index(fills, 0))->rgb, ==, 0x6d4c41);
    g_assert_cmpuint(((Fill *)g_ptr_array_index(fills, 1))->rgb, ==, 0x1e88e5);
    g_assert_cmpuint(((Fill *)g_ptr_array_index(fills, 2))->rgb, ==, 0xfdd835);

    g_assert_true(shot_redo(shot));
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(fills->len, ==, 1);
    g_assert_cmpuint(last_fill(shot)->rgb, ==, 0xfdd835);
    shot_free(shot); /* fills held by the history are freed too */
}

static void test_taking_colour_out_leaves_holes_other_drawings_and_locked_levels_alone(void)
{
    Shot *shot = shot_new();

    draw_square(shot, 300, 200, 900, 800);
    draw_square(shot, 500, 400, 700, 600);
    shot_fill(shot, (Point){ 350, 250 }, 0x43a047, 0); /* a ring with the inner square a hole */
    g_assert_false(shot_remove_fill(shot, (Point){ 600, 500 }));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);

    shot_add_drawing(shot);
    g_assert_false(shot_remove_fill(shot, (Point){ 350, 250 }));
    shot_go_to(shot, 0);
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);

    shot_set_level_locked(shot, 0, TRUE);
    g_assert_false(shot_remove_fill(shot, (Point){ 350, 250 }));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);
    shot_set_level_locked(shot, 0, FALSE);
    g_assert_true(shot_remove_fill(shot, (Point){ 350, 250 }));
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 0);

    /* Undo goes to the drawing it changed, from another. */
    shot_go_to(shot, 1);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->current, ==, 0);
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 1);
    shot_free(shot);
}

#define WIDE ((Camera){ 0, 0, PAPER_WIDTH })
#define TIGHT ((Camera){ 600, 400, 400 })

static Shot *make_shot_of_frames(guint frames)
{
    Shot *shot = shot_new();

    shot_shoot_drawing(shot, 0, 0, frames);
    shot_forget_history(shot);
    return shot;
}

static void assert_camera(Camera actual, Camera expected)
{
    g_assert_cmpfloat_with_epsilon(actual.x, expected.x, 1e-9);
    g_assert_cmpfloat_with_epsilon(actual.y, expected.y, 1e-9);
    g_assert_cmpfloat_with_epsilon(actual.width, expected.width, 1e-9);
}

static void test_the_camera_starts_on_the_whole_paper_on_every_frame(void)
{
    Shot *shot = make_shot_of_frames(30);

    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    g_assert_cmpfloat(camera_height(&(Camera){ 0, 0, PAPER_WIDTH }), ==, PAPER_HEIGHT);
    for (guint f = 0; f < 40; f += 7)
        assert_camera(shot_camera_at(shot, f), WIDE);
    g_assert_null(shot_camera_key_at(shot, 0));
    shot_free(shot);
}

static void test_a_camera_field_is_kept_on_the_paper_in_its_shape(void)
{
    Camera c = camera_clamp((Camera){ -10, -10, 800 });

    g_assert_cmpfloat(c.x, ==, 0);
    g_assert_cmpfloat(c.y, ==, 0);
    c = camera_clamp((Camera){ 1500, 1100, 800 });
    g_assert_cmpfloat(c.x, ==, PAPER_WIDTH - 800);
    g_assert_cmpfloat(c.y, ==, PAPER_HEIGHT - 600);
    c = camera_clamp((Camera){ 5, 5, 9000 });
    g_assert_cmpfloat(c.width, ==, PAPER_WIDTH);
    g_assert_cmpfloat(c.x, ==, 0);
    c = camera_clamp((Camera){ 5, 5, 1 });
    g_assert_cmpfloat(c.width, ==, CAMERA_MIN_WIDTH);
    c = camera_clamp((Camera){ NAN, 0, 800 });
    assert_camera(c, WIDE);
    g_assert_cmpfloat_with_epsilon(camera_height(&(Camera){ 0, 0, 400 }) / 400,
                                   PAPER_HEIGHT / PAPER_WIDTH, 1e-12);
}

static void test_the_camera_travels_in_a_straight_line_between_two_fields(void)
{
    Camera a = WIDE;
    Camera b = TIGHT;

    assert_camera(camera_between(&a, &b, 0), a);
    assert_camera(camera_between(&a, &b, 1), b);
    assert_camera(camera_between(&a, &b, 0.5), (Camera){ 300, 200, 1000 });
    assert_camera(camera_between(&b, &a, 0.5), (Camera){ 300, 200, 1000 });
    assert_camera(camera_between(&a, &b, 0.25), (Camera){ 150, 100, 1300 });
}

static void test_the_camera_holds_before_the_first_position_and_after_the_last(void)
{
    Shot *shot = make_shot_of_frames(30);

    g_assert_true(shot_set_camera(shot, 5, TIGHT));
    for (guint f = 0; f < 40; f += 3)
        assert_camera(shot_camera_at(shot, f), TIGHT);

    g_assert_true(shot_set_camera(shot, 20, (Camera){ 100, 100, 800 }));
    assert_camera(shot_camera_at(shot, 0), TIGHT);
    assert_camera(shot_camera_at(shot, 5), TIGHT);
    assert_camera(shot_camera_at(shot, 20), (Camera){ 100, 100, 800 });
    assert_camera(shot_camera_at(shot, 29), (Camera){ 100, 100, 800 });
    assert_camera(shot_camera_at(shot, 500), (Camera){ 100, 100, 800 });
    shot_free(shot);
}

static void test_the_camera_eases_out_and_in(void)
{
    g_assert_cmpfloat(camera_ease(0), ==, 0);
    g_assert_cmpfloat(camera_ease(1), ==, 1);
    g_assert_cmpfloat(camera_ease(0.5), ==, 0.5);
    g_assert_cmpfloat(camera_ease(-3), ==, 0);
    g_assert_cmpfloat(camera_ease(7), ==, 1);
    g_assert_cmpfloat_with_epsilon(camera_ease(0.2) + camera_ease(0.8), 1, 1e-12);
    double last = 0;

    for (int i = 1; i <= 100; i++) {
        double e = camera_ease(i / 100.0);

        g_assert_cmpfloat(e, >, last);
        last = e;
    }
    /* Slow at the ends, and quickest in the middle. */
    g_assert_cmpfloat(camera_ease(0.01), <, 0.01 / 10);
    g_assert_cmpfloat(1 - camera_ease(0.99), <, 0.01 / 10);
    g_assert_cmpfloat(camera_ease(0.55) - camera_ease(0.45), >, 0.1 * 1.4);
}

static void test_the_camera_goes_from_wide_on_frame_1_to_tight_on_frame_26(void)
{
    Shot *shot = make_shot_of_frames(30);

    g_assert_true(shot_set_camera(shot, 0, WIDE));
    g_assert_true(shot_set_camera(shot, 25, TIGHT));

    assert_camera(shot_camera_at(shot, 0), WIDE);
    assert_camera(shot_camera_at(shot, 25), TIGHT);
    Camera wide = WIDE;
    Camera tight = TIGHT;
    assert_camera(shot_camera_at(shot, 10),
                  camera_between(&wide, &tight, camera_ease(10.0 / 25.0)));

    /* Every frame to frame 26 is narrower than the one before it, and then it holds. */
    double step[30] = { 0 };

    for (guint f = 1; f < 30; f++) {
        Camera before = shot_camera_at(shot, f - 1);
        Camera now = shot_camera_at(shot, f);

        step[f] = before.width - now.width;
        if (f <= 25)
            g_assert_cmpfloat(step[f], >, 0);
        else
            g_assert_cmpfloat(step[f], ==, 0);
    }
    /* Small steps leaving the first position and arriving at the last, large ones
     * in the middle, the same either side. */
    g_assert_cmpfloat(step[1], <, step[2]);
    g_assert_cmpfloat(step[25], <, step[24]);
    g_assert_cmpfloat(step[1], <, step[13] / 5);
    g_assert_cmpfloat(step[25], <, step[13] / 5);
    g_assert_cmpfloat_with_epsilon(step[1], step[25], 1e-9);
    g_assert_cmpfloat_with_epsilon(step[5], step[21], 1e-9);
    for (guint f = 2; f <= 13; f++)
        g_assert_cmpfloat(step[f], >=, step[f - 1]);
    for (guint f = 14; f <= 25; f++)
        g_assert_cmpfloat(step[f], <=, step[f - 1]);
    shot_free(shot);
}

static void test_the_camera_eases_through_every_position_it_is_given(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 10, (Camera){ 100, 100, 800 });
    shot_set_camera(shot, 20, TIGHT);

    /* Each stretch eases on its own, so the camera slows to every position. */
    double into = shot_camera_at(shot, 9).width - shot_camera_at(shot, 10).width;
    double middle = shot_camera_at(shot, 4).width - shot_camera_at(shot, 5).width;
    double out = shot_camera_at(shot, 10).width - shot_camera_at(shot, 11).width;

    g_assert_cmpfloat(into, <, middle);
    g_assert_cmpfloat(out, <, shot_camera_at(shot, 14).width - shot_camera_at(shot, 15).width);
    g_assert_cmpfloat(into, >, 0);
    g_assert_cmpfloat(out, >, 0);
    shot_free(shot);
}

static void test_positions_are_kept_in_order_of_frame_whatever_order_they_are_set_in(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 20, TIGHT);
    shot_set_camera(shot, 3, WIDE);
    shot_set_camera(shot, 10, (Camera){ 100, 100, 800 });
    g_assert_cmpuint(shot->camera_keys->len, ==, 3);
    g_assert_cmpuint(g_array_index(shot->camera_keys, CameraKey, 0).frame, ==, 3);
    g_assert_cmpuint(g_array_index(shot->camera_keys, CameraKey, 1).frame, ==, 10);
    g_assert_cmpuint(g_array_index(shot->camera_keys, CameraKey, 2).frame, ==, 20);
    assert_camera(shot_camera_at(shot, 15),
                  camera_between(&(Camera){ 100, 100, 800 }, &(Camera){ 600, 400, 400 }, 0.5));
    shot_free(shot);
}

static void test_setting_a_position_equal_to_where_the_camera_is_still_makes_a_mark(void)
{
    Shot *shot = make_shot_of_frames(30);

    /* The camera sees the whole paper, and the first mark says so on frame 1. */
    g_assert_true(shot_set_camera(shot, 0, WIDE));
    g_assert_nonnull(shot_camera_key_at(shot, 0));
    g_assert_false(shot_set_camera(shot, 0, WIDE));
    g_assert_cmpuint(shot->camera_keys->len, ==, 1);

    /* Likewise in the middle of a move, where the field is already what it will be. */
    g_assert_true(shot_set_camera(shot, 20, TIGHT));
    Camera on_the_way = shot_camera_at(shot, 10);
    g_assert_null(shot_camera_key_at(shot, 10));
    g_assert_true(shot_set_camera(shot, 10, on_the_way));
    g_assert_nonnull(shot_camera_key_at(shot, 10));
    assert_camera(shot_camera_at(shot, 15), camera_between(&on_the_way, &TIGHT, 0.5));
    shot_free(shot);
}

static void test_positions_are_only_set_on_frames_of_the_sheet(void)
{
    Shot *shot = make_shot_of_frames(10);

    g_assert_true(shot_set_camera(shot, 9, TIGHT));
    g_assert_false(shot_set_camera(shot, 10, WIDE)); /* the blank row */
    g_assert_false(shot_set_camera(shot, 99, WIDE));
    g_assert_cmpuint(shot->camera_keys->len, ==, 1);
    shot_free(shot);
}

static void test_a_position_asked_for_is_clamped(void)
{
    Shot *shot = make_shot_of_frames(10);

    g_assert_true(shot_set_camera(shot, 2, (Camera){ 1500, 1100, 800 }));
    assert_camera(shot_camera_at(shot, 2), (Camera){ PAPER_WIDTH - 800, PAPER_HEIGHT - 600, 800 });
    shot_free(shot);
}

static void test_setting_a_position_can_be_undone_and_redone(void)
{
    Shot *shot = make_shot_of_frames(30);
    guint64 before = shot_edit_state(shot);

    g_assert_true(shot_set_camera(shot, 12, TIGHT));
    g_assert_cmpuint(shot_edit_state(shot), !=, before);
    shot_select_frame(shot, 0);

    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    assert_camera(shot_camera_at(shot, 12), WIDE);
    g_assert_cmpuint(shot_edit_state(shot), ==, before);
    g_assert_cmpuint(shot->frame, ==, 12); /* the sheet goes to where it changed */
    shot_select_frame(shot, 0);
    g_assert_true(shot_redo(shot));
    assert_camera(shot_camera_at(shot, 12), TIGHT);
    g_assert_nonnull(shot_camera_key_at(shot, 12));
    g_assert_cmpuint(shot->frame, ==, 12);
    shot_free(shot);
}

static void test_changing_and_removing_a_position_can_be_undone_and_redone(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 20, TIGHT);
    g_assert_true(shot_set_camera(shot, 20, (Camera){ 200, 100, 600 }));
    g_assert_true(shot_remove_camera_key(shot, 0));
    g_assert_cmpuint(shot->camera_keys->len, ==, 1);
    g_assert_false(shot_remove_camera_key(shot, 0));
    g_assert_false(shot_remove_camera_key(shot, 7));

    g_assert_true(shot_undo(shot)); /* the removal */
    g_assert_cmpuint(shot->camera_keys->len, ==, 2);
    assert_camera(shot_camera_key_at(shot, 0)->camera, WIDE);
    g_assert_true(shot_undo(shot)); /* the change */
    assert_camera(shot_camera_key_at(shot, 20)->camera, TIGHT);
    g_assert_true(shot_redo(shot));
    assert_camera(shot_camera_key_at(shot, 20)->camera, (Camera){ 200, 100, 600 });
    g_assert_true(shot_redo(shot));
    g_assert_null(shot_camera_key_at(shot, 0));
    g_assert_cmpuint(shot->camera_keys->len, ==, 1);
    shot_free(shot);
}

static void test_dragging_the_camera_is_one_undo_but_a_new_drag_is_another(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 4, (Camera){ 10, 10, 1000 }));
    g_assert_true(shot_drag_camera(shot, 4, (Camera){ 20, 20, 900 }));
    g_assert_true(shot_drag_camera(shot, 4, (Camera){ 30, 30, 800 }));
    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 4, (Camera){ 40, 40, 700 }));
    g_assert_true(shot_drag_camera(shot, 4, (Camera){ 50, 50, 600 }));

    g_assert_true(shot_undo(shot));
    assert_camera(shot_camera_at(shot, 4), (Camera){ 30, 30, 800 });
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    g_assert_false(shot_can_undo(shot));
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_redo(shot));
    assert_camera(shot_camera_at(shot, 4), (Camera){ 50, 50, 600 });
    shot_free(shot);
}

static void test_a_drag_on_another_frame_or_after_another_edit_is_another_undo(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 4, (Camera){ 10, 10, 1000 }));
    g_assert_true(shot_drag_camera(shot, 8, (Camera){ 20, 20, 900 })); /* never the same edit */
    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 8, (Camera){ 25, 25, 900 }));
    shot_add_level(shot);
    g_assert_true(shot_drag_camera(shot, 8, (Camera){ 30, 30, 900 }));

    g_assert_true(shot_undo(shot)); /* the last camera edit */
    assert_camera(shot_camera_key_at(shot, 8)->camera, (Camera){ 25, 25, 900 });
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_true(shot_undo(shot)); /* the level */
    g_assert_cmpuint(shot_level_count(shot), ==, 1);
    g_assert_true(shot_undo(shot)); /* the second drag */
    assert_camera(shot_camera_key_at(shot, 8)->camera, (Camera){ 20, 20, 900 });
    g_assert_true(shot_undo(shot));
    g_assert_null(shot_camera_key_at(shot, 8));
    g_assert_nonnull(shot_camera_key_at(shot, 4));
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    shot_free(shot);
}

static void test_setting_a_position_again_is_never_part_of_an_earlier_edit(void)
{
    Shot *shot = make_shot_of_frames(30);

    g_assert_true(shot_set_camera(shot, 4, (Camera){ 10, 10, 1000 }));
    g_assert_true(shot_set_camera(shot, 4, (Camera){ 20, 20, 900 }));
    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 4, (Camera){ 30, 30, 800 }));
    g_assert_true(shot_set_camera(shot, 4, (Camera){ 40, 40, 700 }));

    g_assert_true(shot_undo(shot));
    assert_camera(shot_camera_at(shot, 4), (Camera){ 30, 30, 800 });
    g_assert_true(shot_undo(shot));
    assert_camera(shot_camera_at(shot, 4), (Camera){ 20, 20, 900 });
    g_assert_true(shot_undo(shot));
    assert_camera(shot_camera_at(shot, 4), (Camera){ 10, 10, 1000 });
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    shot_free(shot);
}

static void test_a_drag_after_an_undo_starts_a_new_edit(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 3, (Camera){ 10, 10, 1000 }));
    g_assert_true(shot_undo(shot));
    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 3, (Camera){ 20, 20, 900 }));
    g_assert_false(shot_can_redo(shot));
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    shot_free(shot);
}

static void test_the_camera_can_be_set_on_a_locked_level_and_belongs_to_no_level(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_level_locked(shot, 0, TRUE);
    g_assert_true(shot_set_camera(shot, 3, (Camera){ 100, 100, 800 }));
    shot_add_level(shot);
    assert_camera(shot_camera_at(shot, 3), (Camera){ 100, 100, 800 });
    shot_select_level(shot, 0);
    assert_camera(shot_camera_at(shot, 3), (Camera){ 100, 100, 800 });
    g_assert_true(shot_undo(shot)); /* the level */
    g_assert_true(shot_undo(shot)); /* the camera */
    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    shot_free(shot);
}

static void test_positions_stay_on_their_frames_when_a_levels_frames_move(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 10, TIGHT);
    shot_set_camera(shot, 20, WIDE);
    shot_insert_frame(shot, 5);
    shot_delete_frame(shot, 2);
    shot_hold_more(shot, 0);
    g_assert_cmpuint(shot->camera_keys->len, ==, 2);
    g_assert_nonnull(shot_camera_key_at(shot, 10));
    g_assert_nonnull(shot_camera_key_at(shot, 20));

    /* And undoing those frame edits leaves them alone too. */
    g_assert_true(shot_undo(shot));
    g_assert_true(shot_undo(shot));
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->camera_keys->len, ==, 2);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->camera_keys->len, ==, 1);
    shot_free(shot);
}

static void test_forgetting_history_keeps_the_positions(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 3, (Camera){ 100, 100, 800 });
    shot_forget_history(shot);
    g_assert_cmpuint(shot->camera_keys->len, ==, 1);
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

static PaperRect camera_test_rect(void)
{
    return paper_rect_place(100, 50, 800); /* 1 area pixel to 2 paper units */
}

static void test_camera_hit_test_finds_corners_then_body(void)
{
    PaperRect rect = camera_test_rect();
    Camera camera = { 400, 300, 800 }; /* area x 300..700, y 200..500 */

    g_assert_cmpint(camera_hit_test(&camera, &rect, 300, 200, 12), ==, CAMERA_HIT_NW);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 705, 195, 12), ==, CAMERA_HIT_NE);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 295, 505, 12), ==, CAMERA_HIT_SW);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 700, 500, 12), ==, CAMERA_HIT_SE);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 500, 350, 12), ==, CAMERA_HIT_BODY);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 310, 350, 8), ==, CAMERA_HIT_BODY);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 200, 350, 12), ==, CAMERA_HIT_NONE);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 500, 100, 12), ==, CAMERA_HIT_NONE);
    g_assert_cmpint(camera_hit_test(&camera, &rect, 500, 530, 12), ==, CAMERA_HIT_NONE);
}

static void test_camera_hit_test_takes_the_nearer_of_two_corners(void)
{
    PaperRect rect = camera_test_rect();
    Camera tiny = { 400, 300, CAMERA_MIN_WIDTH }; /* 80 by 60 pixels */

    g_assert_cmpint(camera_hit_test(&tiny, &rect, 300 + 2, 200 + 2, 1000), ==, CAMERA_HIT_NW);
    g_assert_cmpint(camera_hit_test(&tiny, &rect, 300 + 78, 200 + 58, 1000), ==, CAMERA_HIT_SE);
}

static void test_the_camera_can_be_moved_about_but_not_off_the_paper(void)
{
    Camera camera = { 400, 300, 800 };
    Camera moved = camera_moved(camera, 50, -20);

    g_assert_true(camera_equal(&moved, &(Camera){ 450, 280, 800 }));
    moved = camera_moved(camera, 9999, 9999);
    g_assert_true(camera_equal(&moved, &(Camera){ PAPER_WIDTH - 800, PAPER_HEIGHT - 600, 800 }));
    moved = camera_moved(camera, -9999, -9999);
    g_assert_true(camera_equal(&moved, &(Camera){ 0, 0, 800 }));
}

static void test_a_corner_pulls_the_field_while_the_opposite_corner_stays(void)
{
    Camera camera = { 400, 300, 800 }; /* corners 400,300 to 1200,900 */

    Camera c = camera_resized(camera, CAMERA_HIT_SE, 1000, 750);
    g_assert_true(camera_equal(&c, &(Camera){ 400, 300, 600 }));
    c = camera_resized(camera, CAMERA_HIT_NW, 600, 450);
    g_assert_true(camera_equal(&c, &(Camera){ 600, 450, 600 }));
    c = camera_resized(camera, CAMERA_HIT_NE, 1000, 450);
    g_assert_true(camera_equal(&c, &(Camera){ 400, 450, 600 }));
    c = camera_resized(camera, CAMERA_HIT_SW, 600, 750);
    g_assert_true(camera_equal(&c, &(Camera){ 600, 300, 600 }));
    c = camera_resized(camera, CAMERA_HIT_SE, 400 + 800, 900);
    g_assert_true(camera_equal(&c, &camera));
}

static void test_a_corner_dragged_off_the_diagonal_still_reaches_the_pointer(void)
{
    Camera camera = { 400, 300, 800 };

    /* Wider than tall asked for: the width follows the pointer across... */
    Camera c = camera_resized(camera, CAMERA_HIT_SE, 1000, 400);
    g_assert_cmpfloat(c.width, ==, 600);
    /* ...and taller than wide asked for: the height does. */
    c = camera_resized(camera, CAMERA_HIT_SE, 600, 750);
    g_assert_cmpfloat(c.width, ==, 600);
    g_assert_cmpfloat(camera_height(&c), ==, 450);
    g_assert_cmpfloat(c.x, ==, 400);
    g_assert_cmpfloat(c.y, ==, 300);
}

static void test_a_corner_pulled_past_its_limits_stops_at_them(void)
{
    Camera camera = { 400, 300, 800 };

    Camera c = camera_resized(camera, CAMERA_HIT_SE, 401, 301);
    g_assert_cmpfloat(c.width, ==, CAMERA_MIN_WIDTH);
    g_assert_cmpfloat(c.x, ==, 400);
    g_assert_cmpfloat(c.y, ==, 300);
    /* Past the opposite corner leaves the smallest field, not a flipped one. */
    c = camera_resized(camera, CAMERA_HIT_SE, 100, 100);
    g_assert_cmpfloat(c.width, ==, CAMERA_MIN_WIDTH);
    g_assert_cmpfloat(c.x, ==, 400);
    g_assert_cmpfloat(c.y, ==, 300);
    c = camera_resized(camera, CAMERA_HIT_NW, 1199, 899);
    g_assert_cmpfloat(c.width, ==, CAMERA_MIN_WIDTH);
    g_assert_cmpfloat(c.x + c.width, ==, 1200);
    g_assert_cmpfloat(c.y + camera_height(&c), ==, 900);

    /* As large as fits on the paper from the corner that stays. */
    c = camera_resized(camera, CAMERA_HIT_SE, 9999, 9999);
    g_assert_cmpfloat(c.x, ==, 400);
    g_assert_cmpfloat(c.y, ==, 300);
    g_assert_cmpfloat(c.width, ==, MIN(PAPER_WIDTH - 400, (PAPER_HEIGHT - 300) * 4 / 3));
    c = camera_resized(camera, CAMERA_HIT_NW, -9999, -9999);
    g_assert_cmpfloat(c.x + c.width, ==, 1200);
    g_assert_cmpfloat(c.x, >=, 0);
    g_assert_cmpfloat(c.y, >=, 0);
    g_assert_cmpfloat(c.y + camera_height(&c), ==, 900);
}

static void test_the_camera_outline_is_painted_only_when_there_is_something_to_show(void)
{
    PaperRect rect = paper_rect_place(0, 0, 400);
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 400, 300);
    cairo_t *cr = cairo_create(surface);
    Camera whole = camera_whole_paper();
    Camera part = { 800, 600, 800 };

    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    render_camera(cr, &rect, &whole, FALSE);
    cairo_surface_flush(surface);
    const guint32 *pixels = (const guint32 *)cairo_image_surface_get_data(surface);
    g_assert_cmphex(pixels[10 * 400 + 10] & 0xffffff, ==, 0xffffff);
    g_assert_cmphex(pixels[0] & 0xffffff, ==, 0xffffff);

    /* Whole paper with handles: its edge is outlined. */
    render_camera(cr, &rect, &whole, TRUE);
    cairo_surface_flush(surface);
    g_assert_cmphex(pixels[150 * 400 + 0] & 0xffffff, !=, 0xffffff);

    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    render_camera(cr, &rect, &part, FALSE);
    cairo_surface_flush(surface);
    g_assert_cmphex(pixels[10 * 400 + 10] & 0xffffff, !=, 0xffffff); /* dimmed, outside */
    g_assert_cmphex(pixels[250 * 400 + 350] & 0xffffff, ==, 0xffffff); /* inside */
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}

/* Sound */

static void test_a_shot_starts_with_no_sound_and_setting_it_can_be_undone(void)
{
    Shot *shot = shot_on_twos(2);
    guint64 saved = shot_edit_state(shot);

    g_assert_null(shot->sound);
    g_assert_false(shot_set_sound(shot, NULL));
    g_assert_false(shot_can_undo(shot));

    g_assert_true(shot_set_sound(shot, "/audio/take1.wav"));
    g_assert_cmpstr(shot->sound, ==, "/audio/take1.wav");
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);
    g_assert_false(shot_set_sound(shot, "/audio/take1.wav"));
    g_assert_true(shot_set_sound(shot, "/audio/take2.wav"));

    g_assert_true(shot_undo(shot));
    g_assert_cmpstr(shot->sound, ==, "/audio/take1.wav");
    g_assert_true(shot_undo(shot));
    g_assert_null(shot->sound);
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_redo(shot));
    g_assert_cmpstr(shot->sound, ==, "/audio/take2.wav");

    g_assert_true(shot_set_sound(shot, NULL));
    g_assert_null(shot->sound);
    g_assert_true(shot_undo(shot));
    g_assert_cmpstr(shot->sound, ==, "/audio/take2.wav");
    shot_free(shot);
}

static void test_the_sound_is_separate_from_the_background_and_the_levels(void)
{
    Shot *shot = shot_on_twos(2);

    shot_add_level(shot);
    shot_set_background(shot, "/art/field.png");
    shot_set_sound(shot, "/audio/take1.wav");
    shot_set_level_locked(shot, 1, TRUE);
    g_assert_true(shot_set_sound(shot, "/audio/take2.wav")); /* locked levels don't matter */
    g_assert_cmpstr(shot->background, ==, "/art/field.png");

    shot_set_sound(shot, NULL);
    g_assert_cmpstr(shot->background, ==, "/art/field.png");
    shot_set_background(shot, NULL);
    g_assert_null(shot->sound);

    /* Undone in order, each puts back its own. */
    shot_undo(shot);
    g_assert_cmpstr(shot->background, ==, "/art/field.png");
    g_assert_null(shot->sound);
    shot_undo(shot);
    g_assert_cmpstr(shot->sound, ==, "/audio/take2.wav");
    shot_free(shot);
}

static void test_a_sound_path_must_fit_on_a_line(void)
{
    Shot *shot = shot_new();

    g_assert_false(shot_set_sound(shot, ""));
    g_assert_false(shot_set_sound(shot, "a\nb.wav"));
    g_assert_false(shot_set_sound(shot, "a\rb.wav"));
    g_assert_null(shot->sound);
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

static void test_the_sound_column_sits_between_the_levels_and_the_camera(void)
{
    for (guint levels = 1; levels < 4; levels++) {
        double edge = xsheet_column_x(0, levels);

        g_assert_cmpfloat(edge, ==, xsheet_sound_column_x(levels));
        g_assert_cmpfloat(xsheet_sound_column_x(levels) + XSHEET_SOUND_WIDTH, ==,
                          xsheet_camera_column_x(levels));
    }
    /* A click there is on the row and on no level's column. */
    Shot *shot = shot_on_twos(2);
    double x = xsheet_sound_column_x(1) + XSHEET_SOUND_WIDTH / 2.0;
    XSheetHit hit = xsheet_hit(shot, x, XSHEET_ROW_HEIGHT + 5);

    g_assert_cmpint(hit.frame, ==, 1);
    g_assert_cmpint(hit.level, ==, 0);
    g_assert_false(hit.camera);
    g_assert_true(hit.sound);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);
    g_assert_false(xsheet_hit(shot, xsheet_sound_column_x(1) - 1, XSHEET_ROW_HEIGHT + 5).sound);
    g_assert_false(xsheet_hit(shot, xsheet_camera_column_x(1), XSHEET_ROW_HEIGHT + 5).sound);
    g_assert_true(xsheet_hit(shot, xsheet_camera_column_x(1), XSHEET_ROW_HEIGHT + 5).camera);
    g_assert_false(xsheet_hit(shot, 5, XSHEET_ROW_HEIGHT + 5).sound);
    shot_free(shot);
}

static void test_a_height_on_the_sheet_is_a_moment_in_the_shot(void)
{
    g_assert_cmpfloat(xsheet_time_at(0), ==, 0);
    g_assert_cmpfloat(xsheet_time_at(-30), ==, 0);
    /* Each row is a frame long, so row n begins n / 24 seconds in. */
    g_assert_cmpfloat_with_epsilon(xsheet_time_at(XSHEET_ROW_HEIGHT), 1.0 / 24, 1e-12);
    g_assert_cmpfloat_with_epsilon(xsheet_time_at(24 * XSHEET_ROW_HEIGHT), 1.0, 1e-12);
    g_assert_cmpfloat_with_epsilon(xsheet_time_at(2.5 * XSHEET_ROW_HEIGHT), 2.5 / 24, 1e-12);
    /* So the middle of a row is half a frame into it, in the sound column's slices too. */
    for (guint frame = 0; frame < 5; frame++)
        g_assert_cmpfloat_with_epsilon(
            xsheet_time_at((frame + 0.5) * XSHEET_ROW_HEIGHT),
            (frame * XSHEET_SOUND_SLICES + XSHEET_SOUND_SLICES / 2.0) / (24.0 * XSHEET_SOUND_SLICES),
            1e-12);
}

static void test_a_hit_on_nothing_says_so(void)
{
    Shot *shot = shot_on_twos(2);
    XSheetHit hit = xsheet_hit(shot, 5, xsheet_height(shot_frame_count(shot)) + 5);

    g_assert_cmpint(hit.part, ==, XSHEET_PART_NONE);
    g_assert_cmpint(hit.frame, ==, -1);
    g_assert_cmpint(hit.level, ==, -1);
    g_assert_cmpint(hit.drawing, ==, -1);
    g_assert_false(hit.camera);
    g_assert_false(hit.sound);
    shot_free(shot);
}

static void test_the_sound_column_reads_the_frames_the_sound_falls_on(void)
{
    /* 24 samples a second, so a sample is a frame: loud on frames 3 and 4 only (from 1),
     * which are 2/24 to 4/24 of a second in. */
    guint8 wav[44 + 2 * 48] = { 0 };
    gint16 loud = 20000;

    memcpy(wav, "RIFF", 4);
    wav[4] = 36 + 96;
    memcpy(wav + 8, "WAVEfmt ", 8);
    wav[16] = 16;
    wav[20] = 1;
    wav[22] = 1;
    wav[24] = 24 * 8; /* 192 samples a second: eight to a frame */
    wav[28] = 384 & 0xFF; /* two bytes a sample */
    wav[29] = 384 >> 8;
    wav[32] = 2;
    wav[34] = 16;
    memcpy(wav + 36, "data", 4);
    wav[40] = 96;
    for (guint i = 16; i < 32; i++)
        memcpy(wav + 44 + 2 * i, &loud, 2);

    Sound *sound = sound_from_data(wav, sizeof wav, NULL);

    g_assert_nonnull(sound);
    g_assert_cmpuint(sound_frame_count(sound, XSHEET_FRAMES_PER_SECOND), ==, 6);
    for (guint frame = 0; frame < 6; frame++)
        for (guint slice = 0; slice < XSHEET_SOUND_SLICES; slice++)
            g_assert_cmpfloat(xsheet_sound_level(sound, 0, frame, slice), ==,
                              frame == 2 || frame == 3 ? 1.0 : 0.0);
    g_assert_cmpfloat(xsheet_sound_level(sound, 0, 6, 0), ==, 0);
    sound_free(sound);
}

static void test_a_frame_can_be_labelled_beside_the_sound(void)
{
    Shot *shot = shot_on_twos(4); /* 8 frames */
    guint64 saved = shot_edit_state(shot);

    g_assert_cmpuint(shot->sound_labels->len, ==, 0);
    g_assert_null(shot_sound_label_at(shot, 3));
    g_assert_false(shot_set_sound_label(shot, 3, NULL)); /* nothing to take off */
    g_assert_false(shot_can_undo(shot));

    g_assert_true(shot_set_sound_label(shot, 5, "th"));
    g_assert_true(shot_set_sound_label(shot, 2, "p"));
    g_assert_cmpstr(shot_sound_label_at(shot, 2), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 5), ==, "th");
    g_assert_null(shot_sound_label_at(shot, 3));
    g_assert_cmpuint(shot->sound_labels->len, ==, 2);
    /* In order of frame, whatever order they were left in. */
    g_assert_cmpuint(g_array_index(shot->sound_labels, SoundLabel, 0).frame, ==, 2);
    g_assert_cmpuint(g_array_index(shot->sound_labels, SoundLabel, 1).frame, ==, 5);
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);

    /* The same again changes nothing; another replaces it. */
    g_assert_false(shot_set_sound_label(shot, 2, "p"));
    g_assert_true(shot_set_sound_label(shot, 2, " ee "));
    g_assert_cmpstr(shot_sound_label_at(shot, 2), ==, "ee");
    g_assert_false(shot_set_sound_label(shot, 2, "ee"));
    g_assert_cmpuint(shot->sound_labels->len, ==, 2);

    /* Taking it off, with nothing or with only spaces. */
    g_assert_true(shot_set_sound_label(shot, 5, ""));
    g_assert_null(shot_sound_label_at(shot, 5));
    g_assert_false(shot_set_sound_label(shot, 5, "   "));
    g_assert_true(shot_set_sound_label(shot, 2, NULL));
    g_assert_cmpuint(shot->sound_labels->len, ==, 0);

    /* Undone and redone, each putting the sheet on its frame. */
    shot_select_frame(shot, 7);
    g_assert_true(shot_undo(shot)); /* taking off the label on 2 */
    g_assert_cmpstr(shot_sound_label_at(shot, 2), ==, "ee");
    g_assert_cmpuint(shot->frame, ==, 2);
    g_assert_true(shot_undo(shot)); /* taking off the label on 5 */
    g_assert_cmpstr(shot_sound_label_at(shot, 5), ==, "th");
    g_assert_cmpuint(shot->frame, ==, 5);
    g_assert_true(shot_undo(shot)); /* p became ee */
    g_assert_cmpstr(shot_sound_label_at(shot, 2), ==, "p");
    g_assert_true(shot_undo(shot)); /* p */
    g_assert_null(shot_sound_label_at(shot, 2));
    g_assert_true(shot_undo(shot)); /* th */
    g_assert_cmpuint(shot->sound_labels->len, ==, 0);
    g_assert_false(shot_can_undo(shot));
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    for (guint i = 0; i < 5; i++)
        g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot->sound_labels->len, ==, 0);
    g_assert_true(shot_undo(shot));
    g_assert_cmpstr(shot_sound_label_at(shot, 2), ==, "ee");
    shot_free(shot);
}

static void test_what_makes_a_label(void)
{
    g_assert_true(shot_sound_label_valid("p"));
    g_assert_true(shot_sound_label_valid("th"));
    g_assert_true(shot_sound_label_valid("abcde"));
    g_assert_true(shot_sound_label_valid("a b"));
    g_assert_true(shot_sound_label_valid("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9")); /* five characters, ten bytes */
    g_assert_false(shot_sound_label_valid(NULL));
    g_assert_false(shot_sound_label_valid(""));
    g_assert_false(shot_sound_label_valid("abcdef"));
    g_assert_false(shot_sound_label_valid(" p"));
    g_assert_false(shot_sound_label_valid("p "));
    g_assert_false(shot_sound_label_valid("a\tb"));
    g_assert_false(shot_sound_label_valid("a\nb"));
    g_assert_false(shot_sound_label_valid("a\rb"));
    g_assert_false(shot_sound_label_valid("\xff\xfe"));

    Shot *shot = shot_on_twos(2);

    g_assert_false(shot_set_sound_label(shot, 0, "toolong"));
    g_assert_false(shot_set_sound_label(shot, 0, "a\nb"));
    g_assert_cmpuint(shot->sound_labels->len, ==, 0);
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

static void test_labels_go_on_rows_of_the_sheet_and_stay_with_them(void)
{
    Shot *shot = shot_on_twos(2); /* 4 frames */

    g_assert_false(shot_set_sound_label(shot, 4, "p")); /* the blank row */
    g_assert_false(shot_set_sound_label(shot, 40, "p"));

    /* Not tied to a level's drawings: frames inserted or taken off don't move them, and
     * a label left past the end is kept for if the sheet grows to it again. */
    shot_set_sound_label(shot, 3, "p");
    shot_select_frame(shot, 0);
    shot_insert_frame(shot, 0);
    g_assert_cmpstr(shot_sound_label_at(shot, 3), ==, "p");
    shot_delete_frame(shot, 0);
    shot_delete_frame(shot, 0);
    shot_delete_frame(shot, 0);
    g_assert_cmpuint(shot_frame_count(shot), ==, 2);
    g_assert_cmpstr(shot_sound_label_at(shot, 3), ==, "p");
    g_assert_cmpuint(shot->sound_labels->len, ==, 1);

    /* Locked levels don't matter, and neither does there being no sound. */
    shot_set_level_locked(shot, 0, TRUE);
    g_assert_null(shot->sound);
    g_assert_true(shot_set_sound_label(shot, 1, "m"));
    shot_free(shot);
}

static void test_a_sound_placed_later_leaves_a_lead_in_on_the_sheet(void)
{
    /* The sound of the test above, but begun on frame 13 (row 12): loud on its frames 3 and
     * 4, so on rows 14 and 15, with silence on every row before it. */
    guint8 wav[44 + 2 * 48] = { 0 };
    gint16 loud = 20000;

    memcpy(wav, "RIFF", 4);
    wav[4] = 36 + 96;
    memcpy(wav + 8, "WAVEfmt ", 8);
    wav[16] = 16;
    wav[20] = 1;
    wav[22] = 1;
    wav[24] = 24 * 8;
    wav[28] = 384 & 0xFF;
    wav[29] = 384 >> 8;
    wav[32] = 2;
    wav[34] = 16;
    memcpy(wav + 36, "data", 4);
    wav[40] = 96;
    for (guint i = 16; i < 32; i++)
        memcpy(wav + 44 + 2 * i, &loud, 2);
    Sound *sound = sound_from_data(wav, sizeof wav, NULL);

    g_assert_nonnull(sound);
    for (guint frame = 0; frame < 30; frame++)
        for (guint slice = 0; slice < XSHEET_SOUND_SLICES; slice++)
            g_assert_cmpfloat(xsheet_sound_level(sound, 12, frame, slice), ==,
                              frame == 14 || frame == 15 ? 1.0 : 0.0);
    /* Every slice is the sound's own, whichever frame it falls on, as the sound begins. */
    g_assert_cmpfloat(xsheet_sound_level(sound, 12, 11, 3), ==, 0);
    g_assert_cmpfloat(xsheet_sound_level(sound, 12, 12, 0), ==, 0);
    g_assert_cmpfloat(xsheet_sound_level(sound, 12, 18, 0), ==, 0);
    sound_free(sound);

    g_assert_cmpfloat_with_epsilon(xsheet_sound_time_at(12, 12 * XSHEET_ROW_HEIGHT), 0.0, 1e-12);
    g_assert_cmpfloat_with_epsilon(xsheet_sound_time_at(12, 14.5 * XSHEET_ROW_HEIGHT), 2.5 / 24, 1e-12);
    g_assert_cmpfloat_with_epsilon(xsheet_sound_time_at(12, 6 * XSHEET_ROW_HEIGHT), -0.25, 1e-12);
    g_assert_cmpfloat_with_epsilon(xsheet_sound_time_at(0, 6 * XSHEET_ROW_HEIGHT), 0.25, 1e-12);
}

static void test_a_sound_can_be_placed_on_a_later_frame_with_its_labels(void)
{
    Shot *shot = shot_on_twos(20); /* 40 frames */
    guint64 saved;

    g_assert_cmpuint(shot->sound_start, ==, 0);
    g_assert_false(shot_set_sound_start(shot, 12)); /* no sound to move */
    g_assert_false(shot_can_move_sound_to(shot, 12));
    g_assert_false(shot_can_undo(shot));

    shot_set_sound(shot, "/audio/take1.wav");
    shot_set_sound_label(shot, 3, "p");
    shot_set_sound_label(shot, 9, "th");
    saved = shot_edit_state(shot);

    g_assert_true(shot_can_move_sound_to(shot, 12));
    g_assert_true(shot_set_sound_start(shot, 12));
    g_assert_cmpuint(shot->sound_start, ==, 12);
    g_assert_cmpstr(shot_sound_label_at(shot, 15), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 21), ==, "th");
    g_assert_null(shot_sound_label_at(shot, 3));
    g_assert_null(shot_sound_label_at(shot, 9));
    g_assert_cmpuint(shot->sound_labels->len, ==, 2);
    g_assert_cmpuint(g_array_index(shot->sound_labels, SoundLabel, 0).frame, ==, 15);
    g_assert_cmpuint(shot_edit_state(shot), !=, saved);

    /* Where it already is, or off the sheet, changes nothing. */
    g_assert_false(shot_set_sound_start(shot, 12));
    g_assert_false(shot_set_sound_start(shot, 40));
    g_assert_false(shot_set_sound_start(shot, 400));

    /* A label added later is where it was put, and moves with the sound after that. */
    shot_set_sound_label(shot, 30, "m");
    g_assert_true(shot_set_sound_start(shot, 10));
    g_assert_cmpstr(shot_sound_label_at(shot, 13), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 19), ==, "th");
    g_assert_cmpstr(shot_sound_label_at(shot, 28), ==, "m");

    /* Undone, the sound and its labels go back together; redone, forward again. */
    shot_select_frame(shot, 0);
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->sound_start, ==, 12);
    g_assert_cmpuint(shot->frame, ==, 12);
    g_assert_cmpstr(shot_sound_label_at(shot, 15), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 30), ==, "m");
    g_assert_true(shot_undo(shot)); /* the label on 30 */
    g_assert_true(shot_undo(shot));
    g_assert_cmpuint(shot->sound_start, ==, 0);
    g_assert_cmpstr(shot_sound_label_at(shot, 3), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 9), ==, "th");
    g_assert_cmpuint(shot_edit_state(shot), ==, saved);
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot->sound_start, ==, 12);
    g_assert_cmpstr(shot_sound_label_at(shot, 15), ==, "p");
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_redo(shot));
    g_assert_cmpuint(shot->sound_start, ==, 10);
    g_assert_cmpstr(shot_sound_label_at(shot, 28), ==, "m");
    shot_free(shot);
}

static void test_a_sound_cannot_be_moved_so_far_that_a_label_leaves_the_sheet(void)
{
    Shot *shot = shot_on_twos(10);

    shot_set_sound(shot, "/audio/take1.wav");
    shot_set_sound_start(shot, 10);
    shot_set_sound_label(shot, 2, "p"); /* in the lead-in, before the sound */
    shot_set_sound_label(shot, 14, "th");

    /* Moving the sound 2 frames earlier takes the first label to row 0, and no further. */
    g_assert_true(shot_can_move_sound_to(shot, 8));
    g_assert_false(shot_can_move_sound_to(shot, 7));
    g_assert_false(shot_set_sound_start(shot, 7));
    g_assert_false(shot_set_sound_start(shot, 0));
    g_assert_cmpuint(shot->sound_start, ==, 10);
    g_assert_cmpstr(shot_sound_label_at(shot, 2), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 14), ==, "th");
    g_assert_true(shot_set_sound_start(shot, 8));
    g_assert_cmpstr(shot_sound_label_at(shot, 0), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 12), ==, "th");

    /* Later is always possible, to any row of the sheet. */
    g_assert_true(shot_set_sound_start(shot, 19));
    g_assert_cmpstr(shot_sound_label_at(shot, 11), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(shot, 23), ==, "th");
    shot_free(shot);
}

static void test_taking_the_sound_away_puts_it_back_at_the_start_without_moving_labels(void)
{
    Shot *shot = shot_on_twos(20);

    shot_set_sound(shot, "/audio/take1.wav");
    shot_set_sound_start(shot, 12);
    shot_set_sound_label(shot, 15, "p");

    /* Another recording keeps the place. */
    g_assert_true(shot_set_sound(shot, "/audio/take2.wav"));
    g_assert_cmpuint(shot->sound_start, ==, 12);
    g_assert_cmpstr(shot_sound_label_at(shot, 15), ==, "p");

    g_assert_true(shot_set_sound(shot, NULL));
    g_assert_cmpuint(shot->sound_start, ==, 0);
    g_assert_cmpstr(shot_sound_label_at(shot, 15), ==, "p");
    g_assert_false(shot_set_sound_start(shot, 4)); /* nothing to move */

    g_assert_true(shot_set_sound(shot, "/audio/take3.wav"));
    g_assert_cmpuint(shot->sound_start, ==, 0);

    g_assert_true(shot_undo(shot));
    g_assert_true(shot_undo(shot));
    g_assert_cmpstr(shot->sound, ==, "/audio/take2.wav");
    g_assert_cmpuint(shot->sound_start, ==, 12);
    g_assert_true(shot_undo(shot));
    g_assert_true(shot_undo(shot)); /* the label */
    g_assert_cmpstr(shot->sound, ==, "/audio/take1.wav");
    g_assert_cmpuint(shot->sound_start, ==, 12);
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_redo(shot));
    g_assert_null(shot->sound);
    g_assert_cmpuint(shot->sound_start, ==, 0);
    shot_free(shot);
}

static void test_the_mute_switch_is_under_the_sound_header(void)
{
    for (guint levels = 1; levels < 4; levels++) {
        XSheetRect rect = xsheet_header_mute_rect(levels);

        /* Inside the sound column, below its name and inside the header. */
        g_assert_cmpfloat(rect.x, >=, xsheet_sound_column_x(levels));
        g_assert_cmpfloat(rect.x + rect.width, <=, xsheet_camera_column_x(levels));
        g_assert_cmpfloat(rect.y, >=, XSHEET_HEADER_LABEL_HEIGHT);
        g_assert_cmpfloat(rect.y + rect.height, <=, XSHEET_HEADER_HEIGHT);

        for (guint selected = 0; selected < levels; selected++) {
            XSheetHeaderHit hit = xsheet_header_hit(levels, selected, rect.x + rect.width / 2,
                                                    rect.y + rect.height / 2);

            g_assert_true(hit.mute);
            g_assert_cmpint(hit.level, ==, -1); /* no level's column */
            g_assert_false(hit.eye);
            g_assert_false(hit.lock);

            /* The name above it is not the switch, nor are the columns either side. */
            g_assert_false(xsheet_header_hit(levels, selected, rect.x + 2, 5).mute);
            g_assert_false(xsheet_header_hit(levels, selected, rect.x - 3, rect.y + 2).mute);
            g_assert_false(xsheet_header_hit(levels, selected, rect.x + rect.width + 1,
                                             rect.y + 2).mute);
            g_assert_false(xsheet_header_hit(levels, selected, rect.x + 2,
                                             XSHEET_HEADER_HEIGHT + 1).mute);
            for (guint level = 0; level < levels; level++) {
                XSheetRect eye = xsheet_header_eye_rect(selected, level);

                g_assert_false(xsheet_header_hit(levels, selected, eye.x + 1, eye.y + 1).mute);
            }
        }
    }
}

static void test_a_click_in_the_camera_column_is_on_its_row_and_the_selected_level(void)
{
    Shot *shot = shot_new();
    shot_add_level(shot);
    shot_select_level(shot, 0);
    double x = xsheet_camera_column_x(2) + XSHEET_CAMERA_WIDTH / 2.0;
    double y = 1 * XSHEET_ROW_HEIGHT + 5;

    XSheetHit hit = xsheet_hit(shot, x, y);
    g_assert_true(hit.camera);
    g_assert_cmpint(hit.frame, ==, 1);
    g_assert_cmpint(hit.level, ==, 0);
    g_assert_cmpint(hit.part, ==, XSHEET_PART_ROW);

    g_assert_false(xsheet_hit(shot, xsheet_camera_column_x(2) - 1, y).camera);
    g_assert_false(xsheet_hit(shot, 5, y).camera);
    g_assert_cmpint(xsheet_hit(shot, x, xsheet_height(shot_frame_count(shot)) + 5).part, ==,
                    XSHEET_PART_NONE);
    shot_free(shot);
}

static void add_red_block(Shot *shot)
{
    Fill *fill = drawing_begin_fill(shot_current_drawing(shot), 0xe53935);
    GArray *loop = fill_begin_loop(fill);
    Point corners[] = { { 400, 300 }, { 800, 300 }, { 800, 600 }, { 400, 600 } };

    g_array_append_vals(loop, corners, 4);
}

static void test_the_camera_view_fills_the_sheet_with_the_field(void)
{
    Shot *shot = shot_new();
    PaperRect rect = paper_rect_place(10, 20, 400); /* 1 pixel to 4 paper units */
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 420, 320);
    cairo_t *cr = cairo_create(surface);
    Camera field = { 400, 300, 800 }; /* 2 paper units to the pixel */

    add_red_block(shot);

    /* The whole paper: the block is the 100 by 75 pixels at 110, 95. */
    render_shot(cr, &rect, shot, FALSE, NULL, 1.0);
    g_assert_cmphex(pixel_at(surface, 150, 120), ==, 0xe53935);
    g_assert_cmphex(pixel_at(surface, 250, 120), !=, 0xe53935);

    /* Through the camera it takes up a quarter of the sheet, from its top-left corner. */
    render_shot_through_camera(cr, &rect, shot, &field, NULL);
    g_assert_cmphex(pixel_at(surface, 10 + 100, 20 + 75), ==, 0xe53935);
    g_assert_cmphex(pixel_at(surface, 10 + 2, 20 + 2), ==, 0xe53935);
    g_assert_cmphex(pixel_at(surface, 10 + 198, 20 + 148), ==, 0xe53935);
    g_assert_cmphex(pixel_at(surface, 10 + 202, 20 + 75), !=, 0xe53935);
    g_assert_cmphex(pixel_at(surface, 10 + 100, 20 + 152), !=, 0xe53935);
    /* The paper's blank colour reaches the edges of the sheet, and the desk stays outside it. */
    g_assert_cmphex(pixel_at(surface, 10 + 398, 20 + 298), ==, pixel_at(surface, 10 + 300, 20 + 200));
    g_assert_cmphex(pixel_at(surface, 5, 5), !=, pixel_at(surface, 10 + 300, 20 + 200));

    /* The whole paper as the field is the same as no camera at all. */
    Camera whole = camera_whole_paper();
    cairo_t *cr2;
    cairo_surface_t *other = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 420, 320);

    render_shot_through_camera(cr, &rect, shot, &whole, NULL);
    cr2 = cairo_create(other);
    render_shot(cr2, &rect, shot, FALSE, NULL, 1.0);
    for (int y = 0; y < 320; y += 13)
        for (int x = 0; x < 420; x += 11)
            g_assert_cmphex(pixel_at(surface, x, y), ==, pixel_at(other, x, y));
    cairo_destroy(cr2);
    cairo_surface_destroy(other);

    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    shot_free(shot);
}

static void test_the_camera_view_shows_the_other_levels_on_the_frame_the_sheet_is_on(void)
{
    Shot *shot = make_shot_of_frames(4);
    PaperRect rect = paper_rect_place(0, 0, 400);
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 400, 300);
    cairo_t *cr = cairo_create(surface);
    Camera field = { 400, 300, 800 };

    shot_add_level(shot);
    add_red_block(shot); /* on the new level, which is selected */
    shot_select_level(shot, 0);
    shot_set_level_hidden(shot, 1, TRUE);
    render_shot_through_camera(cr, &rect, shot, &field, NULL);
    g_assert_cmphex(pixel_at(surface, 100, 75), !=, 0xe53935);
    shot_set_level_hidden(shot, 1, FALSE);
    render_shot_through_camera(cr, &rect, shot, &field, NULL);
    g_assert_cmphex(pixel_at(surface, 100, 75), ==, 0xe53935);

    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    shot_free(shot);
}

static double width_step(const Shot *shot, guint frame)
{
    return shot_camera_at(shot, frame - 1).width - shot_camera_at(shot, frame).width;
}

static void test_a_passing_position_is_gone_through_without_slowing(void)
{
    Shot *shot = make_shot_of_frames(30);
    Camera wide = WIDE;
    Camera tight = TIGHT;
    Camera middle = camera_between(&wide, &tight, 0.5);

    shot_set_camera(shot, 0, wide);
    shot_set_camera(shot, 12, middle);
    shot_set_camera(shot, 24, tight);

    /* As a stop, the camera creeps up to the middle position and away from it. */
    double stop_in = width_step(shot, 12);
    double stop_out = width_step(shot, 13);
    g_assert_cmpfloat(stop_in, <, 12);
    g_assert_cmpfloat(stop_out, <, 12);

    g_assert_true(shot_set_camera_passing(shot, 12, TRUE));
    assert_camera(shot_camera_at(shot, 12), middle);
    assert_camera(shot_camera_at(shot, 0), wide);
    assert_camera(shot_camera_at(shot, 24), tight);
    /* As a passing position, it goes through at the pace of the whole move (50 a frame). */
    g_assert_cmpfloat(width_step(shot, 12), >, 40);
    g_assert_cmpfloat(width_step(shot, 13), >, 40);
    g_assert_cmpfloat(fabs(width_step(shot, 12) - width_step(shot, 13)), <, 3);
    /* The ends still ease. */
    g_assert_cmpfloat(width_step(shot, 1), <, width_step(shot, 6) / 4);
    g_assert_cmpfloat(width_step(shot, 24), <, width_step(shot, 18) / 4);
    for (guint f = 1; f <= 24; f++)
        g_assert_cmpfloat(width_step(shot, f), >, 0);
    shot_free(shot);
}

static void test_a_passing_position_curves_the_path_without_a_corner(void)
{
    Shot *shot = make_shot_of_frames(30);

    /* The field goes right, then back left: x turns round at the passing position. */
    shot_set_camera(shot, 0, (Camera){ 0, 0, 800 });
    shot_set_camera(shot, 10, (Camera){ 800, 0, 800 });
    shot_set_camera(shot, 20, (Camera){ 0, 0, 800 });
    shot_set_camera_passing(shot, 10, TRUE);

    for (guint f = 0; f <= 20; f++) {
        g_assert_cmpfloat(shot_camera_at(shot, f).x, >=, 0);
        g_assert_cmpfloat(shot_camera_at(shot, f).x, <=, 800);
    }
    g_assert_cmpfloat(shot_camera_at(shot, 9).x, <, 800);
    g_assert_cmpfloat(shot_camera_at(shot, 11).x, <, 800);
    g_assert_cmpfloat(shot_camera_at(shot, 9).x, >, 700);
    shot_free(shot);
}

static void test_a_passing_position_never_makes_the_camera_overshoot(void)
{
    Shot *shot = make_shot_of_frames(40);

    /* A long fast move then a short slow one: a careless curve would swing past 900. */
    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 5, (Camera){ 300, 200, 1000 });
    shot_set_camera(shot, 25, (Camera){ 330, 220, 900 });
    shot_set_camera_passing(shot, 5, TRUE);

    double last = PAPER_WIDTH;
    for (guint f = 0; f <= 25; f++) {
        double width = shot_camera_at(shot, f).width;

        g_assert_cmpfloat(width, <=, last);
        g_assert_cmpfloat(width, >=, 900);
        last = width;
    }
    shot_free(shot);
}

static void test_the_first_and_last_positions_are_stops_whatever_they_are_marked(void)
{
    Shot *shot = make_shot_of_frames(30);
    Shot *other = make_shot_of_frames(30);

    for (int i = 0; i < 2; i++) {
        Shot *s = i == 0 ? shot : other;

        shot_set_camera(s, 2, WIDE);
        shot_set_camera(s, 12, (Camera){ 200, 100, 1000 });
        shot_set_camera(s, 22, TIGHT);
    }
    shot_set_camera_passing(other, 2, TRUE);
    shot_set_camera_passing(other, 22, TRUE);
    for (guint f = 0; f < 30; f++)
        assert_camera(shot_camera_at(shot, f), shot_camera_at(other, f));
    shot_free(shot);
    shot_free(other);
}

static void test_a_stop_next_to_a_passing_position_is_still_slowed_into(void)
{
    Shot *shot = make_shot_of_frames(40);

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 10, (Camera){ 100, 100, 1300 });
    shot_set_camera(shot, 20, (Camera){ 300, 200, 1000 });
    shot_set_camera(shot, 30, TIGHT);
    shot_set_camera_passing(shot, 10, TRUE);
    shot_set_camera_passing(shot, 20, TRUE);

    /* Both passing, so the pace carries across 10 and 20 and eases only into 30. */
    g_assert_cmpfloat(width_step(shot, 30), <, width_step(shot, 25) / 3);
    g_assert_cmpfloat(width_step(shot, 20), >, width_step(shot, 30) * 2);
    g_assert_cmpfloat(width_step(shot, 11), >, width_step(shot, 1) * 3);
    shot_free(shot);
}

static void test_a_position_is_made_passing_or_a_stop_in_place(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 20, TIGHT);
    Camera there = shot_camera_at(shot, 10);

    /* No position on frame 10: one is made where the camera is, of the kind asked for. */
    g_assert_true(shot_set_camera_passing(shot, 10, TRUE));
    g_assert_true(shot_camera_key_at(shot, 10)->passing);
    assert_camera(shot_camera_key_at(shot, 10)->camera, there);
    g_assert_false(shot_set_camera_passing(shot, 10, TRUE));

    /* Making it a stop leaves it where it is. */
    g_assert_true(shot_set_camera_passing(shot, 10, FALSE));
    g_assert_false(shot_camera_key_at(shot, 10)->passing);
    assert_camera(shot_camera_key_at(shot, 10)->camera, there);
    g_assert_false(shot_set_camera_passing(shot, 10, FALSE));

    /* A new position is a stop. */
    g_assert_true(shot_set_camera(shot, 15, TIGHT));
    g_assert_false(shot_camera_key_at(shot, 15)->passing);
    g_assert_false(shot_set_camera_passing(shot, 30, TRUE)); /* past the sheet */
    g_assert_null(shot_camera_key_at(shot, 30));
    shot_free(shot);
}

static void test_moving_a_passing_position_leaves_it_passing(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 20, TIGHT);
    shot_set_camera_passing(shot, 10, TRUE);

    g_assert_true(shot_set_camera(shot, 10, (Camera){ 200, 100, 1200 }));
    g_assert_true(shot_camera_key_at(shot, 10)->passing);
    shot_begin_camera(shot);
    g_assert_true(shot_drag_camera(shot, 10, (Camera){ 300, 150, 1100 }));
    g_assert_true(shot_drag_camera(shot, 10, (Camera){ 320, 160, 1050 }));
    g_assert_true(shot_camera_key_at(shot, 10)->passing);
    assert_camera(shot_camera_key_at(shot, 10)->camera, (Camera){ 320, 160, 1050 });
    shot_free(shot);
}

static void test_the_kind_of_a_position_can_be_undone_and_removal_keeps_it(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 20, TIGHT);
    g_assert_true(shot_set_camera_passing(shot, 10, TRUE));
    g_assert_true(shot_set_camera_passing(shot, 10, FALSE));
    g_assert_true(shot_set_camera_passing(shot, 10, TRUE));
    g_assert_true(shot_remove_camera_key(shot, 10));

    g_assert_true(shot_undo(shot)); /* the removal */
    g_assert_true(shot_camera_key_at(shot, 10)->passing);
    g_assert_true(shot_undo(shot)); /* passing again */
    g_assert_false(shot_camera_key_at(shot, 10)->passing);
    g_assert_true(shot_undo(shot)); /* the stop */
    g_assert_true(shot_camera_key_at(shot, 10)->passing);
    g_assert_true(shot_undo(shot)); /* the position itself */
    g_assert_null(shot_camera_key_at(shot, 10));
    g_assert_true(shot_redo(shot));
    g_assert_true(shot_camera_key_at(shot, 10)->passing);
    g_assert_true(shot_redo(shot));
    g_assert_false(shot_camera_key_at(shot, 10)->passing);
    shot_free(shot);
}

static void test_stops_alone_move_exactly_as_the_ease_says(void)
{
    Shot *shot = make_shot_of_frames(30);
    Camera wide = WIDE;
    Camera tight = TIGHT;

    shot_set_camera(shot, 0, wide);
    shot_set_camera(shot, 20, tight);
    for (guint f = 0; f <= 20; f++)
        assert_camera(shot_camera_at(shot, f), camera_between(&wide, &tight, camera_ease(f / 20.0)));
    shot_free(shot);
}

static void test_next_and_previous_camera_positions_are_found_of_either_kind(void)
{
    Shot *shot = make_shot_of_frames(60);
    guint found = 99;

    g_assert_false(shot_next_camera_key(shot, 0, &found));
    g_assert_false(shot_previous_camera_key(shot, 30, &found));
    g_assert_cmpuint(found, ==, 99); /* left alone */

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera_passing(shot, 20, TRUE);
    shot_set_camera(shot, 41, TIGHT);

    g_assert_true(shot_next_camera_key(shot, 0, &found));
    g_assert_cmpuint(found, ==, 20);
    g_assert_true(shot_next_camera_key(shot, 20, &found)); /* from a position, the one after */
    g_assert_cmpuint(found, ==, 41);
    g_assert_true(shot_next_camera_key(shot, 7, &found));
    g_assert_cmpuint(found, ==, 20);
    g_assert_false(shot_next_camera_key(shot, 41, &found));
    g_assert_false(shot_next_camera_key(shot, 59, &found));
    g_assert_false(shot_next_camera_key(shot, 60, &found)); /* the blank row */

    g_assert_true(shot_previous_camera_key(shot, 41, &found));
    g_assert_cmpuint(found, ==, 20);
    g_assert_true(shot_previous_camera_key(shot, 20, &found));
    g_assert_cmpuint(found, ==, 0);
    g_assert_true(shot_previous_camera_key(shot, 59, &found));
    g_assert_cmpuint(found, ==, 41);
    g_assert_true(shot_previous_camera_key(shot, 60, &found)); /* from the blank row */
    g_assert_cmpuint(found, ==, 41);
    g_assert_false(shot_previous_camera_key(shot, 0, &found));
    g_assert_true(shot_previous_camera_key(shot, 1, &found));
    g_assert_cmpuint(found, ==, 0);
    shot_free(shot);
}

static void test_finding_camera_positions_changes_nothing_and_skips_those_off_the_sheet(void)
{
    Shot *shot = make_shot_of_frames(30);
    guint found;

    shot_set_camera(shot, 5, WIDE);
    shot_set_camera(shot, 25, TIGHT);
    shot_set_camera_passing(shot, 15, TRUE);
    guint64 state = shot_edit_state(shot);
    guint keys = shot->camera_keys->len;

    g_assert_true(shot_next_camera_key(shot, 5, &found));
    g_assert_true(shot_previous_camera_key(shot, 25, &found));
    g_assert_cmpuint(shot_edit_state(shot), ==, state);
    g_assert_cmpuint(shot->camera_keys->len, ==, keys);

    /* Take frames off the end of the sheet: the position at 25 stays, but isn't a row. */
    shot_select_frame(shot, 0);
    shot_forget_history(shot);
    for (int i = 0; i < 10; i++)
        shot_delete_frame(shot, 29 - (guint)i);
    g_assert_cmpuint(shot_frame_count(shot), ==, 20);
    g_assert_nonnull(shot_camera_key_at(shot, 25));
    g_assert_true(shot_next_camera_key(shot, 5, &found));
    g_assert_cmpuint(found, ==, 15);
    g_assert_false(shot_next_camera_key(shot, 15, &found));
    g_assert_true(shot_previous_camera_key(shot, 20, &found));
    g_assert_cmpuint(found, ==, 15);
    shot_free(shot);
}

static void take_frames_off_the_end(Shot *shot, guint keep)
{
    while (shot_frame_count(shot) > keep)
        g_assert_true(shot_delete_frame(shot, shot_frame_count(shot) - 1));
}

static void test_a_position_beyond_the_end_of_the_sheet_is_kept_but_takes_no_part_in_the_move(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 0, WIDE);
    shot_set_camera(shot, 25, TIGHT);
    Camera at_10 = shot_camera_at(shot, 10);

    g_assert_cmpuint(shot_camera_key_count(shot), ==, 2);
    g_assert_cmpfloat(at_10.width, <, PAPER_WIDTH);

    take_frames_off_the_end(shot, 20); /* frames 0 to 19: the position on 25 is off the end */
    g_assert_cmpuint(shot_camera_key_count(shot), ==, 1);
    g_assert_cmpuint(shot->camera_keys->len, ==, 2);
    g_assert_nonnull(shot_camera_key_at(shot, 25));
    for (guint f = 0; f < 40; f += 3)
        assert_camera(shot_camera_at(shot, f), WIDE); /* nothing pulls it towards 25 */

    /* Lengthen the sheet to reach it again, and it is part of the move once more. */
    shot_shoot_drawing(shot, 0, 0, 30);
    g_assert_cmpuint(shot_frame_count(shot), ==, 30);
    g_assert_cmpuint(shot_camera_key_count(shot), ==, 2);
    assert_camera(shot_camera_at(shot, 10), at_10);
    assert_camera(shot_camera_at(shot, 25), TIGHT);
    shot_free(shot);
}

static void test_the_last_position_on_the_sheet_ends_the_move_as_a_stop(void)
{
    Shot *shot = make_shot_of_frames(30);
    Camera wide = WIDE;
    Camera middle = { 300, 200, 1000 };

    shot_set_camera(shot, 0, wide);
    shot_set_camera(shot, 10, middle);
    shot_set_camera(shot, 25, TIGHT);
    shot_set_camera_passing(shot, 10, TRUE);
    take_frames_off_the_end(shot, 20);

    /* The passing position is now the last that counts, and so the end of the move. */
    for (guint f = 0; f <= 10; f++)
        assert_camera(shot_camera_at(shot, f), camera_between(&wide, &middle, camera_ease(f / 10.0)));
    for (guint f = 11; f < 25; f++)
        assert_camera(shot_camera_at(shot, f), middle);
    shot_free(shot);
}

static void test_with_every_position_beyond_the_sheet_the_camera_sees_the_whole_paper(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 22, TIGHT);
    shot_set_camera(shot, 27, WIDE);
    take_frames_off_the_end(shot, 20);
    g_assert_cmpuint(shot_camera_key_count(shot), ==, 0);
    g_assert_cmpuint(shot->camera_keys->len, ==, 2);
    for (guint f = 0; f < 30; f += 4)
        assert_camera(shot_camera_at(shot, f), WIDE);

    /* A position on the blank row is beyond the end too. */
    shot_set_camera(shot, 5, TIGHT);
    shot_shoot_drawing(shot, 0, 0, 22);
    g_assert_cmpuint(shot_frame_count(shot), ==, 22);
    g_assert_cmpuint(shot_camera_key_count(shot), ==, 1); /* frame 22 is the blank row */
    shot_shoot_drawing(shot, 0, 0, 23);
    g_assert_cmpuint(shot_camera_key_count(shot), ==, 2);
    shot_free(shot);
}

static void test_a_new_position_among_those_beyond_the_sheet_goes_in_order(void)
{
    Shot *shot = make_shot_of_frames(30);

    shot_set_camera(shot, 25, TIGHT);
    take_frames_off_the_end(shot, 20);
    g_assert_true(shot_set_camera(shot, 3, WIDE));
    g_assert_true(shot_set_camera(shot, 15, (Camera){ 100, 100, 800 }));
    g_assert_cmpuint(shot->camera_keys->len, ==, 3);
    g_assert_cmpuint(shot_camera_key_count(shot), ==, 2);
    g_assert_cmpuint(g_array_index(shot->camera_keys, CameraKey, 2).frame, ==, 25);
    assert_camera(shot_camera_at(shot, 19), (Camera){ 100, 100, 800 });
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
    g_test_add_func("/sheet/shoot-twos", test_shoot_on_twos_fills_two_frames_each);
    g_test_add_func("/sheet/shoot-ones", test_shoot_one_frame_is_a_plain_set);
    g_test_add_func("/sheet/shoot-undo", test_a_shot_of_two_frames_is_one_undo);
    g_test_add_func("/sheet/shoot-partial-undo", test_a_shot_that_changes_one_frame_still_undoes_cleanly);
    g_test_add_func("/light-box/along-the-sheet", test_light_box_follows_the_sheet_when_moving_along_it);
    g_test_add_func("/light-box/blank-row", test_light_box_from_the_blank_row_looks_back_along_the_sheet);
    g_test_add_func("/light-box/along-the-strip", test_light_box_follows_the_strip_when_moving_along_it);
    g_test_add_func("/light-box/after-edits", test_light_box_sheet_neighbours_follow_edits);
    g_test_add_func("/marks/range", test_play_range_is_the_whole_shot_until_marked);
    g_test_add_func("/marks/not-edits", test_marks_are_not_edits);
    g_test_add_func("/marks/other-mark", test_marking_past_the_other_mark_removes_it);
    g_test_add_func("/marks/follow-frames", test_marks_follow_their_frames);
    g_test_add_func("/marks/go-with-frames", test_marks_go_when_their_frames_do);
    g_test_add_func("/marks/drawings", test_marks_follow_added_and_deleted_drawings);
    g_test_add_func("/xsheet/range-playback", test_playback_loops_over_a_range);
    g_test_add_func("/xsheet/frames-to-drawings", test_xsheet_maps_frames_to_drawings);
    g_test_add_func("/xsheet/playback-clock", test_playback_frame_follows_the_clock);
    g_test_add_func("/xsheet/layout", test_xsheet_layout);
    g_test_add_func("/xsheet/click", test_xsheet_click_finds_row_and_buttons);
    g_test_add_func("/xsheet/repeated-drawing", test_a_drawing_repeated_has_a_run_each_time);
    g_test_add_func("/levels/new-shot", test_a_new_shot_has_one_level);
    g_test_add_func("/levels/new-level-fills-the-shot", test_a_new_level_holds_its_first_drawing_through_the_shot);
    g_test_add_func("/levels/new-level-empty-sheet", test_a_level_added_to_an_empty_sheet_gets_a_default_hold);
    g_test_add_func("/levels/stack", test_levels_stack_above_the_selected_one);
    g_test_add_func("/levels/own-drawings-and-column", test_drawings_and_columns_belong_to_their_level);
    g_test_add_func("/levels/strokes", test_strokes_go_on_the_selected_level);
    g_test_add_func("/levels/select", test_selecting_a_level_stays_on_the_row);
    g_test_add_func("/levels/short-column", test_a_short_column_ends_while_the_shot_goes_on);
    g_test_add_func("/levels/shoot-past-the-end", test_shooting_past_a_columns_end_holds_its_last_drawing);
    g_test_add_func("/levels/shoot-beyond-sheet", test_shooting_beyond_the_sheet_is_refused);
    g_test_add_func("/levels/pad-empty-column", test_padding_an_empty_column_holds_the_new_drawing);
    g_test_add_func("/levels/frame-edits", test_run_buttons_and_frame_edits_work_on_the_selected_column);
    g_test_add_func("/levels/undo-add", test_undo_and_redo_adding_a_level);
    g_test_add_func("/levels/delete", test_deleting_a_level_and_undoing_it);
    g_test_add_func("/levels/delete-top", test_deleting_the_top_level_selects_the_one_below);
    g_test_add_func("/levels/delete-shortens-sheet", test_deleting_a_level_that_made_the_sheet_longer_shortens_it);
    g_test_add_func("/levels/undo-goes-to-level", test_undo_goes_to_the_level_it_changed);
    g_test_add_func("/levels/undo-everything", test_edits_to_a_level_undo_after_other_levels_were_added);
    g_test_add_func("/levels/edit-state", test_level_edits_count_as_changes);
    g_test_add_func("/levels/delete-drawing", test_deleting_a_drawing_leaves_the_other_levels_alone);
    g_test_add_func("/levels/playback-range", test_playback_covers_the_longest_column);
    g_test_add_func("/levels/marks", test_marks_stay_on_rows_past_the_edited_column);
    g_test_add_func("/levels/light-box", test_the_light_box_looks_along_the_selected_level_only);
    g_test_add_func("/levels/render", test_every_level_shows_on_the_paper);
    g_test_add_func("/levels/xsheet-columns", test_xsheet_columns_for_each_level);
    g_test_add_func("/levels/xsheet-click", test_xsheet_click_finds_the_level);

    g_test_add_func("/background/none", test_a_shot_starts_with_no_background);
    g_test_add_func("/background/undo", test_setting_the_background_can_be_undone);
    g_test_add_func("/background/not-a-level-edit", test_a_background_is_not_tied_to_a_level);
    g_test_add_func("/background/path", test_a_background_path_must_fit_on_a_line);
    g_test_add_func("/background/render", test_the_background_lies_under_every_level_and_fits_the_paper);

    g_test_add_func("/sound/undo", test_a_shot_starts_with_no_sound_and_setting_it_can_be_undone);
    g_test_add_func("/sound/not-another-edit", test_the_sound_is_separate_from_the_background_and_the_levels);
    g_test_add_func("/sound/path", test_a_sound_path_must_fit_on_a_line);
    g_test_add_func("/sound/xsheet-column", test_the_sound_column_sits_between_the_levels_and_the_camera);
    g_test_add_func("/sound/mute-switch", test_the_mute_switch_is_under_the_sound_header);
    g_test_add_func("/sound/label", test_a_frame_can_be_labelled_beside_the_sound);
    g_test_add_func("/sound/label-valid", test_what_makes_a_label);
    g_test_add_func("/sound/label-rows", test_labels_go_on_rows_of_the_sheet_and_stay_with_them);
    g_test_add_func("/sound/start-xsheet", test_a_sound_placed_later_leaves_a_lead_in_on_the_sheet);
    g_test_add_func("/sound/start", test_a_sound_can_be_placed_on_a_later_frame_with_its_labels);
    g_test_add_func("/sound/start-limit", test_a_sound_cannot_be_moved_so_far_that_a_label_leaves_the_sheet);
    g_test_add_func("/sound/start-removed", test_taking_the_sound_away_puts_it_back_at_the_start_without_moving_labels);
    g_test_add_func("/sound/xsheet-time", test_a_height_on_the_sheet_is_a_moment_in_the_shot);
    g_test_add_func("/sound/xsheet-nothing", test_a_hit_on_nothing_says_so);
    g_test_add_func("/sound/xsheet-levels", test_the_sound_column_reads_the_frames_the_sound_falls_on);

    g_test_add_func("/hidden/undo", test_hiding_a_level_can_be_undone);
    g_test_add_func("/hidden/keeps-content", test_a_hidden_level_keeps_its_drawings_and_column);
    g_test_add_func("/hidden/playback", test_playback_leaves_out_what_only_a_hidden_level_adds);
    g_test_add_func("/hidden/all-hidden", test_playing_with_every_level_hidden_still_has_the_whole_sheet);
    g_test_add_func("/hidden/render", test_hidden_levels_are_left_off_the_paper);
    g_test_add_func("/hidden/header-eye", test_each_levels_header_has_an_eye);

    g_test_add_func("/background/wash", test_the_background_can_be_washed_out_under_the_pencil);

    g_test_add_func("/locked/refuses", test_a_locked_level_refuses_every_change);
    g_test_add_func("/locked/still-viewable", test_a_locked_level_can_still_be_looked_at_and_played);
    g_test_add_func("/locked/others-free", test_other_levels_are_still_free_to_change_beside_a_locked_one);
    g_test_add_func("/locked/unlock", test_unlocking_a_level_lets_it_be_changed_again);
    g_test_add_func("/locked/undo", test_locking_can_be_undone_and_keeps_the_selection);
    g_test_add_func("/locked/undo-order", test_undoing_past_a_lock_unlocks_before_it_changes_the_level);
    g_test_add_func("/locked/delete-and-back", test_a_locked_level_stays_locked_when_deleted_and_brought_back);
    g_test_add_func("/locked/header", test_each_levels_header_has_a_lock_beside_its_eye);

    g_test_add_func("/erase/cuts-in-two", test_erase_cuts_a_line_in_two);
    g_test_add_func("/erase/miss", test_erase_that_misses_changes_nothing);
    g_test_add_func("/erase/end-of-line", test_erase_takes_off_the_end_of_a_line);
    g_test_add_func("/erase/between-points", test_erase_cuts_where_the_eraser_edge_crosses_between_points);
    g_test_add_func("/erase/whole-line", test_erase_rubs_out_a_whole_line_and_a_dot);
    g_test_add_func("/erase/drag", test_erase_follows_the_drag_between_events);
    g_test_add_func("/erase/order", test_erase_leaves_other_lines_and_keeps_their_order);
    g_test_add_func("/erase/one-undo-per-drag", test_a_drag_of_the_eraser_is_one_undo);
    g_test_add_func("/erase/undo-per-drag", test_each_drag_of_the_eraser_is_its_own_undo);
    g_test_add_func("/erase/after-undo", test_erasing_after_undo_starts_a_new_edit);
    g_test_add_func("/erase/undo-order", test_erase_undoes_in_order_with_strokes);
    g_test_add_func("/erase/this-drawing", test_erase_only_touches_the_drawing_it_is_on);
    g_test_add_func("/erase/this-level", test_erase_only_touches_the_level_it_is_on);
    g_test_add_func("/erase/locked", test_a_locked_level_cannot_be_erased);

    g_test_add_func("/fill/closed-shape", test_fill_pours_colour_into_a_closed_shape);
    g_test_add_func("/fill/under-the-line", test_fill_reaches_the_middle_of_the_line_so_no_paper_shows);
    g_test_add_func("/fill/on-a-line", test_fill_on_a_line_or_off_the_paper_does_nothing);
    g_test_add_func("/fill/outside", test_fill_outside_a_shape_goes_round_it);
    g_test_add_func("/fill/hole", test_fill_between_two_shapes_leaves_the_inner_one_alone);
    g_test_add_func("/fill/gaps", test_fill_closes_small_gaps_but_leaks_through_big_ones);
    g_test_add_func("/fill/curve", test_fill_follows_a_curve_in_one_piece);
    g_test_add_func("/fill/house", test_fill_closes_a_house_that_stops_short_of_the_ground);
    g_test_add_func("/fill/wide-gap", test_a_gap_wider_than_the_reach_still_lets_the_colour_out);
    g_test_add_func("/fill/join-lines", test_a_line_joins_the_middle_of_another_and_the_end_of_another);
    g_test_add_func("/fill/loop-and-hook", test_a_loop_that_nearly_closes_counts_as_closed_but_a_hook_does_not_join_itself);
    g_test_add_func("/fill/no-new-lines", test_filling_with_reach_changes_no_lines);
    g_test_add_func("/fill/paper-edge", test_a_line_that_stops_just_short_of_the_paper_edge_reaches_it);
    g_test_add_func("/fill/undo", test_fill_is_one_undo);
    g_test_add_func("/fill/undo-clears-redo", test_a_new_edit_after_undoing_a_fill_forgets_it);
    g_test_add_func("/fill/refill", test_refilling_paints_a_new_colour_over_the_old);
    g_test_add_func("/fill/this-drawing", test_fill_only_counts_and_changes_the_drawing_it_is_on);
    g_test_add_func("/fill/locked", test_a_locked_level_cannot_be_filled);
    g_test_add_func("/fill/eraser", test_the_eraser_leaves_fills_alone);
    g_test_add_func("/fill/render", test_fill_is_painted_under_the_pencil);
    g_test_add_func("/fill/light-box", test_light_box_shows_over_the_colour_but_not_its_colours);

    g_test_add_func("/move-level/up-and-down", test_a_level_moves_up_and_down_the_stack_with_its_column);
    g_test_add_func("/move-level/keeps-state", test_moving_a_level_keeps_the_row_the_drawing_and_everything_on_it);
    g_test_add_func("/move-level/undo", test_moving_a_level_can_be_undone_and_redone);
    g_test_add_func("/move-level/undo-order", test_moving_levels_undoes_in_order_with_other_edits);
    g_test_add_func("/move-level/render", test_a_level_moved_in_front_is_painted_over_the_other);

    g_test_add_func("/colour/default", test_strokes_start_in_the_usual_pencil_colour);
    g_test_add_func("/colour/render", test_each_stroke_is_painted_in_its_own_colour);
    g_test_add_func("/colour/light-box", test_the_light_box_tints_strokes_whatever_their_colour);
    g_test_add_func("/colour/eraser", test_the_eraser_keeps_the_colour_of_what_is_left);

    g_test_add_func("/unfill/remove", test_colour_can_be_taken_back_out_of_a_shape);
    g_test_add_func("/unfill/undo", test_taking_colour_out_is_one_undo_and_it_comes_back_in_place);
    g_test_add_func("/unfill/limits", test_taking_colour_out_leaves_holes_other_drawings_and_locked_levels_alone);

    g_test_add_func("/camera/default", test_the_camera_starts_on_the_whole_paper_on_every_frame);
    g_test_add_func("/camera/clamp", test_a_camera_field_is_kept_on_the_paper_in_its_shape);
    g_test_add_func("/camera/between", test_the_camera_travels_in_a_straight_line_between_two_fields);
    g_test_add_func("/camera/hold", test_the_camera_holds_before_the_first_position_and_after_the_last);
    g_test_add_func("/camera/ease", test_the_camera_eases_out_and_in);
    g_test_add_func("/camera/ease-every-position", test_the_camera_eases_through_every_position_it_is_given);
    g_test_add_func("/camera/wide-to-tight", test_the_camera_goes_from_wide_on_frame_1_to_tight_on_frame_26);
    g_test_add_func("/camera/order", test_positions_are_kept_in_order_of_frame_whatever_order_they_are_set_in);
    g_test_add_func("/camera/equal-position", test_setting_a_position_equal_to_where_the_camera_is_still_makes_a_mark);
    g_test_add_func("/camera/sheet-frames", test_positions_are_only_set_on_frames_of_the_sheet);
    g_test_add_func("/camera/set-clamps", test_a_position_asked_for_is_clamped);
    g_test_add_func("/camera/undo", test_setting_a_position_can_be_undone_and_redone);
    g_test_add_func("/camera/undo-change-remove", test_changing_and_removing_a_position_can_be_undone_and_redone);
    g_test_add_func("/camera/drag-one-undo", test_dragging_the_camera_is_one_undo_but_a_new_drag_is_another);
    g_test_add_func("/camera/drag-ended", test_a_drag_on_another_frame_or_after_another_edit_is_another_undo);
    g_test_add_func("/camera/set-never-merges", test_setting_a_position_again_is_never_part_of_an_earlier_edit);
    g_test_add_func("/camera/drag-after-undo", test_a_drag_after_an_undo_starts_a_new_edit);
    g_test_add_func("/camera/locked-and-levels", test_the_camera_can_be_set_on_a_locked_level_and_belongs_to_no_level);
    g_test_add_func("/camera/frames-move", test_positions_stay_on_their_frames_when_a_levels_frames_move);
    g_test_add_func("/camera/forget-history", test_forgetting_history_keeps_the_positions);
    g_test_add_func("/camera/stops-are-the-ease", test_stops_alone_move_exactly_as_the_ease_says);
    g_test_add_func("/camera/passing", test_a_passing_position_is_gone_through_without_slowing);
    g_test_add_func("/camera/passing-curve", test_a_passing_position_curves_the_path_without_a_corner);
    g_test_add_func("/camera/passing-no-overshoot", test_a_passing_position_never_makes_the_camera_overshoot);
    g_test_add_func("/camera/passing-ends", test_the_first_and_last_positions_are_stops_whatever_they_are_marked);
    g_test_add_func("/camera/passing-then-stop", test_a_stop_next_to_a_passing_position_is_still_slowed_into);
    g_test_add_func("/camera/passing-set", test_a_position_is_made_passing_or_a_stop_in_place);
    g_test_add_func("/camera/passing-moved", test_moving_a_passing_position_leaves_it_passing);
    g_test_add_func("/camera/passing-undo", test_the_kind_of_a_position_can_be_undone_and_removal_keeps_it);
    g_test_add_func("/camera/find", test_next_and_previous_camera_positions_are_found_of_either_kind);
    g_test_add_func("/camera/find-changes-nothing", test_finding_camera_positions_changes_nothing_and_skips_those_off_the_sheet);
    g_test_add_func("/camera/beyond-end", test_a_position_beyond_the_end_of_the_sheet_is_kept_but_takes_no_part_in_the_move);
    g_test_add_func("/camera/beyond-end-last", test_the_last_position_on_the_sheet_ends_the_move_as_a_stop);
    g_test_add_func("/camera/beyond-end-all", test_with_every_position_beyond_the_sheet_the_camera_sees_the_whole_paper);
    g_test_add_func("/camera/beyond-end-order", test_a_new_position_among_those_beyond_the_sheet_goes_in_order);
    g_test_add_func("/camera/xsheet-column", test_a_click_in_the_camera_column_is_on_its_row_and_the_selected_level);
    g_test_add_func("/camera/view", test_the_camera_view_fills_the_sheet_with_the_field);
    g_test_add_func("/camera/view-levels", test_the_camera_view_shows_the_other_levels_on_the_frame_the_sheet_is_on);
    g_test_add_func("/camera/hit-test", test_camera_hit_test_finds_corners_then_body);
    g_test_add_func("/camera/hit-test-nearer", test_camera_hit_test_takes_the_nearer_of_two_corners);
    g_test_add_func("/camera/move", test_the_camera_can_be_moved_about_but_not_off_the_paper);
    g_test_add_func("/camera/resize", test_a_corner_pulls_the_field_while_the_opposite_corner_stays);
    g_test_add_func("/camera/resize-off-diagonal", test_a_corner_dragged_off_the_diagonal_still_reaches_the_pointer);
    g_test_add_func("/camera/resize-limits", test_a_corner_pulled_past_its_limits_stops_at_them);
    g_test_add_func("/camera/render", test_the_camera_outline_is_painted_only_when_there_is_something_to_show);

    return g_test_run();
}
