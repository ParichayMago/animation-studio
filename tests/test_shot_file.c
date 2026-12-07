#include <glib/gstdio.h>
#include <locale.h>
#include <string.h>

#include "shot_file.h"

static Shot *make_ball_shot(void)
{
    Shot *shot = shot_new();
    Stroke *ball = drawing_begin_stroke(shot_current_drawing(shot), 300.25, 300.5);
    stroke_add_point(ball, 360, 300);
    stroke_add_point(ball, 300, 360.75);
    drawing_begin_stroke(shot_current_drawing(shot), 10, 20); /* a dot */
    shot_add_drawing(shot);                                    /* left blank */
    Stroke *line = drawing_begin_stroke(shot_add_drawing(shot), 0, 0);
    stroke_add_point(line, PAPER_WIDTH, PAPER_HEIGHT);
    /* Drawings 1 2 3 on twos, then the ball goes back: 1 1 2 2 3 3, then 2 1 1 3. */
    shot_select_frame(shot, shot->frames->len);
    shot_set_frame_drawing(shot, 6, 1);
    shot_set_frame_drawing(shot, 7, 0);
    shot_hold_more(shot, 7);
    shot_set_frame_drawing(shot, 9, 2);
    shot_go_to(shot, 1);
    return shot;
}

static void expect_invalid(const char *text, const char *message_part);

static char *sheet(const Shot *shot)
{
    GString *out = g_string_new(NULL);

    for (guint f = 0; f < shot->frames->len; f++) {
        guint index = 0;

        g_ptr_array_find(shot->drawings, g_ptr_array_index(shot->frames, f), &index);
        g_string_append_printf(out, "%s%u", f > 0 ? " " : "", index + 1);
    }
    return g_string_free(out, FALSE);
}

static void assert_sheet(const Shot *shot, const char *expected)
{
    char *actual = sheet(shot);

    g_assert_cmpstr(actual, ==, expected);
    g_free(actual);
}

static void assert_same_shot(const Shot *a, const Shot *b)
{
    char *sheet_a = sheet(a);
    char *sheet_b = sheet(b);

    g_assert_cmpstr(sheet_a, ==, sheet_b);
    g_free(sheet_a);
    g_free(sheet_b);
    g_assert_cmpuint(shot_count(a), ==, shot_count(b));
    for (guint d = 0; d < shot_count(a); d++) {
        const Drawing *da = g_ptr_array_index(a->drawings, d);
        const Drawing *db = g_ptr_array_index(b->drawings, d);
        g_assert_cmpuint(da->strokes->len, ==, db->strokes->len);
        for (guint s = 0; s < da->strokes->len; s++) {
            const Stroke *sa = g_ptr_array_index(da->strokes, s);
            const Stroke *sb = g_ptr_array_index(db->strokes, s);
            g_assert_cmpuint(sa->points->len, ==, sb->points->len);
            for (guint p = 0; p < sa->points->len; p++) {
                Point pa = g_array_index(sa->points, Point, p);
                Point pb = g_array_index(sb->points, Point, p);
                g_assert_cmpfloat_with_epsilon(pa.x, pb.x, 0.005);
                g_assert_cmpfloat_with_epsilon(pa.y, pb.y, 0.005);
            }
        }
    }
}

static void test_text_round_trip(void)
{
    Shot *shot = make_ball_shot();
    char *text = shot_to_text(shot);
    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_nonnull(copy);
    assert_same_shot(shot, copy);
    g_assert_cmpuint(copy->current, ==, 0);
    g_assert_cmpuint(copy->frame, ==, 0);
    assert_sheet(copy, "1 1 2 2 3 3 2 1 1 3");
    g_assert_false(shot_can_undo(copy)); /* opening a shot isn't an edit */

    char *again = shot_to_text(copy);
    g_assert_cmpstr(text, ==, again);

    g_free(again);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_text_format(void)
{
    Shot *shot = shot_new();
    Stroke *stroke = drawing_begin_stroke(shot_current_drawing(shot), 1.5, 2);
    stroke_add_point(stroke, 3, 4.25);
    shot_add_drawing(shot);
    shot_set_frame_drawing(shot, 4, 0);
    char *text = shot_to_text(shot);

    g_assert_cmpstr(text, ==,
                    "animation-studio-shot 3\n"
                    "drawings 2\n"
                    "drawing 1 strokes 1\n"
                    "stroke 1 points 2\n"
                    "1.50 2.00\n"
                    "3.00 4.25\n"
                    "drawing 2 strokes 0\n"
                    "frames 5\n"
                    "1\n"
                    "1\n"
                    "2\n"
                    "2\n"
                    "1\n");
    g_free(text);
    shot_free(shot);
}

static void test_numbers_ignore_locale(void)
{
    /* Locales that write 1,5 must not change the file. Skipped if none is installed. */
    const char *locales[] = { "de_DE.UTF-8", "fr_FR.UTF-8", "de_DE.utf8", "fr_FR.utf8" };
    char *saved = g_strdup(setlocale(LC_NUMERIC, NULL));
    gboolean switched = FALSE;

    for (gsize i = 0; i < G_N_ELEMENTS(locales) && !switched; i++)
        switched = setlocale(LC_NUMERIC, locales[i]) != NULL;
    if (!switched) {
        g_free(saved);
        g_test_skip("no locale with a decimal comma is installed");
        return;
    }

    Shot *shot = make_ball_shot();
    char *text = shot_to_text(shot);
    Shot *copy = shot_from_text(text, NULL);
    setlocale(LC_NUMERIC, saved);

    g_assert_nonnull(strstr(text, "300.25 300.50\n"));
    g_assert_nonnull(copy);
    assert_same_shot(shot, copy);
    shot_free(copy);
    g_free(text);
    shot_free(shot);
    g_free(saved);
}

static void test_older_formats_are_read_on_twos_or_by_hold(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 1\n"
                                "drawings 2\n"
                                "drawing 1 strokes 0\n"
                                "drawing 2 strokes 0\n",
                                &error);

    g_assert_no_error(error);
    assert_sheet(shot, "1 1 2 2");
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);

    shot = shot_from_text("animation-studio-shot 2\n"
                          "drawings 3\n"
                          "drawing 1 strokes 0\n"
                          "hold 1\n"
                          "drawing 2 strokes 0\n"
                          "hold 3\n"
                          "drawing 3 strokes 0\n"
                          "hold 2\n",
                          &error);
    g_assert_no_error(error);
    assert_sheet(shot, "1 2 2 2 3 3");
    g_assert_cmpuint(shot->current, ==, 0);
    shot_free(shot);

    expect_invalid("animation-studio-shot 2\ndrawings 1\ndrawing 1 strokes 0\nhold 100\n",
                   "Line 4");
    expect_invalid("animation-studio-shot 2\ndrawings 1\ndrawing 1 strokes 0\nhold 0\n",
                   "Line 4");
    expect_invalid("animation-studio-shot 2\ndrawings 1\ndrawing 1 strokes 0\n",
                   "ends too early");
}

static void test_a_sheet_with_no_frames_round_trips(void)
{
    GError *error = NULL;
    Shot *empty = shot_from_text("animation-studio-shot 3\ndrawings 1\ndrawing 1 strokes 0\n"
                                 "frames 0\n",
                                 &error);
    g_assert_no_error(error);
    g_assert_cmpuint(empty->frames->len, ==, 0);
    g_assert_cmpuint(empty->frame, ==, 0);
    char *text = shot_to_text(empty);
    Shot *again = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(again->frames->len, ==, 0);
    g_free(text);
    shot_free(again);
    shot_free(empty);
}

static void test_frames_round_trip(void)
{
    Shot *shot = make_ball_shot();
    char *text = shot_to_text(shot);
    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);

    g_assert_no_error(error);
    assert_sheet(copy, "1 1 2 2 3 3 2 1 1 3");
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_crlf_and_trailing_blank_lines(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 1\r\n"
                                "drawings 1\r\n"
                                "drawing 1 strokes 1\r\n"
                                "stroke 1 points 1\r\n"
                                "5 6\r\n"
                                "\r\n",
                                &error);
    g_assert_no_error(error);
    g_assert_cmpuint(shot_current_drawing(shot)->strokes->len, ==, 1);
    shot_free(shot);
}

static void expect_invalid(const char *text, const char *message_part)
{
    GError *error = NULL;
    Shot *shot = shot_from_text(text, &error);

    g_assert_null(shot);
    g_assert_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID);
    if (strstr(error->message, message_part) == NULL)
        g_error("expected \"%s\" in \"%s\"", message_part, error->message);
    g_error_free(error);
}

static void test_rejects_bad_files(void)
{
    expect_invalid("", "not an Animation Studio shot");
    expect_invalid("hello\n", "not an Animation Studio shot");
    expect_invalid("animation-studio-shot 1\ndrawings 0\n", "Line 2");
    expect_invalid("animation-studio-shot 1\ndrawings 2\ndrawing 1 strokes 0\n",
                   "ends too early");
    expect_invalid("animation-studio-shot 1\ndrawings 1\ndrawing 2 strokes 0\n", "Line 3");
    expect_invalid("animation-studio-shot 1\ndrawings 1\ndrawing -1 strokes 0\n", "Line 3");
    expect_invalid("animation-studio-shot 1\ndrawings 1\ndrawing 1 strokes 1\n"
                   "stroke 1 points 0\n",
                   "at least one point");
    expect_invalid("animation-studio-shot 1\ndrawings 1\ndrawing 1 strokes 1\n"
                   "stroke 1 points 2\n1 2\n3\n",
                   "Line 6");
    expect_invalid("animation-studio-shot 1\ndrawings 1\ndrawing 1 strokes 1\n"
                   "stroke 1 points 1\n1 nan\n",
                   "Line 5");
    expect_invalid("animation-studio-shot 1\ndrawings 1\ndrawing 1 strokes 0\nextra\n",
                   "Line 4");
}

static void test_rejects_bad_frames(void)
{
    const char *head = "animation-studio-shot 3\ndrawings 2\ndrawing 1 strokes 0\n"
                       "drawing 2 strokes 0\n";
    const struct {
        const char *tail;
        const char *message;
    } bad[] = {
        { "", "ends too early" },
        { "frames\n", "Line 5" },
        { "frames -1\n", "Line 5" },
        { "frames 2\n1\n", "ends too early" },
        { "frames 1\n0\n", "Line 6" },
        { "frames 1\n3\n", "Line 6" },
        { "frames 1\n-1\n", "Line 6" },
        { "frames 1\n+1\n", "Line 6" },
        { "frames 1\none\n", "Line 6" },
        { "frames 1\n1 \n", "Line 6" },
        { "frames 1\n99999999999999999999\n", "Line 6" },
        { "frames 1\n1\n2\n", "Line 7" },
    };

    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        char *text = g_strconcat(head, bad[i].tail, NULL);
        expect_invalid(text, bad[i].message);
        g_free(text);
    }
}

static void test_rejects_newer_version(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 4\ndrawings 1\n", &error);

    g_assert_null(shot);
    g_assert_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_NEWER_VERSION);
    g_error_free(error);
}

static void test_save_and_load_file(void)
{
    GError *error = NULL;
    char *dir = g_dir_make_tmp("shot-test-XXXXXX", &error);
    g_assert_no_error(error);
    char *path = g_build_filename(dir, "ball" SHOT_FILE_EXTENSION, NULL);
    Shot *shot = make_ball_shot();

    g_assert_true(shot_save(shot, path, &error));
    g_assert_no_error(error);
    Shot *loaded = shot_load(path, &error);
    g_assert_no_error(error);
    assert_same_shot(shot, loaded);

    /* Saving again over the same file replaces it. */
    shot_add_drawing(loaded);
    g_assert_true(shot_save(loaded, path, &error));
    Shot *reloaded = shot_load(path, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(shot_count(reloaded), ==, shot_count(shot) + 1);

    shot_free(reloaded);
    shot_free(loaded);
    shot_free(shot);
    g_remove(path);
    g_rmdir(dir);
    g_free(path);
    g_free(dir);
}

static void test_load_errors(void)
{
    GError *error = NULL;
    char *dir = g_dir_make_tmp("shot-test-XXXXXX", NULL);
    char *missing = g_build_filename(dir, "missing" SHOT_FILE_EXTENSION, NULL);
    char *binary = g_build_filename(dir, "binary" SHOT_FILE_EXTENSION, NULL);
    char *nowhere = g_build_filename(dir, "no-such-folder", "x" SHOT_FILE_EXTENSION, NULL);

    g_assert_null(shot_load(missing, &error));
    g_assert_error(error, G_FILE_ERROR, G_FILE_ERROR_NOENT);
    g_clear_error(&error);

    g_assert_true(g_file_set_contents(binary, "animation-studio-shot 1\n\0", 25, NULL));
    g_assert_null(shot_load(binary, &error));
    g_assert_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID);
    g_clear_error(&error);

    Shot *shot = shot_new();
    g_assert_false(shot_save(shot, nowhere, &error));
    g_assert_nonnull(error);
    g_clear_error(&error);
    shot_free(shot);

    g_remove(binary);
    g_rmdir(dir);
    g_free(nowhere);
    g_free(binary);
    g_free(missing);
    g_free(dir);
}

int main(int argc, char **argv)
{
    setlocale(LC_ALL, "");
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/shot-file/round-trip", test_text_round_trip);
    g_test_add_func("/shot-file/format", test_text_format);
    g_test_add_func("/shot-file/locale", test_numbers_ignore_locale);
    g_test_add_func("/shot-file/older-formats", test_older_formats_are_read_on_twos_or_by_hold);
    g_test_add_func("/shot-file/empty-sheet", test_a_sheet_with_no_frames_round_trips);
    g_test_add_func("/shot-file/frames", test_frames_round_trip);
    g_test_add_func("/shot-file/bad-frames", test_rejects_bad_frames);
    g_test_add_func("/shot-file/crlf", test_crlf_and_trailing_blank_lines);
    g_test_add_func("/shot-file/bad-files", test_rejects_bad_files);
    g_test_add_func("/shot-file/newer-version", test_rejects_newer_version);
    g_test_add_func("/shot-file/save-load", test_save_and_load_file);
    g_test_add_func("/shot-file/load-errors", test_load_errors);
    return g_test_run();
}
