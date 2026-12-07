#ifndef ANIMATION_STUDIO_AUDIO_LOOP_H
#define ANIMATION_STUDIO_AUDIO_LOOP_H

#include <glib.h>

#include "scrub.h"

/* Plays a piece of sound over and over, from the start each time, on a thread of its own:
 * the dialogue under the loop of frames the shot plays. The piece is as long as the
 * loop of frames, so that each time round the sound is back at the same place against the
 * drawings, however long the loop runs.
 *
 * The loop is seconds long, which need not be a whole number of samples (a loop of frames at
 * 24 a second seldom is): the pcm has seconds * rate samples rounded up, and each time round
 * plays the number of whole samples that keeps the average length exactly seconds, so one
 * time is a sample shorter than another and the sound doesn't drift against the frames. */

typedef struct AudioLoop AudioLoop;

/* Called once, from the loop's thread, when the first of the sound is on its way to being
 * heard: heard_at is the time, in the units of g_get_monotonic_time, at which the first
 * sample comes out of the speakers, so that the frames can be shown against it. If the
 * sound can't be played at all it is called at once with the time it is, so playback of
 * the frames goes ahead in silence. It isn't called if the loop is freed first. */
typedef void (*AudioLoopStarted)(gpointer user_data, gint64 heard_at);

/* Starts playing pcm, count mono 16-bit samples at rate a second, which the loop takes and
 * frees. seconds is the length of the loop, and count must be at least seconds * rate
 * rounded up. muted starts it silent (see audio_loop_set_muted). The backend (see
 * ScrubBackend) must outlast the loop. */
AudioLoop *audio_loop_new(const ScrubBackend *backend, gpointer data, gint16 *pcm, gsize count,
                          guint rate, double seconds, gboolean muted, AudioLoopStarted started,
                          gpointer user_data);

/* Silences the sound, or brings it back, while the loop runs on. The loop doesn't stop or
 * lose its place, silence being written in the sound's stead, so the sound that comes back is
 * the part of the loop the frames have reached, in step with them, however long it was off.
 * It takes effect within a twentieth of a second or so: the length of the sound already on its
 * way to being heard, at either end, so the sound is no more out of step after it than before. */
void audio_loop_set_muted(AudioLoop *loop, gboolean muted);

/* Stops the sound at once, throwing away what hasn't been heard, and waits for the thread. */
void audio_loop_free(AudioLoop *loop);

/* Whether the sound couldn't be played: the backend wouldn't open or write. */
gboolean audio_loop_failed(AudioLoop *loop);

#endif
