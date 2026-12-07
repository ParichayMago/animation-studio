#include "scrub.h"

#include <string.h>

typedef struct {
    gint16 *samples;
    gsize count;
    guint rate;
} Grain;

struct Scrubber {
    const ScrubBackend *backend;
    gpointer data;
    GThread *thread;

    GMutex lock;
    GCond cond;
    Grain pending; /* samples NULL if none */
    gboolean busy; /* the thread has taken a grain and is not yet done with it */
    gboolean quit;
    gboolean failed;

    /* Used only by the thread. */
    guint open_rate; /* 0 while no stream is open */
};

static void grain_clear(Grain *grain)
{
    g_free(grain->samples);
    *grain = (Grain){ 0 };
}

static void play_grain(Scrubber *scrubber, const Grain *grain)
{
    const ScrubBackend *backend = scrubber->backend;
    gsize chunk = MAX(grain->rate / 100, 1u); /* a hundredth of a second */
    gsize minimum = (gsize)(SCRUB_MIN_PLAY_SECONDS * grain->rate);
    gboolean ok = TRUE;

    if (scrubber->open_rate != grain->rate) {
        if (scrubber->open_rate != 0)
            backend->close(scrubber->data);
        scrubber->open_rate = 0;
        ok = backend->open(scrubber->data, grain->rate);
        if (ok)
            scrubber->open_rate = grain->rate;
    }
    for (gsize played = 0; ok && played < grain->count;) {
        gsize now = MIN(chunk, grain->count - played);

        ok = backend->write(scrubber->data, grain->samples + played, now);
        played += now;
        if (!ok)
            break;
        g_mutex_lock(&scrubber->lock);
        gboolean replaced = scrubber->pending.samples != NULL && played >= minimum;
        g_mutex_unlock(&scrubber->lock);
        if (replaced) {
            backend->flush(scrubber->data);
            break;
        }
    }
    g_mutex_lock(&scrubber->lock);
    scrubber->failed = !ok;
    g_mutex_unlock(&scrubber->lock);
}

static gpointer scrubber_thread(gpointer user_data)
{
    Scrubber *scrubber = user_data;

    g_mutex_lock(&scrubber->lock);
    for (;;) {
        while (scrubber->pending.samples == NULL && !scrubber->quit)
            g_cond_wait(&scrubber->cond, &scrubber->lock);
        if (scrubber->quit)
            break;

        Grain grain = scrubber->pending;

        scrubber->pending = (Grain){ 0 };
        scrubber->busy = TRUE;
        g_mutex_unlock(&scrubber->lock);
        play_grain(scrubber, &grain);
        grain_clear(&grain);
        g_mutex_lock(&scrubber->lock);
        scrubber->busy = FALSE;
        g_cond_broadcast(&scrubber->cond);
    }
    g_mutex_unlock(&scrubber->lock);
    if (scrubber->open_rate != 0)
        scrubber->backend->close(scrubber->data);
    return NULL;
}

Scrubber *scrubber_new(const ScrubBackend *backend, gpointer data)
{
    Scrubber *scrubber = g_new0(Scrubber, 1);

    scrubber->backend = backend;
    scrubber->data = data;
    g_mutex_init(&scrubber->lock);
    g_cond_init(&scrubber->cond);
    scrubber->thread = g_thread_new("scrubber", scrubber_thread, scrubber);
    return scrubber;
}

void scrubber_free(Scrubber *scrubber)
{
    if (scrubber == NULL)
        return;
    g_mutex_lock(&scrubber->lock);
    scrubber->quit = TRUE;
    g_cond_broadcast(&scrubber->cond);
    g_mutex_unlock(&scrubber->lock);
    g_thread_join(scrubber->thread);
    if (scrubber->backend->destroy != NULL)
        scrubber->backend->destroy(scrubber->data);
    grain_clear(&scrubber->pending);
    g_mutex_clear(&scrubber->lock);
    g_cond_clear(&scrubber->cond);
    g_free(scrubber);
}

void scrubber_play(Scrubber *scrubber, const gint16 *samples, gsize count, guint rate)
{
    if (count == 0 || rate == 0)
        return;
    gint16 *copy = g_new(gint16, count);

    memcpy(copy, samples, count * sizeof *copy);
    g_mutex_lock(&scrubber->lock);
    grain_clear(&scrubber->pending);
    scrubber->pending = (Grain){ copy, count, rate };
    g_cond_broadcast(&scrubber->cond);
    g_mutex_unlock(&scrubber->lock);
}

gboolean scrubber_failed(Scrubber *scrubber)
{
    g_mutex_lock(&scrubber->lock);
    gboolean failed = scrubber->failed;
    g_mutex_unlock(&scrubber->lock);
    return failed;
}

void scrubber_wait_idle(Scrubber *scrubber)
{
    g_mutex_lock(&scrubber->lock);
    while (scrubber->pending.samples != NULL || scrubber->busy)
        g_cond_wait(&scrubber->cond, &scrubber->lock);
    g_mutex_unlock(&scrubber->lock);
}
