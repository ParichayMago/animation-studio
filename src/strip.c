#include "strip.h"

#include <math.h>

#define ROW_PITCH (STRIP_THUMB_HEIGHT + STRIP_GAP)

int strip_height(guint count)
{
    return STRIP_GAP + (int)count * ROW_PITCH;
}

PaperRect strip_thumb_rect(guint index)
{
    return paper_rect_place(STRIP_GAP + STRIP_NUMBER_WIDTH, STRIP_GAP + (double)index * ROW_PITCH,
                            STRIP_THUMB_WIDTH);
}

int strip_index_at(guint count, double y)
{
    double row = floor((y - STRIP_GAP / 2.0) / ROW_PITCH);

    if (row < 0 || row >= count)
        return -1;
    return (int)row;
}
