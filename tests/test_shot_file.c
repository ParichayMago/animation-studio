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
    shot_set_hold(shot, 0, 1);
    shot_set_hold(shot, 2, 7);
    shot_go_to(shot, 1);
    return shot;
}

static void assert_same_shot(const Shot *a, const Shot *b)
{
    g_assert_cmpuint(shot_count(a), ==, shot_count(b));
    for (guint d = 0; d < shot_count(a); d++) {
        const Drawing *da = g_ptr_array_index(a->drawings, d);
        const Drawing *db = g_ptr_array_index(b->drawings, d);
        g_assert_cmpuint(da->strokes->len, ==, db->strokes->len);
        g_assert_cmpuint(da->hold, ==, db->hold);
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
    shot_set_hold(shot, 1, 3);
    char *text = shot_to_text(shot);

    g_assert_cmpstr(text, ==,
                    "animation-studio-shot 2\n"
                    "drawings 2\n"
                    "drawing 1 strokes 1\n"
                    "hold 2\n"
                    "stroke 1 points 2\n"
                    "1.50 2.00\n"
                    "3.00 4.25\n"
                    "drawing 2 strokes 0\n"
                    "hold 3\n");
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

static void test_format_one_files_start_on_twos(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 1\n"
                                "drawings 2\n"
                                "drawing 1 strokes 0\n"
                                "drawing 2 strokes 0\n",
                                &error);

    g_assert_no_error(error);
    g_assert_cmpuint(shot_count(shot), ==, 2);
    for (guint d = 0; d < 2; d++)
        g_assert_cmpuint(((Drawing *)g_ptr_array_index(shot->drawings, d))->hold, ==, 2);
    g_assert_false(shot_can_undo(shot));
    shot_free(shot);
}

static void test_holds_round_trip(void)
{
    Shot *shot = make_ball_shot();
    char *text = shot_to_text(shot);
    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(copy->drawings, 0))->hold, ==, 1);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(copy->drawings, 1))->hold, ==, 2);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(copy->drawings, 2))->hold, ==, 7);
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

static void test_rejects_bad_holds(void)
{
    const char *head = "animation-studio-shot 2\ndrawings 1\ndrawing 1 strokes 0\n";
    const char *bad[] = { "", "hold\n", "hold 0\n", "hold 100\n", "hold -2\n", "hold +2\n",
                          "hold two\n", "hold 2 \n", "hold 99999999999999999999\n",
                          "stroke 1 points 1\n" };

    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        char *text = g_strconcat(head, bad[i], NULL);
        expect_invalid(text, i == 0 ? "ends too early" : "Line 4");
        g_free(text);
    }
}

static void test_rejects_newer_version(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 3\ndrawings 1\n", &error);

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
    g_test_add_func("/shot-file/format-one", test_format_one_files_start_on_twos);
    g_test_add_func("/shot-file/holds", test_holds_round_trip);
    g_test_add_func("/shot-file/bad-holds", test_rejects_bad_holds);
    g_test_add_func("/shot-file/crlf", test_crlf_and_trailing_blank_lines);
    g_test_add_func("/shot-file/bad-files", test_rejects_bad_files);
    g_test_add_func("/shot-file/newer-version", test_rejects_newer_version);
    g_test_add_func("/shot-file/save-load", test_save_and_load_file);
    g_test_add_func("/shot-file/load-errors", test_load_errors);
    return g_test_run();
}
