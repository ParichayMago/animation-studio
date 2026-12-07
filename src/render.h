#ifndef ANIMATION_STUDIO_RENDER_H
#define ANIMATION_STUDIO_RENDER_H

#include <cairo.h>

#include "shot.h"

/* Where the paper sits inside an area of the given size: as large as fits,
 * centred, keeping 4:3. scale converts paper units to area pixels. */
typedef struct {
    double x;
    double y;
    double width;
    double height;
    double scale;
} PaperRect;

PaperRect paper_rect_fit(double area_width, double area_height);

/* A sheet of paper of the given width with its top-left corner at x, y. */
PaperRect paper_rect_place(double x, double y, double width);

void paper_to_area(const PaperRect *rect, double px, double py, double *ax, double *ay);
void area_to_paper(const PaperRect *rect, double ax, double ay, double *px, double *py);

/* Paints the desk background, the sheet of paper and every fill and stroke of
 * drawing, the fills under the strokes. The drawings before and after it, when not NULL, show faintly through the
 * paper as they would on a light box, tinted so they can be told apart. */
void render_sheet(cairo_t *cr, const PaperRect *rect, const Drawing *drawing,
                  const Drawing *before, const Drawing *after);

/* Paints the desk, the paper and every level of the shot on it, the later levels
 * over the earlier: the selected level's current drawing, and for each other
 * level the drawing shot on the frame the sheet is on, if any. With light_box
 * the selected level's neighbouring drawings (as shot_previous_drawing and
 * shot_next_drawing give them) show faintly through the paper as in
 * render_sheet. Hidden levels are left out. The background, a picture the caller has loaded (or NULL), is
 * painted on the paper first, under every level, as large as fits on the paper
 * and centred, with its shape kept; any paper it doesn't reach stays blank.
 * background_strength, from 0 to 1, is how much of it shows against the paper. */
void render_shot(cairo_t *cr, const PaperRect *rect, const Shot *shot, gboolean light_box,
                 cairo_surface_t *background, double background_strength);

/* Paints what the camera sees on the frame the sheet is on: the desk and a sheet
 * of paper at rect, with the part of the shot inside camera, a field in paper
 * units, filling the sheet. It is the shot as it will be seen, without the light
 * box or any washing out of the background, and without any frame marking the
 * camera. Lines and the background grow with the zoom. */
void render_shot_through_camera(cairo_t *cr, const PaperRect *rect, const Shot *shot,
                                const Camera *camera, cairo_surface_t *background);

/* How strongly the background is painted when it is washed out so pencil lines
 * show over it: about a third, the rest of the way to the blank paper. */
#define BACKGROUND_WASHED_OUT 0.33

/* Paints a small picture of drawing on its sheet, with no desk around it and
 * nothing showing through. Lines are kept thick enough to see. */
void render_thumbnail(cairo_t *cr, const PaperRect *rect, const Drawing *drawing);

/* Marks the camera's field on the paper already painted by render_shot: when it
 * isn't the whole paper, the paper outside it is dimmed, and its edge is outlined.
 * With handles, it is outlined even when it is the whole paper, and its corners
 * are marked as the places to pull it larger or smaller. */
void render_camera(cairo_t *cr, const PaperRect *rect, const Camera *camera, gboolean handles);

/* The side, in area pixels, of the square drawn at each corner of the field. */
#define CAMERA_HANDLE_SIZE 10.0

/* The grey of the desk the paper lies on. */
#define DESK_RGB 0.33, 0.34, 0.36

/* Paints one pencil segment, in paper units and the colour rgb (0xRRGGBB), onto an
 * already-rendered sheet.
 * Use it to extend a stroke as it is drawn without repainting the rest. */
void render_pencil_segment(cairo_t *cr, const PaperRect *rect, Point from, Point to,
                           guint32 rgb);

/* Area pixels a segment can touch, for limiting redraws. */
void pencil_segment_extent(const PaperRect *rect, Point from, Point to,
                           int *x, int *y, int *width, int *height);

#endif
