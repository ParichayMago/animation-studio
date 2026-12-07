#ifndef ANIMATION_STUDIO_SHOT_FILE_H
#define ANIMATION_STUDIO_SHOT_FILE_H

#include "shot.h"

/* A shot is saved as one plain-text file:
 *
 *   animation-studio-shot 2
 *   drawings 2
 *   drawing 1 strokes 1
 *   hold 2
 *   stroke 1 points 3
 *   120.50 300.00
 *   ...one "x y" line per point, in paper units...
 *   drawing 2 strokes 0
 *   hold 1
 *
 * "hold" is how many frames the drawing is shot for. Files of format 1 have
 * no hold lines; their drawings are all held for DEFAULT_HOLD frames.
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
