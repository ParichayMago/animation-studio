#include <string.h>

#include "scrub.h"

/* A stand-in for the sound card that writes only as fast as the test allows, and
 * records what it was asked to do. */
typedef struct {
    GMutex lock;
    GCond cond;
    gint permits;       /* writes that may go ahead; negative for as many as you like */
    GArray *written;    /* of gint16: everything written, in order */
    GString *events;    /* "o<rate> " for opens, "f" for flushes, "c" for closes */
    gboolean open_fails;
    guint writes;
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
    while (fake->permits == 0)
        g_cond_wait(&fake->cond, &fake->lock);
    if (fake->permits > 0)
        fake->permits--;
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

static const ScrubBackend fake_backend = { fake_open, fake_write, fake_flush, fake_close, NULL, NULL };

static Fake *fake_new(gint permits)
{
    Fake *fake = g_new0(Fake, 1);

    g_mutex_init(&fake->lock);
    g_cond_init(&fake->cond);
    fake->permits = permits;
    fake->written = g_array_new(FALSE, FALSE, sizeof(gint16));
    fake->events = g_string_new(NULL);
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

static void fake_allow(Fake *fake, gint permits)
{
    g_mutex_lock(&fake->lock);
    fake->permits = permits;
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

/* count samples that are all value. */
static gint16 *level_samples(gsize count, gint16 value)
{
    gint16 *samples = g_new(gint16, count);

    for (gsize i = 0; i < count; i++)
        samples[i] = value;
    return samples;
}

static void expect_written(Fake *fake, gsize first_count, gint16 first, gsize second_count,
                           gint16 second)
{
    g_assert_cmpuint(fake->written->len, ==, first_count + second_count);
    for (gsize i = 0; i < first_count; i++)
        g_assert_cmpint(g_array_index(fake->written, gint16, i), ==, first);
    for (gsize i = 0; i < second_count; i++)
        g_assert_cmpint(g_array_index(fake->written, gint16, first_count + i), ==, second);
}

static void test_a_grain_is_played_whole(void)
{
    Fake *fake = fake_new(-1);
    Scrubber *scrubber = scrubber_new(&fake_backend, fake);
    gint16 *grain = level_samples(250, 7);

    scrubber_play(scrubber, grain, 250, 1000);
    scrubber_wait_idle(scrubber);
    expect_written(fake, 250, 7, 0, 0);
    g_assert_cmpstr(fake->events->str, ==, "o1000 "); /* nothing thrown away */
    g_assert_false(scrubber_failed(scrubber));

    /* The stream is kept for the next grain at the same rate. */
    scrubber_play(scrubber, grain, 250, 1000);
    scrubber_wait_idle(scrubber);
    g_assert_cmpuint(fake->written->len, ==, 500);
    g_assert_cmpstr(fake->events->str, ==, "o1000 ");

    scrubber_free(scrubber);
    g_assert_cmpstr(fake->events->str, ==, "o1000 c ");
    g_free(grain);
    fake_free(fake);
}

static void test_a_new_grain_waits_until_the_old_one_has_been_heard_a_while(void)
{
    /* At 1000 samples a second the grain is written 10 at a time, and a grain is heard
     * for 30 samples before another may cut it off. */
    for (gint heard = 1; heard <= 2; heard++) {
        Fake *fake = fake_new(heard);
        Scrubber *scrubber = scrubber_new(&fake_backend, fake);
        gint16 *first = level_samples(200, 1);
        gint16 *second = level_samples(100, 2);

        scrubber_play(scrubber, first, 200, 1000);
        fake_wait_for_writes(fake, (guint)heard);
        scrubber_play(scrubber, second, 100, 1000);
        fake_allow(fake, -1);
        scrubber_wait_idle(scrubber);

        expect_written(fake, 30, 1, 100, 2);
        g_assert_cmpstr(fake->events->str, ==, "o1000 f ");
        scrubber_free(scrubber);
        g_free(first);
        g_free(second);
        fake_free(fake);
    }
}

static void test_a_grain_asked_for_after_that_cuts_the_old_one_off_at_once(void)
{
    Fake *fake = fake_new(5);
    Scrubber *scrubber = scrubber_new(&fake_backend, fake);
    gint16 *first = level_samples(200, 1);
    gint16 *second = level_samples(100, 2);

    scrubber_play(scrubber, first, 200, 1000);
    fake_wait_for_writes(fake, 5);
    scrubber_play(scrubber, second, 100, 1000);
    fake_allow(fake, -1);
    scrubber_wait_idle(scrubber);

    /* Written up to the next ten after being asked for, and no more. */
    g_assert_cmpuint(fake->written->len, >=, 50 + 100);
    g_assert_cmpuint(fake->written->len, <=, 60 + 100);
    g_assert_cmpint(g_array_index(fake->written, gint16, 0), ==, 1);
    g_assert_cmpint(g_array_index(fake->written, gint16, fake->written->len - 1), ==, 2);
    g_assert_cmpstr(fake->events->str, ==, "o1000 f ");
    scrubber_free(scrubber);
    g_free(first);
    g_free(second);
    fake_free(fake);
}

static void test_only_the_latest_of_the_grains_asked_for_in_the_meantime_is_played(void)
{
    Fake *fake = fake_new(1);
    Scrubber *scrubber = scrubber_new(&fake_backend, fake);
    gint16 *first = level_samples(200, 1);
    gint16 *second = level_samples(100, 2);
    gint16 *third = level_samples(60, 3);
    gint16 *fourth = level_samples(40, 4);

    scrubber_play(scrubber, first, 200, 1000);
    fake_wait_for_writes(fake, 1);
    scrubber_play(scrubber, second, 100, 1000);
    scrubber_play(scrubber, third, 60, 1000);
    scrubber_play(scrubber, fourth, 40, 1000);
    fake_allow(fake, -1);
    scrubber_wait_idle(scrubber);

    expect_written(fake, 30, 1, 40, 4);
    scrubber_free(scrubber);
    g_free(first);
    g_free(second);
    g_free(third);
    g_free(fourth);
    fake_free(fake);
}

static void test_a_different_sampling_rate_opens_the_stream_again(void)
{
    Fake *fake = fake_new(-1);
    Scrubber *scrubber = scrubber_new(&fake_backend, fake);
    gint16 *grain = level_samples(50, 1);

    scrubber_play(scrubber, grain, 50, 1000);
    scrubber_wait_idle(scrubber);
    scrubber_play(scrubber, grain, 50, 8000);
    scrubber_wait_idle(scrubber);
    g_assert_cmpstr(fake->events->str, ==, "o1000 c o8000 ");
    scrubber_free(scrubber);
    g_free(grain);
    fake_free(fake);
}

static void test_a_stream_that_will_not_open_is_reported_and_tried_again(void)
{
    Fake *fake = fake_new(-1);
    Scrubber *scrubber = scrubber_new(&fake_backend, fake);
    gint16 *grain = level_samples(50, 1);

    fake->open_fails = TRUE;
    scrubber_play(scrubber, grain, 50, 1000);
    scrubber_wait_idle(scrubber);
    g_assert_true(scrubber_failed(scrubber));
    g_assert_cmpuint(fake->written->len, ==, 0);

    fake->open_fails = FALSE;
    scrubber_play(scrubber, grain, 50, 1000);
    scrubber_wait_idle(scrubber);
    g_assert_false(scrubber_failed(scrubber));
    g_assert_cmpuint(fake->written->len, ==, 50);
    g_assert_cmpstr(fake->events->str, ==, "o1000 o1000 ");
    scrubber_free(scrubber);
    g_free(grain);
    fake_free(fake);
}

static void test_nothing_to_play_and_freeing_with_a_grain_waiting(void)
{
    Fake *fake = fake_new(0); /* the stream never takes anything */
    Scrubber *scrubber = scrubber_new(&fake_backend, fake);
    gint16 grain[10] = { 0 };

    scrubber_play(scrubber, grain, 0, 1000);
    scrubber_play(scrubber, grain, 10, 0);
    scrubber_wait_idle(scrubber);
    g_assert_cmpstr(fake->events->str, ==, "");

    /* Freeing it with a grain stuck in a write and another waiting behind it doesn't hang. */
    scrubber_play(scrubber, grain, 10, 1000);
    fake_wait_for_writes(fake, 0);
    g_usleep(20000);
    scrubber_play(scrubber, grain, 10, 1000);
    fake_allow(fake, -1);
    scrubber_free(scrubber);
    g_assert_cmpuint(fake->written->len, <=, 20);
    fake_free(fake);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/scrub/whole", test_a_grain_is_played_whole);
    g_test_add_func("/scrub/waits", test_a_new_grain_waits_until_the_old_one_has_been_heard_a_while);
    g_test_add_func("/scrub/cuts-off", test_a_grain_asked_for_after_that_cuts_the_old_one_off_at_once);
    g_test_add_func("/scrub/latest", test_only_the_latest_of_the_grains_asked_for_in_the_meantime_is_played);
    g_test_add_func("/scrub/rate", test_a_different_sampling_rate_opens_the_stream_again);
    g_test_add_func("/scrub/failure", test_a_stream_that_will_not_open_is_reported_and_tried_again);
    g_test_add_func("/scrub/free", test_nothing_to_play_and_freeing_with_a_grain_waiting);
    return g_test_run();
}
