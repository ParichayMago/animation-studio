#ifndef ANIMATION_STUDIO_SCRUB_H
#define ANIMATION_STUDIO_SCRUB_H

#include <glib.h>

/* Plays short pieces of sound ("grains") one after another as the pointer is dragged
 * along a recording, on a thread of its own so the window never waits for the sound
 * card. Mono, 16-bit samples. A grain asked for while another is playing waits for the
 * one playing to be heard for SCRUB_MIN_PLAY_SECONDS, then cuts it off and takes its
 * place; if several are asked for in the meantime only the latest is played, so the
 * sound keeps up with a pointer that moves faster than the sound can. */

#define SCRUB_MIN_PLAY_SECONDS 0.03

/* Where the sound goes. The functions are called only from the scrubber's thread. */
typedef struct {
    /* Gets ready to play at rate samples a second, closing any stream already open;
     * FALSE if there is nowhere to play it. */
    gboolean (*open)(gpointer data, guint rate);
    /* Plays count samples, returning once they are on their way (it may wait until
     * there is room for them). FALSE if the sound couldn't be played. */
    gboolean (*write)(gpointer data, const gint16 *samples, gsize count);
    /* Throws away what has been written but not yet heard. */
    void (*flush)(gpointer data);
    void (*close)(gpointer data);
    /* How long, in microseconds, sound just written takes to be heard; may be NULL, for none. */
    gint64 (*latency)(gpointer data);
    /* Frees data, once the scrubber or loop using the backend is done with it; may be NULL. */
    void (*destroy)(gpointer data);
} ScrubBackend;

typedef struct Scrubber Scrubber;

/* The backend must outlast the scrubber, and its data too, unless the backend has a
 * destroy function, which scrubber_free calls on the data. */
Scrubber *scrubber_new(const ScrubBackend *backend, gpointer data);

/* Stops the thread, waiting for the grain it is in the middle of writing, and
 * closes the backend's stream. */
void scrubber_free(Scrubber *scrubber);

/* Plays samples, which are copied, as described above. Never waits for the backend. */
void scrubber_play(Scrubber *scrubber, const gint16 *samples, gsize count, guint rate);

/* Whether the last grain that was tried couldn't be played: the backend wouldn't open
 * or write. It is tried again with the next grain. */
gboolean scrubber_failed(Scrubber *scrubber);

/* Waits until every grain asked for has been written or thrown away. */
void scrubber_wait_idle(Scrubber *scrubber);

/* A scrubber playing through the computer's sound system, or NULL if this build of the
 * program has no way of playing sound. */
Scrubber *scrubber_new_for_system(void);

/* A loop of sound playing through the computer's sound system, as audio_loop_new does, or
 * NULL if this build of the program has no way of playing sound; pcm is freed either way. */
struct AudioLoop;
struct AudioLoop *audio_loop_new_for_system(gint16 *pcm, gsize count, guint rate, double seconds,
                                            gboolean muted,
                                            void (*started)(gpointer user_data, gint64 heard_at),
                                            gpointer user_data);

#endif
