#include <pulse/simple.h>

#include "audio_loop.h"
#include "scrub.h"

/* Plays through PulseAudio, or PipeWire's stand-in for it. The stream is asked to keep
 * little sound waiting to be heard, and to start at once, so a grain is heard as soon as
 * it is written and can be thrown away quickly. Each scrubber or loop has a stream of
 * its own. */

#define LATENCY_MICROSECONDS 40000

typedef struct {
    pa_simple *stream;
} Pulse;

static void pulse_close(gpointer data)
{
    Pulse *pulse = data;

    if (pulse->stream != NULL)
        pa_simple_free(pulse->stream);
    pulse->stream = NULL;
}

static gboolean pulse_open(gpointer data, guint rate)
{
    Pulse *pulse = data;

    pulse_close(pulse);
    pa_sample_spec spec = { .format = PA_SAMPLE_S16NE, .rate = rate, .channels = 1 };
    pa_buffer_attr attr = {
        .maxlength = (guint32)-1,
        .tlength = (guint32)pa_usec_to_bytes(LATENCY_MICROSECONDS, &spec),
        .prebuf = 0,
        .minreq = (guint32)-1,
        .fragsize = (guint32)-1,
    };

    pulse->stream = pa_simple_new(NULL, "Animation Studio", PA_STREAM_PLAYBACK, NULL,
                                  "Dialogue", &spec, NULL, &attr, NULL);
    return pulse->stream != NULL;
}

static gboolean pulse_write(gpointer data, const gint16 *samples, gsize count)
{
    Pulse *pulse = data;

    return pulse->stream != NULL &&
           pa_simple_write(pulse->stream, samples, count * sizeof *samples, NULL) == 0;
}

static void pulse_flush(gpointer data)
{
    Pulse *pulse = data;

    if (pulse->stream != NULL)
        pa_simple_flush(pulse->stream, NULL);
}

static gint64 pulse_latency(gpointer data)
{
    Pulse *pulse = data;
    pa_usec_t latency = pulse->stream != NULL ? pa_simple_get_latency(pulse->stream, NULL) : 0;

    return latency == (pa_usec_t)-1 ? 0 : (gint64)latency;
}

static const ScrubBackend pulse_backend = { pulse_open,  pulse_write,   pulse_flush,
                                            pulse_close, pulse_latency, g_free };

Scrubber *scrubber_new_for_system(void)
{
    return scrubber_new(&pulse_backend, g_new0(Pulse, 1));
}

struct AudioLoop *audio_loop_new_for_system(gint16 *pcm, gsize count, guint rate, double seconds,
                                            gboolean muted,
                                            void (*started)(gpointer user_data, gint64 heard_at),
                                            gpointer user_data)
{
    return audio_loop_new(&pulse_backend, g_new0(Pulse, 1), pcm, count, rate, seconds, muted,
                          started, user_data);
}
