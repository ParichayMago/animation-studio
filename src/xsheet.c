#include "xsheet.h"

#include <math.h>

guint xsheet_frame_count(const Shot *shot)
{
    return shot->frames->len;
}

int xsheet_drawing_at_frame(const Shot *shot, guint frame)
{
    guint index = 0;

    if (frame >= shot->frames->len ||
        !g_ptr_array_find(shot->drawings, g_ptr_array_index(shot->frames, frame), &index))
        return -1;
    return (int)index;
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

XSheetRect xsheet_row_rect(guint frame)
{
    XSheetRect rect = { 0, (double)frame * XSHEET_ROW_HEIGHT, XSHEET_WIDTH, XSHEET_ROW_HEIGHT };
    return rect;
}

XSheetRect xsheet_button_rect(guint first_frame, XSheetPart part)
{
    double x = XSHEET_FRAME_WIDTH + XSHEET_DRAWING_WIDTH + XSHEET_PADDING;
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

XSheetHit xsheet_hit(const Shot *shot, double x, double y)
{
    XSheetHit hit = { XSHEET_PART_NONE, -1, -1 };
    int frame = xsheet_frame_at(xsheet_frame_count(shot), y);

    if (frame < 0)
        return hit;
    hit.frame = frame;
    hit.drawing = xsheet_drawing_at_frame(shot, (guint)frame);
    hit.part = XSHEET_PART_ROW;
    if (hit.drawing >= 0 && shot_run_start(shot, (guint)frame) == (guint)frame) {
        if (rect_contains(xsheet_button_rect((guint)frame, XSHEET_PART_SHORTER), x, y))
            hit.part = XSHEET_PART_SHORTER;
        else if (rect_contains(xsheet_button_rect((guint)frame, XSHEET_PART_LONGER), x, y))
            hit.part = XSHEET_PART_LONGER;
    }
    return hit;
}
