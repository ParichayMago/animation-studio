#ifndef ANIMATION_STUDIO_SHOT_FILE_H
#define ANIMATION_STUDIO_SHOT_FILE_H

#include "shot.h"

/* A shot is saved as one plain-text file:
 *
 *   animation-studio-shot 14
 *   background pictures/field.png
 *   sound dialogue/take3.wav
 *   sound-start 13
 *   labels 2
 *   label 7 p
 *   label 15 th
 *   cameras 3
 *   camera 1 0.00 0.00 1600.00
 *   camera 13 800.00 600.00 800.00 passing
 *   camera 26 400.00 300.00 800.00
 *   levels 2
 *   level 1 drawings 2
 *   drawing 1 strokes 1
 *   stroke 1 points 3 colour 1e88e5
 *   120.50 300.00
 *   ...one "x y" line per point, in paper units...
 *   fills 1
 *   fill 1 e53935 loops 1
 *   loop 1 points 4
 *   ...one "x y" line per point...
 *   drawing 2 strokes 0
 *   frames 5
 *   1
 *   1
 *   2
 *   2
 *   1
 *   level 2 drawings 1
 *   hidden
 *   locked
 *   drawing 1 strokes 0
 *   frames 5
 *   1
 *   ...
 *
 * The background line is there only when the shot has a background picture, and
 * gives the path of its PNG file to the end of the line. A path that isn't
 * absolute is relative to the folder the shot file is in. shot_save writes a
 * background inside that folder that way, so the folder can be moved or shared,
 * and shot_load makes it absolute again; shot_to_text and shot_from_text keep the
 * path just as it is.
 *
 * The sound line, from format 12, is there only when the shot has a recording, and
 * is the same in every way: the path of its WAV file to the end of the line, relative
 * to the shot file's folder when inside it. It comes after the background line, if
 * there is one.
 *
 * A "sound-start <frame>" line, from format 14, comes right after the sound line and is
 * there only when the sound doesn't begin on the first frame: the frame it begins on,
 * numbered from 1 as on the exposure sheet, which is after the first. It is an error
 * without a sound line. The first frames of the sheet are then a lead-in before the
 * recording. The labels' frames are those on the sheet, wherever the sound begins; they
 * were put beside it and move with it when it is moved (see shot_set_sound_start).
 *
 * A "labels <number>" line, from format 13 and only there if any frames have been
 * labelled beside the sound, comes after the sound line, if there is one, and is followed
 * by that many lines "label <frame> <text>", in order of frame, with the frame numbered
 * from 1 as on the exposure sheet and the text, to the end of the line, a short label
 * (see shot_sound_label_valid): one to SOUND_LABEL_MAX_CHARS characters with no space at
 * either end. A frame that isn't after the one before is an error. Labels are kept
 * whether or not the shot has a sound line.
 *
 * A "cameras <number>" line, only there if the camera has been given any positions,
 * comes after the labels, if there are any, and before "levels". It is
 * followed by that many lines "camera <frame> <x> <y> <width>", one for each frame
 * a position is set on, in order of frame, with the frame numbered from 1 as on the
 * exposure sheet and the position given as the x and y of the top-left corner of
 * the camera's field and its width, in paper units; its height is the paper's
 * shape over that width. " passing" after the width, from format 11, says the camera
 * goes through that position without stopping; without it the camera comes to a stop
 * there. The camera travels between the positions (see CameraKey and Shot in
 * shot.h). Numbers that put the field outside the paper or make it too small are
 * brought back to the nearest field that isn't, but a width of nothing or less is
 * an error, and so is a frame that isn't after the one before.
 *
 * A "hidden" line right after a level's header, only there if the level is
 * hidden, says it isn't shown on the paper or played. A "locked" line after
 * that (or right after the header, if it isn't hidden), only there if the level
 * is locked, says it can't be changed.
 *
 * A stroke's header ends with " colour <rrggbb>", six lower-case hex digits, unless
 * it is in the usual pencil colour (PENCIL_RGB), when there is nothing more.
 *
 * A "fills <number>" line after a drawing's strokes, only there if the drawing
 * has any fills, is followed by that many fills, oldest first: "fill <number>
 * <rrggbb> loops <number>" with the colour as six lower-case hex digits, then for
 * each loop "loop <number> points <number>" and at least three points. They are
 * painted under the drawing's strokes with the even-odd rule.
 *
 * Each level, lowest first, has its drawings and then the frames of its column
 * of the exposure sheet in order, one line for each with the number of the
 * drawing of that level shot on it. A drawing can be on any number of frames,
 * or none, and one level's column can be shorter than another's.
 *
 * Formats before 14 had no sound-start line (the sound began on the first frame), formats before 13 had no labels lines, formats before 12 had no sound line, formats before 11 had no " passing", formats before 10 had no cameras lines, formats before 9 had no stroke colours, formats before 8 no fills lines, formats before 7 no locked lines, formats before 6 no hidden lines, and
 * formats before 5 no background line.
 * Format 3 had a single level, with no "levels" or "level" lines: just
 * "drawings <number>" and what follows it. Format 2 had no frames lines, but a "hold <number>" line after each drawing's header: the
 * drawing was shot for that many frames, one drawing after another. Format 1 had
 * neither; every drawing was held for DEFAULT_HOLD frames. All are still read;
 * formats before 4 as one level.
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
