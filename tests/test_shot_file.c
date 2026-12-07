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
    g_assert_cmpuint(a->camera_keys->len, ==, b->camera_keys->len);
    for (guint k = 0; k < a->camera_keys->len; k++) {
        const CameraKey *ka = &g_array_index(a->camera_keys, CameraKey, k);
        const CameraKey *kb = &g_array_index(b->camera_keys, CameraKey, k);

        g_assert_cmpuint(ka->frame, ==, kb->frame);
        g_assert_cmpint(ka->passing, ==, kb->passing);
        g_assert_cmpfloat_with_epsilon(ka->camera.x, kb->camera.x, 0.005);
        g_assert_cmpfloat_with_epsilon(ka->camera.y, kb->camera.y, 0.005);
        g_assert_cmpfloat_with_epsilon(ka->camera.width, kb->camera.width, 0.005);
    }
    for (guint d = 0; d < shot_count(a); d++) {
        const Drawing *da = g_ptr_array_index(a->drawings, d);
        const Drawing *db = g_ptr_array_index(b->drawings, d);
        g_assert_cmpuint(da->fills->len, ==, db->fills->len);
        for (guint f = 0; f < da->fills->len; f++) {
            const Fill *fa = g_ptr_array_index(da->fills, f);
            const Fill *fb = g_ptr_array_index(db->fills, f);

            g_assert_cmpuint(fa->rgb, ==, fb->rgb);
            g_assert_cmpuint(fa->loops->len, ==, fb->loops->len);
            for (guint l = 0; l < fa->loops->len; l++) {
                const GArray *la = g_ptr_array_index(fa->loops, l);
                const GArray *lb = g_ptr_array_index(fb->loops, l);

                g_assert_cmpuint(la->len, ==, lb->len);
                for (guint p = 0; p < la->len; p++) {
                    g_assert_cmpfloat_with_epsilon(g_array_index(la, Point, p).x,
                                                   g_array_index(lb, Point, p).x, 0.005);
                    g_assert_cmpfloat_with_epsilon(g_array_index(la, Point, p).y,
                                                   g_array_index(lb, Point, p).y, 0.005);
                }
            }
        }
        g_assert_cmpuint(da->strokes->len, ==, db->strokes->len);
        for (guint s = 0; s < da->strokes->len; s++) {
            const Stroke *sa = g_ptr_array_index(da->strokes, s);
            const Stroke *sb = g_ptr_array_index(db->strokes, s);
            g_assert_cmpuint(sa->rgb, ==, sb->rgb);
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
                    "animation-studio-shot 14\n"
                    "levels 1\n"
                    "level 1 drawings 2\n"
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

static char *level_sheet(const Shot *shot, guint level)
{
    const Level *l = g_ptr_array_index(shot->levels, level);
    GString *out = g_string_new(NULL);

    for (guint f = 0; f < l->frames->len; f++) {
        guint index = 0;

        g_ptr_array_find(l->drawings, g_ptr_array_index(l->frames, f), &index);
        g_string_append_printf(out, "%s%u", f > 0 ? " " : "", index + 1);
    }
    return g_string_free(out, FALSE);
}

static Shot *make_two_level_shot(void)
{
    Shot *shot = make_ball_shot();

    shot_add_level(shot);
    Stroke *ground = drawing_begin_stroke(shot_current_drawing(shot), 0, 1000);
    stroke_add_point(ground, PAPER_WIDTH, 1000.5);
    shot_add_drawing(shot);
    shot_select_level(shot, 0);
    return shot;
}

static void test_levels_round_trip(void)
{
    Shot *shot = make_two_level_shot();
    char *text = shot_to_text(shot);
    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_nonnull(copy);
    g_assert_cmpuint(shot_level_count(copy), ==, 2);
    g_assert_cmpuint(copy->level, ==, 0);
    g_assert_cmpuint(copy->current, ==, 0);
    g_assert_false(shot_can_undo(copy));

    for (guint l = 0; l < 2; l++) {
        char *a = level_sheet(shot, l);
        char *b = level_sheet(copy, l);
        const Level *la = g_ptr_array_index(shot->levels, l);
        const Level *lb = g_ptr_array_index(copy->levels, l);

        g_assert_cmpstr(a, ==, b);
        g_assert_cmpuint(la->drawings->len, ==, lb->drawings->len);
        for (guint d = 0; d < la->drawings->len; d++) {
            const Drawing *da = g_ptr_array_index(la->drawings, d);
            const Drawing *db = g_ptr_array_index(lb->drawings, d);

            g_assert_cmpuint(da->strokes->len, ==, db->strokes->len);
        }
        g_free(a);
        g_free(b);
    }
    char *ground = level_sheet(copy, 1);
    g_assert_cmpstr(ground, ==, "1 1 1 1 1 1 1 1 1 1 2 2");
    g_free(ground);
    shot_select_level(copy, 1);
    g_assert_cmpuint(shot_current_drawing(copy)->strokes->len, ==, 1);

    shot_select_level(copy, 0);
    char *again = shot_to_text(copy);
    g_assert_cmpstr(text, ==, again);
    g_free(again);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_levels_text_format(void)
{
    Shot *shot = shot_new();

    drawing_begin_stroke(shot_current_drawing(shot), 1, 2);
    shot_add_level(shot);
    shot_hold_less(shot, 0);
    char *text = shot_to_text(shot);

    g_assert_cmpstr(text, ==,
                    "animation-studio-shot 14\n"
                    "levels 2\n"
                    "level 1 drawings 1\n"
                    "drawing 1 strokes 1\n"
                    "stroke 1 points 1\n"
                    "1.00 2.00\n"
                    "frames 2\n"
                    "1\n"
                    "1\n"
                    "level 2 drawings 1\n"
                    "drawing 1 strokes 0\n"
                    "frames 1\n"
                    "1\n");
    g_free(text);
    shot_free(shot);
}

static void test_a_shot_with_one_level_in_format_three_opens_as_one_level(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 3\n"
                                "drawings 2\n"
                                "drawing 1 strokes 0\n"
                                "drawing 2 strokes 1\n"
                                "stroke 1 points 1\n"
                                "5.00 6.00\n"
                                "frames 3\n1\n2\n2\n",
                                &error);

    g_assert_no_error(error);
    g_assert_cmpuint(shot_level_count(shot), ==, 1);
    g_assert_cmpuint(shot_count(shot), ==, 2);
    assert_sheet(shot, "1 2 2");
    shot_free(shot);
}

static void test_levels_columns_may_differ_in_length(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 4\n"
                                "levels 2\n"
                                "level 1 drawings 2\n"
                                "drawing 1 strokes 0\n"
                                "drawing 2 strokes 0\n"
                                "frames 4\n1\n1\n2\n2\n"
                                "level 2 drawings 1\n"
                                "drawing 1 strokes 0\n"
                                "frames 0\n",
                                &error);

    g_assert_no_error(error);
    g_assert_cmpuint(shot_level_count(shot), ==, 2);
    g_assert_cmpuint(shot_frame_count(shot), ==, 4);
    char *empty = level_sheet(shot, 1);
    g_assert_cmpstr(empty, ==, "");
    g_free(empty);
    shot_free(shot);
}

static void test_rejects_bad_levels(void)
{
    const char *two = "animation-studio-shot 4\nlevels 2\n";
    const char *one_level = "level 1 drawings 1\ndrawing 1 strokes 0\nframes 1\n1\n";
    char *text;

    expect_invalid("animation-studio-shot 4\n", "ends too early");
    expect_invalid("animation-studio-shot 4\ndrawings 1\n", "Line 2");
    expect_invalid("animation-studio-shot 4\nlevels 0\n", "Line 2");
    expect_invalid("animation-studio-shot 4\nlevels -1\n", "Line 2");
    expect_invalid("animation-studio-shot 4\nlevels 1\nlevel 1 drawings 0\n", "Line 3");
    expect_invalid("animation-studio-shot 4\nlevels 1\nlevel 2 drawings 1\n", "Line 3");
    expect_invalid("animation-studio-shot 4\nlevels 1\ndrawings 1\n", "Line 3");
    text = g_strconcat(two, one_level, NULL);
    expect_invalid(text, "ends too early"); /* the second level is missing */
    g_free(text);
    text = g_strconcat(two, one_level, "level 3 drawings 1\n", NULL);
    expect_invalid(text, "Line 7");
    g_free(text);
    text = g_strconcat("animation-studio-shot 4\nlevels 1\n", one_level, "extra\n", NULL);
    expect_invalid(text, "Line 7");
    g_free(text);
    /* A level's frames can only name that level's drawings. */
    expect_invalid("animation-studio-shot 4\nlevels 2\n"
                   "level 1 drawings 2\ndrawing 1 strokes 0\ndrawing 2 strokes 0\n"
                   "frames 1\n1\n"
                   "level 2 drawings 1\ndrawing 1 strokes 0\nframes 1\n2\n",
                   "Line 11");
}

static void test_the_sound_is_remembered(void)
{
    Shot *shot = make_ball_shot();

    shot_set_background(shot, "field.png");
    shot_set_sound(shot, "dialogue/take 3.wav");
    char *text = shot_to_text(shot);
    g_assert_true(g_str_has_prefix(text, "animation-studio-shot 14\nbackground field.png\n"
                                         "sound dialogue/take 3.wav\nlevels 1\n"));
    Shot *copy = shot_from_text(text, NULL);
    g_assert_nonnull(copy);
    g_assert_cmpstr(copy->sound, ==, "dialogue/take 3.wav");
    g_assert_cmpstr(copy->background, ==, "field.png");
    g_assert_false(shot_can_undo(copy));
    shot_free(copy);
    g_free(text);

    /* With the camera as well, the sound comes before it. */
    shot_set_camera(shot, 0, (Camera){ 0, 0, 800 });
    text = shot_to_text(shot);
    g_assert_nonnull(strstr(text, "sound dialogue/take 3.wav\ncameras 1\n"));
    copy = shot_from_text(text, NULL);
    g_assert_nonnull(copy);
    g_assert_cmpstr(copy->sound, ==, "dialogue/take 3.wav");
    g_assert_cmpuint(copy->camera_keys->len, ==, 1);
    shot_free(copy);
    g_free(text);

    shot_set_sound(shot, NULL);
    text = shot_to_text(shot);
    g_assert_null(strstr(text, "sound"));
    copy = shot_from_text(text, NULL);
    g_assert_null(copy->sound);
    shot_free(copy);
    g_free(text);
    shot_free(shot);
}

static void test_a_sound_after_crlf_and_older_formats(void)
{
    Shot *shot = shot_from_text("animation-studio-shot 13\r\nsound a.wav\r\nlevels 1\r\n"
                                "level 1 drawings 1\r\ndrawing 1 strokes 0\r\nframes 1\r\n1\r\n",
                                NULL);
    g_assert_nonnull(shot);
    g_assert_cmpstr(shot->sound, ==, "a.wav");
    shot_free(shot);

    /* Formats before 12 had no sound line, so one there is not a sound. */
    expect_invalid("animation-studio-shot 11\nsound a.wav\nlevels 1\n", "Line 2");
    shot = shot_from_text("animation-studio-shot 11\nlevels 1\nlevel 1 drawings 1\n"
                          "drawing 1 strokes 0\nframes 1\n1\n", NULL);
    g_assert_nonnull(shot);
    g_assert_null(shot->sound);
    shot_free(shot);
}

static void test_rejects_a_bad_sound_line(void)
{
    expect_invalid("animation-studio-shot 13\nsound \nlevels 1\n", "Line 2");
    expect_invalid("animation-studio-shot 13\nsound\nlevels 1\n", "Line 2");
    expect_invalid("animation-studio-shot 13\nsound a.wav\nsound b.wav\nlevels 1\n", "Line 3");
    /* It comes after the background, not before it. */
    expect_invalid("animation-studio-shot 13\nsound a.wav\nbackground b.png\nlevels 1\n", "Line 3");
}

static void test_a_sound_inside_the_files_folder_is_saved_relative(void)
{
    GError *error = NULL;
    char *dir = g_dir_make_tmp("shot-test-XXXXXX", &error);
    g_assert_no_error(error);
    char *path = g_build_filename(dir, "ball" SHOT_FILE_EXTENSION, NULL);
    char *inside = g_build_filename(dir, "audio", "take.wav", NULL);
    Shot *shot = shot_new();

    shot_set_sound(shot, inside);
    g_assert_true(shot_save(shot, path, &error));
    g_assert_no_error(error);

    char *text = NULL;
    g_assert_true(g_file_get_contents(path, &text, NULL, &error));
    g_assert_nonnull(strstr(text, "\nsound audio/take.wav\n"));
    g_assert_null(strstr(text, dir));
    g_free(text);
    g_assert_cmpstr(shot->sound, ==, inside);

    Shot *loaded = shot_load(path, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(loaded->sound, ==, inside);
    shot_free(loaded);

    shot_set_sound(shot, "/somewhere/else/take.wav");
    g_assert_true(shot_save(shot, path, &error));
    loaded = shot_load(path, &error);
    g_assert_cmpstr(loaded->sound, ==, "/somewhere/else/take.wav");
    shot_free(loaded);

    g_remove(path);
    g_rmdir(dir);
    g_free(inside);
    g_free(path);
    g_free(dir);
    shot_free(shot);
}

static void test_sound_labels_are_remembered(void)
{
    Shot *shot = make_ball_shot();

    shot_set_sound_label(shot, 6, "th");
    shot_set_sound_label(shot, 2, "p");
    shot_set_sound(shot, "take.wav");
    shot_set_camera(shot, 0, (Camera){ 0, 0, 800 });
    char *text = shot_to_text(shot);

    g_assert_nonnull(strstr(text, "\nsound take.wav\nlabels 2\nlabel 3 p\nlabel 7 th\ncameras 1\n"));
    Shot *copy = shot_from_text(text, NULL);
    g_assert_nonnull(copy);
    g_assert_cmpuint(copy->sound_labels->len, ==, 2);
    g_assert_cmpstr(shot_sound_label_at(copy, 2), ==, "p");
    g_assert_cmpstr(shot_sound_label_at(copy, 6), ==, "th");
    g_assert_cmpuint(copy->camera_keys->len, ==, 1);
    g_assert_false(shot_can_undo(copy));
    char *again = shot_to_text(copy);
    g_assert_cmpstr(again, ==, text);
    g_free(again);
    shot_free(copy);
    g_free(text);

    /* Labels stay when the sound is taken away, and a label a space and a letter long is
     * kept as it is. */
    shot_set_sound(shot, NULL);
    shot_set_sound_label(shot, 2, "a b");
    text = shot_to_text(shot);
    g_assert_null(strstr(text, "sound"));
    copy = shot_from_text(text, NULL);
    g_assert_nonnull(copy);
    g_assert_cmpstr(shot_sound_label_at(copy, 2), ==, "a b");
    shot_free(copy);
    g_free(text);

    /* A label past the end of the sheet is saved, too. */
    shot_set_sound_label(shot, 2, NULL);
    shot_set_sound_label(shot, 6, NULL);
    shot_set_sound_label(shot, 8, "p");
    text = shot_to_text(shot);
    g_assert_nonnull(strstr(text, "labels 1\nlabel 9 p\n"));
    g_free(text);
    shot_free(shot);
}

static void test_labels_in_older_formats_and_after_crlf(void)
{
    const char *tail = "levels 1\r\nlevel 1 drawings 1\r\ndrawing 1 strokes 0\r\nframes 3\r\n1\r\n1\r\n1\r\n";
    GError *error = NULL;
    char *text = g_strconcat("animation-studio-shot 13\r\nlabels 1\r\nlabel 2 p\r\n", tail, NULL);
    Shot *shot = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_cmpstr(shot_sound_label_at(shot, 1), ==, "p");
    shot_free(shot);
    g_free(text);

    /* Format 12 had no labels, so a labels line there is in the wrong place. */
    text = g_strconcat("animation-studio-shot 12\nlabels 1\nlabel 2 p\n", tail, NULL);
    expect_invalid(text, "Line 2");
    g_free(text);
    text = g_strconcat("animation-studio-shot 12\nsound a.wav\n", tail, NULL);
    shot = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(shot->sound_labels->len, ==, 0);
    g_assert_cmpstr(shot->sound, ==, "a.wav");
    shot_free(shot);
    g_free(text);
}

static void test_rejects_bad_sound_labels(void)
{
    const char *tail = "levels 1\nlevel 1 drawings 1\ndrawing 1 strokes 0\nframes 3\n1\n1\n1\n";
    const char *bad[] = {
        "labels 0\n",
        "labels\n",
        "labels -1\nlabel 1 p\n",
        "labels 1\n",                           /* the label line isn't there */
        "labels 2\nlabel 1 p\n",                /* the second isn't */
        "labels 1\nlabel 0 p\n",                /* frames count from 1 */
        "labels 1\nlabel p\n",
        "labels 1\nlabel 1\n",
        "labels 1\nlabel 1 \n",
        "labels 1\nlabel 1  p\n",               /* space at the start */
        "labels 1\nlabel 1 p \n",               /* and at the end */
        "labels 1\nlabel 1 toolong\n",
        "labels 1\nlabel 1p p\n",
        "labels 1\nlabel 1 p\nlabel 2 th\n",   /* one more than promised */
        "labels 2\nlabel 2 p\nlabel 2 th\n",   /* not after the one before */
        "labels 2\nlabel 3 p\nlabel 2 th\n",
        "labels 1\nlabel 1 p\nlabels 1\nlabel 2 p\n",
        "cameras 1\ncamera 1 0.00 0.00 800.00\nlabels 1\nlabel 1 p\n", /* before the camera */
    };

    for (guint i = 0; i < G_N_ELEMENTS(bad); i++) {
        char *text = g_strconcat("animation-studio-shot 13\n", bad[i], tail, NULL);
        GError *error = NULL;
        Shot *shot = shot_from_text(text, &error);

        if (shot != NULL)
            g_test_message("accepted: %s", bad[i]);
        g_assert_null(shot);
        g_assert_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID);
        g_error_free(error);
        g_free(text);
    }
}

static void test_where_the_sound_starts_is_remembered(void)
{
    Shot *shot = make_ball_shot(); /* ten frames */

    shot_set_sound(shot, "take.wav");
    shot_set_sound_label(shot, 1, "p");
    shot_set_sound_start(shot, 4);
    char *text = shot_to_text(shot);

    g_assert_nonnull(strstr(text, "\nsound take.wav\nsound-start 5\nlabels 1\nlabel 6 p\n"));
    Shot *copy = shot_from_text(text, NULL);
    g_assert_nonnull(copy);
    g_assert_cmpuint(copy->sound_start, ==, 4);
    g_assert_cmpstr(shot_sound_label_at(copy, 5), ==, "p");
    g_assert_false(shot_can_undo(copy));
    char *again = shot_to_text(copy);
    g_assert_cmpstr(again, ==, text);
    g_free(again);

    /* Moved on after opening, the label goes with it. */
    g_assert_true(shot_set_sound_start(copy, 7));
    g_assert_cmpstr(shot_sound_label_at(copy, 8), ==, "p");
    shot_free(copy);
    g_free(text);

    /* On the first frame there is no line, and without a sound there is none either. */
    shot_set_sound_start(shot, 0);
    text = shot_to_text(shot);
    g_assert_null(strstr(text, "sound-start"));
    g_free(text);
    shot_set_sound_start(shot, 3);
    shot_set_sound(shot, NULL);
    text = shot_to_text(shot);
    g_assert_null(strstr(text, "sound"));
    copy = shot_from_text(text, NULL);
    g_assert_cmpuint(copy->sound_start, ==, 0);
    shot_free(copy);
    g_free(text);
    shot_free(shot);
}

static void test_a_sound_start_line_is_read_where_it_belongs(void)
{
    const char *tail = "levels 1\nlevel 1 drawings 1\ndrawing 1 strokes 0\nframes 3\n1\n1\n1\n";
    GError *error = NULL;
    char *text = g_strconcat("animation-studio-shot 14\r\nsound a.wav\r\nsound-start 2\r\n",
                             "labels 1\r\nlabel 2 p\r\n", tail, NULL);
    Shot *shot = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_cmpuint(shot->sound_start, ==, 1);
    g_assert_cmpstr(shot_sound_label_at(shot, 1), ==, "p"); /* where the file puts it */
    shot_free(shot);
    g_free(text);

    /* Format 13 files have no such line, and begin on the first frame. */
    text = g_strconcat("animation-studio-shot 13\nsound a.wav\nsound-start 2\n", tail, NULL);
    expect_invalid(text, "Line 3");
    g_free(text);
    text = g_strconcat("animation-studio-shot 13\nsound a.wav\n", tail, NULL);
    shot = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(shot->sound_start, ==, 0);
    shot_free(shot);
    g_free(text);

    const char *bad[] = {
        "sound a.wav\nsound-start 1\n",     /* the first frame is what it is without the line */
        "sound a.wav\nsound-start 0\n",
        "sound a.wav\nsound-start\n",
        "sound a.wav\nsound-start \n",
        "sound a.wav\nsound-start x\n",
        "sound a.wav\nsound-start -3\n",
        "sound a.wav\nsound-start 3 4\n",
        "sound a.wav\nsound-start 3\nsound-start 4\n",
        "sound-start 3\n",                   /* no sound for it to belong to */
        "sound-start 3\nsound a.wav\n",
        "labels 1\nlabel 1 p\nsound a.wav\nsound-start 3\n",
    };

    for (guint i = 0; i < G_N_ELEMENTS(bad); i++) {
        text = g_strconcat("animation-studio-shot 14\n", bad[i], tail, NULL);
        shot = shot_from_text(text, &error);
        if (shot != NULL)
            g_test_message("accepted: %s", bad[i]);
        g_assert_null(shot);
        g_assert_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID);
        g_error_free(error);
        error = NULL;
        g_free(text);
    }
}

static void test_the_background_is_remembered(void)
{
    Shot *shot = shot_new();

    shot_set_background(shot, "pictures/field one.png");
    char *text = shot_to_text(shot);
    g_assert_true(g_str_has_prefix(text, "animation-studio-shot 14\nbackground pictures/field one.png\nlevels 1\n"));

    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(copy->background, ==, "pictures/field one.png");
    g_assert_false(shot_can_undo(copy));
    char *again = shot_to_text(copy);
    g_assert_cmpstr(text, ==, again);
    g_free(again);
    g_free(text);
    shot_free(copy);

    /* No line at all when there is none. */
    shot_set_background(shot, NULL);
    text = shot_to_text(shot);
    g_assert_null(strstr(text, "background"));
    copy = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_null(copy->background);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_a_background_after_crlf_and_older_formats(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 5\r\nbackground a.png\r\nlevels 1\r\n"
                                "level 1 drawings 1\r\ndrawing 1 strokes 0\r\nframes 0\r\n",
                                &error);
    g_assert_no_error(error);
    g_assert_cmpstr(shot->background, ==, "a.png");
    shot_free(shot);

    shot = shot_from_text("animation-studio-shot 4\nlevels 1\nlevel 1 drawings 1\n"
                          "drawing 1 strokes 0\nframes 0\n",
                          &error);
    g_assert_no_error(error);
    g_assert_null(shot->background);
    shot_free(shot);

    /* Format 4 had no such line. */
    expect_invalid("animation-studio-shot 4\nbackground a.png\nlevels 1\n", "Line 2");
}

static void test_rejects_a_bad_background_line(void)
{
    expect_invalid("animation-studio-shot 5\nbackground \nlevels 1\n", "Line 2");
    expect_invalid("animation-studio-shot 5\nbackground\nlevels 1\n", "Line 2");
    expect_invalid("animation-studio-shot 5\nbackground a.png\nbackground b.png\nlevels 1\n",
                   "Line 3");
}

static void test_a_background_inside_the_files_folder_is_saved_relative(void)
{
    GError *error = NULL;
    char *dir = g_dir_make_tmp("shot-test-XXXXXX", &error);
    g_assert_no_error(error);
    char *path = g_build_filename(dir, "ball" SHOT_FILE_EXTENSION, NULL);
    char *inside = g_build_filename(dir, "art", "field.png", NULL);
    Shot *shot = shot_new();

    shot_set_background(shot, inside);
    g_assert_true(shot_save(shot, path, &error));
    g_assert_no_error(error);

    char *text = NULL;
    g_assert_true(g_file_get_contents(path, &text, NULL, &error));
    g_assert_nonnull(strstr(text, "\nbackground art/field.png\n"));
    g_assert_null(strstr(text, dir));
    g_free(text);
    g_assert_cmpstr(shot->background, ==, inside); /* the shot itself keeps the full path */

    Shot *loaded = shot_load(path, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(loaded->background, ==, inside);
    shot_free(loaded);

    /* Moved along with the picture, it still finds it. */
    char *other = g_dir_make_tmp("shot-test-XXXXXX", &error);
    char *moved = g_build_filename(other, "ball" SHOT_FILE_EXTENSION, NULL);
    char *moved_picture = g_build_filename(other, "art", "field.png", NULL);
    g_assert_true(g_file_get_contents(path, &text, NULL, &error));
    g_assert_true(g_file_set_contents(moved, text, -1, &error));
    g_free(text);
    loaded = shot_load(moved, &error);
    g_assert_no_error(error);
    g_assert_cmpstr(loaded->background, ==, moved_picture);
    shot_free(loaded);

    /* A picture elsewhere is kept as an absolute path. */
    shot_set_background(shot, "/somewhere/else/field.png");
    g_assert_true(shot_save(shot, path, &error));
    loaded = shot_load(path, &error);
    g_assert_cmpstr(loaded->background, ==, "/somewhere/else/field.png");
    shot_free(loaded);

    /* So is a neighbouring folder with the same start to its name. */
    char *sibling = g_strconcat(dir, "-art/field.png", NULL);
    shot_set_background(shot, sibling);
    g_assert_true(shot_save(shot, path, &error));
    loaded = shot_load(path, &error);
    g_assert_cmpstr(loaded->background, ==, sibling);
    shot_free(loaded);

    g_remove(path);
    g_remove(moved);
    g_rmdir(dir);
    g_rmdir(other);
    g_free(sibling);
    g_free(moved_picture);
    g_free(moved);
    g_free(other);
    g_free(inside);
    g_free(path);
    g_free(dir);
    shot_free(shot);
}

static void test_hidden_levels_are_remembered(void)
{
    Shot *shot = make_two_level_shot();

    shot_set_level_hidden(shot, 1, TRUE);
    char *text = shot_to_text(shot);
    g_assert_nonnull(strstr(text, "level 2 drawings 2\nhidden\ndrawing 1 strokes 1\n"));
    g_assert_null(strstr(text, "level 1 drawings 3\nhidden\n"));

    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_false(((Level *)g_ptr_array_index(copy->levels, 0))->hidden);
    g_assert_true(((Level *)g_ptr_array_index(copy->levels, 1))->hidden);
    char *again = shot_to_text(copy);
    g_assert_cmpstr(text, ==, again);
    g_free(again);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_hidden_lines_are_only_read_where_they_belong(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 5\nlevels 1\nlevel 1 drawings 1\n"
                                "drawing 1 strokes 0\nframes 0\n",
                                &error);
    g_assert_no_error(error);
    g_assert_false(((Level *)g_ptr_array_index(shot->levels, 0))->hidden);
    shot_free(shot);

    /* Format 5 had none. */
    expect_invalid("animation-studio-shot 5\nlevels 1\nlevel 1 drawings 1\nhidden\n"
                   "drawing 1 strokes 0\nframes 0\n",
                   "Line 4");
    expect_invalid("animation-studio-shot 6\nlevels 1\nlevel 1 drawings 1\nhidden\nhidden\n"
                   "drawing 1 strokes 0\nframes 0\n",
                   "Line 5");
    expect_invalid("animation-studio-shot 6\nlevels 1\nlevel 1 drawings 1\nHidden\n"
                   "drawing 1 strokes 0\nframes 0\n",
                   "Line 4");
}

static void test_locked_levels_are_remembered(void)
{
    Shot *shot = make_two_level_shot();

    shot_set_level_locked(shot, 1, TRUE);
    shot_set_level_hidden(shot, 1, TRUE);
    shot_set_level_locked(shot, 0, TRUE);
    char *text = shot_to_text(shot);
    g_assert_nonnull(strstr(text, "level 1 drawings 3\nlocked\ndrawing 1 strokes 2\n"));
    g_assert_nonnull(strstr(text, "level 2 drawings 2\nhidden\nlocked\ndrawing 1 strokes 1\n"));

    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_true(((Level *)g_ptr_array_index(copy->levels, 0))->locked);
    g_assert_false(((Level *)g_ptr_array_index(copy->levels, 0))->hidden);
    g_assert_true(((Level *)g_ptr_array_index(copy->levels, 1))->locked);
    g_assert_true(((Level *)g_ptr_array_index(copy->levels, 1))->hidden);
    /* Everything in the level came in all the same. */
    g_assert_cmpuint(shot_count(copy), ==, 3);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(copy->drawings, 0))->strokes->len, ==, 2);
    shot_select_level(copy, 1);
    g_assert_cmpuint(shot_count(copy), ==, 2);
    g_assert_cmpuint(shot_current_drawing(copy)->strokes->len, ==, 1);
    g_assert_false(shot_can_undo(copy));
    char *again = shot_to_text(copy);
    g_assert_cmpstr(text, ==, again);
    g_free(again);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_locked_lines_are_only_read_where_they_belong(void)
{
    GError *error = NULL;
    Shot *shot = shot_from_text("animation-studio-shot 7\nlevels 1\nlevel 1 drawings 1\n"
                                "hidden\nlocked\ndrawing 1 strokes 0\nframes 0\n",
                                &error);
    g_assert_no_error(error);
    g_assert_true(((Level *)g_ptr_array_index(shot->levels, 0))->locked);
    g_assert_true(((Level *)g_ptr_array_index(shot->levels, 0))->hidden);
    shot_free(shot);

    /* Format 6 had none. */
    expect_invalid("animation-studio-shot 6\nlevels 1\nlevel 1 drawings 1\nlocked\n"
                   "drawing 1 strokes 0\nframes 0\n",
                   "Line 4");
    /* They come in order, and once. */
    expect_invalid("animation-studio-shot 7\nlevels 1\nlevel 1 drawings 1\nlocked\nhidden\n"
                   "drawing 1 strokes 0\nframes 0\n",
                   "Line 5");
    expect_invalid("animation-studio-shot 7\nlevels 1\nlevel 1 drawings 1\nlocked\nlocked\n"
                   "drawing 1 strokes 0\nframes 0\n",
                   "Line 5");
    expect_invalid("animation-studio-shot 7\nlevels 1\nlevel 1 drawings 1\nLocked\n"
                   "drawing 1 strokes 0\nframes 0\n",
                   "Line 4");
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
    Shot *shot = shot_from_text("animation-studio-shot 15\ndrawings 1\n", &error);

    g_assert_null(shot);
    g_assert_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_NEWER_VERSION);
    g_error_free(error);
}


static Shot *make_painted_shot(void)
{
    Shot *shot = shot_new();
    Stroke *outer = shot_begin_stroke(shot, 400, 300);

    stroke_add_point(outer, 800, 300);
    stroke_add_point(outer, 800, 700);
    stroke_add_point(outer, 400, 700);
    stroke_add_point(outer, 400, 300);
    Stroke *inner = shot_begin_stroke(shot, 500, 400);
    stroke_add_point(inner, 700, 400);
    stroke_add_point(inner, 600, 600);
    stroke_add_point(inner, 500, 400);
    shot_fill(shot, (Point){ 450, 350 }, 0xe53935, 0);
    shot_fill(shot, (Point){ 600, 450 }, 0x0000ff, 0);
    shot_add_drawing(shot); /* nothing painted on this one */
    return shot;
}

static void test_fills_round_trip(void)
{
    Shot *shot = make_painted_shot();
    char *text = shot_to_text(shot);
    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_nonnull(copy);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(copy->drawings, 0))->fills->len, ==, 2);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(copy->drawings, 1))->fills->len, ==, 0);
    g_assert_cmpuint(((Fill *)g_ptr_array_index(((Drawing *)g_ptr_array_index(copy->drawings, 0))->fills, 0))->rgb, ==, 0xe53935);
    assert_same_shot(shot, copy);
    g_assert_false(shot_can_undo(copy));

    char *again = shot_to_text(copy);

    g_assert_cmpstr(text, ==, again);
    g_free(again);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_fills_text_format(void)
{
    Shot *shot = shot_new();
    Fill *fill = drawing_begin_fill(shot_current_drawing(shot), 0x0a0b0c);
    GArray *loop = fill_begin_loop(fill);
    Point square[] = { { 0, 0 }, { 10, 0 }, { 10, 5.5 } };

    g_array_append_vals(loop, square, 3);
    char *text = shot_to_text(shot);

    g_assert_cmpstr(text, ==,
                    "animation-studio-shot 14\n"
                    "levels 1\n"
                    "level 1 drawings 1\n"
                    "drawing 1 strokes 0\n"
                    "fills 1\n"
                    "fill 1 0a0b0c loops 1\n"
                    "loop 1 points 3\n"
                    "0.00 0.00\n"
                    "10.00 0.00\n"
                    "10.00 5.50\n"
                    "frames 2\n"
                    "1\n"
                    "1\n");
    g_free(text);
    shot_free(shot);
}

static void test_shots_without_fills_have_no_fill_lines_and_older_ones_open(void)
{
    Shot *shot = shot_new();
    char *text = shot_to_text(shot);

    g_assert_null(strstr(text, "fill"));
    g_free(text);
    shot_free(shot);

    shot = shot_from_text("animation-studio-shot 7\nlevels 1\nlevel 1 drawings 1\n"
                          "drawing 1 strokes 0\nframes 1\n1\n", NULL);
    g_assert_nonnull(shot);
    g_assert_cmpuint(shot_current_drawing(shot)->fills->len, ==, 0);
    shot_free(shot);

    expect_invalid("animation-studio-shot 7\nlevels 1\nlevel 1 drawings 1\n"
                   "drawing 1 strokes 0\nfills 0\nframes 1\n1\n", "Line 5");
}

static void test_rejects_bad_fills(void)
{
    const char *head = "animation-studio-shot 8\nlevels 1\nlevel 1 drawings 1\ndrawing 1 strokes 0\n";
    const char *square = "loop 1 points 3\n0 0\n1 0\n1 1\n";
    const char *tail = "frames 1\n1\n";
    char *text;

    text = g_strconcat(head, "fills 0\n", tail, NULL);
    expect_invalid(text, "at least 1");
    g_free(text);
    text = g_strconcat(head, "fills 1\n", tail, NULL);
    expect_invalid(text, "Line 6");
    g_free(text);
    text = g_strconcat(head, "fills 1\nfill 2 ff0000 loops 1\n", square, tail, NULL);
    expect_invalid(text, "fill 1");
    g_free(text);
    text = g_strconcat(head, "fills 1\nfill 1 ff00 loops 1\n", square, tail, NULL);
    expect_invalid(text, "Line 6");
    g_free(text);
    text = g_strconcat(head, "fills 1\nfill 1 ff00000 loops 1\n", square, tail, NULL);
    expect_invalid(text, "Line 6");
    g_free(text);
    text = g_strconcat(head, "fills 1\nfill 1 red000 loops 1\n", square, tail, NULL);
    expect_invalid(text, "Line 6");
    g_free(text);
    text = g_strconcat(head, "fills 1\nfill 1 ff0000 loops 1\nloop 1 points 2\n0 0\n1 1\n", tail,
                       NULL);
    expect_invalid(text, "three points");
    g_free(text);
    text = g_strconcat(head, "fills 2\nfill 1 ff0000 loops 1\n", square, tail, NULL);
    expect_invalid(text, "Line 11");
    g_free(text);
    text = g_strconcat(head, "fills 1\nfill 1 ff0000 loops 1\nloop 1 points 3\n0 0\n1 0\n", tail,
                       NULL);
    expect_invalid(text, "point");
    g_free(text);
}

static void test_a_moved_level_is_saved_in_its_new_place(void)
{
    Shot *shot = shot_new();

    shot_begin_stroke(shot, 1, 1);
    shot_add_level(shot);
    shot_begin_stroke(shot, 2, 2);
    shot_begin_stroke(shot, 2, 2);
    shot_select_level(shot, 0);
    shot_move_level(shot, 1);
    shot_reset_view(shot); /* a file opens on its first level */

    char *text = shot_to_text(shot);
    Shot *copy = shot_from_text(text, NULL);

    g_assert_nonnull(copy);
    assert_same_shot(shot, copy);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(((Level *)g_ptr_array_index(copy->levels, 0))->drawings, 0))->strokes->len, ==, 2);
    g_assert_cmpuint(((Drawing *)g_ptr_array_index(((Level *)g_ptr_array_index(copy->levels, 1))->drawings, 0))->strokes->len, ==, 1);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_stroke_colours_round_trip(void)
{
    Shot *shot = shot_new();
    Stroke *blue = shot_begin_stroke(shot, 1, 2);

    blue->rgb = 0x1e88e5;
    stroke_add_point(blue, 3, 4);
    Stroke *plain = shot_begin_stroke(shot, 5, 6);
    stroke_add_point(plain, 7, 8);
    Stroke *black = shot_begin_stroke(shot, 9, 10);

    black->rgb = 0x000000;
    char *text = shot_to_text(shot);

    g_assert_nonnull(strstr(text, "stroke 1 points 2 colour 1e88e5\n"));
    g_assert_nonnull(strstr(text, "stroke 2 points 2\n"));
    g_assert_nonnull(strstr(text, "stroke 3 points 1 colour 000000\n"));

    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_nonnull(copy);
    assert_same_shot(shot, copy);
    g_assert_cmpuint(((Stroke *)g_ptr_array_index(shot_current_drawing(copy)->strokes, 0))->rgb, ==, 0x1e88e5);
    g_assert_cmpuint(((Stroke *)g_ptr_array_index(shot_current_drawing(copy)->strokes, 1))->rgb, ==, PENCIL_RGB);
    g_assert_cmpuint(((Stroke *)g_ptr_array_index(shot_current_drawing(copy)->strokes, 2))->rgb, ==, 0);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_older_shots_open_with_the_usual_pencil_and_reject_colours_they_never_had(void)
{
    Shot *shot = shot_from_text("animation-studio-shot 8\nlevels 1\nlevel 1 drawings 1\n"
                                "drawing 1 strokes 1\nstroke 1 points 1\n5 5\nframes 1\n1\n", NULL);

    g_assert_nonnull(shot);
    g_assert_cmpuint(((Stroke *)g_ptr_array_index(shot_current_drawing(shot)->strokes, 0))->rgb, ==, PENCIL_RGB);
    shot_free(shot);

    expect_invalid("animation-studio-shot 8\nlevels 1\nlevel 1 drawings 1\n"
                   "drawing 1 strokes 1\nstroke 1 points 1 colour 1e88e5\n5 5\nframes 1\n1\n",
                   "Line 5");
}

static void test_rejects_bad_stroke_colours(void)
{
    const char *head = "animation-studio-shot 9\nlevels 1\nlevel 1 drawings 1\ndrawing 1 strokes 1\n";
    const char *bad[] = { "stroke 1 points 1 colour 1e88e\n", "stroke 1 points 1 colour 1e88e55\n",
                          "stroke 1 points 1 colour 1E88E5\n", "stroke 1 points 1 colour red\n",
                          "stroke 1 points 1 colour\n", "stroke 1 points 1 colour 1e88e5 \n",
                          "stroke 1 points 1 1e88e5\n", "stroke 1 points 1colour 1e88e5\n",
                          "stroke 1 points 1 colour 1e88e5 extra\n" };

    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        char *text = g_strconcat(head, bad[i], "5 5\nframes 1\n1\n", NULL);

        expect_invalid(text, "Line 5");
        g_free(text);
    }
}

static void test_colour_can_be_taken_out_of_a_shape_in_a_shot_opened_from_a_file(void)
{
    Shot *shot = make_painted_shot();
    char *text = shot_to_text(shot);
    Shot *opened = shot_from_text(text, NULL);

    g_assert_nonnull(opened);
    g_assert_false(shot_can_undo(opened));
    g_assert_cmpuint(shot_current_drawing(opened)->fills->len, ==, 2);

    /* The brown of the first shape came from before the file was saved. */
    g_assert_true(shot_remove_fill(opened, (Point){ 600, 450 }));
    g_assert_true(shot_remove_fill(opened, (Point){ 450, 350 }));
    g_assert_cmpuint(shot_current_drawing(opened)->fills->len, ==, 0);
    g_assert_cmpuint(shot_current_drawing(opened)->strokes->len, ==, 2);

    char *bare = shot_to_text(opened);

    g_assert_null(strstr(bare, "fill"));
    g_assert_nonnull(strstr(bare, "stroke 2 points"));
    g_assert_true(shot_undo(opened));
    g_assert_true(shot_undo(opened));
    char *again = shot_to_text(opened);

    g_assert_cmpstr(again, ==, text);
    g_free(again);
    g_free(bare);
    g_free(text);
    shot_free(opened);
    shot_free(shot);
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

static Shot *make_shot_with_camera(void)
{
    Shot *shot = shot_new();

    shot_shoot_drawing(shot, 0, 0, 30);
    shot_set_camera(shot, 0, camera_whole_paper());
    shot_set_camera(shot, 25, (Camera){ 600, 400, 400 });
    return shot;
}

static void test_the_camera_is_remembered(void)
{
    Shot *shot = shot_new();

    /* No lines for a camera that has never been given a position. */
    char *text = shot_to_text(shot);
    g_assert_null(strstr(text, "camera"));
    g_free(text);
    shot_free(shot);

    shot = make_shot_with_camera();
    shot_set_background(shot, "field.png");
    text = shot_to_text(shot);
    g_assert_true(g_str_has_prefix(text,
                                   "animation-studio-shot 14\nbackground field.png\ncameras 2\n"
                                   "camera 1 0.00 0.00 1600.00\ncamera 26 600.00 400.00 400.00\n"
                                   "levels 1\n"));

    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(copy->camera_keys->len, ==, 2);
    g_assert_cmpuint(g_array_index(copy->camera_keys, CameraKey, 0).frame, ==, 0);
    g_assert_cmpuint(g_array_index(copy->camera_keys, CameraKey, 1).frame, ==, 25);
    g_assert_cmpfloat(g_array_index(copy->camera_keys, CameraKey, 1).camera.x, ==, 600);
    g_assert_cmpfloat(g_array_index(copy->camera_keys, CameraKey, 1).camera.y, ==, 400);
    g_assert_cmpfloat(g_array_index(copy->camera_keys, CameraKey, 1).camera.width, ==, 400);
    g_assert_false(shot_can_undo(copy));
    Camera mid = shot_camera_at(copy, 10);
    Camera expected = shot_camera_at(shot, 10);
    g_assert_cmpfloat(mid.width, ==, expected.width);
    char *again = shot_to_text(copy);
    g_assert_cmpstr(text, ==, again);
    g_free(again);
    g_free(text);
    shot_free(copy);

    /* Take the positions away again and the lines go. */
    g_assert_true(shot_remove_camera_key(shot, 0));
    g_assert_true(shot_remove_camera_key(shot, 25));
    text = shot_to_text(shot);
    g_assert_null(strstr(text, "camera"));
    g_free(text);
    shot_free(shot);
}

static void test_a_camera_survives_the_rounding_of_a_save(void)
{
    Shot *shot = shot_new();

    /* Pressed against the paper's far corner, with a width that doesn't round exactly. */
    g_assert_true(shot_set_camera(shot, 1, (Camera){ PAPER_WIDTH, PAPER_HEIGHT, 1234.5678 }));
    char *text = shot_to_text(shot);
    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_nonnull(copy);
    assert_same_shot(shot, copy);
    Camera clamped = camera_clamp(shot_camera_key_at(copy, 1)->camera);
    g_assert_true(camera_equal(&clamped, &shot_camera_key_at(copy, 1)->camera));
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_the_camera_lines_are_read_in_their_place_and_checked(void)
{
    const char *tail = "levels 1\nlevel 1 drawings 1\ndrawing 1 strokes 0\nframes 1\n1\n";
    char *text = g_strconcat("animation-studio-shot 10\ncameras 2\ncamera 2 10.00 20.50 640.00\n"
                             "camera 40 0.00 0.00 1600.00\n", tail, NULL);
    GError *error = NULL;
    Shot *shot = shot_from_text(text, &error);

    g_assert_no_error(error);
    g_assert_cmpuint(shot->camera_keys->len, ==, 2);
    g_assert_cmpuint(shot_camera_key_at(shot, 1)->frame, ==, 1);
    g_assert_cmpfloat(shot_camera_key_at(shot, 1)->camera.x, ==, 10);
    g_assert_cmpfloat(shot_camera_key_at(shot, 1)->camera.y, ==, 20.5);
    g_assert_cmpfloat(shot_camera_key_at(shot, 1)->camera.width, ==, 640);
    g_assert_nonnull(shot_camera_key_at(shot, 39)); /* past the sheet, but kept */
    shot_free(shot);
    g_free(text);

    /* Outside the paper, or too small, is brought back rather than refused. */
    text = g_strconcat("animation-studio-shot 10\ncameras 1\ncamera 1 -50.00 1190.00 5000.00\n",
                       tail, NULL);
    shot = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_true(camera_equal(&shot_camera_key_at(shot, 0)->camera, &(Camera){ 0, 0, PAPER_WIDTH }));
    shot_free(shot);
    g_free(text);
    text = g_strconcat("animation-studio-shot 10\ncameras 1\ncamera 1 100.00 100.00 3.00\n", tail,
                       NULL);
    shot = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpfloat(shot_camera_key_at(shot, 0)->camera.width, ==, CAMERA_MIN_WIDTH);
    shot_free(shot);
    g_free(text);

    const char *bad[] = {
        "cameras\n", "cameras 0\n", "cameras x\n", "cameras 1 2\n", "cameras -1\n",
        "cameras 1\n", /* and no camera line */
        "cameras 2\ncamera 1 0.00 0.00 800.00\n", /* only one of two */
        "cameras 1\ncamera\n", "cameras 1\ncamera 1\n", "cameras 1\ncamera 1 2 3\n",
        "cameras 1\ncamera 0 0.00 0.00 800.00\n", "cameras 1\ncamera -1 0.00 0.00 800.00\n",
        "cameras 1\ncamera 1.5 0.00 0.00 800.00\n", "cameras 1\ncamera a 0.00 0.00 800.00\n",
        "cameras 1\ncamera 1 0.00 0.00\n", "cameras 1\ncamera 1 0.00 0.00 800.00 5\n",
        "cameras 1\ncamera 1 a b c\n", "cameras 1\ncamera 1 0.00 0.00 0.00\n",
        "cameras 1\ncamera 1 0.00 0.00 -5.00\n", "cameras 1\ncamera 1 0.00  0.00 800.00\n",
        "cameras 1\ncamera 1 nan 0.00 800.00\n", "cameras 1\ncamera 1 0.00 0.00 inf\n",
        "cameras 1\ncamera 99999999999 0.00 0.00 800.00\n",
    };
    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        text = g_strconcat("animation-studio-shot 10\n", bad[i], tail, NULL);
        expect_invalid(text, "");
        g_free(text);
    }
    /* In order of frame, each after the one before. */
    text = g_strconcat("animation-studio-shot 10\ncameras 2\ncamera 5 0.00 0.00 800.00\n"
                       "camera 5 0.00 0.00 800.00\n", tail, NULL);
    expect_invalid(text, "after the one before");
    g_free(text);
    text = g_strconcat("animation-studio-shot 10\ncameras 2\ncamera 5 0.00 0.00 800.00\n"
                       "camera 3 0.00 0.00 800.00\n", tail, NULL);
    expect_invalid(text, "after the one before");
    g_free(text);

    /* Older formats had no cameras lines, and they can't come after the levels. */
    text = g_strconcat("animation-studio-shot 9\ncameras 1\ncamera 1 10.00 20.00 640.00\n", tail,
                       NULL);
    expect_invalid(text, "levels");
    g_free(text);
    text = g_strconcat("animation-studio-shot 10\n", tail, "cameras 1\ncamera 1 10.00 20.00 640.00\n",
                       NULL);
    expect_invalid(text, "end of the file");
    g_free(text);

    text = g_strconcat("animation-studio-shot 9\n", tail, NULL);
    shot = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(shot->camera_keys->len, ==, 0);
    shot_free(shot);
    g_free(text);
}

static void test_the_camera_is_saved_and_loaded_with_the_file(void)
{
    char *dir = g_dir_make_tmp("studio-camera-XXXXXX", NULL);
    char *path = g_build_filename(dir, "camera.shot", NULL);
    Shot *shot = make_shot_with_camera();
    GError *error = NULL;

    g_assert_true(shot_save(shot, path, &error));
    g_assert_no_error(error);
    Shot *loaded = shot_load(path, &error);
    g_assert_no_error(error);
    g_assert_nonnull(loaded);
    assert_same_shot(shot, loaded);
    g_assert_cmpuint(loaded->camera_keys->len, ==, 2);
    for (guint f = 0; f < 30; f += 4) {
        Camera a = shot_camera_at(shot, f);
        Camera b = shot_camera_at(loaded, f);

        g_assert_cmpfloat_with_epsilon(a.width, b.width, 1e-6);
        g_assert_cmpfloat_with_epsilon(a.x, b.x, 1e-6);
    }
    shot_free(loaded);
    shot_free(shot);
    g_remove(path);
    g_rmdir(dir);
    g_free(path);
    g_free(dir);
}

static void test_passing_camera_positions_are_remembered(void)
{
    Shot *shot = make_shot_with_camera();

    g_assert_true(shot_set_camera_passing(shot, 12, TRUE));
    g_assert_true(shot_set_camera(shot, 20, (Camera){ 100, 100, 900 }));
    char *text = shot_to_text(shot);

    g_assert_nonnull(strstr(text, "cameras 4\ncamera 1 0.00 0.00 1600.00\ncamera 13 "));
    g_assert_nonnull(strstr(text, " passing\ncamera 21 100.00 100.00 900.00\ncamera 26 "));
    /* Only the one is passing. */
    g_assert_cmpuint(strlen(text) - strlen(strstr(text, " passing") + 1), >, 0);
    g_assert_null(strstr(strstr(text, " passing") + 1, " passing"));

    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(copy->camera_keys->len, ==, 4);
    g_assert_true(shot_camera_key_at(copy, 12)->passing);
    g_assert_false(shot_camera_key_at(copy, 0)->passing);
    g_assert_false(shot_camera_key_at(copy, 20)->passing);
    g_assert_false(shot_camera_key_at(copy, 25)->passing);
    assert_same_shot(shot, copy);
    char *again = shot_to_text(copy);
    g_assert_cmpstr(text, ==, again);
    for (guint f = 0; f < 30; f++) {
        Camera a = shot_camera_at(shot, f);
        Camera b = shot_camera_at(copy, f);

        g_assert_cmpfloat_with_epsilon(a.width, b.width, 0.01);
    }
    g_free(again);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
}

static void test_passing_is_only_read_where_it_belongs(void)
{
    const char *tail = "levels 1\nlevel 1 drawings 1\ndrawing 1 strokes 0\nframes 1\n1\n";
    GError *error = NULL;

    char *text = g_strconcat("animation-studio-shot 11\ncameras 2\ncamera 1 0.00 0.00 800.00\n"
                             "camera 5 0.00 0.00 800.00 passing\n", tail, NULL);
    Shot *shot = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_false(shot_camera_key_at(shot, 0)->passing);
    g_assert_true(shot_camera_key_at(shot, 4)->passing);
    shot_free(shot);
    g_free(text);

    /* Format 10 had stops only. */
    text = g_strconcat("animation-studio-shot 10\ncameras 1\ncamera 1 0.00 0.00 800.00\n", tail, NULL);
    shot = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_false(shot_camera_key_at(shot, 0)->passing);
    shot_free(shot);
    g_free(text);
    text = g_strconcat("animation-studio-shot 10\ncameras 1\ncamera 1 0.00 0.00 800.00 passing\n", tail,
                       NULL);
    expect_invalid(text, "camera");
    g_free(text);

    const char *bad[] = { "passing", " Passing", " passing ", "  passing", " passing x", " pass",
                          " stopping", "passing " };
    for (gsize i = 0; i < G_N_ELEMENTS(bad); i++) {
        text = g_strconcat("animation-studio-shot 11\ncameras 1\ncamera 1 0.00 0.00 800.00", bad[i],
                           "\n", tail, NULL);
        expect_invalid(text, "camera");
        g_free(text);
    }
}

static void test_a_position_beyond_the_end_of_the_sheet_is_saved_and_kept_out_of_the_move(void)
{
    Shot *shot = make_shot_with_camera(); /* positions on frames 1 and 26 of 30 */

    while (shot_frame_count(shot) > 20)
        shot_delete_frame(shot, shot_frame_count(shot) - 1);
    g_assert_cmpuint(shot_camera_key_count(shot), ==, 1);

    char *text = shot_to_text(shot);
    g_assert_nonnull(strstr(text, "cameras 2\ncamera 1 "));
    g_assert_nonnull(strstr(text, "\ncamera 26 600.00 400.00 400.00\n"));

    GError *error = NULL;
    Shot *copy = shot_from_text(text, &error);
    g_assert_no_error(error);
    g_assert_cmpuint(copy->camera_keys->len, ==, 2);
    g_assert_cmpuint(shot_camera_key_count(copy), ==, 1);
    for (guint f = 0; f < 20; f += 3)
        g_assert_cmpfloat(shot_camera_at(copy, f).width, ==, PAPER_WIDTH);

    /* Lengthen the loaded shot and the position is back in the move. */
    shot_shoot_drawing(copy, 0, 0, 30);
    g_assert_cmpuint(shot_camera_key_count(copy), ==, 2);
    g_assert_cmpfloat(shot_camera_at(copy, 25).width, ==, 400);
    g_assert_cmpfloat(shot_camera_at(copy, 12).width, <, PAPER_WIDTH);
    g_free(text);
    shot_free(copy);
    shot_free(shot);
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
    g_test_add_func("/shot-file/levels", test_levels_round_trip);
    g_test_add_func("/shot-file/levels-format", test_levels_text_format);
    g_test_add_func("/shot-file/levels-from-format-three", test_a_shot_with_one_level_in_format_three_opens_as_one_level);
    g_test_add_func("/shot-file/levels-column-lengths", test_levels_columns_may_differ_in_length);
    g_test_add_func("/shot-file/bad-levels", test_rejects_bad_levels);
    g_test_add_func("/shot-file/labels", test_sound_labels_are_remembered);
    g_test_add_func("/shot-file/labels-formats", test_labels_in_older_formats_and_after_crlf);
    g_test_add_func("/shot-file/bad-labels", test_rejects_bad_sound_labels);
    g_test_add_func("/shot-file/sound-start", test_where_the_sound_starts_is_remembered);
    g_test_add_func("/shot-file/sound-start-line", test_a_sound_start_line_is_read_where_it_belongs);
    g_test_add_func("/shot-file/sound", test_the_sound_is_remembered);
    g_test_add_func("/shot-file/sound-formats", test_a_sound_after_crlf_and_older_formats);
    g_test_add_func("/shot-file/bad-sound", test_rejects_a_bad_sound_line);
    g_test_add_func("/shot-file/sound-relative", test_a_sound_inside_the_files_folder_is_saved_relative);
    g_test_add_func("/shot-file/background", test_the_background_is_remembered);
    g_test_add_func("/shot-file/background-formats", test_a_background_after_crlf_and_older_formats);
    g_test_add_func("/shot-file/bad-background", test_rejects_a_bad_background_line);
    g_test_add_func("/shot-file/background-relative", test_a_background_inside_the_files_folder_is_saved_relative);
    g_test_add_func("/shot-file/hidden", test_hidden_levels_are_remembered);
    g_test_add_func("/shot-file/hidden-lines", test_hidden_lines_are_only_read_where_they_belong);
    g_test_add_func("/shot-file/locked", test_locked_levels_are_remembered);
    g_test_add_func("/shot-file/locked-lines", test_locked_lines_are_only_read_where_they_belong);
    g_test_add_func("/shot-file/fills", test_fills_round_trip);
    g_test_add_func("/shot-file/fills-format", test_fills_text_format);
    g_test_add_func("/shot-file/fills-versions", test_shots_without_fills_have_no_fill_lines_and_older_ones_open);
    g_test_add_func("/shot-file/bad-fills", test_rejects_bad_fills);
    g_test_add_func("/shot-file/moved-level", test_a_moved_level_is_saved_in_its_new_place);
    g_test_add_func("/shot-file/stroke-colours", test_stroke_colours_round_trip);
    g_test_add_func("/shot-file/stroke-colours-older", test_older_shots_open_with_the_usual_pencil_and_reject_colours_they_never_had);
    g_test_add_func("/shot-file/bad-stroke-colours", test_rejects_bad_stroke_colours);
    g_test_add_func("/shot-file/unfill-after-open", test_colour_can_be_taken_out_of_a_shape_in_a_shot_opened_from_a_file);
    g_test_add_func("/shot-file/camera", test_the_camera_is_remembered);
    g_test_add_func("/shot-file/camera-rounding", test_a_camera_survives_the_rounding_of_a_save);
    g_test_add_func("/shot-file/camera-line", test_the_camera_lines_are_read_in_their_place_and_checked);
    g_test_add_func("/shot-file/camera-passing", test_passing_camera_positions_are_remembered);
    g_test_add_func("/shot-file/camera-passing-lines", test_passing_is_only_read_where_it_belongs);
    g_test_add_func("/shot-file/camera-beyond-end", test_a_position_beyond_the_end_of_the_sheet_is_saved_and_kept_out_of_the_move);
    g_test_add_func("/shot-file/camera-save-load", test_the_camera_is_saved_and_loaded_with_the_file);
    g_test_add_func("/shot-file/crlf", test_crlf_and_trailing_blank_lines);
    g_test_add_func("/shot-file/bad-files", test_rejects_bad_files);
    g_test_add_func("/shot-file/newer-version", test_rejects_newer_version);
    g_test_add_func("/shot-file/save-load", test_save_and_load_file);
    g_test_add_func("/shot-file/load-errors", test_load_errors);
    return g_test_run();
}
