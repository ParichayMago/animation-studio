#include <math.h>
#include <string.h>

#include "audio_loop.h"

typedef struct {
    GMutex lock;
    GCond cond;
    GArray *written;  /* of gint16 */
    guint writes;
    guint max_writes; /* the stream takes no more than this many writes, blocking on the next */
    GString *events;
    gboolean open_fails;
    gboolean write_fails;
    gboolean eventually; /* a write held up for want of room goes through after a while */
    gint64 latency;

    guint started_calls;
    gint64 heard_at;
} Fake;

static gboolean fake_open(gpointer data, guint rate)
{
    Fake *fake = data;

    g_mutex_lock(&fake->lock);
    g_string_append_printf(fake->events, "o%u ", rate);
    gboolean ok = !fake->open_fails;
    g_mutex_unlock(&fake->lock);
    return ok;
}

static gboolean fake_write(gpointer data, const gint16 *samples, gsize count)
{
    Fake *fake = data;

    g_mutex_lock(&fake->lock);
    gint64 give_up = g_get_monotonic_time() + 200000;

    while (fake->writes >= fake->max_writes && !fake->write_fails) {
        if (fake->eventually) {
            if (!g_cond_wait_until(&fake->cond, &fake->lock, give_up))
                break;
        } else {
            g_cond_wait(&fake->cond, &fake->lock);
        }
    }
    if (fake->write_fails) {
        g_mutex_unlock(&fake->lock);
        return FALSE;
    }
    g_array_append_vals(fake->written, samples, (guint)count);
    fake->writes++;
    g_cond_broadcast(&fake->cond);
    g_mutex_unlock(&fake->lock);
    return TRUE;
}

static void fake_flush(gpointer data)
{
    Fake *fake = data;

    g_mutex_lock(&fake->lock);
    g_string_append(fake->events, "f ");
    g_mutex_unlock(&fake->lock);
}

static void fake_close(gpointer data)
{
    Fake *fake = data;

    g_mutex_lock(&fake->lock);
    g_string_append(fake->events, "c ");
    g_mutex_unlock(&fake->lock);
}

static gint64 fake_latency(gpointer data)
{
    return ((Fake *)data)->latency;
}

static const ScrubBackend fake_backend = { fake_open, fake_write, fake_flush, fake_close,
                                           fake_latency, NULL };

static void fake_started(gpointer data, gint64 heard_at)
{
    Fake *fake = data;

    g_mutex_lock(&fake->lock);
    fake->started_calls++;
    fake->heard_at = heard_at;
    g_cond_broadcast(&fake->cond);
    g_mutex_unlock(&fake->lock);
}

static Fake *fake_new(guint max_writes)
{
    Fake *fake = g_new0(Fake, 1);

    g_mutex_init(&fake->lock);
    g_cond_init(&fake->cond);
    fake->written = g_array_new(FALSE, FALSE, sizeof(gint16));
    fake->events = g_string_new(NULL);
    fake->max_writes = max_writes;
    return fake;
}

static void fake_free(Fake *fake)
{
    g_array_free(fake->written, TRUE);
    g_string_free(fake->events, TRUE);
    g_mutex_clear(&fake->lock);
    g_cond_clear(&fake->cond);
    g_free(fake);
}

static void fake_allow(Fake *fake, guint max_writes)
{
    g_mutex_lock(&fake->lock);
    fake->max_writes = max_writes;
    g_cond_broadcast(&fake->cond);
    g_mutex_unlock(&fake->lock);
}

static void fake_wait_for_writes(Fake *fake, guint writes)
{
    g_mutex_lock(&fake->lock);
    while (fake->writes < writes)
        g_cond_wait(&fake->cond, &fake->lock);
    g_mutex_unlock(&fake->lock);
}

static void fake_wait_for_start(Fake *fake)
{
    g_mutex_lock(&fake->lock);
    while (fake->started_calls == 0)
        g_cond_wait(&fake->cond, &fake->lock);
    g_mutex_unlock(&fake->lock);
}

/* 1, 2, 3 ... count. */
static gint16 *ramp(gsize count)
{
    gint16 *pcm = g_new(gint16, count);

    for (gsize i = 0; i < count; i++)
        pcm[i] = (gint16)(i + 1);
    return pcm;
}

/* The sound the loop should have written: round after round, each a ramp from 1 as long as
 * the whole samples that keep the average length at length. */
static gint16 expected_at(double length, guint64 position)
{
    guint64 from = 0;

    for (guint64 round = 0;; round++) {
        guint64 to = (guint64)floor((double)(round + 1) * length + 1e-6);

        if (position < to)
            return (gint16)(position - from + 1);
        from = to;
    }
}

static void test_the_loop_goes_round_and_round_without_drifting(void)
{
    /* 1000 samples a second, a loop of 10.5 samples: rounds of 10 and 11. Written 10 at a
     * time, so a round of 11 takes two writes. */
    Fake *fake = fake_new(20);
    AudioLoop *loop = audio_loop_new(&fake_backend, fake, ramp(11), 11, 1000, 0.0105, FALSE,
                                     fake_started, fake);

    fake_wait_for_writes(fake, 20);
    fake_allow(fake, G_MAXUINT);
    fake_wait_for_writes(fake, 21);
    audio_loop_free(loop);

    g_assert_cmpuint(fake->written->len, >=, 100);
    for (guint i = 0; i < fake->written->len; i++)
        g_assert_cmpint(g_array_index(fake->written, gint16, i), ==, expected_at(10.5, i));
    fake_free(fake);
}

static void test_it_says_when_the_sound_is_heard(void)
{
    Fake *fake = fake_new(1);
    gint64 before = g_get_monotonic_time();

    fake->latency = 70000;
    AudioLoop *loop = audio_loop_new(&fake_backend, fake, ramp(100), 100, 1000, 0.1, FALSE,
                                     fake_started, fake);

    fake_wait_for_start(fake);
    gint64 after = g_get_monotonic_time();

    /* The first sample is heard a latency after it was written. */
    g_assert_cmpint(fake->heard_at, >=, before + 70000);
    g_assert_cmpint(fake->heard_at, <=, after + 70000);
    g_assert_cmpuint(fake->started_calls, ==, 1);
    fake_allow(fake, G_MAXUINT);
    fake_wait_for_writes(fake, 30);
    audio_loop_free(loop);
    g_assert_cmpuint(fake->started_calls, ==, 1); /* once only, not every time round */
    g_assert_cmpstr(fake->events->str, ==, "o1000 f c ");
    fake_free(fake);
}

static void test_stopping_throws_away_what_is_not_heard_and_closes(void)
{
    Fake *fake = fake_new(3);
    fake->eventually = TRUE;
    AudioLoop *loop = audio_loop_new(&fake_backend, fake, ramp(500), 500, 1000, 0.5, FALSE,
                                     fake_started, fake);

    fake_wait_for_writes(fake, 3);
    fake_wait_for_start(fake);
    /* The thread is held up in its fourth write, and goes on only as the stream takes the
     * sound, a write every 30 ms. */
    audio_loop_free(loop);
    g_assert_cmpuint(fake->writes, <=, 4);
    g_assert_cmpstr(fake->events->str, ==, "o1000 f c ");
    fake_free(fake);
}

static void test_a_stream_that_will_not_open_still_lets_the_frames_play(void)
{
    Fake *fake = fake_new(G_MAXUINT);
    gint64 before = g_get_monotonic_time();

    fake->open_fails = TRUE;
    AudioLoop *loop = audio_loop_new(&fake_backend, fake, ramp(100), 100, 1000, 0.1, FALSE,
                                     fake_started, fake);

    fake_wait_for_start(fake);
    g_assert_cmpint(fake->heard_at, >=, before);
    g_assert_cmpuint(fake->written->len, ==, 0);
    audio_loop_free(loop);
    g_assert_cmpuint(fake->started_calls, ==, 1);
    g_assert_cmpstr(fake->events->str, ==, "o1000 "); /* nothing to close */
    fake_free(fake);
}

static void test_a_stream_that_stops_taking_sound_is_reported(void)
{
    Fake *fake = fake_new(G_MAXUINT);
    AudioLoop *loop;

    fake->write_fails = TRUE;
    loop = audio_loop_new(&fake_backend, fake, ramp(100), 100, 1000, 0.1, FALSE, fake_started, fake);
    fake_wait_for_start(fake); /* the frames go ahead anyway */
    g_usleep(20000);
    g_assert_true(audio_loop_failed(loop));
    audio_loop_free(loop);
    g_assert_cmpuint(fake->started_calls, ==, 1);
    fake_free(fake);
}

static void test_freeing_before_the_sound_has_started_says_nothing(void)
{
    Fake *fake = fake_new(0); /* the first write never completes */
    AudioLoop *loop = audio_loop_new(&fake_backend, fake, ramp(100), 100, 1000, 0.1, FALSE,
                                     fake_started, fake);

    g_usleep(20000);
    fake_allow(fake, 0);
    g_mutex_lock(&fake->lock);
    fake->write_fails = TRUE; /* lets the blocked write return, as a closing stream does */
    g_cond_broadcast(&fake->cond);
    g_mutex_unlock(&fake->lock);
    audio_loop_free(loop);
    /* Said at most once, and not at all if the loop was freed before the thread gave up on
     * the stream. */
    g_assert_cmpuint(fake->started_calls, <=, 1);
    fake_free(fake);
}

static void test_muting_writes_silence_in_its_place_and_keeps_the_loop_in_step(void)
{
    /* A loop of 10 samples at 1000 a second, written 10 at a time: each write is one time
     * round, 1 to 10. */
    Fake *fake = fake_new(4);
    fake->eventually = TRUE;
    AudioLoop *loop = audio_loop_new(&fake_backend, fake, ramp(10), 10, 1000, 0.01, FALSE,
                                     fake_started, fake);

    fake_wait_for_writes(fake, 4);
    audio_loop_set_muted(loop, TRUE);
    fake_allow(fake, 12);
    fake_wait_for_writes(fake, 12);
    audio_loop_set_muted(loop, FALSE);
    fake_allow(fake, 24);
    fake_wait_for_writes(fake, 24);
    audio_loop_free(loop);

    g_assert_cmpuint(fake->written->len, >=, 240);
    for (guint write = 0; write < 24; write++) {
        gboolean silent = write >= 5 && write < 12;
        gboolean sound = write < 4 || write >= 13;

        /* The writes either side of a change may go either way, as the thread was already
         * on them; the rest are as set, and none is part sound and part silence. */
        for (guint i = 0; i < 10; i++) {
            gint16 sample = g_array_index(fake->written, gint16, write * 10 + i);

            g_assert_true(sample == 0 || sample == (gint16)(i + 1));
            if (silent)
                g_assert_cmpint(sample, ==, 0);
            if (sound)
                g_assert_cmpint(sample, ==, (gint16)(i + 1));
        }
    }
    g_assert_cmpuint(fake->started_calls, ==, 1); /* muting doesn't start it over */
    g_assert_cmpstr(fake->events->str, ==, "o1000 f c ");
    fake_free(fake);
}

static void test_a_loop_can_begin_muted_and_be_unmuted(void)
{
    Fake *fake = fake_new(3);
    fake->eventually = TRUE;
    AudioLoop *loop = audio_loop_new(&fake_backend, fake, ramp(10), 10, 1000, 0.01, TRUE,
                                     fake_started, fake);

    fake_wait_for_writes(fake, 3);
    fake_wait_for_start(fake); /* the frames start as they would with sound */
    for (guint i = 0; i < 30; i++)
        g_assert_cmpint(g_array_index(fake->written, gint16, i), ==, 0);
    audio_loop_set_muted(loop, FALSE);
    fake_allow(fake, 12);
    fake_wait_for_writes(fake, 12);
    audio_loop_free(loop);
    g_assert_cmpint(g_array_index(fake->written, gint16, 119), ==, 10);
    g_assert_cmpint(g_array_index(fake->written, gint16, 110), ==, 1);
    fake_free(fake);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/audio-loop/rounds", test_the_loop_goes_round_and_round_without_drifting);
    g_test_add_func("/audio-loop/heard-at", test_it_says_when_the_sound_is_heard);
    g_test_add_func("/audio-loop/stop", test_stopping_throws_away_what_is_not_heard_and_closes);
    g_test_add_func("/audio-loop/mute", test_muting_writes_silence_in_its_place_and_keeps_the_loop_in_step);
    g_test_add_func("/audio-loop/begin-muted", test_a_loop_can_begin_muted_and_be_unmuted);
    g_test_add_func("/audio-loop/open-fails", test_a_stream_that_will_not_open_still_lets_the_frames_play);
    g_test_add_func("/audio-loop/write-fails", test_a_stream_that_stops_taking_sound_is_reported);
    g_test_add_func("/audio-loop/free-early", test_freeing_before_the_sound_has_started_says_nothing);
    return g_test_run();
}
