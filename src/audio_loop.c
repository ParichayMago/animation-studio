#include "audio_loop.h"

#include <math.h>

struct AudioLoop {
    const ScrubBackend *backend;
    gpointer data;
    GThread *thread;

    gint16 *pcm;
    gsize count;
    guint rate;
    double seconds;
    AudioLoopStarted started;
    gpointer user_data;

    GMutex lock;
    gboolean muted;
    gboolean stop;
    gboolean failed;
};

static gboolean should_stop(AudioLoop *loop)
{
    g_mutex_lock(&loop->lock);
    gboolean stop = loop->stop;
    g_mutex_unlock(&loop->lock);
    return stop;
}

static gboolean is_muted(AudioLoop *loop)
{
    g_mutex_lock(&loop->lock);
    gboolean muted = loop->muted;
    g_mutex_unlock(&loop->lock);
    return muted;
}

static gpointer loop_thread(gpointer user_data)
{
    AudioLoop *loop = user_data;
    const ScrubBackend *backend = loop->backend;
    double length = loop->seconds * loop->rate;
    gsize chunk = MAX(loop->rate / 100, 1u); /* a hundredth of a second */
    gint16 *silence = g_new0(gint16, chunk);
    gboolean opened = backend->open(loop->data, loop->rate);
    gboolean announced = FALSE;
    gboolean ok = opened;

    for (guint64 round = 0; ok && !should_stop(loop); round++) {
        guint64 from = (guint64)floor((double)round * length + 1e-6);
        guint64 to = (guint64)floor((double)(round + 1) * length + 1e-6);
        gsize samples = MIN((gsize)(to - from), loop->count);

        for (gsize at = 0; at < samples; at += chunk) {
            gsize now = MIN(chunk, samples - at);
            gint64 before = g_get_monotonic_time();

            if (should_stop(loop)) {
                ok = FALSE;
                break;
            }
            if (!backend->write(loop->data, is_muted(loop) ? silence : loop->pcm + at, now)) {
                g_mutex_lock(&loop->lock);
                loop->failed = TRUE;
                g_mutex_unlock(&loop->lock);
                ok = FALSE;
                break;
            }
            if (!announced) {
                announced = TRUE;
                loop->started(loop->user_data,
                              before + (backend->latency != NULL ? backend->latency(loop->data) : 0));
            }
        }
    }
    if (!opened) {
        g_mutex_lock(&loop->lock);
        loop->failed = TRUE;
        g_mutex_unlock(&loop->lock);
    }
    if (!announced && !should_stop(loop))
        loop->started(loop->user_data, g_get_monotonic_time());
    if (opened) {
        if (should_stop(loop))
            backend->flush(loop->data);
        backend->close(loop->data);
    }
    g_free(silence);
    return NULL;
}

AudioLoop *audio_loop_new(const ScrubBackend *backend, gpointer data, gint16 *pcm, gsize count,
                          guint rate, double seconds, gboolean muted, AudioLoopStarted started,
                          gpointer user_data)
{
    AudioLoop *loop = g_new0(AudioLoop, 1);

    loop->backend = backend;
    loop->data = data;
    loop->pcm = pcm;
    loop->count = count;
    loop->rate = rate;
    loop->seconds = seconds;
    loop->muted = muted;
    loop->started = started;
    loop->user_data = user_data;
    g_mutex_init(&loop->lock);
    loop->thread = g_thread_new("audio-loop", loop_thread, loop);
    return loop;
}

void audio_loop_free(AudioLoop *loop)
{
    if (loop == NULL)
        return;
    g_mutex_lock(&loop->lock);
    loop->stop = TRUE;
    g_mutex_unlock(&loop->lock);
    g_thread_join(loop->thread);
    if (loop->backend->destroy != NULL)
        loop->backend->destroy(loop->data);
    g_mutex_clear(&loop->lock);
    g_free(loop->pcm);
    g_free(loop);
}

void audio_loop_set_muted(AudioLoop *loop, gboolean muted)
{
    g_mutex_lock(&loop->lock);
    loop->muted = muted;
    g_mutex_unlock(&loop->lock);
}

gboolean audio_loop_failed(AudioLoop *loop)
{
    g_mutex_lock(&loop->lock);
    gboolean failed = loop->failed;
    g_mutex_unlock(&loop->lock);
    return failed;
}
