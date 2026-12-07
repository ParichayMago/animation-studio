#include "shot_file.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAGIC "animation-studio-shot"
#define VERSION 14

/* Shots of format 2 gave every drawing a single run of frames, up to this long. */
#define V2_MAX_HOLD 99

G_DEFINE_QUARK(animation-studio-shot-file-error, shot_file_error)

static void append_number(GString *out, double value)
{
    char buf[G_ASCII_DTOSTR_BUF_SIZE];
    g_string_append(out, g_ascii_formatd(buf, sizeof buf, "%.2f", value));
}

/* A picture's or recording's path as the file says it: relative to dir, the
 * folder the file is in, when it is inside it, so the folder can be moved or
 * shared. */
static const char *path_in_file(const char *path, const char *dir)
{
    gsize length = dir != NULL ? strlen(dir) : 0;

    if (length > 0 && g_path_is_absolute(path) && strncmp(path, dir, length) == 0 &&
        path[length] == G_DIR_SEPARATOR && path[length + 1] != '\0')
        return path + length + 1;
    return path;
}

static char *shot_text(const Shot *shot, const char *dir)
{
    GString *out = g_string_new(NULL);

    g_string_append_printf(out, MAGIC " %d\n", VERSION);
    if (shot->background != NULL)
        g_string_append_printf(out, "background %s\n", path_in_file(shot->background, dir));
    if (shot->sound != NULL)
        g_string_append_printf(out, "sound %s\n", path_in_file(shot->sound, dir));
    if (shot->sound != NULL && shot->sound_start > 0)
        g_string_append_printf(out, "sound-start %u\n", shot->sound_start + 1);
    if (shot->sound_labels->len > 0)
        g_string_append_printf(out, "labels %u\n", shot->sound_labels->len);
    for (guint k = 0; k < shot->sound_labels->len; k++) {
        const SoundLabel *label = &g_array_index(shot->sound_labels, SoundLabel, k);

        g_string_append_printf(out, "label %u %s\n", label->frame + 1, label->text);
    }
    if (shot->camera_keys->len > 0)
        g_string_append_printf(out, "cameras %u\n", shot->camera_keys->len);
    for (guint k = 0; k < shot->camera_keys->len; k++) {
        const CameraKey *key = &g_array_index(shot->camera_keys, CameraKey, k);

        g_string_append_printf(out, "camera %u ", key->frame + 1);
        append_number(out, key->camera.x);
        g_string_append_c(out, ' ');
        append_number(out, key->camera.y);
        g_string_append_c(out, ' ');
        append_number(out, key->camera.width);
        if (key->passing)
            g_string_append(out, " passing");
        g_string_append_c(out, '\n');
    }
    g_string_append_printf(out, "levels %u\n", shot_level_count(shot));
    for (guint l = 0; l < shot_level_count(shot); l++) {
        const Level *level = g_ptr_array_index(shot->levels, l);

        g_string_append_printf(out, "level %u drawings %u\n", l + 1, level->drawings->len);
        if (level->hidden)
            g_string_append(out, "hidden\n");
        if (level->locked)
            g_string_append(out, "locked\n");
        for (guint d = 0; d < level->drawings->len; d++) {
            const Drawing *drawing = g_ptr_array_index(level->drawings, d);
            g_string_append_printf(out, "drawing %u strokes %u\n", d + 1, drawing->strokes->len);
            for (guint s = 0; s < drawing->strokes->len; s++) {
                const Stroke *stroke = g_ptr_array_index(drawing->strokes, s);
                g_string_append_printf(out, "stroke %u points %u", s + 1, stroke->points->len);
                if (stroke->rgb != PENCIL_RGB)
                    g_string_append_printf(out, " colour %06x", stroke->rgb);
                g_string_append_c(out, '\n');
                for (guint p = 0; p < stroke->points->len; p++) {
                    Point pt = g_array_index(stroke->points, Point, p);
                    append_number(out, pt.x);
                    g_string_append_c(out, ' ');
                    append_number(out, pt.y);
                    g_string_append_c(out, '\n');
                }
            }
            if (drawing->fills->len > 0)
                g_string_append_printf(out, "fills %u\n", drawing->fills->len);
            for (guint f = 0; f < drawing->fills->len; f++) {
                const Fill *fill = g_ptr_array_index(drawing->fills, f);

                g_string_append_printf(out, "fill %u %06x loops %u\n", f + 1, fill->rgb,
                                       fill->loops->len);
                for (guint l = 0; l < fill->loops->len; l++) {
                    const GArray *loop = g_ptr_array_index(fill->loops, l);

                    g_string_append_printf(out, "loop %u points %u\n", l + 1, loop->len);
                    for (guint p = 0; p < loop->len; p++) {
                        Point pt = g_array_index(loop, Point, p);
                        append_number(out, pt.x);
                        g_string_append_c(out, ' ');
                        append_number(out, pt.y);
                        g_string_append_c(out, '\n');
                    }
                }
            }
        }
        g_string_append_printf(out, "frames %u\n", level->frames->len);
        for (guint f = 0; f < level->frames->len; f++) {
            guint index = 0;

            g_ptr_array_find(level->drawings, g_ptr_array_index(level->frames, f), &index);
            g_string_append_printf(out, "%u\n", index + 1);
        }
    }
    return g_string_free(out, FALSE);
}

char *shot_to_text(const Shot *shot)
{
    return shot_text(shot, NULL);
}

typedef struct {
    char **lines;
    guint count;
    guint next;
    int version;
} Reader;

static gboolean fail(GError **error, const Reader *reader, const char *what)
{
    if (reader->next > reader->count)
        g_set_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID,
                    "The file ends too early; expected %s.", what);
    else
        g_set_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID,
                    "Line %u should be %s.", reader->next, what);
    return FALSE;
}

/* Returns the next line without its line ending, or NULL at the end. */
static const char *next_line(Reader *reader)
{
    reader->next++;
    if (reader->next > reader->count)
        return NULL;
    char *line = reader->lines[reader->next - 1];
    gsize len = strlen(line);
    if (len > 0 && line[len - 1] == '\r')
        line[len - 1] = '\0';
    return line;
}

/* Reads a line "<label> <index> <what> <count>", with index as expected. */
static gboolean read_header(Reader *reader, const char *label, guint index, const char *what,
                            guint *count, GError **error)
{
    char *expected = g_strdup_printf("\u201c%s %u %s <number>\u201d", label, index, what);
    char *format = g_strdup_printf("%s %%u %s %%u%%n", label, what);
    const char *line = next_line(reader);
    gsize label_len = strlen(label);
    guint got_index = 0;
    int used = -1;
    gboolean ok = line != NULL && strncmp(line, label, label_len) == 0 &&
                  line[label_len] == ' ' && g_ascii_isdigit(line[label_len + 1]) &&
                  sscanf(line, format, &got_index, count, &used) == 2 &&
                  used == (int)strlen(line) && got_index == index;

    if (!ok)
        fail(error, reader, expected);
    g_free(format);
    g_free(expected);
    return ok;
}

static gboolean read_point(Reader *reader, Point *point, GError **error)
{
    const char *line = next_line(reader);
    char *end;

    if (line == NULL)
        return fail(error, reader, "a point \u201cx y\u201d");
    point->x = g_ascii_strtod(line, &end);
    if (end == line || *end != ' ')
        return fail(error, reader, "a point \u201cx y\u201d");
    const char *rest = end + 1;
    point->y = g_ascii_strtod(rest, &end);
    if (end == rest || *end != '\0' || !isfinite(point->x) || !isfinite(point->y))
        return fail(error, reader, "a point \u201cx y\u201d");
    return TRUE;
}

/* Reads "fill <number> <rrggbb> loops <number>" and the loops after it. */
static gboolean read_fill(Reader *reader, Drawing *drawing, guint index, GError **error)
{
    char *expected = g_strdup_printf("\u201cfill %u <colour> loops <number>\u201d", index);
    const char *line = next_line(reader);
    guint got_index = 0;
    char colour[7] = { 0 };
    guint loops = 0;
    int used = -1;
    gboolean ok = line != NULL && sscanf(line, "fill %u %6[0-9a-f] loops %u%n", &got_index,
                                         colour, &loops, &used) == 3 &&
                  used == (int)strlen(line) && got_index == index && strlen(colour) == 6 &&
                  g_ascii_isdigit(line[5]);

    if (!ok) {
        fail(error, reader, expected);
        g_free(expected);
        return FALSE;
    }
    g_free(expected);
    Fill *fill = drawing_begin_fill(drawing, (guint32)g_ascii_strtoull(colour, NULL, 16));

    for (guint l = 1; l <= loops; l++) {
        guint points;

        if (!read_header(reader, "loop", l, "points", &points, error))
            return FALSE;
        if (points < 3)
            return fail(error, reader, "a loop with at least three points");
        GArray *loop = fill_begin_loop(fill);

        for (guint p = 0; p < points; p++) {
            Point pt;

            if (!read_point(reader, &pt, error))
                return FALSE;
            g_array_append_val(loop, pt);
        }
    }
    return TRUE;
}

/* Reads "stroke <number> points <number>", and from format 9 on, when the stroke
 * isn't in the usual pencil colour, " colour <rrggbb>" after it. */
static gboolean read_stroke_header(Reader *reader, guint index, guint *points, guint32 *rgb,
                                   GError **error)
{
    char *expected = g_strdup_printf("\u201cstroke %u points <number>\u201d", index);
    const char *line = next_line(reader);
    guint got_index = 0;
    int used = -1;
    gboolean ok = line != NULL && strncmp(line, "stroke ", 7) == 0 && g_ascii_isdigit(line[7]) &&
                  sscanf(line, "stroke %u points %u%n", &got_index, points, &used) == 2 &&
                  got_index == index && used > 0 && g_ascii_isdigit(line[used - 1]);

    *rgb = PENCIL_RGB;
    if (ok && line[used] != '\0') {
        char colour[7] = { 0 };
        int more = -1;

        ok = reader->version >= 9 && line[used] == ' ' &&
             sscanf(line + used, " colour %6[0-9a-f]%n", colour, &more) == 1 &&
             strlen(colour) == 6 && line[used + more] == '\0';
        if (ok)
            *rgb = (guint32)g_ascii_strtoull(colour, NULL, 16);
    }
    if (!ok)
        fail(error, reader, expected);
    g_free(expected);
    return ok;
}

/* *hold is how long format 2 said the drawing is shot for. */
static gboolean read_drawing(Reader *reader, Drawing *drawing, guint index, guint *hold,
                             GError **error)
{
    guint strokes;

    *hold = DEFAULT_HOLD;
    if (!read_header(reader, "drawing", index, "strokes", &strokes, error))
        return FALSE;
    if (reader->version == 2) {
        const char *line = next_line(reader);
        char *end = NULL;
        guint64 value = 0;

        if (line != NULL && strncmp(line, "hold ", 5) == 0 && g_ascii_isdigit(line[5]))
            value = g_ascii_strtoull(line + 5, &end, 10);
        if (end == NULL || *end != '\0' || value < 1 || value > V2_MAX_HOLD) {
            char *expected = g_strdup_printf("\u201chold <number>\u201d, from 1 to %d",
                                             V2_MAX_HOLD);
            fail(error, reader, expected);
            g_free(expected);
            return FALSE;
        }
        *hold = (guint)value;
    }
    for (guint s = 1; s <= strokes; s++) {
        guint points;
        guint32 rgb;
        Point pt;

        if (!read_stroke_header(reader, s, &points, &rgb, error))
            return FALSE;
        if (points == 0)
            return fail(error, reader, "a stroke with at least one point");
        if (!read_point(reader, &pt, error))
            return FALSE;
        Stroke *stroke = drawing_begin_stroke(drawing, pt.x, pt.y);
        stroke->rgb = rgb;
        for (guint p = 1; p < points; p++) {
            if (!read_point(reader, &pt, error))
                return FALSE;
            stroke_add_point(stroke, pt.x, pt.y);
        }
    }
    if (reader->version >= 8) {
        const char *line = next_line(reader);
        guint fills = 0;
        int used = -1;

        if (line != NULL && strncmp(line, "fills", 5) == 0) {
            if (sscanf(line, "fills %u%n", &fills, &used) != 1 || used != (int)strlen(line) ||
                !g_ascii_isdigit(line[6]) || fills == 0)
                return fail(error, reader, "\u201cfills <number>\u201d, at least 1");
            for (guint f = 1; f <= fills; f++)
                if (!read_fill(reader, drawing, f, error))
                    return FALSE;
        } else {
            reader->next--;
        }
    }
    return TRUE;
}

/* Fills the level's column: from the frames lines of format 3 and later, or from
 * the drawings' holds, one run each in order, for earlier formats. */
static gboolean read_frames(Reader *reader, Shot *shot, const GArray *holds, GError **error)
{
    guint drawings = shot_count(shot);

    g_ptr_array_set_size(shot->frames, 0);
    if (reader->version < 3) {
        for (guint d = 0; d < drawings; d++)
            for (guint i = 0; i < g_array_index(holds, guint, d); i++)
                g_ptr_array_add(shot->frames, g_ptr_array_index(shot->drawings, d));
        return TRUE;
    }

    const char *line = next_line(reader);
    guint frames = 0;
    int used = -1;

    if (line == NULL || sscanf(line, "frames %u%n", &frames, &used) != 1 ||
        used != (int)strlen(line) || !g_ascii_isdigit(line[7]))
        return fail(error, reader, "\u201cframes <number>\u201d");
    for (guint f = 0; f < frames; f++) {
        char *end = NULL;
        guint64 number = 0;

        line = next_line(reader);
        if (line != NULL && g_ascii_isdigit(line[0]))
            number = g_ascii_strtoull(line, &end, 10);
        if (end == NULL || *end != '\0' || number < 1 || number > drawings) {
            char *expected = g_strdup_printf("a drawing number from 1 to %u", drawings);
            fail(error, reader, expected);
            g_free(expected);
            return FALSE;
        }
        g_ptr_array_add(shot->frames, g_ptr_array_index(shot->drawings, number - 1));
    }
    return TRUE;
}

/* Reads the drawings and frames of one level into the selected level: a line
 * "drawings <number>" first in formats before 4, which had only one level, and
 * "level <number> drawings <number>" in format 4. */
static gboolean read_level(Reader *reader, Shot *shot, guint level, GError **error)
{
    guint drawings = 0;
    int used = -1;
    gboolean locked = FALSE;

    if (reader->version < 4) {
        const char *line = next_line(reader);

        if (line == NULL || sscanf(line, "drawings %u%n", &drawings, &used) != 1 ||
            used != (int)strlen(line) || drawings == 0)
            return fail(error, reader, "\u201cdrawings <number>\u201d, at least 1");
    } else {
        if (!read_header(reader, "level", level, "drawings", &drawings, error))
            return FALSE;
        if (drawings == 0)
            return fail(error, reader, "a level with at least one drawing");
        if (reader->version >= 6) {
            const char *line = next_line(reader);

            if (line != NULL && strcmp(line, "hidden") == 0)
                ((Level *)g_ptr_array_index(shot->levels, shot->level))->hidden = TRUE;
            else
                reader->next--;
        }
        if (reader->version >= 7) {
            const char *line = next_line(reader);

            if (line != NULL && strcmp(line, "locked") == 0)
                locked = TRUE;
            else
                reader->next--;
        }
    }

    GArray *holds = g_array_new(FALSE, FALSE, sizeof(guint));
    gboolean ok = TRUE;

    for (guint d = 1; ok && d <= drawings; d++) {
        Drawing *drawing = d == 1 ? shot_current_drawing(shot) : shot_add_drawing(shot);
        guint hold;

        ok = read_drawing(reader, drawing, d, &hold, error);
        g_array_append_val(holds, hold);
    }
    if (ok)
        ok = read_frames(reader, shot, holds, error);
    g_array_free(holds, TRUE);
    /* Only now, as filling the level in is a change a locked level refuses. */
    ((Level *)g_ptr_array_index(shot->levels, shot->level))->locked = locked;
    return ok;
}

/* Reads "camera <frame> <x> <y> <width>", the frame from 1, with " passing" after
 * it from format 11. A field that strays
 * outside the paper, or is smaller than the camera allows, is brought back in
 * rather than refused: the numbers are saved to two decimals, so one at the
 * paper's edge can come back a hair over it. */
static gboolean read_camera_key(const char *line, int version, CameraKey *key)
{
    const char *p = line + strlen("camera");
    double value[3];

    if (*p != ' ' || !g_ascii_isdigit(p[1]))
        return FALSE;
    char *end;
    guint64 frame = g_ascii_strtoull(p + 1, &end, 10);

    if (frame < 1 || frame > G_MAXINT)
        return FALSE;
    p = end;
    for (int i = 0; i < 3; i++) {
        if (*p != ' ' || g_ascii_isspace(p[1]))
            return FALSE;
        p++;
        value[i] = g_ascii_strtod(p, &end);
        if (end == p || !isfinite(value[i]))
            return FALSE;
        p = end;
    }
    key->passing = FALSE;
    if (version >= 11 && strcmp(p, " passing") == 0)
        key->passing = TRUE;
    else if (*p != '\0')
        return FALSE;
    if (value[2] <= 0)
        return FALSE;
    key->frame = (guint)frame - 1;
    key->camera = camera_clamp((Camera){ value[0], value[1], value[2] });
    return TRUE;
}

/* Reads the "labels <number>" line, if there is one, and the label lines it promises,
 * which must come in order of frame. */
static gboolean read_sound_labels(Reader *reader, Shot *shot, GError **error)
{
    const char *line = next_line(reader);
    guint count = 0;
    int used = -1;

    if (line == NULL || strncmp(line, "labels", strlen("labels")) != 0) {
        reader->next--;
        return TRUE;
    }
    if (sscanf(line, "labels %u%n", &count, &used) != 1 || used != (int)strlen(line) ||
        count == 0 || !g_ascii_isdigit(line[7]))
        return fail(error, reader, "\u201clabels <number>\u201d, at least 1");
    for (guint k = 0; k < count; k++) {
        guint frame = 0;
        int number_end = -1;

        line = next_line(reader);
        if (line == NULL || sscanf(line, "label %u%n", &frame, &number_end) != 1 ||
            !g_ascii_isdigit(line[6]) || frame == 0 || line[number_end] != ' ' ||
            !shot_sound_label_valid(line + number_end + 1))
            return fail(error, reader, "\u201clabel <frame> <text>\u201d, with a short text");
        if (k > 0 && frame - 1 <= g_array_index(shot->sound_labels, SoundLabel, k - 1).frame)
            return fail(error, reader, "a label frame after the one before");
        SoundLabel label = { frame - 1, g_strdup(line + number_end + 1) };

        g_array_append_val(shot->sound_labels, label);
    }
    return TRUE;
}

/* Reads the "cameras <number>" line, if there is one, and the camera lines it
 * promises, which must come in order of frame. */
static gboolean read_cameras(Reader *reader, Shot *shot, GError **error)
{
    const char *line = next_line(reader);
    guint count = 0;
    int used = -1;

    if (line == NULL || strncmp(line, "cameras", strlen("cameras")) != 0) {
        reader->next--;
        return TRUE;
    }
    if (sscanf(line, "cameras %u%n", &count, &used) != 1 || used != (int)strlen(line) ||
        count == 0 || !g_ascii_isdigit(line[8]))
        return fail(error, reader, "\u201ccameras <number>\u201d, at least 1");
    for (guint k = 0; k < count; k++) {
        CameraKey key;

        line = next_line(reader);
        if (line == NULL || !read_camera_key(line, reader->version, &key))
            return fail(error, reader, "\u201ccamera <frame> <x> <y> <width>\u201d, and \u201cpassing\u201d if it is");
        if (k > 0 && key.frame <= g_array_index(shot->camera_keys, CameraKey, k - 1).frame)
            return fail(error, reader, "a camera frame after the one before");
        g_array_append_val(shot->camera_keys, key);
    }
    return TRUE;
}

static gboolean read_shot(Reader *reader, Shot *shot, GError **error)
{
    const char *line = next_line(reader);
    int version = 0;
    int used = -1;
    guint levels = 1;

    if (line == NULL || sscanf(line, MAGIC " %d%n", &version, &used) != 1 ||
        used != (int)strlen(line) || version < 1) {
        g_set_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID,
                    "This is not an Animation Studio shot.");
        return FALSE;
    }
    reader->version = version;
    if (version > VERSION) {
        g_set_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_NEWER_VERSION,
                    "This shot was saved by a newer version of Animation Studio "
                    "(file format %d; this version reads up to %d).",
                    version, VERSION);
        return FALSE;
    }

    if (version >= 5) {
        const char *key = "background ";

        line = next_line(reader);
        if (line != NULL && strncmp(line, key, strlen(key)) == 0) {
            if (line[strlen(key)] == '\0')
                return fail(error, reader, "\u201cbackground <path>\u201d");
            shot->background = g_strdup(line + strlen(key));
        } else {
            reader->next--;
        }
    }
    if (version >= 12) {
        const char *key = "sound ";

        line = next_line(reader);
        if (line != NULL && strncmp(line, key, strlen(key)) == 0) {
            if (line[strlen(key)] == '\0')
                return fail(error, reader, "\u201csound <path>\u201d");
            shot->sound = g_strdup(line + strlen(key));
        } else {
            reader->next--;
        }
    }
    if (version >= 14 && shot->sound != NULL) {
        const char *key = "sound-start ";

        line = next_line(reader);
        if (line != NULL && strncmp(line, key, strlen(key)) == 0) {
            guint frame = 0;
            int used = -1;

            if (sscanf(line, "sound-start %u%n", &frame, &used) != 1 || used != (int)strlen(line) ||
                !g_ascii_isdigit(line[strlen(key)]) || frame < 2)
                return fail(error, reader, "\u201csound-start <frame>\u201d, after the first");
            shot->sound_start = frame - 1;
        } else {
            reader->next--;
        }
    }
    if (version >= 13 && !read_sound_labels(reader, shot, error))
        return FALSE;
    if (version >= 10 && !read_cameras(reader, shot, error))
        return FALSE;
    if (version >= 4) {
        line = next_line(reader);
        if (line == NULL || sscanf(line, "levels %u%n", &levels, &used) != 1 ||
            used != (int)strlen(line) || levels == 0 || !g_ascii_isdigit(line[7]))
            return fail(error, reader, "\u201clevels <number>\u201d, at least 1");
    }
    for (guint l = 1; l <= levels; l++) {
        if (l > 1)
            shot_add_level(shot);
        if (!read_level(reader, shot, l, error))
            return FALSE;
    }

    if (next_line(reader) != NULL)
        return fail(error, reader, "the end of the file");
    return TRUE;
}

Shot *shot_from_text(const char *text, GError **error)
{
    Reader reader = { 0 };
    Shot *shot = shot_new();

    reader.lines = g_strsplit(text, "\n", -1);
    reader.count = g_strv_length(reader.lines);
    while (reader.count > 0 && (reader.lines[reader.count - 1][0] == '\0' ||
                                strcmp(reader.lines[reader.count - 1], "\r") == 0))
        reader.count--;
    gboolean ok = read_shot(&reader, shot, error);
    g_strfreev(reader.lines);

    if (!ok) {
        shot_free(shot);
        return NULL;
    }
    shot_forget_history(shot);
    shot_reset_view(shot);
    return shot;
}

/* path as an absolute path, whatever folder the program was started in. */
static char *absolute_path(const char *path)
{
    return g_canonicalize_filename(path, NULL);
}

gboolean shot_save(const Shot *shot, const char *path, GError **error)
{
    char *full = absolute_path(path);
    char *dir = g_path_get_dirname(full);
    char *text = shot_text(shot, dir);
    g_free(dir);
    g_free(full);
    gboolean ok = g_file_set_contents(path, text, -1, error);
    g_free(text);
    return ok;
}

/* *path, if it is relative, made relative to dir instead. */
static void make_absolute(char **path, const char *dir)
{
    if (*path == NULL || g_path_is_absolute(*path))
        return;
    char *full = g_canonicalize_filename(*path, dir);

    g_free(*path);
    *path = full;
}

Shot *shot_load(const char *path, GError **error)
{
    char *text = NULL;
    gsize length = 0;

    if (!g_file_get_contents(path, &text, &length, error))
        return NULL;
    if (memchr(text, '\0', length) != NULL) {
        g_free(text);
        g_set_error(error, SHOT_FILE_ERROR, SHOT_FILE_ERROR_INVALID,
                    "This is not an Animation Studio shot.");
        return NULL;
    }
    Shot *shot = shot_from_text(text, error);
    g_free(text);
    if (shot != NULL) {
        char *full = absolute_path(path);
        char *dir = g_path_get_dirname(full);

        make_absolute(&shot->background, dir);
        make_absolute(&shot->sound, dir);
        g_free(dir);
        g_free(full);
    }
    return shot;
}
