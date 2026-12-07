#include "sound.h"

#include <math.h>
#include <string.h>

/* The sound is kept as its loudest sample in each of this many slices a second. */
#define BLOCKS_PER_SECOND 480

struct Sound {
    guint rate;      /* samples a second */
    guint64 samples; /* in each channel */
    float *blocks;   /* the loudest sample of any channel in each slice, as 0 to 1 or more */
    guint64 block_count;
    float peak;      /* the largest of blocks, above 0 */
    gint16 *pcm;     /* every sample, the channels mixed to one, for listening to */
};

GQuark sound_error_quark(void)
{
    return g_quark_from_static_string("sound-error-quark");
}

enum {
    FORMAT_PCM = 1,
    FORMAT_FLOAT = 3,
    FORMAT_EXTENSIBLE = 0xFFFE,
};

typedef struct {
    guint format;
    guint channels;
    guint rate;
    guint bits;
} Format;

static guint read_u16(const guint8 *p)
{
    return (guint)p[0] | (guint)p[1] << 8;
}

static guint32 read_u32(const guint8 *p)
{
    return (guint32)p[0] | (guint32)p[1] << 8 | (guint32)p[2] << 16 | (guint32)p[3] << 24;
}

static gboolean invalid(GError **error, const char *message)
{
    g_set_error_literal(error, SOUND_ERROR, SOUND_ERROR_INVALID, message);
    return FALSE;
}

/* One sample, from -1 to 1 (floating point files may go beyond). */
static double sample_value(const Format *format, const guint8 *p)
{
    switch (format->bits) {
    case 8:
        return ((int)p[0] - 128) / 128.0;
    case 16:
        return (gint16)read_u16(p) / 32768.0;
    case 24: {
        gint32 value = (gint32)((guint32)p[0] << 8 | (guint32)p[1] << 16 | (guint32)p[2] << 24);

        return value / 2147483648.0;
    }
    default:
        break;
    }
    if (format->format == FORMAT_FLOAT) {
        double value;

        if (format->bits == 32) {
            guint32 bits = read_u32(p);
            float f;

            memcpy(&f, &bits, sizeof f);
            value = f;
        } else {
            guint64 bits = (guint64)read_u32(p) | (guint64)read_u32(p + 4) << 32;

            memcpy(&value, &bits, sizeof value);
        }
        return isfinite(value) ? value : 0;
    }
    return (gint32)read_u32(p) / 2147483648.0;
}

static gboolean check_format(Format *format, const guint8 *chunk, gsize size, GError **error)
{
    if (size < 16)
        return invalid(error, "This WAV file\u2019s format is damaged.");
    format->format = read_u16(chunk);
    format->channels = read_u16(chunk + 2);
    format->rate = read_u32(chunk + 4);
    format->bits = read_u16(chunk + 14);
    if (format->format == FORMAT_EXTENSIBLE && size >= 26)
        format->format = read_u16(chunk + 24);
    if (format->format != FORMAT_PCM && format->format != FORMAT_FLOAT) {
        g_set_error_literal(error, SOUND_ERROR, SOUND_ERROR_UNSUPPORTED,
                            "Only uncompressed WAV files can be used.");
        return FALSE;
    }
    if (format->channels == 0 || format->rate == 0)
        return invalid(error, "This WAV file\u2019s format is damaged.");
    if (format->format == FORMAT_PCM ? (format->bits != 8 && format->bits != 16 &&
                                         format->bits != 24 && format->bits != 32)
                                     : (format->bits != 32 && format->bits != 64)) {
        g_set_error(error, SOUND_ERROR, SOUND_ERROR_UNSUPPORTED,
                    "WAV files with %u bits to a sample can\u2019t be used.", format->bits);
        return FALSE;
    }
    return TRUE;
}

Sound *sound_from_data(const guint8 *data, gsize length, GError **error)
{
    Format format = { 0 };
    gboolean have_format = FALSE;
    const guint8 *audio = NULL;
    gsize audio_size = 0;
    gsize at = 12;

    if (length < 12 || memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) {
        invalid(error, "This is not a WAV file.");
        return NULL;
    }
    while (at + 8 <= length && !(have_format && audio != NULL)) {
        const guint8 *chunk = data + at + 8;
        gsize size = read_u32(data + at + 4);
        gsize room = length - (at + 8);
        gboolean cut_short = size > room;

        if (cut_short)
            size = room;
        if (memcmp(data + at, "fmt ", 4) == 0 && !have_format) {
            if (!check_format(&format, chunk, size, error))
                return NULL;
            have_format = TRUE;
        } else if (memcmp(data + at, "data", 4) == 0 && audio == NULL) {
            audio = chunk;
            audio_size = size;
        }
        if (cut_short)
            break;
        at += 8 + size + (size & 1);
    }
    if (!have_format || audio == NULL) {
        invalid(error, "This WAV file has no sound in it.");
        return NULL;
    }

    gsize sample_size = format.bits / 8;
    gsize frame_size = sample_size * format.channels;
    guint64 samples = audio_size / frame_size;

    if (samples == 0) {
        invalid(error, "This WAV file has no sound in it.");
        return NULL;
    }

    Sound *sound = g_new0(Sound, 1);

    sound->rate = format.rate;
    sound->samples = samples;
    sound->block_count = (samples * BLOCKS_PER_SECOND + format.rate - 1) / format.rate;
    sound->blocks = g_new0(float, sound->block_count);
    sound->pcm = g_new(gint16, samples);
    for (guint64 i = 0; i < samples; i++) {
        const guint8 *p = audio + i * frame_size;
        guint64 block = i * BLOCKS_PER_SECOND / format.rate;
        double loudest = 0;
        double mix = 0;

        for (guint c = 0; c < format.channels; c++) {
            double value = sample_value(&format, p + c * sample_size);

            loudest = MAX(loudest, fabs(value));
            mix += value;
        }
        if (loudest > sound->blocks[block])
            sound->blocks[block] = (float)loudest;
        sound->pcm[i] = (gint16)lround(CLAMP(mix / format.channels, -1.0, 1.0) * 32767);
    }
    for (guint64 b = 0; b < sound->block_count; b++)
        sound->peak = MAX(sound->peak, sound->blocks[b]);
    return sound;
}

Sound *sound_load(const char *path, GError **error)
{
    char *contents = NULL;
    gsize length = 0;

    if (!g_file_get_contents(path, &contents, &length, error))
        return NULL;
    Sound *sound = sound_from_data((const guint8 *)contents, length, error);
    g_free(contents);
    return sound;
}

void sound_free(Sound *sound)
{
    if (sound == NULL)
        return;
    g_free(sound->blocks);
    g_free(sound->pcm);
    g_free(sound);
}

double sound_duration(const Sound *sound)
{
    return (double)sound->samples / sound->rate;
}

guint sound_frame_count(const Sound *sound, guint frames_per_second)
{
    return (guint)ceil(sound_duration(sound) * frames_per_second - 1e-9);
}

double sound_level(const Sound *sound, double from, double to)
{
    if (sound->peak <= 0 || to < 0 || (to == 0 && from < 0) || from >= sound_duration(sound))
        return 0;
    double first = floor(MAX(from, 0) * BLOCKS_PER_SECOND);
    double last = MAX(ceil(to * BLOCKS_PER_SECOND) - 1, first);

    last = MIN(last, (double)sound->block_count - 1);
    if (first > last)
        return 0;
    float loudest = 0;

    for (guint64 b = (guint64)first; b <= (guint64)last; b++)
        loudest = MAX(loudest, sound->blocks[b]);
    return loudest / sound->peak;
}

/* The first and last samples of a grain fade in and out over this long, so that
 * cutting the sound out of the middle of a word doesn't click. */
#define FADE_SECONDS 0.003

static void fade_ends(gint16 *samples, gsize length, guint rate)
{
    gsize fade = MIN((gsize)(FADE_SECONDS * rate), length / 2);

    for (gsize i = 0; i < fade; i++) {
        double gain = (double)(i + 1) / (fade + 1);

        samples[i] = (gint16)lround(samples[i] * gain);
        samples[length - 1 - i] = (gint16)lround(samples[length - 1 - i] * gain);
    }
}

gint16 *sound_grain(const Sound *sound, double from, double seconds, guint *rate, gsize *count)
{
    gint64 first = (gint64)llround(from * sound->rate);
    gint64 last = first + (gint64)llround(seconds * sound->rate);

    first = CLAMP(first, 0, (gint64)sound->samples);
    last = CLAMP(last, 0, (gint64)sound->samples);
    *rate = sound->rate;
    *count = 0;
    if (last <= first)
        return NULL;

    gsize length = (gsize)(last - first);
    gint16 *grain = g_new(gint16, length);
    memcpy(grain, sound->pcm + first, length * sizeof *grain);
    fade_ends(grain, length, sound->rate);
    *count = length;
    return grain;
}

gint16 *sound_loop(const Sound *sound, double from, double seconds, guint *rate, gsize *count)
{
    *rate = sound->rate;
    *count = 0;
    if (!(seconds > 0))
        return NULL;

    gsize length = (gsize)ceil(seconds * sound->rate - 1e-9);
    gint64 first = (gint64)llround(from * sound->rate);
    gint16 *loop = g_new0(gint16, length);

    for (gsize i = 0; i < length; i++) {
        gint64 at = first + (gint64)i;

        if (at >= 0 && at < (gint64)sound->samples)
            loop[i] = sound->pcm[at];
    }
    fade_ends(loop, length, sound->rate);
    *count = length;
    return loop;
}
