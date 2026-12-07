#include "shot_file.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAGIC "animation-studio-shot"
#define VERSION 3

/* Shots of format 2 gave every drawing a single run of frames, up to this long. */
#define V2_MAX_HOLD 99

G_DEFINE_QUARK(animation-studio-shot-file-error, shot_file_error)

static void append_number(GString *out, double value)
{
    char buf[G_ASCII_DTOSTR_BUF_SIZE];
    g_string_append(out, g_ascii_formatd(buf, sizeof buf, "%.2f", value));
}

char *shot_to_text(const Shot *shot)
{
    GString *out = g_string_new(NULL);

    g_string_append_printf(out, MAGIC " %d\n", VERSION);
    g_string_append_printf(out, "drawings %u\n", shot_count(shot));
    for (guint d = 0; d < shot_count(shot); d++) {
        const Drawing *drawing = g_ptr_array_index(shot->drawings, d);
        g_string_append_printf(out, "drawing %u strokes %u\n", d + 1, drawing->strokes->len);
        for (guint s = 0; s < drawing->strokes->len; s++) {
            const Stroke *stroke = g_ptr_array_index(drawing->strokes, s);
            g_string_append_printf(out, "stroke %u points %u\n", s + 1, stroke->points->len);
            for (guint p = 0; p < stroke->points->len; p++) {
                Point pt = g_array_index(stroke->points, Point, p);
                append_number(out, pt.x);
                g_string_append_c(out, ' ');
                append_number(out, pt.y);
                g_string_append_c(out, '\n');
            }
        }
    }
    g_string_append_printf(out, "frames %u\n", shot->frames->len);
    for (guint f = 0; f < shot->frames->len; f++) {
        guint index = 0;

        g_ptr_array_find(shot->drawings, g_ptr_array_index(shot->frames, f), &index);
        g_string_append_printf(out, "%u\n", index + 1);
    }
    return g_string_free(out, FALSE);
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
        Point pt;

        if (!read_header(reader, "stroke", s, "points", &points, error))
            return FALSE;
        if (points == 0)
            return fail(error, reader, "a stroke with at least one point");
        if (!read_point(reader, &pt, error))
            return FALSE;
        Stroke *stroke = drawing_begin_stroke(drawing, pt.x, pt.y);
        for (guint p = 1; p < points; p++) {
            if (!read_point(reader, &pt, error))
                return FALSE;
            stroke_add_point(stroke, pt.x, pt.y);
        }
    }
    return TRUE;
}

/* Fills the sheet: from the frames lines of format 3, or from the drawings'
 * holds, one run each in order, for earlier formats. */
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

static gboolean read_shot(Reader *reader, Shot *shot, GError **error)
{
    const char *line = next_line(reader);
    int version = 0;
    int used = -1;
    guint drawings = 0;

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

    line = next_line(reader);
    if (line == NULL || sscanf(line, "drawings %u%n", &drawings, &used) != 1 ||
        used != (int)strlen(line) || drawings == 0)
        return fail(error, reader, "\u201cdrawings <number>\u201d, at least 1");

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
    if (!ok)
        return FALSE;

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

gboolean shot_save(const Shot *shot, const char *path, GError **error)
{
    char *text = shot_to_text(shot);
    gboolean ok = g_file_set_contents(path, text, -1, error);
    g_free(text);
    return ok;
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
    return shot;
}
