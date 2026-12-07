#include "camera.h"

#include <math.h>

Point camera_corner(const Camera *camera, CameraHit corner)
{
    gboolean east = corner == CAMERA_HIT_NE || corner == CAMERA_HIT_SE;
    gboolean south = corner == CAMERA_HIT_SW || corner == CAMERA_HIT_SE;

    return (Point){ camera->x + (east ? camera->width : 0),
                    camera->y + (south ? camera_height(camera) : 0) };
}

CameraHit camera_hit_test(const Camera *camera, const PaperRect *rect, double ax, double ay,
                          double radius)
{
    static const CameraHit corners[] = { CAMERA_HIT_NW, CAMERA_HIT_NE, CAMERA_HIT_SW,
                                         CAMERA_HIT_SE };
    CameraHit best = CAMERA_HIT_NONE;
    double best_distance = radius;

    for (gsize i = 0; i < G_N_ELEMENTS(corners); i++) {
        Point corner = camera_corner(camera, corners[i]);
        double cx, cy;

        paper_to_area(rect, corner.x, corner.y, &cx, &cy);
        double distance = hypot(ax - cx, ay - cy);
        if (distance <= best_distance) {
            best = corners[i];
            best_distance = distance;
        }
    }
    if (best != CAMERA_HIT_NONE)
        return best;

    double px, py;

    area_to_paper(rect, ax, ay, &px, &py);
    if (px >= camera->x && px <= camera->x + camera->width && py >= camera->y &&
        py <= camera->y + camera_height(camera))
        return CAMERA_HIT_BODY;
    return CAMERA_HIT_NONE;
}

Camera camera_moved(Camera start, double dx, double dy)
{
    start.x += dx;
    start.y += dy;
    return camera_clamp(start);
}

Camera camera_resized(Camera start, CameraHit corner, double px, double py)
{
    gboolean east = corner == CAMERA_HIT_NE || corner == CAMERA_HIT_SE;
    gboolean south = corner == CAMERA_HIT_SW || corner == CAMERA_HIT_SE;
    /* The corner diagonally opposite the one being pulled. */
    Point anchor = camera_corner(&start, south ? (east ? CAMERA_HIT_NW : CAMERA_HIT_NE)
                                               : (east ? CAMERA_HIT_SW : CAMERA_HIT_SE));

    double across = (east ? px - anchor.x : anchor.x - px);
    double down = (south ? py - anchor.y : anchor.y - py);
    double room_across = east ? PAPER_WIDTH - anchor.x : anchor.x;
    double room_down = south ? PAPER_HEIGHT - anchor.y : anchor.y;
    double ratio = PAPER_WIDTH / PAPER_HEIGHT;
    double width = fmax(across, down * ratio);
    double widest = fmin(room_across, room_down * ratio);

    width = CLAMP(width, CAMERA_MIN_WIDTH, fmax(widest, CAMERA_MIN_WIDTH));

    Camera resized = { east ? anchor.x : anchor.x - width, 0, width };

    resized.y = south ? anchor.y : anchor.y - camera_height(&resized);
    return camera_clamp(resized);
}
