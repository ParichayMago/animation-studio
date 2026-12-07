#ifndef ANIMATION_STUDIO_CAMERA_H
#define ANIMATION_STUDIO_CAMERA_H

#include "render.h"
#include "shot.h"

/* Dragging the camera's field about on the paper. The functions here only work
 * out geometry; shot_set_camera is what changes the shot. */

typedef enum {
    CAMERA_HIT_NONE,
    CAMERA_HIT_BODY, /* inside the field, away from its corners */
    CAMERA_HIT_NW,
    CAMERA_HIT_NE,
    CAMERA_HIT_SW,
    CAMERA_HIT_SE,
} CameraHit;

/* What is under the point ax, ay of the area the paper sits in: a corner of the
 * field if within radius area pixels of it (the nearest, if two are), else the
 * body of the field if inside it, else nothing. */
CameraHit camera_hit_test(const Camera *camera, const PaperRect *rect, double ax, double ay,
                          double radius);

/* start moved by dx, dy paper units, stopping where it meets the paper's edge. */
Camera camera_moved(Camera start, double dx, double dy);

/* start with the given corner pulled to the paper point px, py while the opposite
 * corner stays put. The field keeps the paper's shape: it is as large as is needed
 * to reach px, py in both directions, and no smaller than CAMERA_MIN_WIDTH or
 * larger than fits on the paper. Pulling a corner past the opposite one leaves
 * the smallest field. corner must be one of the four corners. */
Camera camera_resized(Camera start, CameraHit corner, double px, double py);

/* Where the given corner of the field is, in paper units. */
Point camera_corner(const Camera *camera, CameraHit corner);

#endif
