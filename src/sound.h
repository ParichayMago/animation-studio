#ifndef ANIMATION_STUDIO_SOUND_H
#define ANIMATION_STUDIO_SOUND_H

#include <glib.h>

/* A recording of dialogue or music, read from a WAV file: kept as how loud it is from
 * moment to moment, to draw it down the exposure sheet beside the frames, and as
 * every sample with the channels mixed into one, to listen to a short piece of it at a
 * time. Every sound starts at the first frame of the shot. */

typedef struct Sound Sound;

#define SOUND_ERROR (sound_error_quark())
GQuark sound_error_quark(void);

typedef enum {
    SOUND_ERROR_INVALID,     /* not a WAV file, or damaged */
    SOUND_ERROR_UNSUPPORTED, /* a WAV file this program can't read, such as a compressed one */
} SoundError;

/* Reads uncompressed WAV: integer samples of 8, 16, 24 or 32 bits and floating
 * point of 32 or 64, with any number of channels and any sampling rate. A file cut
 * short is read as far as it goes. The error is set on failure, and NULL returned. */
Sound *sound_from_data(const guint8 *data, gsize length, GError **error);
Sound *sound_load(const char *path, GError **error);
void sound_free(Sound *sound);

/* How long the sound lasts, in seconds. */
double sound_duration(const Sound *sound);

/* The number of frames, at the given number of frames a second, that the sound
 * reaches into: its duration rounded up. A sound with nothing in it has none. */
guint sound_frame_count(const Sound *sound, guint frames_per_second);

/* How loud the loudest moment between from and to seconds after the start is, from
 * 0 for silence to 1 for the loudest moment in the whole sound, which makes a quiet
 * recording as easy to read as a loud one. Any part of the interval before the start
 * or after the end is silent, and an interval that ends at the start, or begins at the end,
 * is silent altogether. A recording that is silent all through is 0 everywhere. */
double sound_level(const Sound *sound, double from, double to);

/* The piece of the sound that lasts seconds from `from` seconds after the start, mixed
 * to one channel as 16-bit samples, newly allocated (free it with g_free), with its
 * sampling rate in *rate and the number of samples in *count. The first and last few
 * thousandths of a second fade, so that it can be played alone without clicking. A
 * piece that runs past either end of the sound is cut short there. Returns NULL, with
 * *count 0, if none of it is inside the sound. */
gint16 *sound_grain(const Sound *sound, double from, double seconds, guint *rate, gsize *count);

/* The sound as a loop to be played over and over: the seconds of it that begin `from`
 * seconds after the sound does (a negative `from` begins in a lead-in before the sound), as
 * one channel of 16-bit samples like sound_grain gives, newly allocated, with the number of
 * samples, which is seconds rounded up to a whole sample, in *count and the sampling rate
 * in *rate. Anything before the sound begins or after it ends is silence, so the lead-in
 * and the tail of a loop are quiet. The ends fade as in sound_grain, so the join where the
 * loop goes round again doesn't click. Returns NULL, with *count 0, if seconds is not
 * more than 0. */
gint16 *sound_loop(const Sound *sound, double from, double seconds, guint *rate, gsize *count);

#endif
