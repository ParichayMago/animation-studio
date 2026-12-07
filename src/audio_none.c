#include "audio_loop.h"
#include "scrub.h"

Scrubber *scrubber_new_for_system(void)
{
    return NULL;
}

struct AudioLoop *audio_loop_new_for_system(gint16 *pcm, gsize count, guint rate, double seconds,
                                            gboolean muted,
                                            void (*started)(gpointer user_data, gint64 heard_at),
                                            gpointer user_data)
{
    (void)count;
    (void)rate;
    (void)seconds;
    (void)muted;
    (void)started;
    (void)user_data;
    g_free(pcm);
    return NULL;
}
