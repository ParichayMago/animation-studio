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

int xsheet_width(guint levels)
{
    return XSHEET_FRAME_WIDTH + (int)levels * XSHEET_COLUMN_WIDTH;
}

double xsheet_column_x(guint level)
{
    return XSHEET_FRAME_WIDTH + (double)level * XSHEET_COLUMN_WIDTH;
}

int xsheet_level_at(guint levels, double x)
{
    if (x < XSHEET_FRAME_WIDTH || x >= xsheet_width(levels))
        return -1;
    return (int)floor((x - XSHEET_FRAME_WIDTH) / XSHEET_COLUMN_WIDTH);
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
    double x = xsheet_column_x(level) + XSHEET_DRAWING_WIDTH + XSHEET_PADDING;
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

XSheetRect xsheet_header_eye_rect(guint level)
{
    XSheetRect rect = { xsheet_column_x(level) + XSHEET_COLUMN_WIDTH - XSHEET_EYE_WIDTH - 3, 2,
                        XSHEET_EYE_WIDTH, XSHEET_HEADER_HEIGHT - 5 };
    return rect;
}

XSheetHeaderHit xsheet_header_hit(guint levels, double x, double y)
{
    XSheetHeaderHit hit = { xsheet_level_at(levels, x), FALSE };

    if (y < 0 || y >= XSHEET_HEADER_HEIGHT)
        hit.level = -1;
    if (hit.level >= 0)
        hit.eye = rect_contains(xsheet_header_eye_rect((guint)hit.level), x, y);
    return hit;
}

XSheetHit xsheet_hit(const Shot *shot, double x, double y)
{
    XSheetHit hit = { XSHEET_PART_NONE, -1, -1, -1 };
    int frame = xsheet_frame_at(xsheet_frame_count(shot), y);

    if (frame < 0)
        return hit;
    int level = xsheet_level_at(shot_level_count(shot), x);

    hit.frame = frame;
    hit.level = level >= 0 ? level : (int)shot->level;
    hit.drawing = xsheet_level_drawing_at_frame(shot, (guint)hit.level, (guint)frame);
    hit.part = XSHEET_PART_ROW;
    if (level >= 0 && hit.drawing >= 0 &&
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
