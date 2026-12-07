#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include <unistd.h>

#include "sound.h"

typedef struct {
    guint format; /* 1 for integers, 3 for floating point, 0xFFFE for extensible (integers) */
    guint channels;
    guint rate;
    guint bits;
} Spec;

static void put16(GByteArray *out, guint value)
{
    guint8 bytes[2] = { value & 0xFF, (value >> 8) & 0xFF };

    g_byte_array_append(out, bytes, 2);
}

static void put32(GByteArray *out, guint32 value)
{
    put16(out, value & 0xFFFF);
    put16(out, value >> 16);
}

static void put_sample(GByteArray *out, const Spec *spec, double value)
{
    if (spec->format == 3) {
        if (spec->bits == 32) {
            float f = (float)value;
            guint32 bits;

            memcpy(&bits, &f, sizeof bits);
            put32(out, bits);
        } else {
            guint64 bits;

            memcpy(&bits, &value, sizeof bits);
            put32(out, (guint32)bits);
            put32(out, (guint32)(bits >> 32));
        }
        return;
    }
    switch (spec->bits) {
    case 8:
        g_byte_array_append(out, &(guint8){ (guint8)lround(128 + value * 127) }, 1);
        break;
    case 16:
        put16(out, (guint)(gint16)lround(value * 32767));
        break;
    case 24: {
        gint32 v = (gint32)lround(value * 8388607);

        put16(out, (guint)v & 0xFFFF);
        g_byte_array_append(out, &(guint8){ (guint8)((v >> 16) & 0xFF) }, 1);
        break;
    }
    default:
        put32(out, (guint32)(gint32)lround(value * 2147483647.0));
    }
}

/* A WAV file of the given interleaved samples, each from -1 to 1. */
static GByteArray *make_wav(const Spec *spec, const double *samples, guint count)
{
    GByteArray *out = g_byte_array_new();
    guint sample_bytes = spec->bits / 8;
    gboolean extensible = spec->format == 0xFFFE;
    guint fmt_size = extensible ? 40 : 16;
    guint data_size = count * sample_bytes;

    g_byte_array_append(out, (const guint8 *)"RIFF", 4);
    put32(out, 4 + 8 + fmt_size + 8 + data_size);
    g_byte_array_append(out, (const guint8 *)"WAVE", 4);
    g_byte_array_append(out, (const guint8 *)"fmt ", 4);
    put32(out, fmt_size);
    put16(out, spec->format);
    put16(out, spec->channels);
    put32(out, spec->rate);
    put32(out, spec->rate * spec->channels * sample_bytes);
    put16(out, spec->channels * sample_bytes);
    put16(out, spec->bits);
    if (extensible) {
        put16(out, 22);
        put16(out, spec->bits);
        put32(out, 4);
        put16(out, 1); /* the sample format: integers */
        for (guint i = 0; i < 7; i++)
            put16(out, 0x1234);
    }
    g_byte_array_append(out, (const guint8 *)"data", 4);
    put32(out, data_size);
    for (guint i = 0; i < count; i++)
        put_sample(out, spec, samples[i]);
    return out;
}

/* Mono, 1000 samples a second: a second of nothing, then a half second at a quarter of
 * full scale, then a half second at a half of it, then a second of nothing. */
static double *test_signal(guint *count)
{
    *count = 3000;
    double *samples = g_new0(double, *count);

    for (guint i = 1000; i < 1500; i++)
        samples[i] = i % 2 ? 0.25 : -0.25;
    for (guint i = 1500; i < 2000; i++)
        samples[i] = i % 2 ? 0.5 : -0.5;
    return samples;
}

static void check_test_signal(const Sound *sound, double tolerance)
{
    g_assert_cmpfloat_with_epsilon(sound_duration(sound), 3.0, 1e-9);
    g_assert_cmpfloat(sound_level(sound, 0, 0.9), ==, 0);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 1.0, 1.4), 0.5, tolerance);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 1.5, 1.9), 1.0, tolerance);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 0.5, 2.5), 1.0, tolerance);
    g_assert_cmpfloat(sound_level(sound, 2.1, 3.0), ==, 0);
}

static Sound *read_wav(const Spec *spec, const double *samples, guint count)
{
    GError *error = NULL;
    GByteArray *wav = make_wav(spec, samples, count);
    Sound *sound = sound_from_data(wav->data, wav->len, &error);

    g_assert_no_error(error);
    g_assert_nonnull(sound);
    g_byte_array_free(wav, TRUE);
    return sound;
}

static void test_how_loud_a_sound_is_at_each_moment(void)
{
    guint count;
    double *samples = test_signal(&count);
    Sound *sound = read_wav(&(Spec){ 1, 1, 1000, 16 }, samples, count);

    check_test_signal(sound, 0.01);
    /* Quiet is read against the loudest moment, not against full scale. */
    g_assert_cmpfloat(sound_level(sound, 1.2, 1.3), <, sound_level(sound, 1.7, 1.8));
    sound_free(sound);
    g_free(samples);
}

static void test_every_kind_of_sample_reads_the_same(void)
{
    guint count;
    double *samples = test_signal(&count);
    Spec specs[] = {
        { 1, 1, 1000, 8 },  { 1, 1, 1000, 16 },     { 1, 1, 1000, 24 },
        { 1, 1, 1000, 32 }, { 3, 1, 1000, 32 },     { 3, 1, 1000, 64 },
        { 0xFFFE, 1, 1000, 16 },
    };

    for (guint i = 0; i < G_N_ELEMENTS(specs); i++) {
        Sound *sound = read_wav(&specs[i], samples, count);

        check_test_signal(sound, specs[i].bits == 8 ? 0.05 : 0.01);
        sound_free(sound);
    }
    g_free(samples);
}

static void test_the_loudest_channel_counts(void)
{
    /* Stereo, 1000 frames a second, a tenth of a second long: only the right channel is
     * loud, in the second half. */
    double samples[200] = { 0 };

    for (guint i = 50; i < 100; i++)
        samples[i * 2 + 1] = 0.8;
    Sound *sound = read_wav(&(Spec){ 1, 2, 1000, 16 }, samples, 200);

    g_assert_cmpfloat_with_epsilon(sound_duration(sound), 0.1, 1e-9);
    g_assert_cmpfloat(sound_level(sound, 0, 0.04), ==, 0);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 0.05, 0.1), 1.0, 0.001);
    sound_free(sound);
}

static void test_a_sampling_rate_that_is_not_a_round_number(void)
{
    guint count = 44100 * 2;
    double *samples = g_new0(double, count);

    for (guint i = 44100; i < count; i++)
        samples[i] = i % 2 ? 0.4 : -0.4;
    Sound *sound = read_wav(&(Spec){ 1, 1, 44100, 16 }, samples, count);

    g_assert_cmpfloat_with_epsilon(sound_duration(sound), 2.0, 1e-9);
    g_assert_cmpfloat(sound_level(sound, 0, 0.99), ==, 0);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 1.0, 1.01), 1.0, 0.001);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 1.99, 2.5), 1.0, 0.001);
    sound_free(sound);
    g_free(samples);
}

static void test_outside_the_sound_is_silent(void)
{
    guint count;
    double *samples = test_signal(&count);
    Sound *sound = read_wav(&(Spec){ 1, 1, 1000, 16 }, samples, count);

    g_assert_cmpfloat(sound_level(sound, -5, -1), ==, 0);
    g_assert_cmpfloat(sound_level(sound, 3, 4), ==, 0);
    g_assert_cmpfloat(sound_level(sound, 10, 11), ==, 0);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, -1, 1.6), 1.0, 0.01);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 1.6, 9), 1.0, 0.01);
    /* An interval of no length is the moment it is at. */
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 1.7, 1.7), 1.0, 0.01);
    sound_free(sound);
    g_free(samples);
}

static void test_a_silent_recording_is_silent_everywhere(void)
{
    double samples[100] = { 0 };
    Sound *sound = read_wav(&(Spec){ 1, 1, 100, 16 }, samples, 100);

    g_assert_cmpfloat(sound_level(sound, 0, 1), ==, 0);
    sound_free(sound);
}

static void test_how_many_frames_a_sound_reaches_into(void)
{
    double samples[1010] = { 0 };
    Sound *half = read_wav(&(Spec){ 1, 1, 1000, 16 }, samples, 500);
    Sound *second = read_wav(&(Spec){ 1, 1, 1000, 16 }, samples, 1000);
    GByteArray *wav = make_wav(&(Spec){ 1, 1, 1000, 16 }, samples, 1010);
    Sound *over = sound_from_data(wav->data, wav->len, NULL);

    g_assert_cmpuint(sound_frame_count(half, 24), ==, 12);
    g_assert_cmpuint(sound_frame_count(second, 24), ==, 24);
    g_assert_cmpuint(sound_frame_count(over, 24), ==, 25);
    g_assert_cmpuint(sound_frame_count(second, 12), ==, 12);
    sound_free(half);
    sound_free(second);
    sound_free(over);
    g_byte_array_free(wav, TRUE);
}

static void test_a_file_cut_short_is_read_as_far_as_it_goes(void)
{
    double samples[1000];

    for (guint i = 0; i < 1000; i++)
        samples[i] = 0.5;
    GByteArray *wav = make_wav(&(Spec){ 1, 1, 1000, 16 }, samples, 1000);
    GError *error = NULL;

    /* Lose the last 600 bytes, so the file ends in the middle of a sample... */
    Sound *sound = sound_from_data(wav->data, wav->len - 601, &error);
    g_assert_no_error(error);
    g_assert_cmpfloat_with_epsilon(sound_duration(sound), 0.7, 0.002);
    sound_free(sound);

    /* ...and a recording whose header doesn't say how long it is (as when written to
     * a pipe) goes to the end of the file. */
    wav->data[40] = wav->data[41] = wav->data[42] = wav->data[43] = 0xFF;
    sound = sound_from_data(wav->data, wav->len, &error);
    g_assert_no_error(error);
    g_assert_cmpfloat_with_epsilon(sound_duration(sound), 1.0, 1e-9);
    sound_free(sound);
    g_byte_array_free(wav, TRUE);
}

static void test_other_chunks_are_stepped_over(void)
{
    double samples[100];

    for (guint i = 0; i < 100; i++)
        samples[i] = 0.5;
    GByteArray *plain = make_wav(&(Spec){ 1, 1, 100, 16 }, samples, 100);
    GByteArray *wav = g_byte_array_new();

    /* A chunk of odd length, which is followed by a byte of padding, between the
     * format and the sound, and another after the sound. */
    g_byte_array_append(wav, plain->data, 36);
    g_byte_array_append(wav, (const guint8 *)"LIST", 4);
    put32(wav, 3);
    g_byte_array_append(wav, (const guint8 *)"abc\0", 4);
    g_byte_array_append(wav, plain->data + 36, plain->len - 36);
    g_byte_array_append(wav, (const guint8 *)"junk", 4);
    put32(wav, 2);
    g_byte_array_append(wav, (const guint8 *)"zz", 2);

    GError *error = NULL;
    Sound *sound = sound_from_data(wav->data, wav->len, &error);

    g_assert_no_error(error);
    g_assert_cmpfloat_with_epsilon(sound_duration(sound), 1.0, 1e-9);
    g_assert_cmpfloat_with_epsilon(sound_level(sound, 0.5, 0.6), 1.0, 0.001);
    sound_free(sound);
    g_byte_array_free(wav, TRUE);
    g_byte_array_free(plain, TRUE);
}

static void expect_error(const guint8 *data, gsize length, SoundError code)
{
    GError *error = NULL;
    Sound *sound = sound_from_data(data, length, &error);

    g_assert_null(sound);
    g_assert_error(error, SOUND_ERROR, (int)code);
    g_assert_nonnull(error->message);
    g_error_free(error);
}

static void test_what_is_not_a_usable_wav_is_refused(void)
{
    double samples[100] = { 0 };
    GByteArray *wav;

    expect_error((const guint8 *)"", 0, SOUND_ERROR_INVALID);
    expect_error((const guint8 *)"RIFF", 4, SOUND_ERROR_INVALID);
    expect_error((const guint8 *)"ID3\x04 not a wav file at all", 26, SOUND_ERROR_INVALID);

    wav = make_wav(&(Spec){ 2, 1, 8000, 16 }, samples, 100); /* ADPCM */
    expect_error(wav->data, wav->len, SOUND_ERROR_UNSUPPORTED);
    g_byte_array_free(wav, TRUE);

    wav = make_wav(&(Spec){ 1, 1, 8000, 12 }, samples, 100);
    expect_error(wav->data, wav->len, SOUND_ERROR_UNSUPPORTED);
    g_byte_array_free(wav, TRUE);

    wav = make_wav(&(Spec){ 3, 1, 8000, 16 }, samples, 100);
    expect_error(wav->data, wav->len, SOUND_ERROR_UNSUPPORTED);
    g_byte_array_free(wav, TRUE);

    wav = make_wav(&(Spec){ 1, 0, 8000, 16 }, samples, 100);
    expect_error(wav->data, wav->len, SOUND_ERROR_INVALID);
    g_byte_array_free(wav, TRUE);

    wav = make_wav(&(Spec){ 1, 1, 0, 16 }, samples, 100);
    expect_error(wav->data, wav->len, SOUND_ERROR_INVALID);
    g_byte_array_free(wav, TRUE);

    /* Nothing in it. */
    wav = make_wav(&(Spec){ 1, 1, 8000, 16 }, samples, 0);
    expect_error(wav->data, wav->len, SOUND_ERROR_INVALID);
    g_byte_array_free(wav, TRUE);

    /* A format and no sound, and sound and no format. */
    wav = make_wav(&(Spec){ 1, 1, 8000, 16 }, samples, 100);
    expect_error(wav->data, 36, SOUND_ERROR_INVALID);
    memcpy(wav->data + 12, "fmx ", 4);
    expect_error(wav->data, wav->len, SOUND_ERROR_INVALID);
    g_byte_array_free(wav, TRUE);

    /* A format cut off short. */
    wav = make_wav(&(Spec){ 1, 1, 8000, 16 }, samples, 100);
    expect_error(wav->data, 28, SOUND_ERROR_INVALID);
    g_byte_array_free(wav, TRUE);
}

static void test_a_grain_is_the_piece_of_sound_to_listen_to(void)
{
    /* 1000 samples a second: nothing for a second, then 0.5, then nothing. */
    double samples[3000] = { 0 };

    for (guint i = 1000; i < 2000; i++)
        samples[i] = 0.5;
    Sound *sound = read_wav(&(Spec){ 1, 1, 1000, 16 }, samples, 3000);
    guint rate = 0;
    gsize count = 99;
    gint16 *grain = sound_grain(sound, 0.9, 0.2, &rate, &count);

    g_assert_cmpuint(rate, ==, 1000);
    g_assert_cmpuint(count, ==, 200);
    g_assert_cmpint(grain[0], ==, 0);
    g_assert_cmpint(grain[50], ==, 0);
    g_assert_cmpint(grain[150], ==, 16384);
    g_free(grain);

    /* Inside a loud part, the ends fade in and out (a few thousandths of a second) and the
     * middle is as it was. */
    grain = sound_grain(sound, 1.2, 0.1, &rate, &count);
    g_assert_cmpuint(count, ==, 100);
    g_assert_cmpint(grain[0], >, 0);
    g_assert_cmpint(grain[0], <, 16384 / 2);
    g_assert_cmpint(grain[1], >, grain[0]);
    g_assert_cmpint(grain[50], ==, 16384);
    g_assert_cmpint(grain[99], >, 0);
    g_assert_cmpint(grain[99], <, 16384 / 2);
    g_assert_cmpint(grain[98], >, grain[99]);
    g_free(grain);

    /* Cut short where the sound begins and ends. */
    grain = sound_grain(sound, -0.05, 0.1, &rate, &count);
    g_assert_cmpuint(count, ==, 50);
    g_free(grain);
    grain = sound_grain(sound, 2.95, 0.1, &rate, &count);
    g_assert_cmpuint(count, ==, 50);
    g_free(grain);
    grain = sound_grain(sound, 3.0, 0.1, &rate, &count);
    g_assert_null(grain);
    g_assert_cmpuint(count, ==, 0);
    g_assert_null(sound_grain(sound, -1, 0.5, &rate, &count));
    g_assert_null(sound_grain(sound, 1, 0, &rate, &count));
    sound_free(sound);
}

static void test_a_grain_mixes_the_channels(void)
{
    /* Stereo: one channel at +0.5 and the other at -0.5 cancel; both at 0.5 stay. */
    double samples[400];

    for (guint i = 0; i < 100; i++) {
        samples[i * 2] = 0.5;
        samples[i * 2 + 1] = -0.5;
    }
    for (guint i = 100; i < 200; i++)
        samples[i * 2] = samples[i * 2 + 1] = 0.5;
    Sound *sound = read_wav(&(Spec){ 1, 2, 1000, 16 }, samples, 400);
    guint rate;
    gsize count;
    gint16 *grain = sound_grain(sound, 0, 0.2, &rate, &count);

    g_assert_cmpuint(count, ==, 200);
    g_assert_cmpint(grain[50], ==, 0);
    g_assert_cmpint(grain[150], ==, 16384);
    g_free(grain);
    sound_free(sound);
}

static void test_a_loop_is_silent_before_and_after_the_sound(void)
{
    /* 1000 samples a second, a second of 0.5 beginning at 0.3 s in a recording of 1.3 s. */
    double samples[1300] = { 0 };

    for (guint i = 300; i < 1300; i++)
        samples[i] = 0.5;
    Sound *sound = read_wav(&(Spec){ 1, 1, 1000, 16 }, samples, 1300);
    guint rate = 0;
    gsize count = 0;

    /* From 0.1 s before the sound to 0.4 s in: 500 samples, 100 of lead-in. */
    gint16 *loop = sound_loop(sound, -0.1, 0.5, &rate, &count);
    g_assert_cmpuint(rate, ==, 1000);
    g_assert_cmpuint(count, ==, 500);
    for (guint i = 0; i < 100; i++)
        g_assert_cmpint(loop[i], ==, 0);
    g_assert_cmpint(loop[100], ==, 0); /* the recording's own first 0.3 s are quiet */
    g_assert_cmpint(loop[300], ==, 0);
    g_assert_cmpint(loop[450], ==, 16384);
    g_assert_cmpint(loop[0], ==, 0);
    g_free(loop);

    /* Over the end: 0.2 s of the loud part, then the sound ends and the rest is silent. */
    loop = sound_loop(sound, 1.1, 0.5, &rate, &count);
    g_assert_cmpuint(count, ==, 500);
    g_assert_cmpint(loop[100], ==, 16384);
    g_assert_cmpint(loop[199], ==, 16384); /* the last of the sound */
    g_assert_cmpint(loop[250], ==, 0);
    g_assert_cmpint(loop[499], ==, 0);
    g_free(loop);

    /* Wholly inside the loud part: the ends fade and the middle is as it was. */
    loop = sound_loop(sound, 0.5, 0.2, &rate, &count);
    g_assert_cmpuint(count, ==, 200);
    g_assert_cmpint(loop[0], >, 0);
    g_assert_cmpint(loop[0], <, 16384 / 2);
    g_assert_cmpint(loop[100], ==, 16384);
    g_assert_cmpint(loop[199], >, 0);
    g_assert_cmpint(loop[199], <, 16384 / 2);
    g_free(loop);

    /* A length that isn't a whole number of samples is rounded up. */
    loop = sound_loop(sound, 0.5, 0.0105, &rate, &count);
    g_assert_cmpuint(count, ==, 11);
    g_free(loop);
    loop = sound_loop(sound, 0.5, 0.2, &rate, &count);
    g_assert_cmpuint(count, ==, 200);
    g_free(loop);

    /* Wholly before or after the sound is a loop of silence, as long as asked. */
    loop = sound_loop(sound, -5, 0.2, &rate, &count);
    g_assert_cmpuint(count, ==, 200);
    for (guint i = 0; i < count; i++)
        g_assert_cmpint(loop[i], ==, 0);
    g_free(loop);

    g_assert_null(sound_loop(sound, 0, 0, &rate, &count));
    g_assert_cmpuint(count, ==, 0);
    g_assert_null(sound_loop(sound, 0, -1, &rate, &count));
    sound_free(sound);
}

static void test_a_sound_is_loaded_from_a_file(void)
{
    double samples[100];
    GError *error = NULL;

    for (guint i = 0; i < 100; i++)
        samples[i] = 0.5;
    GByteArray *wav = make_wav(&(Spec){ 1, 1, 100, 16 }, samples, 100);
    char *path = NULL;
    int fd = g_file_open_tmp("sound-test-XXXXXX.wav", &path, &error);

    g_assert_no_error(error);
    close(fd);
    g_assert_true(g_file_set_contents(path, (const char *)wav->data, (gssize)wav->len, &error));
    Sound *sound = sound_load(path, &error);
    g_assert_no_error(error);
    g_assert_cmpfloat_with_epsilon(sound_duration(sound), 1.0, 1e-9);
    sound_free(sound);

    g_assert_cmpint(g_unlink(path), ==, 0);
    g_assert_null(sound_load(path, &error));
    g_assert_error(error, G_FILE_ERROR, G_FILE_ERROR_NOENT);
    g_error_free(error);
    g_free(path);
    g_byte_array_free(wav, TRUE);
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/sound/levels", test_how_loud_a_sound_is_at_each_moment);
    g_test_add_func("/sound/sample-kinds", test_every_kind_of_sample_reads_the_same);
    g_test_add_func("/sound/channels", test_the_loudest_channel_counts);
    g_test_add_func("/sound/rates", test_a_sampling_rate_that_is_not_a_round_number);
    g_test_add_func("/sound/outside", test_outside_the_sound_is_silent);
    g_test_add_func("/sound/silent", test_a_silent_recording_is_silent_everywhere);
    g_test_add_func("/sound/frames", test_how_many_frames_a_sound_reaches_into);
    g_test_add_func("/sound/cut-short", test_a_file_cut_short_is_read_as_far_as_it_goes);
    g_test_add_func("/sound/chunks", test_other_chunks_are_stepped_over);
    g_test_add_func("/sound/refused", test_what_is_not_a_usable_wav_is_refused);
    g_test_add_func("/sound/grain", test_a_grain_is_the_piece_of_sound_to_listen_to);
    g_test_add_func("/sound/grain-channels", test_a_grain_mixes_the_channels);
    g_test_add_func("/sound/loop", test_a_loop_is_silent_before_and_after_the_sound);
    g_test_add_func("/sound/file", test_a_sound_is_loaded_from_a_file);
    return g_test_run();
}
