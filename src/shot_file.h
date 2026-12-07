#ifndef ANIMATION_STUDIO_SHOT_FILE_H
#define ANIMATION_STUDIO_SHOT_FILE_H

#include "shot.h"

/* A shot is saved as one plain-text file:
 *
 *   animation-studio-shot 3
 *   drawings 2
 *   drawing 1 strokes 1
 *   stroke 1 points 3
 *   120.50 300.00
 *   ...one "x y" line per point, in paper units...
 *   drawing 2 strokes 0
 *   frames 5
 *   1
 *   1
 *   2
 *   2
 *   1
 *
 * After the drawings come the frames of the exposure sheet in order, one line
 * for each with the number of the drawing shot on it. A drawing can be on any
 * number of frames, or none.
 *
 * Format 2 had no frames lines, but a "hold <number>" line after each drawing's
 * header: the drawing was shot for that many frames, one drawing after another.
 * Format 1 had neither; every drawing was held for DEFAULT_HOLD frames. Both
 * are still read.
 *
 * Numbers always use '.' as the decimal point, whatever the locale. */

#define SHOT_FILE_EXTENSION ".shot"

#define SHOT_FILE_ERROR (shot_file_error_quark())
GQuark shot_file_error_quark(void);

typedef enum {
    SHOT_FILE_ERROR_INVALID,       /* not a shot file, or damaged */
    SHOT_FILE_ERROR_NEWER_VERSION, /* written by a newer Animation Studio */
} ShotFileError;

char *shot_to_text(const Shot *shot);
Shot *shot_from_text(const char *text, GError **error);

/* Replaces path in one step, so a failed save never leaves half a file. */
gboolean shot_save(const Shot *shot, const char *path, GError **error);
Shot *shot_load(const char *path, GError **error);

#endif
