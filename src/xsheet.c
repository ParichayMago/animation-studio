#include "xsheet.h"

#include <math.h>

guint xsheet_frame_count(const Shot *shot)
{
    return shot_frame_count(shot);
}

int xsheet_level_drawing_at_frame(const Shot *shot, guint level, guint frame)
{
    const Drawing *drawing = shot_level_drawing_at(shot, level, frame);
    const Level *l;
    guint index = 0;

    if (drawing == NULL)
        return -1;
    l = g_ptr_array_index(shot->levels, level);
    if (!g_ptr_array_find(l->drawings, drawing, &index))
        return -1;
    return (int)index;
}

int xsheet_drawing_at_frame(const Shot *shot, guint frame)
{
    return xsheet_level_drawing_at_frame(shot, shot->level, frame);
}

int xsheet_first_frame(const Shot *shot, guint index)
{
    if (index >= shot_count(shot))
        return -1;
    for (guint f = 0; f < shot->frames->len; f++)
        if (g_ptr_array_index(shot->frames, f) == g_ptr_array_index(shot->drawings, index))
            return (int)f;
    return -1;
}

guint xsheet_frame_at_time(gint64 elapsed_us, guint frames)
{
    if (elapsed_us < 0 || frames == 0)
        return 0;
    return (guint)((elapsed_us * XSHEET_FRAMES_PER_SECOND / G_USEC_PER_SEC) % frames);
}

guint xsheet_frame_in_range(gint64 elapsed_us, guint first, guint last)
{
    return first + xsheet_frame_at_time(elapsed_us, last - first + 1);
}

#define XSHEET_SELECTED_EXTRA (XSHEET_SELECTED_COLUMN_WIDTH - XSHEET_COLUMN_WIDTH)

int xsheet_width(guint levels)
{
    return XSHEET_FRAME_WIDTH + (int)levels * XSHEET_COLUMN_WIDTH + XSHEET_SELECTED_EXTRA +
           XSHEET_SOUND_WIDTH + XSHEET_CAMERA_WIDTH;
}

double xsheet_sound_column_x(guint levels)
{
    return xsheet_camera_column_x(levels) - XSHEET_SOUND_WIDTH;
}

double xsheet_sound_level(const Sound *sound, guint start, guint frame, guint slice)
{
    /* Whole numbers of slices until the division, so the slice that ends where the
     * sound begins ends at exactly 0. */
    gint64 n = ((gint64)frame - (gint64)start) * XSHEET_SOUND_SLICES + slice;
    double per_second = XSHEET_FRAMES_PER_SECOND * XSHEET_SOUND_SLICES;

    return sound_level(sound, (double)n / per_second, (double)(n + 1) / per_second);
}

double xsheet_sound_time_at(guint start, double y)
{
    return xsheet_time_at(y) - (double)start / XSHEET_FRAMES_PER_SECOND;
}

double xsheet_camera_column_x(guint levels)
{
    return xsheet_width(levels) - XSHEET_CAMERA_WIDTH;
}

double xsheet_column_x(guint selected, guint level)
{
    return XSHEET_FRAME_WIDTH + (double)level * XSHEET_COLUMN_WIDTH +
           (level > selected ? XSHEET_SELECTED_EXTRA : 0);
}

double xsheet_column_width(guint selected, guint level)
{
    return level == selected ? XSHEET_SELECTED_COLUMN_WIDTH : XSHEET_COLUMN_WIDTH;
}

int xsheet_level_at(guint levels, guint selected, double x)
{
    for (guint level = 0; level < levels; level++)
        if (x >= xsheet_column_x(selected, level) &&
            x < xsheet_column_x(selected, level) + xsheet_column_width(selected, level))
            return (int)level;
    return -1;
}

double xsheet_time_at(double y)
{
    return y > 0 ? y / XSHEET_ROW_HEIGHT / XSHEET_FRAMES_PER_SECOND : 0;
}

int xsheet_height(guint frames)
{
    return ((int)frames + 1) * XSHEET_ROW_HEIGHT;
}

int xsheet_frame_at(guint frames, double y)
{
    double row = floor(y / XSHEET_ROW_HEIGHT);

    if (row < 0 || row > frames)
        return -1;
    return (int)row;
}

XSheetRect xsheet_row_rect(guint levels, guint frame)
{
    XSheetRect rect = { 0, (double)frame * XSHEET_ROW_HEIGHT, xsheet_width(levels),
                        XSHEET_ROW_HEIGHT };
    return rect;
}

XSheetRect xsheet_button_rect(guint level, guint first_frame, XSheetPart part)
{
    double x = xsheet_column_x(level, level) + XSHEET_DRAWING_WIDTH + XSHEET_PADDING;
    XSheetRect rect = { x, (double)first_frame * XSHEET_ROW_HEIGHT + 2, XSHEET_BUTTON_WIDTH,
                        XSHEET_ROW_HEIGHT - 4 };

    if (part == XSHEET_PART_LONGER)
        rect.x += XSHEET_BUTTON_WIDTH + XSHEET_BUTTON_GAP;
    return rect;
}

static gboolean rect_contains(XSheetRect rect, double x, double y)
{
    return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

XSheetRect xsheet_header_eye_rect(guint selected, guint level)
{
    XSheetRect rect = { xsheet_column_x(selected, level) + XSHEET_ICON_GAP,
                        XSHEET_HEADER_LABEL_HEIGHT + 2, XSHEET_EYE_WIDTH,
                        XSHEET_HEADER_HEIGHT - XSHEET_HEADER_LABEL_HEIGHT - 4 };
    return rect;
}

XSheetRect xsheet_header_lock_rect(guint selected, guint level)
{
    XSheetRect rect = xsheet_header_eye_rect(selected, level);

    rect.x += XSHEET_EYE_WIDTH + XSHEET_ICON_GAP;
    rect.width = XSHEET_LOCK_WIDTH;
    return rect;
}

XSheetRect xsheet_header_mute_rect(guint levels)
{
    XSheetRect rect = { xsheet_sound_column_x(levels) + XSHEET_ICON_GAP + 1,
                        XSHEET_HEADER_LABEL_HEIGHT + 2, XSHEET_SOUND_WIDTH - 2 * XSHEET_ICON_GAP - 3,
                        XSHEET_HEADER_HEIGHT - XSHEET_HEADER_LABEL_HEIGHT - 4 };
    return rect;
}

XSheetHeaderHit xsheet_header_hit(guint levels, guint selected, double x, double y)
{
    XSheetHeaderHit hit = { xsheet_level_at(levels, selected, x), FALSE, FALSE, FALSE };

    if (y < 0 || y >= XSHEET_HEADER_HEIGHT)
        hit.level = -1;
    hit.mute = rect_contains(xsheet_header_mute_rect(levels), x, y);
    if (hit.level >= 0) {
        hit.eye = rect_contains(xsheet_header_eye_rect(selected, (guint)hit.level), x, y);
        hit.lock = rect_contains(xsheet_header_lock_rect(selected, (guint)hit.level), x, y);
    }
    return hit;
}

XSheetHit xsheet_hit(const Shot *shot, double x, double y)
{
    XSheetHit hit = { .part = XSHEET_PART_NONE, .frame = -1, .level = -1, .drawing = -1 };
    int frame = xsheet_frame_at(xsheet_frame_count(shot), y);

    if (frame < 0)
        return hit;
    int level = xsheet_level_at(shot_level_count(shot), shot->level, x);

    hit.frame = frame;
    hit.camera = x >= xsheet_camera_column_x(shot_level_count(shot));
    hit.sound = x >= xsheet_sound_column_x(shot_level_count(shot)) && !hit.camera;
    hit.level = level >= 0 ? level : (int)shot->level;
    hit.drawing = xsheet_level_drawing_at_frame(shot, (guint)hit.level, (guint)frame);
    hit.part = XSHEET_PART_ROW;
    if (level >= 0 && (guint)level == shot->level && hit.drawing >= 0 &&
        shot_level_run_start(shot, (guint)level, (guint)frame) == (guint)frame) {
        if (rect_contains(xsheet_button_rect((guint)level, (guint)frame, XSHEET_PART_SHORTER),
                          x, y))
            hit.part = XSHEET_PART_SHORTER;
        else if (rect_contains(xsheet_button_rect((guint)level, (guint)frame, XSHEET_PART_LONGER),
                               x, y))
            hit.part = XSHEET_PART_LONGER;
    }
    return hit;
}
