#include <gtk/gtk.h>
#include <math.h>
#include <stdarg.h>

#include "camera.h"
#include "render.h"
#include "shot.h"
#include "audio_loop.h"
#include "scrub.h"
#include "shot_file.h"
#include "sound.h"
#include "strip.h"
#include "xsheet.h"

typedef enum {
    TOOL_PENCIL,
    TOOL_ERASER,
    TOOL_FILL,
    TOOL_CAMERA,
} Tool;

/* The colours the pencil draws in and fills are poured in, 0xRRGGBB. */
static const struct {
    const char *name;
    guint32 rgb;
} PALETTE[] = {
    { "Red", 0xe53935 },
    { "Orange", 0xfb8c00 },
    { "Yellow", 0xfdd835 },
    { "Green", 0x43a047 },
    { "Blue", 0x1e88e5 },
    { "Purple", 0x8e24aa },
    { "Brown", 0x6d4c41 },
    { "Skin", 0xf2c9a0 },
    { "White", 0xffffff },
    { "Black", 0x212121 },
};
#define PALETTE_SIZE G_N_ELEMENTS(PALETTE)
#define PALETTE_BLACK 9 /* the colour the pencil starts on */

/* A line that stops this many screen pixels short of another, or fewer, counts as
 * meeting it when filling. */
#define FILL_GAP_PIXELS 10.0

/* How near a corner of the camera's field the pointer must be, in screen pixels,
 * to pull it. */
#define CAMERA_GRAB_PIXELS 12.0

typedef struct {
    Shot *shot;
    char *path;        /* where the shot is saved, or NULL if it never has been */
    guint64 saved_state; /* shot_edit_state() when last saved or opened */

    GtkWidget *window;
    GtkWidget *header;
    GtkWidget *canvas;
    GtkWidget *strip;          /* numbered thumbnails of every drawing */
    GtkWidget *strip_scroller; /* scrolls the strip */
    GtkWidget *xsheet;          /* exposure sheet: which drawing is shot on each frame */
    GtkWidget *xsheet_header;   /* names the sheet's columns, one for each level */
    GtkWidget *xsheet_scroller; /* scrolls the exposure sheet */

    /* The current drawing as it looks on screen, so a stroke in progress only
     * has to paint its newest segment. Rebuilt when the size or drawing changes. */
    cairo_surface_t *sheet_cache;
    int cache_width;
    int cache_height;
    int cache_scale;
    gboolean cache_valid;

    Stroke *stroke; /* stroke being drawn, or NULL */

    Tool tool;
    GtkWidget *pencil_button;
    GtkWidget *eraser_button;
    GtkWidget *fill_button;
    GtkWidget *camera_button;
    gboolean take_colour_off;        /* a click with Fill takes the colour out of a shape */
    GtkWidget *take_colour_off_button;
    guint colour;                      /* index into PALETTE of the colour the pencil draws in and fills are poured in */
    GtkWidget *swatches[PALETTE_SIZE]; /* one radio button for each colour */
    CameraHit camera_drag;  /* the camera's field is being dragged: by a corner, or by its body, or CAMERA_HIT_NONE */
    guint camera_frame;     /* the frame of the sheet the drag is setting the camera's position on */
    Camera camera_start;    /* the field as it was when the drag began */
    Point camera_press;     /* where the pointer was when it was taken hold of, in paper units */
    Point camera_grab;      /* the corner taken hold of, in paper units (for a drag by a corner) */
    const char *camera_cursor; /* name of the cursor shown over the field, or NULL for the usual */
    gboolean erasing;       /* the eraser is being dragged with the button down */
    Point erase_last;       /* where it was last, in paper units */
    gboolean pointer_over;  /* the pointer is over the canvas, at pointer_x, pointer_y */
    double pointer_x;
    double pointer_y;

    /* The picture under the levels, read from the shot's background path. The
     * path it was read from is kept to tell when the shot's has changed; if the
     * file can't be read there is no picture but the path stays in the shot. */
    cairo_surface_t *background;
    char *background_path;
    gboolean background_missing;

    /* The recording the shot is timed to, read from the shot's sound path in the
     * same way: kept only as how loud it is. If the file can't be read there is
     * no sound but the path stays in the shot. */
    Sound *sound;
    char *sound_path;
    gboolean sound_missing;

    /* Listening to the sound by dragging along the sheet's sound column: the player,
     * made when first needed (NULL if this build can't play sound, in which case
     * no_sound_output is set), and whether the mouse button is down on the column. */
    Scrubber *scrubber;
    gboolean no_sound_output;
    /* All sound off, for watching the frames in silence: not part of the shot, saved,
     * or undone, and the sound itself, where it starts and its labels are as they were. */
    gboolean sound_muted;

    /* The sound playing under the loop of frames, when there is a sound: nothing is shown
     * until the sound is on its way to being heard (play_waiting_for_audio), then the
     * frames follow the time it is heard at. audio_session counts playbacks, so that a
     * report of the sound starting is ignored if it comes after playback stopped or
     * began again. */
    AudioLoop *audio_loop;
    gboolean play_waiting_for_audio;
    guint audio_session;
    gboolean scrubbing;

    gboolean camera_view; /* show only what the camera sees, filling the paper, as the shot will look;
                             nothing can be drawn or dragged on it */
    gboolean light_box; /* show the drawings before and after through the paper */
    gboolean wash_background; /* paint the background faintly, so pencil lines show over it;
                                 playback shows it as it is */

    gboolean playing;   /* the shot is playing at 24 frames a second */
    guint play_frame;   /* the frame being shown while playing */
    gint64 play_start;  /* frame clock time of the first frame, or -1 until it ticks */
    guint tick_id;
    gboolean space_down; /* so holding the space bar doesn't toggle playback repeatedly */

    /* How many frames each drawing number typed on the sheet fills: 1 or 2. */
    guint step;
    GtkWidget *ones_button;
    GtkWidget *twos_button;

    /* The drawing number being typed for the frame the sheet is on, as digits. */
    char entry[6];
    guint entry_len;
} App;

static PaperRect canvas_paper_rect(App *app)
{
    return paper_rect_fit(gtk_widget_get_allocated_width(app->canvas),
                          gtk_widget_get_allocated_height(app->canvas));
}

static gboolean is_modified(App *app)
{
    return shot_edit_state(app->shot) != app->saved_state;
}

static void set_action_enabled(App *app, const char *name, gboolean enabled)
{
    GAction *action = g_action_map_lookup_action(G_ACTION_MAP(app->window), name);
    g_simple_action_set_enabled(G_SIMPLE_ACTION(action), enabled);
}

static void beep(App *app)
{
    gdk_display_beep(gtk_widget_get_display(app->window));
}

/* Anything in the middle of being dragged on the paper stops, so later movement
 * doesn't change a drawing that has since been saved, undone or left. */
static void end_drag(App *app)
{
    app->stroke = NULL;
    app->erasing = FALSE;
    app->camera_drag = CAMERA_HIT_NONE;
}

static void update_frame_actions(App *app)
{
    gboolean on_frame = app->shot->frame < app->shot->frames->len &&
                        !shot_is_locked(app->shot);

    set_action_enabled(app, "delete-frame", on_frame);
    set_action_enabled(app, "insert-frame", on_frame);
    gboolean on_row = app->shot->frame < shot_frame_count(app->shot);

    set_action_enabled(app, "set-camera-position", on_row);
    set_action_enabled(app, "set-camera-passing", on_row);
    set_action_enabled(app, "remove-camera-position",
                       shot_camera_key_at(app->shot, app->shot->frame) != NULL);
    guint mark;
    set_action_enabled(app, "next-camera-position",
                       shot_next_camera_key(app->shot, app->shot->frame, &mark));
    set_action_enabled(app, "previous-camera-position",
                       shot_previous_camera_key(app->shot, app->shot->frame, &mark));
    set_action_enabled(app, "label-sound-frame", on_row);
    set_action_enabled(app, "start-sound-here",
                       app->shot->frame != app->shot->sound_start &&
                           app->shot->sound != NULL && on_row);
    set_action_enabled(app, "remove-sound-label",
                       shot_sound_label_at(app->shot, app->shot->frame) != NULL);
    set_action_enabled(app, "mark-first", on_row);
    set_action_enabled(app, "mark-last", on_row);
    set_action_enabled(app, "clear-marks",
                       app->shot->mark_first >= 0 || app->shot->mark_last >= 0);
}

static void update_title(App *app)
{
    set_action_enabled(app, "undo", shot_can_undo(app->shot));
    set_action_enabled(app, "redo", shot_can_redo(app->shot));
    set_action_enabled(app, "delete-drawing", shot_can_delete_drawing(app->shot));
    set_action_enabled(app, "delete-level", shot_can_delete_level(app->shot));
    set_action_enabled(app, "move-level-up", shot_can_move_level(app->shot, +1));
    set_action_enabled(app, "move-level-down", shot_can_move_level(app->shot, -1));
    set_action_enabled(app, "remove-background", app->shot->background != NULL);
    set_action_enabled(app, "reload-background", app->shot->background != NULL);
    set_action_enabled(app, "remove-sound", app->shot->sound != NULL);
    update_frame_actions(app);

    char *name = app->path ? g_filename_display_basename(app->path) : g_strdup("Untitled");
    char *title = g_strdup_printf("%s%s", is_modified(app) ? "*" : "", name);
    char *window_title = g_strdup_printf("%s \u2014 Animation Studio", title);
    gtk_window_set_title(GTK_WINDOW(app->window), window_title);
    gtk_header_bar_set_title(GTK_HEADER_BAR(app->header), title);
    g_free(window_title);
    g_free(title);
    g_free(name);

    guint frames = xsheet_frame_count(app->shot);
    guint first, last;
    char *range = NULL;

    if ((app->shot->mark_first >= 0 || app->shot->mark_last >= 0) &&
        shot_mark_range(app->shot, &first, &last))
        range = g_strdup_printf(" \u00b7 frames %u\u2013%u marked", first + 1, last + 1);
    gboolean hidden = ((const Level *)g_ptr_array_index(app->shot->levels, app->shot->level))->hidden;
    gboolean locked = shot_is_locked(app->shot);
    char *level = shot_level_count(app->shot) > 1 || hidden || locked
                      ? g_strdup_printf("Level %u of %u%s%s%s%s \u00b7 ", app->shot->level + 1,
                                        shot_level_count(app->shot),
                                        hidden || locked ? " (" : "", hidden ? "hidden" : "",
                                        hidden && locked ? ", " : "", locked ? "locked)" : "")
                      : g_strdup("");
    char *sound = NULL;

    if (app->sound != NULL) {
        guint sound_frames = sound_frame_count(app->sound, XSHEET_FRAMES_PER_SECOND);

        sound = g_strdup_printf(" \u00b7 sound %u %s", sound_frames,
                                sound_frames == 1 ? "frame" : "frames");
        if (app->shot->sound_start > 0) {
            char *placed = g_strdup_printf("%s from frame %u", sound, app->shot->sound_start + 1);

            g_free(sound);
            sound = placed;
        }
    }
    char *subtitle = g_strdup_printf("%sDrawing %u of %u \u00b7 %u %s%s%s%s%s%s%s%s%s%s%s", level,
                                     app->shot->current + 1, shot_count(app->shot), frames,
                                     frames == 1 ? "frame" : "frames", range ? range : "",
                                     app->playing ? " \u00b7 playing" : "",
                                     app->camera_view ? " \u00b7 camera view" : "",
                                     app->light_box ? "" : " \u00b7 light box off",
                                     app->background_missing ? " \u00b7 background not found" : "",
                                     sound != NULL ? sound : "",
                                     app->sound_missing ? " \u00b7 sound not found" : "",
                                     app->sound_muted && app->sound != NULL ? " \u00b7 sound muted" : "",
                                     app->no_sound_output ? " \u00b7 this build can\u2019t play sound"
                                     : (app->scrubber != NULL && scrubber_failed(app->scrubber)) ||
                                       (app->audio_loop != NULL && audio_loop_failed(app->audio_loop))
                                         ? " \u00b7 can\u2019t play sound" : "",
                                     app->wash_background && !app->playing && app->shot->background != NULL
                                         ? " \u00b7 background washed out" : "");
    g_free(level);
    g_free(range);
    g_free(sound);
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(app->header), subtitle);
    g_free(subtitle);
}

static void scroll_strip_to_current(App *app)
{
    GtkAdjustment *adj =
        gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(app->strip_scroller));
    PaperRect thumb = strip_thumb_rect(app->shot->current);

    gtk_adjustment_clamp_page(adj, thumb.y - STRIP_GAP, thumb.y + thumb.height + STRIP_GAP);
}

/* Once the strip has grown to fit a new drawing, the scroller learns its new
 * height; only then can it scroll down to a drawing added at the end. */
static void on_strip_adjustment_changed(GtkAdjustment *adj, gpointer user_data)
{
    (void)adj;
    scroll_strip_to_current(user_data);
}

static void update_strip(App *app)
{
    gtk_widget_set_size_request(app->strip, STRIP_WIDTH, strip_height(shot_count(app->shot)));
    gtk_widget_queue_draw(app->strip);
    scroll_strip_to_current(app);
}

static void scroll_xsheet_to_cursor(App *app)
{
    GtkAdjustment *adj =
        gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(app->xsheet_scroller));
    XSheetRect row = xsheet_row_rect(shot_level_count(app->shot), app->shot->frame);

    gtk_adjustment_clamp_page(adj, row.y, row.y + row.height);
}

static void on_xsheet_adjustment_changed(GtkAdjustment *adj, gpointer user_data)
{
    (void)adj;
    scroll_xsheet_to_cursor(user_data);
}

static void update_xsheet(App *app)
{
    update_frame_actions(app);
    int width = xsheet_width(shot_level_count(app->shot));

    gtk_widget_set_size_request(app->xsheet, width, xsheet_height(xsheet_frame_count(app->shot)));
    gtk_widget_set_size_request(app->xsheet_header, width, XSHEET_HEADER_HEIGHT);
    gtk_widget_queue_draw(app->xsheet);
    gtk_widget_queue_draw(app->xsheet_header);
    scroll_xsheet_to_cursor(app);
}

/* An edit to the frames that left the same drawing current. The sheet may have
 * moved to a frame where the other levels show something else. */
static void refresh_after_frame_edit(App *app)
{
    app->entry_len = 0;
    app->cache_valid = FALSE;
    update_title(app);
    update_xsheet(app);
    gtk_widget_queue_draw(app->canvas);
}

/* Reads the shot's background picture if it isn't the one already read; with
 * force, reads it again even then, as after painting over the file. */
static void refresh_background(App *app, gboolean force)
{
    const char *path = app->shot->background;

    if (!force && g_strcmp0(path, app->background_path) == 0)
        return;
    g_clear_pointer(&app->background, cairo_surface_destroy);
    g_free(app->background_path);
    app->background_path = g_strdup(path);
    app->background_missing = FALSE;
    app->cache_valid = FALSE;
    if (path == NULL)
        return;
    app->background = cairo_image_surface_create_from_png(path);
    if (cairo_surface_status(app->background) != CAIRO_STATUS_SUCCESS) {
        g_clear_pointer(&app->background, cairo_surface_destroy);
        app->background_missing = TRUE;
    }
}

/* Reads the shot's sound if it isn't the one already read; with force, reads it
 * again even then, as after recording over the file. */
static void refresh_sound(App *app, gboolean force)
{
    const char *path = app->shot->sound;

    if (!force && g_strcmp0(path, app->sound_path) == 0)
        return;
    g_clear_pointer(&app->sound, sound_free);
    g_free(app->sound_path);
    app->sound_path = g_strdup(path);
    app->sound_missing = FALSE;
    if (path == NULL)
        return;
    app->sound = sound_load(path, NULL);
    app->sound_missing = app->sound == NULL;
}

static void show_current_drawing(App *app)
{
    refresh_background(app, FALSE);
    refresh_sound(app, FALSE);
    end_drag(app);
    app->entry_len = 0;
    app->cache_valid = FALSE;
    update_title(app);
    update_strip(app);
    update_xsheet(app);
    gtk_widget_queue_draw(app->canvas);
}

static void stop_audio_loop(App *app)
{
    audio_loop_free(app->audio_loop);
    app->audio_loop = NULL;
    app->play_waiting_for_audio = FALSE;
    app->audio_session++;
}

static void stop_playback(App *app)
{
    if (!app->playing)
        return;
    stop_audio_loop(app);
    app->playing = FALSE;
    gtk_widget_remove_tick_callback(app->canvas, app->tick_id);
    app->tick_id = 0;
    app->cache_valid = FALSE;
    update_title(app);
    gtk_widget_queue_draw(app->canvas);
    gtk_widget_queue_draw(app->xsheet);
}

static void show_playback_frame(App *app, guint frame)
{
    app->play_frame = frame;
    guint before = app->shot->current;

    shot_select_frame(app->shot, frame);
    if (app->shot->current != before || shot_level_count(app->shot) > 1 ||
        app->shot->camera_keys->len > 0) {
        app->cache_valid = FALSE;
        update_title(app);
        update_strip(app);
        gtk_widget_queue_draw(app->canvas);
    }
    update_xsheet(app);
}

/* Timing comes from the frame clock's time rather than counting ticks, so
 * playback keeps 24 frames a second however fast the screen refreshes. */
static gboolean on_playback_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
    App *app = user_data;
    gint64 now = gdk_frame_clock_get_frame_time(clock);
    (void)widget;

    if (app->play_waiting_for_audio)
        return G_SOURCE_CONTINUE;
    if (app->play_start < 0)
        app->play_start = now;
    guint first, last;

    if (!shot_play_range(app->shot, &first, &last))
        return G_SOURCE_CONTINUE;
    guint frame = xsheet_frame_in_range(now - app->play_start, first, last);
    if (frame != app->play_frame)
        show_playback_frame(app, frame);
    return G_SOURCE_CONTINUE;
}

typedef struct {
    App *app;
    guint session;
    gint64 heard_at;
} AudioStart;

/* The sound is on its way to being heard at start->heard_at, so the frames count from there. */
static gboolean audio_started_on_main_thread(gpointer data)
{
    AudioStart *start = data;
    App *app = start->app;

    if (app->playing && app->play_waiting_for_audio && start->session == app->audio_session) {
        app->play_start = start->heard_at;
        app->play_waiting_for_audio = FALSE;
    }
    g_free(start);
    return G_SOURCE_REMOVE;
}

/* Called from the sound's own thread. */
static void on_audio_started(gpointer user_data, gint64 heard_at)
{
    AudioStart *template = user_data;
    AudioStart *start = g_new(AudioStart, 1);

    *start = *template;
    start->heard_at = heard_at;
    g_main_context_invoke(NULL, audio_started_on_main_thread, start);
}

/* Starts the sound under the frames first to last, from where the sound is when the loop
 * begins: before the sound starts the loop is quiet. The frames wait for it. */
static void start_audio_loop(App *app, guint first, guint last)
{
    static AudioStart start;
    guint rate;
    gsize count;
    double seconds = (double)(last - first + 1) / XSHEET_FRAMES_PER_SECOND;
    double from = ((double)first - (double)app->shot->sound_start) / XSHEET_FRAMES_PER_SECOND;
    gint16 *pcm = sound_loop(app->sound, from, seconds, &rate, &count);

    start = (AudioStart){ app, app->audio_session, 0 };
    app->audio_loop = audio_loop_new_for_system(pcm, count, rate, seconds, app->sound_muted,
                                               on_audio_started, &start);
    app->no_sound_output = app->audio_loop == NULL;
    app->play_waiting_for_audio = app->audio_loop != NULL;
}

static void start_playback(App *app)
{
    guint first, last;

    if (app->playing || !shot_play_range(app->shot, &first, &last))
        return;
    end_drag(app);
    app->entry_len = 0;
    app->playing = TRUE;
    app->play_start = -1;
    app->cache_valid = FALSE;
    if (app->sound != NULL)
        start_audio_loop(app, first, last);
    app->tick_id = gtk_widget_add_tick_callback(app->canvas, on_playback_tick, app, NULL);
    show_playback_frame(app, first);
    update_title(app);
    gtk_widget_queue_draw(app->canvas);
}

static void replace_shot(App *app, Shot *shot, const char *path)
{
    stop_playback(app);
    shot_free(app->shot);
    app->shot = shot;
    if (path != app->path) {
        g_free(app->path);
        app->path = g_strdup(path);
    }
    app->saved_state = shot_edit_state(shot);
    show_current_drawing(app);
}

static void ensure_cache(App *app)
{
    int width = gtk_widget_get_allocated_width(app->canvas);
    int height = gtk_widget_get_allocated_height(app->canvas);
    int scale = gtk_widget_get_scale_factor(app->canvas);

    if (app->cache_valid)
        return;

    if (app->sheet_cache == NULL || app->cache_width != width ||
        app->cache_height != height || app->cache_scale != scale) {
        g_clear_pointer(&app->sheet_cache, cairo_surface_destroy);
        app->sheet_cache = gdk_window_create_similar_image_surface(
            gtk_widget_get_window(app->canvas), CAIRO_FORMAT_RGB24, width, height, scale);
        app->cache_width = width;
        app->cache_height = height;
        app->cache_scale = scale;
    }

    PaperRect rect = canvas_paper_rect(app);
    cairo_t *cr = cairo_create(app->sheet_cache);
    if (app->camera_view) {
        Camera camera = shot_camera_at(app->shot, app->shot->frame);

        render_shot_through_camera(cr, &rect, app->shot, &camera, app->background);
    } else {
        render_shot(cr, &rect, app->shot, app->light_box && !app->playing, app->background,
                    app->wash_background && !app->playing ? BACKGROUND_WASHED_OUT : 1.0);
    }
    cairo_destroy(cr);
    app->cache_valid = TRUE;
}

static gboolean on_canvas_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    ensure_cache(app);
    cairo_set_source_surface(cr, app->sheet_cache, 0, 0);
    cairo_paint(cr);
    if (app->camera_view)
        return TRUE;
    if (app->tool == TOOL_ERASER && app->pointer_over && !app->playing) {
        PaperRect rect = canvas_paper_rect(app);
        double radius = ERASER_RADIUS * rect.scale;

        cairo_arc(cr, app->pointer_x, app->pointer_y, radius, 0, 2 * G_PI);
        cairo_set_line_width(cr, 3);
        cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
        cairo_stroke_preserve(cr);
        cairo_set_line_width(cr, 1);
        cairo_set_source_rgba(cr, 0, 0, 0, 0.9);
        cairo_stroke(cr);
    }
    {
        PaperRect rect = canvas_paper_rect(app);
        Camera camera = shot_camera_at(app->shot, app->shot->frame);

        render_camera(cr, &rect, &camera, app->tool == TOOL_CAMERA && !app->playing);
    }
    return TRUE;
}

static void queue_eraser_ring(App *app)
{
    PaperRect rect = canvas_paper_rect(app);
    int pad = (int)(ERASER_RADIUS * rect.scale) + 4;

    gtk_widget_queue_draw_area(app->canvas, (int)app->pointer_x - pad, (int)app->pointer_y - pad,
                               2 * pad, 2 * pad);
}

static void on_canvas_size_allocate(GtkWidget *widget, GdkRectangle *allocation,
                                    gpointer user_data)
{
    App *app = user_data;
    (void)widget;
    (void)allocation;
    app->cache_valid = FALSE;
}

static void on_canvas_realize(GtkWidget *widget, gpointer user_data)
{
    (void)user_data;
    /* Every motion event becomes a point on the line, so don't merge them. */
    gdk_window_set_event_compression(gtk_widget_get_window(widget), FALSE);
    gdk_window_set_event_compression(gtk_widget_get_window(gtk_widget_get_toplevel(widget)),
                                     FALSE);
}

static void on_canvas_scale_factor(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    App *app = user_data;
    (void)object;
    (void)pspec;
    app->cache_valid = FALSE;
    gtk_widget_queue_draw(app->canvas);
}

/* The thumbnail catches up when a stroke or other change is finished rather than
 * on every movement, which would redraw the whole drawing each time. */
static void refresh_thumbnail(App *app)
{
    PaperRect thumb = strip_thumb_rect(app->shot->current);

    gtk_widget_queue_draw_area(app->strip, 0, (int)thumb.y - STRIP_GAP, STRIP_WIDTH,
                               (int)thumb.height + 2 * STRIP_GAP);
}

static gboolean on_canvas_button_press(GtkWidget *widget, GdkEventButton *event,
                                       gpointer user_data)
{
    App *app = user_data;
    double px, py;

    gboolean secondary = event->button == GDK_BUTTON_SECONDARY && app->tool == TOOL_FILL;

    if ((event->button != GDK_BUTTON_PRIMARY && !secondary) || event->type != GDK_BUTTON_PRESS)
        return FALSE;

    stop_playback(app);
    if (app->camera_view) {
        /* What is on show is the camera's view, not the paper anything could be drawn on. */
        beep(app);
        return TRUE;
    }
    PaperRect rect = canvas_paper_rect(app);
    area_to_paper(&rect, event->x, event->y, &px, &py);
    if (app->tool == TOOL_CAMERA) {
        Camera camera = shot_camera_at(app->shot, app->shot->frame);
        CameraHit hit = camera_hit_test(&camera, &rect, event->x, event->y, CAMERA_GRAB_PIXELS);

        if (hit == CAMERA_HIT_NONE)
            return TRUE;
        if (app->shot->frame >= shot_frame_count(app->shot)) {
            /* The blank row after the last frame has nothing to set a position on. */
            beep(app);
            return TRUE;
        }
        app->camera_drag = hit;
        app->camera_frame = app->shot->frame;
        app->camera_start = camera;
        app->camera_press = (Point){ px, py };
        if (hit != CAMERA_HIT_BODY)
            app->camera_grab = camera_corner(&app->camera_start, hit);
        shot_begin_camera(app->shot);
        return TRUE;
    }
    if (px < 0 || py < 0 || px > PAPER_WIDTH || py > PAPER_HEIGHT)
        return FALSE;
    if (((const Level *)g_ptr_array_index(app->shot->levels, app->shot->level))->hidden ||
        shot_is_locked(app->shot)) {
        /* Lines drawn on a level that isn't shown would be invisible, and a locked
         * level can't be drawn on. */
        beep(app);
        return TRUE;
    }

    if (app->tool == TOOL_FILL &&
        (secondary || app->take_colour_off || (event->state & GDK_SHIFT_MASK))) {
        if (!shot_remove_fill(app->shot, (Point){ px, py })) {
            beep(app); /* no colour there */
            return TRUE;
        }
        app->cache_valid = FALSE;
        update_title(app);
        refresh_thumbnail(app);
        gtk_widget_queue_draw(widget);
        return TRUE;
    }
    if (app->tool == TOOL_FILL) {
        /* A gap the same size on the screen whatever size the window is. */
        if (!shot_fill(app->shot, (Point){ px, py }, PALETTE[app->colour].rgb,
                       FILL_GAP_PIXELS / rect.scale)) {
            /* On a line, or nothing to pour into. */
            beep(app);
            return TRUE;
        }
        app->cache_valid = FALSE;
        update_title(app);
        refresh_thumbnail(app);
        gtk_widget_queue_draw(widget);
        return TRUE;
    }
    if (app->tool == TOOL_ERASER) {
        shot_begin_erase(app->shot);
        app->erasing = TRUE;
        app->erase_last = (Point){ px, py };
        if (shot_erase(app->shot, app->erase_last, app->erase_last, ERASER_RADIUS)) {
            app->cache_valid = FALSE;
            update_title(app);
            gtk_widget_queue_draw(widget);
        }
        return TRUE;
    }

    app->stroke = shot_begin_stroke(app->shot, px, py);
    if (app->stroke != NULL)
        app->stroke->rgb = PALETTE[app->colour].rgb;
    update_title(app);

    Point p = { px, py };
    if (app->cache_valid) {
        cairo_t *cr = cairo_create(app->sheet_cache);
        render_pencil_segment(cr, &rect, p, p, PALETTE[app->colour].rgb);
        cairo_destroy(cr);
    }
    int x, y, w, h;
    pencil_segment_extent(&rect, p, p, &x, &y, &w, &h);
    gtk_widget_queue_draw_area(widget, x, y, w, h);
    return TRUE;
}

static void set_canvas_cursor(App *app, const char *name)
{
    GdkWindow *window = gtk_widget_get_window(app->canvas);

    if (window == NULL)
        return;
    GdkCursor *cursor = name == NULL ? NULL
                                     : gdk_cursor_new_from_name(gtk_widget_get_display(app->canvas),
                                                                name);

    gdk_window_set_cursor(window, cursor);
    if (cursor != NULL)
        g_object_unref(cursor);
}

/* The cursor over the camera's field says what dragging there would do. */
static void show_camera_cursor(App *app, CameraHit hit)
{
    const char *name = hit == CAMERA_HIT_BODY                            ? "move"
                       : hit == CAMERA_HIT_NW || hit == CAMERA_HIT_SE    ? "nwse-resize"
                       : hit == CAMERA_HIT_NE || hit == CAMERA_HIT_SW    ? "nesw-resize"
                                                                         : NULL;

    if (name == app->camera_cursor)
        return;
    app->camera_cursor = name;
    set_canvas_cursor(app, name);
}

static gboolean on_canvas_motion(GtkWidget *widget, GdkEventMotion *event,
                                 gpointer user_data)
{
    App *app = user_data;
    Point from, to;

    if (app->camera_view)
        return FALSE;
    if (app->tool == TOOL_ERASER) {
        if (app->pointer_over)
            queue_eraser_ring(app);
        app->pointer_over = TRUE;
        app->pointer_x = event->x;
        app->pointer_y = event->y;
        queue_eraser_ring(app);
    }
    if (app->tool == TOOL_CAMERA) {
        PaperRect rect = canvas_paper_rect(app);

        if (app->camera_drag != CAMERA_HIT_NONE && (event->state & GDK_BUTTON1_MASK)) {
            double px, py;
            Camera camera;

            area_to_paper(&rect, event->x, event->y, &px, &py);
            if (app->camera_drag == CAMERA_HIT_BODY)
                camera = camera_moved(app->camera_start, px - app->camera_press.x,
                                      py - app->camera_press.y);
            else
                camera = camera_resized(app->camera_start, app->camera_drag,
                                        app->camera_grab.x + (px - app->camera_press.x),
                                        app->camera_grab.y + (py - app->camera_press.y));
            Camera there = shot_camera_at(app->shot, app->camera_frame);

            if (!camera_equal(&camera, &there) &&
                shot_drag_camera(app->shot, app->camera_frame, camera)) {
                update_title(app);
                gtk_widget_queue_draw(widget);
                gtk_widget_queue_draw(app->xsheet);
            }
            return TRUE;
        }
        if (app->camera_drag == CAMERA_HIT_NONE && !app->playing) {
            Camera camera = shot_camera_at(app->shot, app->shot->frame);

            show_camera_cursor(app, camera_hit_test(&camera, &rect, event->x, event->y,
                                                    CAMERA_GRAB_PIXELS));
        }
        return FALSE;
    }
    if (app->erasing && (event->state & GDK_BUTTON1_MASK)) {
        PaperRect rect = canvas_paper_rect(app);

        area_to_paper(&rect, event->x, event->y, &to.x, &to.y);
        if (shot_erase(app->shot, app->erase_last, to, ERASER_RADIUS)) {
            app->cache_valid = FALSE;
            update_title(app);
            gtk_widget_queue_draw(widget);
        }
        app->erase_last = to;
        return TRUE;
    }
    if (app->stroke == NULL || !(event->state & GDK_BUTTON1_MASK))
        return FALSE;

    PaperRect rect = canvas_paper_rect(app);
    area_to_paper(&rect, event->x, event->y, &to.x, &to.y);
    from = g_array_index(app->stroke->points, Point, app->stroke->points->len - 1);
    if (from.x == to.x && from.y == to.y)
        return TRUE;
    stroke_add_point(app->stroke, to.x, to.y);

    if (!app->cache_valid) {
        gtk_widget_queue_draw(widget);
        return TRUE;
    }
    cairo_t *cr = cairo_create(app->sheet_cache);
    render_pencil_segment(cr, &rect, from, to, app->stroke->rgb);
    cairo_destroy(cr);

    int x, y, w, h;
    pencil_segment_extent(&rect, from, to, &x, &y, &w, &h);
    gtk_widget_queue_draw_area(widget, x, y, w, h);
    return TRUE;
}

static gboolean on_canvas_button_release(GtkWidget *widget, GdkEventButton *event,
                                         gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (event->button != GDK_BUTTON_PRIMARY)
        return FALSE;
    if (app->stroke != NULL || app->erasing)
        refresh_thumbnail(app);
    end_drag(app);
    return TRUE;
}

static gboolean on_canvas_crossing(GtkWidget *widget, GdkEventCrossing *event,
                                   gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (app->tool == TOOL_ERASER && app->pointer_over)
        queue_eraser_ring(app);
    app->pointer_over = event->type == GDK_ENTER_NOTIFY;
    app->pointer_x = event->x;
    app->pointer_y = event->y;
    if (app->tool == TOOL_ERASER)
        queue_eraser_ring(app);
    return FALSE;
}

static void draw_strip_number(GtkWidget *widget, cairo_t *cr, guint index, gboolean current,
                              const PaperRect *thumb)
{
    char *markup = g_strdup_printf(current ? "<b>%u</b>" : "%u", index + 1);
    PangoLayout *layout = gtk_widget_create_pango_layout(widget, NULL);
    int width, height;

    pango_layout_set_markup(layout, markup, -1);
    pango_layout_get_pixel_size(layout, &width, &height);
    if (current)
        cairo_set_source_rgb(cr, 1, 1, 1);
    else
        cairo_set_source_rgb(cr, 0.80, 0.81, 0.83);
    cairo_move_to(cr, thumb->x - 6 - width, thumb->y + (thumb->height - height) / 2);
    pango_cairo_show_layout(cr, layout);

    g_object_unref(layout);
    g_free(markup);
}

static gboolean on_strip_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data)
{
    App *app = user_data;
    guint count = shot_count(app->shot);
    double x1, y1, x2, y2;

    cairo_set_source_rgb(cr, DESK_RGB);
    cairo_paint(cr);

    cairo_clip_extents(cr, &x1, &y1, &x2, &y2);
    int first = MAX(strip_index_at(count, y1), 0);
    int last = strip_index_at(count, y2);
    if (last < 0)
        last = (int)count - 1;

    for (int i = first; i <= last; i++) {
        PaperRect thumb = strip_thumb_rect((guint)i);
        gboolean current = (guint)i == app->shot->current;

        if (current) {
            cairo_set_source_rgb(cr, 1.0, 0.70, 0.15);
            cairo_rectangle(cr, thumb.x - 4, thumb.y - 4, thumb.width + 8, thumb.height + 8);
            cairo_fill(cr);
        }
        render_thumbnail(cr, &thumb, g_ptr_array_index(app->shot->drawings, i));
        draw_strip_number(widget, cr, (guint)i, current, &thumb);
    }
    return TRUE;
}

static gboolean on_strip_button_press(GtkWidget *widget, GdkEventButton *event,
                                      gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (event->button != GDK_BUTTON_PRIMARY || event->type != GDK_BUTTON_PRESS)
        return FALSE;

    stop_playback(app);
    int index = strip_index_at(shot_count(app->shot), event->y);
    if (index >= 0 && shot_go_to(app->shot, (guint)index))
        show_current_drawing(app);
    return TRUE;
}

static void draw_text_in(GtkWidget *widget, cairo_t *cr, const char *markup, double x,
                         double y, double width, double height, gboolean align_right)
{
    PangoLayout *layout = gtk_widget_create_pango_layout(widget, NULL);
    int text_width, text_height;

    pango_layout_set_markup(layout, markup, -1);
    pango_layout_get_pixel_size(layout, &text_width, &text_height);
    cairo_move_to(cr, align_right ? x + width - text_width : x + (width - text_width) / 2,
                  y + (height - text_height) / 2);
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
}

static void draw_xsheet_button(GtkWidget *widget, cairo_t *cr, XSheetRect rect,
                               const char *label, gboolean enabled)
{
    cairo_rectangle(cr, rect.x + 0.5, rect.y + 0.5, rect.width - 1, rect.height - 1);
    cairo_set_source_rgb(cr, enabled ? 0.99 : 0.90, enabled ? 0.99 : 0.90, enabled ? 0.99 : 0.90);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.60, 0.60, 0.62);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
    if (enabled)
        cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
    else
        cairo_set_source_rgb(cr, 0.68, 0.68, 0.70);
    draw_text_in(widget, cr, label, rect.x, rect.y, rect.width, rect.height, FALSE);
}

typedef struct {
    guint frame;
    gboolean blank;     /* the row after the longest column */
    gboolean cursor;    /* the sheet is on this frame */
    gboolean playhead;  /* playback is showing this frame */
    const char *entry;  /* the drawing number being typed here, or NULL */
    gboolean marked;    /* some frames are marked for playback */
    gboolean in_range;  /* between the marks, so played */
    gboolean first_mark;
    gboolean last_mark;
    gboolean sound_muted; /* the sound is muted, so its bars are drawn grey */
} XSheetRow;

static void set_cell_color(cairo_t *cr, gboolean playhead, gboolean present, gboolean current)
{
    if (playhead)
        cairo_set_source_rgb(cr, 1.0, 0.72, 0.25);
    else if (current)
        cairo_set_source_rgb(cr, 1.0, 0.89, 0.64);
    else if (!present)
        cairo_set_source_rgb(cr, 0.90, 0.90, 0.88);
    else
        cairo_set_source_rgb(cr, 0.97, 0.97, 0.95);
}

/* One level's cell on a row: the drawing shot there, with its run's line and
 * buttons, or nothing once the column has ended. */
static void draw_xsheet_cell(GtkWidget *widget, cairo_t *cr, const Shot *shot, guint level,
                             const XSheetRow *r)
{
    XSheetRect row = xsheet_row_rect(shot_level_count(shot), r->frame);
    double x = xsheet_column_x(shot->level, level);
    double width = xsheet_column_width(shot->level, level);
    double middle = x + XSHEET_DRAWING_WIDTH / 2.0;
    const Drawing *drawing = shot_level_drawing_at(shot, level, r->frame);
    gboolean selected = level == shot->level;
    gboolean hidden = ((const Level *)g_ptr_array_index(shot->levels, level))->hidden;
    char *text;

    set_cell_color(cr, r->playhead, drawing != NULL, selected && drawing != NULL &&
                                                          drawing == shot_current_drawing(shot));
    cairo_rectangle(cr, x, row.y, width, row.height);
    cairo_fill(cr);

    if (drawing != NULL) {
        guint start = shot_level_run_start(shot, level, r->frame);
        guint end = shot_level_run_end(shot, level, r->frame);
        gboolean run_first = start == r->frame;
        gboolean run_last = end == r->frame + 1;

        cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
        if (run_first) {
            text = g_strdup_printf("<b>%d</b>",
                                   xsheet_level_drawing_at_frame(shot, level, r->frame) + 1);
            draw_text_in(widget, cr, text, x, row.y, XSHEET_DRAWING_WIDTH, row.height, FALSE);
            g_free(text);
            if (selected) {
                draw_xsheet_button(widget, cr,
                                   xsheet_button_rect(level, r->frame, XSHEET_PART_SHORTER),
                                   "\u2212", end - start > 1 && !shot_is_locked(shot));
                draw_xsheet_button(widget, cr,
                                   xsheet_button_rect(level, r->frame, XSHEET_PART_LONGER), "+",
                                   !shot_is_locked(shot));
            }
        }
        if (!run_first || !run_last) {
            /* The line that holds the drawing down its run, clear of its number. */
            double top = run_first ? row.y + row.height - 7 : row.y;
            double bottom = run_last ? row.y + row.height - 5 : row.y + row.height;
            cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
            cairo_set_line_width(cr, 1.5);
            cairo_move_to(cr, middle, top);
            cairo_line_to(cr, middle, bottom);
            cairo_stroke(cr);
        }
        /* The column's rules only show where a new run starts. */
        if (run_last) {
            cairo_set_line_width(cr, 1);
            cairo_set_source_rgb(cr, 0.80, 0.80, 0.82);
            cairo_move_to(cr, x, row.y + row.height - 0.5);
            cairo_line_to(cr, x + width, row.y + row.height - 0.5);
            cairo_stroke(cr);
        }
    } else {
        cairo_set_line_width(cr, 1);
        cairo_set_source_rgb(cr, 0.80, 0.80, 0.82);
        cairo_move_to(cr, x, row.y + row.height - 0.5);
        cairo_line_to(cr, x + width, row.y + row.height - 0.5);
        cairo_stroke(cr);
    }
    if (hidden) {
        /* A hidden level's column fades into the desk. */
        cairo_set_source_rgba(cr, 0.33, 0.34, 0.36, 0.55);
        cairo_rectangle(cr, x, row.y, width, row.height);
        cairo_fill(cr);
    }
}

/* The camera's cell on a row: a diamond on a frame the camera has a position
 * set on, and a line between one such frame and the next, where it travels. */
static void draw_xsheet_camera_cell(cairo_t *cr, const Shot *shot, const XSheetRow *r)
{
    XSheetRect row = xsheet_row_rect(shot_level_count(shot), r->frame);
    double x = xsheet_camera_column_x(shot_level_count(shot));
    double middle = x + XSHEET_CAMERA_WIDTH / 2.0;
    double centre = row.y + row.height / 2;
    const GArray *keys = shot->camera_keys;
    gboolean key = shot_camera_key_at(shot, r->frame) != NULL;

    set_cell_color(cr, r->playhead, !r->blank, FALSE);
    cairo_rectangle(cr, x, row.y, XSHEET_CAMERA_WIDTH, row.height);
    cairo_fill(cr);
    cairo_set_line_width(cr, 1);
    cairo_set_source_rgb(cr, 0.80, 0.80, 0.82);
    cairo_move_to(cr, x, row.y + row.height - 0.5);
    cairo_line_to(cr, x + XSHEET_CAMERA_WIDTH, row.y + row.height - 0.5);
    cairo_stroke(cr);

    guint count = shot_camera_key_count(shot);

    if (count > 0) {
        guint first = g_array_index(keys, CameraKey, 0).frame;
        guint last = g_array_index(keys, CameraKey, count - 1).frame;
        /* The camera travels over the top half of the row if it is on the way in from a
         * position on an earlier row, and the bottom half if on the way out to a later one. */
        gboolean before = first < r->frame && last >= r->frame;
        gboolean after = first <= r->frame && last > r->frame;

        cairo_set_source_rgb(cr, 0.10, 0.50, 0.90);
        cairo_set_line_width(cr, 1.5);
        if (before) {
            cairo_move_to(cr, middle, row.y);
            cairo_line_to(cr, middle, centre);
        }
        if (after) {
            cairo_move_to(cr, middle, centre);
            cairo_line_to(cr, middle, row.y + row.height);
        }
        cairo_stroke(cr);
    }
    if (key) {
        /* A diamond where the camera stops, a round dot where it passes through. */
        if (shot_camera_key_at(shot, r->frame)->passing) {
            cairo_arc(cr, middle, centre, 5, 0, 2 * G_PI);
        } else {
            cairo_move_to(cr, middle, centre - 6);
            cairo_line_to(cr, middle + 6, centre);
            cairo_line_to(cr, middle, centre + 6);
            cairo_line_to(cr, middle - 6, centre);
            cairo_close_path(cr);
        }
        cairo_set_source_rgb(cr, 0.10, 0.50, 0.90);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
    }
}

/* The bars for one row of the sound's column: how loud the recording is through the
 * frame, one for each slice of it, out from middle by up to reach. */
static void draw_sound_bars(cairo_t *cr, const Sound *sound, guint start, guint frame,
                            XSheetRect row, double middle, double reach, gboolean muted)
{
    double slice = row.height / XSHEET_SOUND_SLICES;

    cairo_set_source_rgb(cr, muted ? 0.62 : 0.16, muted ? 0.64 : 0.55, muted ? 0.66 : 0.45);
    for (guint s = 0; s < XSHEET_SOUND_SLICES; s++) {
        double level = xsheet_sound_level(sound, start, frame, s);

        if (level <= 0)
            continue;
        double half = MAX(level * reach, 0.5);

        cairo_rectangle(cr, middle - half, row.y + s * slice, 2 * half, slice);
        cairo_fill(cr);
    }
}

/* The sound's cell on a row: a strip at the left with the label left on the frame, if
 * any, and beside it how loud the recording is through the frame, as bars out from
 * the middle of the rest of the column. A labelled frame also has a line across its
 * top, where the sound it names begins. */
static void draw_xsheet_sound_cell(GtkWidget *widget, cairo_t *cr, const Shot *shot,
                                   const Sound *sound, const XSheetRow *r)
{
    guint levels = shot_level_count(shot);
    XSheetRect row = xsheet_row_rect(levels, r->frame);
    double x = xsheet_sound_column_x(levels);
    double wave_width = XSHEET_SOUND_WIDTH - XSHEET_SOUND_LABEL_WIDTH;
    double middle = x + XSHEET_SOUND_LABEL_WIDTH + wave_width / 2.0;
    const char *label = r->blank ? NULL : shot_sound_label_at(shot, r->frame);

    set_cell_color(cr, r->playhead, !r->blank, FALSE);
    cairo_rectangle(cr, x, row.y, XSHEET_SOUND_WIDTH, row.height);
    cairo_fill(cr);
    if (sound != NULL)
        draw_sound_bars(cr, sound, shot->sound_start, r->frame, row, middle, wave_width / 2.0 - 4,
                         r->sound_muted);
    if (label == NULL)
        return;

    char *escaped = g_markup_escape_text(label, -1);
    char *text = g_strdup_printf("<small><b>%s</b></small>", escaped);

    cairo_set_source_rgb(cr, 0.98, 0.93, 0.70);
    cairo_rectangle(cr, x + 1, row.y + 3, XSHEET_SOUND_LABEL_WIDTH - 2, row.height - 5);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.55, 0.28, 0.02);
    draw_text_in(widget, cr, text, x + 1, row.y + 3, XSHEET_SOUND_LABEL_WIDTH - 2, row.height - 5,
                 FALSE);
    cairo_set_source_rgb(cr, 0.90, 0.45, 0.05);
    cairo_rectangle(cr, x, row.y, XSHEET_SOUND_WIDTH, 2);
    cairo_fill(cr);
    g_free(text);
    g_free(escaped);
}

static void draw_xsheet_row(GtkWidget *widget, cairo_t *cr, const Shot *shot, const Sound *sound,
                            const XSheetRow *r)
{
    guint levels = shot_level_count(shot);
    XSheetRect row = xsheet_row_rect(levels, r->frame);
    const Drawing *selected_drawing = shot_level_drawing_at(shot, shot->level, r->frame);
    char *text;

    set_cell_color(cr, r->playhead, !r->blank && selected_drawing != NULL,
                   selected_drawing != NULL && selected_drawing == shot_current_drawing(shot));
    cairo_rectangle(cr, row.x, row.y, XSHEET_FRAME_WIDTH, row.height);
    cairo_fill(cr);

    text = g_strdup_printf("%u", r->frame + 1);
    cairo_set_source_rgb(cr, 0.45, 0.46, 0.50);
    draw_text_in(widget, cr, text, row.x, row.y, XSHEET_FRAME_WIDTH - 8, row.height, TRUE);
    g_free(text);

    for (guint level = 0; level < levels; level++)
        draw_xsheet_cell(widget, cr, shot, level, r);
    draw_xsheet_sound_cell(widget, cr, shot, sound, r);
    draw_xsheet_camera_cell(cr, shot, r);

    /* Rules between frames, heavier at each second. */
    cairo_set_line_width(cr, 1);
    cairo_set_source_rgb(cr, 0.80, 0.80, 0.82);
    cairo_move_to(cr, 0, row.y + row.height - 0.5);
    cairo_line_to(cr, XSHEET_FRAME_WIDTH, row.y + row.height - 0.5);
    cairo_stroke(cr);
    if ((r->frame + 1) % XSHEET_FRAMES_PER_SECOND == 0) {
        cairo_set_source_rgb(cr, 0.40, 0.41, 0.45);
        cairo_move_to(cr, 0, row.y + row.height - 0.5);
        cairo_line_to(cr, row.width, row.y + row.height - 0.5);
        cairo_stroke(cr);
    }
    cairo_set_source_rgb(cr, 0.65, 0.65, 0.68);
    for (guint level = 0; level < levels; level++) {
        double x = xsheet_column_x(shot->level, level);

        cairo_move_to(cr, x - 0.5, row.y);
        cairo_line_to(cr, x - 0.5, row.y + row.height);
    }
    cairo_move_to(cr, xsheet_sound_column_x(levels) - 0.5, row.y);
    cairo_line_to(cr, xsheet_sound_column_x(levels) - 0.5, row.y + row.height);
    cairo_move_to(cr, xsheet_camera_column_x(levels) - 0.5, row.y);
    cairo_line_to(cr, xsheet_camera_column_x(levels) - 0.5, row.y + row.height);
    cairo_stroke(cr);

    if (r->marked && !r->blank) {
        if (!r->in_range) {
            /* Frames that playback skips fade into the desk. */
            cairo_set_source_rgba(cr, 0.33, 0.34, 0.36, 0.45);
            cairo_rectangle(cr, row.x, row.y, row.width, row.height);
            cairo_fill(cr);
        } else {
            cairo_set_source_rgb(cr, 0.12, 0.60, 0.33);
            cairo_rectangle(cr, row.x, row.y, 4, row.height);
            cairo_fill(cr);
            if (r->first_mark) {
                cairo_rectangle(cr, row.x, row.y, row.width, 2);
                cairo_fill(cr);
            }
            if (r->last_mark) {
                cairo_rectangle(cr, row.x, row.y + row.height - 2, row.width, 2);
                cairo_fill(cr);
            }
        }
    }

    if (r->cursor) {
        double x = xsheet_column_x(shot->level, shot->level);

        /* The row the sheet is on, and the cell of the level being drawn on. */
        cairo_set_source_rgb(cr, 0.15, 0.40, 0.85);
        cairo_set_line_width(cr, 1);
        cairo_rectangle(cr, row.x + 0.5, row.y + 0.5, row.width - 1, row.height - 1);
        cairo_stroke(cr);
        cairo_set_line_width(cr, 2);
        cairo_rectangle(cr, x + 1, row.y + 1, XSHEET_SELECTED_COLUMN_WIDTH - 2, row.height - 2);
        cairo_stroke(cr);
        if (r->entry != NULL) {
            /* The number being typed replaces what is on the row until Enter. */
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_rectangle(cr, x + 2, row.y + 2, XSHEET_SELECTED_COLUMN_WIDTH - 4, row.height - 4);
            cairo_fill(cr);
            text = g_strdup_printf("<b>%s</b>\u2581", r->entry);
            cairo_set_source_rgb(cr, 0.15, 0.40, 0.85);
            draw_text_in(widget, cr, text, x, row.y, XSHEET_SELECTED_COLUMN_WIDTH, row.height, FALSE);
            g_free(text);
        }
    }
}

static gboolean on_xsheet_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data)
{
    App *app = user_data;
    Shot *shot = app->shot;
    guint frames = xsheet_frame_count(shot);
    double x1, y1, x2, y2;

    cairo_set_source_rgb(cr, DESK_RGB);
    cairo_paint(cr);

    cairo_clip_extents(cr, &x1, &y1, &x2, &y2);
    int first = MAX(xsheet_frame_at(frames, y1), 0);
    int last = xsheet_frame_at(frames, y2);
    if (last < 0)
        last = (int)frames;

    guint range_first = 0, range_last = 0;
    gboolean marked = (shot->mark_first >= 0 || shot->mark_last >= 0) &&
                      shot_mark_range(shot, &range_first, &range_last);

    app->entry[app->entry_len] = '\0';
    for (int frame = first; frame <= last; frame++) {
        XSheetRow row = { .frame = (guint)frame, .blank = (guint)frame >= frames };

        row.marked = marked;
        row.in_range = (guint)frame >= range_first && (guint)frame <= range_last;
        row.first_mark = frame == shot->mark_first;
        row.last_mark = frame == shot->mark_last;
        row.cursor = !app->playing && (guint)frame == shot->frame;
        row.playhead = app->playing && (guint)frame == app->play_frame;
        row.sound_muted = app->sound_muted;
        row.entry = row.cursor && app->entry_len > 0 ? app->entry : NULL;
        draw_xsheet_row(widget, cr, shot, app->sound, &row);
    }
    return TRUE;
}

/* An eye in rect: open when the level shows, with a slash through it when it
 * is hidden. */
static void draw_eye(cairo_t *cr, XSheetRect rect, gboolean hidden)
{
    double cx = rect.x + rect.width / 2;
    double cy = rect.y + rect.height / 2;
    double w = rect.width / 2 - 1;
    double h = rect.width / 4;

    cairo_save(cr);
    cairo_set_line_width(cr, 1.3);
    cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
    cairo_move_to(cr, cx - w, cy);
    cairo_curve_to(cr, cx - w / 2, cy - 1.8 * h, cx + w / 2, cy - 1.8 * h, cx + w, cy);
    cairo_curve_to(cr, cx + w / 2, cy + 1.8 * h, cx - w / 2, cy + 1.8 * h, cx - w, cy);
    cairo_stroke(cr);
    if (!hidden) {
        cairo_arc(cr, cx, cy, h * 0.6, 0, 2 * G_PI);
        cairo_fill(cr);
    } else {
        cairo_move_to(cr, cx - w, cy + h * 1.6);
        cairo_line_to(cr, cx + w, cy - h * 1.6);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
}

/* A padlock in rect: shut, its body filled, when the level is locked; with the
 * shackle lifted out of one side and the body empty when it isn't. */
static void draw_lock(cairo_t *cr, XSheetRect rect, gboolean locked)
{
    double cx = rect.x + rect.width / 2;
    double body_w = rect.width - 3;
    double body_h = rect.height / 2 - 1;
    double body_y = rect.y + rect.height - body_h - 1;
    double radius = body_w / 2 - 1;
    double lift = locked ? 0 : 2.5;
    double shackle_y = body_y - lift;

    cairo_save(cr);
    cairo_set_line_width(cr, 1.3);
    if (locked)
        cairo_set_source_rgb(cr, 0.75, 0.20, 0.10);
    else
        cairo_set_source_rgb(cr, 0.35, 0.36, 0.40);
    cairo_move_to(cr, cx - radius, shackle_y);
    cairo_line_to(cr, cx - radius, shackle_y - 2);
    cairo_arc(cr, cx, shackle_y - 2, radius, G_PI, 2 * G_PI);
    if (locked)
        cairo_line_to(cr, cx + radius, shackle_y);
    else
        cairo_line_to(cr, cx + radius, shackle_y - 1);
    cairo_stroke(cr);
    cairo_rectangle(cr, cx - body_w / 2, body_y, body_w, body_h);
    if (locked) {
        cairo_fill(cr);
    } else {
        cairo_stroke(cr);
    }
    cairo_restore(cr);
}

/* The switch under "Sound": a speaker with sound waves coming from it and the word "on"
 * when the sound is on, and the speaker crossed out with "muted" on a dark red ground
 * when it is not. */
static void draw_mute_switch(GtkWidget *widget, cairo_t *cr, XSheetRect rect, gboolean muted)
{
    double cy = rect.y + rect.height / 2;
    double sx = rect.x + 4;

    if (muted)
        cairo_set_source_rgb(cr, 0.70, 0.18, 0.18);
    else
        cairo_set_source_rgb(cr, 0.95, 0.98, 0.96);
    cairo_rectangle(cr, rect.x, rect.y, rect.width, rect.height);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.35, 0.40, 0.38);
    cairo_set_line_width(cr, 1);
    cairo_save(cr);
    cairo_translate(cr, 0.5, 0.5);
    cairo_rectangle(cr, rect.x, rect.y, rect.width - 1, rect.height - 1);
    cairo_stroke(cr);
    cairo_restore(cr);

    /* The speaker: a small box and a cone. */
    if (muted)
        cairo_set_source_rgb(cr, 1, 1, 1);
    else
        cairo_set_source_rgb(cr, 0.12, 0.30, 0.25);
    cairo_move_to(cr, sx, cy - 2);
    cairo_line_to(cr, sx + 3, cy - 2);
    cairo_line_to(cr, sx + 7, cy - 5);
    cairo_line_to(cr, sx + 7, cy + 5);
    cairo_line_to(cr, sx + 3, cy + 2);
    cairo_line_to(cr, sx, cy + 2);
    cairo_close_path(cr);
    cairo_fill(cr);
    cairo_set_line_width(cr, 1.3);
    if (muted) {
        cairo_move_to(cr, sx + 9, cy - 3);
        cairo_line_to(cr, sx + 14, cy + 3);
        cairo_move_to(cr, sx + 14, cy - 3);
        cairo_line_to(cr, sx + 9, cy + 3);
    } else {
        cairo_arc(cr, sx + 7, cy, 4, -G_PI / 3, G_PI / 3);
        cairo_move_to(cr, sx + 7 + 7 * cos(G_PI / 3), cy - 7 * sin(G_PI / 3));
        cairo_arc(cr, sx + 7, cy, 7, -G_PI / 3, G_PI / 3);
    }
    cairo_stroke(cr);
    draw_text_in(widget, cr, muted ? "<small><b>muted</b></small>" : "<small>on</small>",
                 rect.x + 18, rect.y, rect.width - 20, rect.height, FALSE);
}

static gboolean on_xsheet_header_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data)
{
    App *app = user_data;
    guint levels = shot_level_count(app->shot);

    cairo_set_source_rgb(cr, DESK_RGB);
    cairo_paint(cr);
    for (guint level = 0; level < levels; level++) {
        double x = xsheet_column_x(app->shot->level, level);
        double width = xsheet_column_width(app->shot->level, level);
        gboolean selected = level == app->shot->level;
        const Level *l = g_ptr_array_index(app->shot->levels, level);
        char *text = g_strdup_printf(selected ? "Level %u" : "%u", level + 1);

        if (selected)
            cairo_set_source_rgb(cr, 1.0, 0.70, 0.15);
        else
            cairo_set_source_rgb(cr, 0.80, 0.81, 0.83);
        cairo_rectangle(cr, x, 0, width - 1, XSHEET_HEADER_HEIGHT - 1);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, l->hidden ? 0.45 : 0.12, l->hidden ? 0.46 : 0.12,
                             l->hidden ? 0.50 : 0.14);
        draw_text_in(widget, cr, text, x, 0, width - 1, XSHEET_HEADER_LABEL_HEIGHT, FALSE);
        g_free(text);
        draw_eye(cr, xsheet_header_eye_rect(app->shot->level, level), l->hidden);
        draw_lock(cr, xsheet_header_lock_rect(app->shot->level, level), l->locked);
    }
    double sound_x = xsheet_sound_column_x(levels);

    /* Grey when muted, however the shot is playing or not. */
    if (app->sound_muted)
        cairo_set_source_rgb(cr, 0.80, 0.81, 0.83);
    else
        cairo_set_source_rgb(cr, 0.60, 0.82, 0.74);
    cairo_rectangle(cr, sound_x, 0, XSHEET_SOUND_WIDTH - 1, XSHEET_HEADER_HEIGHT - 1);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
    draw_text_in(widget, cr, app->sound_missing ? "<small>Sound?</small>" : "<small>Sound</small>",
                 sound_x, 0, XSHEET_SOUND_WIDTH - 1, XSHEET_HEADER_LABEL_HEIGHT, FALSE);
    draw_mute_switch(widget, cr, xsheet_header_mute_rect(levels), app->sound_muted);
    double camera_x = xsheet_camera_column_x(levels);

    cairo_set_source_rgb(cr, 0.55, 0.75, 0.95);
    cairo_rectangle(cr, camera_x, 0, XSHEET_CAMERA_WIDTH - 1, XSHEET_HEADER_HEIGHT - 1);
    cairo_fill(cr);
    cairo_set_source_rgb(cr, 0.12, 0.12, 0.14);
    draw_text_in(widget, cr, "<small>Camera</small>", camera_x, 0, XSHEET_CAMERA_WIDTH - 1,
                 XSHEET_HEADER_LABEL_HEIGHT, FALSE);
    return TRUE;
}

static gboolean on_xsheet_header_button_press(GtkWidget *widget, GdkEventButton *event,
                                              gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (event->button != GDK_BUTTON_PRIMARY || event->type != GDK_BUTTON_PRESS)
        return FALSE;

    XSheetHeaderHit hit = xsheet_header_hit(shot_level_count(app->shot), app->shot->level,
                                            event->x, event->y);

    /* The switch works while the shot plays, without stopping it. */
    if (hit.mute) {
        g_action_group_activate_action(G_ACTION_GROUP(app->window), "mute-sound", NULL);
        return TRUE;
    }
    stop_playback(app);
    if (hit.level < 0)
        return TRUE;
    const Level *level = g_ptr_array_index(app->shot->levels, (guint)hit.level);

    if (hit.eye) {
        if (shot_set_level_hidden(app->shot, (guint)hit.level, !level->hidden))
            show_current_drawing(app);
    } else if (hit.lock) {
        if (shot_set_level_locked(app->shot, (guint)hit.level, !level->locked))
            show_current_drawing(app);
    } else if (shot_select_level(app->shot, (guint)hit.level)) {
        show_current_drawing(app);
    }
    return TRUE;
}

static void label_sound_frame(App *app, guint frame);

/* How much of the sound is played at a time while scrubbing, from the moment under
 * the pointer on. */
#define SCRUB_GRAIN_SECONDS 0.08

/* Plays the bit of the sound that starts where y, a height on the sheet, is. */
static void scrub_to(App *app, double y)
{
    if (app->sound == NULL || app->sound_muted)
        return;
    if (app->scrubber == NULL) {
        app->scrubber = scrubber_new_for_system();
        app->no_sound_output = app->scrubber == NULL;
    }
    if (app->scrubber == NULL)
        return;

    guint rate;
    gsize count;
    gint16 *grain = sound_grain(app->sound, xsheet_sound_time_at(app->shot->sound_start, y),
                                SCRUB_GRAIN_SECONDS, &rate, &count);

    if (grain != NULL)
        scrubber_play(app->scrubber, grain, count, rate);
    g_free(grain);
}

static gboolean on_xsheet_button_release(GtkWidget *widget, GdkEventButton *event,
                                         gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (event->button == GDK_BUTTON_PRIMARY)
        app->scrubbing = FALSE;
    return TRUE;
}

/* Dragging along the sound column keeps the sheet on the row under the pointer and
 * plays the sound there. */
static gboolean on_xsheet_motion(GtkWidget *widget, GdkEventMotion *event, gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (!app->scrubbing)
        return FALSE;

    guint frames = xsheet_frame_count(app->shot);
    int row = event->y < 0 ? 0 : xsheet_frame_at(frames, event->y);

    if (row < 0)
        row = (int)frames;
    if (shot_select_frame(app->shot, (guint)row)) {
        app->entry_len = 0;
        show_current_drawing(app);
    }
    scrub_to(app, event->y);
    return TRUE;
}

static gboolean on_xsheet_button_press(GtkWidget *widget, GdkEventButton *event,
                                       gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (event->button != GDK_BUTTON_PRIMARY ||
        (event->type != GDK_BUTTON_PRESS && event->type != GDK_2BUTTON_PRESS))
        return FALSE;

    stop_playback(app);
    XSheetHit hit = xsheet_hit(app->shot, event->x, event->y);
    if (hit.part == XSHEET_PART_NONE)
        return TRUE;
    if (event->type == GDK_2BUTTON_PRESS) {
        /* The first click of the pair has already put the sheet on the row. */
        if (hit.sound && (guint)hit.frame == app->shot->frame)
            label_sound_frame(app, app->shot->frame);
        return TRUE;
    }
    if (hit.sound) {
        app->scrubbing = TRUE;
        scrub_to(app, event->y);
    }

    app->entry_len = 0;
    gboolean moved = shot_select_level(app->shot, (guint)hit.level);
    moved = shot_select_frame(app->shot, (guint)hit.frame) || moved;
    gboolean held = FALSE;
    if (hit.part == XSHEET_PART_SHORTER)
        held = shot_hold_less(app->shot, (guint)hit.frame);
    else if (hit.part == XSHEET_PART_LONGER)
        held = shot_hold_more(app->shot, (guint)hit.frame);

    if ((hit.part == XSHEET_PART_SHORTER || hit.part == XSHEET_PART_LONGER) &&
        shot_is_locked(app->shot))
        beep(app);
    if (moved)
        show_current_drawing(app);
    else if (held)
        refresh_after_frame_edit(app);
    else
        update_xsheet(app);
    return TRUE;
}

static void on_add_drawing_clicked(GtkButton *button, gpointer user_data)
{
    App *app = user_data;
    (void)button;

    stop_playback(app);
    if (shot_add_drawing(app->shot) == NULL)
        beep(app);
    show_current_drawing(app);
}

static void on_add_level(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    shot_add_level(app->shot);
    show_current_drawing(app);
}

static void on_delete_level(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_delete_level(app->shot))
        show_current_drawing(app);
}

static void move_level(App *app, int delta)
{
    stop_playback(app);
    if (shot_move_level(app->shot, delta))
        show_current_drawing(app);
    else
        beep(app);
}

static void on_move_level_up(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    move_level(user_data, +1);
}

static void on_move_level_down(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    move_level(user_data, -1);
}

static void toggle_level_visibility(App *app)
{
    const Level *level = g_ptr_array_index(app->shot->levels, app->shot->level);

    stop_playback(app);
    if (shot_set_level_hidden(app->shot, app->shot->level, !level->hidden))
        show_current_drawing(app);
}

static void on_toggle_level_visibility(GSimpleAction *action, GVariant *parameter,
                                       gpointer user_data)
{
    (void)action;
    (void)parameter;
    toggle_level_visibility(user_data);
}

static void toggle_level_lock(App *app)
{
    stop_playback(app);
    if (shot_set_level_locked(app->shot, app->shot->level, !shot_is_locked(app->shot)))
        show_current_drawing(app);
}

static void on_toggle_level_lock(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    toggle_level_lock(user_data);
}

static void on_add_level_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    on_add_level(NULL, NULL, user_data);
}

/* A picture that can be read as a PNG, or NULL with the reason in error. */
static cairo_surface_t *read_picture(const char *path, GError **error)
{
    cairo_surface_t *picture = cairo_image_surface_create_from_png(path);
    cairo_status_t status = cairo_surface_status(picture);

    if (status == CAIRO_STATUS_SUCCESS)
        return picture;
    cairo_surface_destroy(picture);
    if (status == CAIRO_STATUS_FILE_NOT_FOUND)
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_NOENT, "The file doesn\u2019t exist.");
    else if (status == CAIRO_STATUS_READ_ERROR)
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                    "The file can\u2019t be read as a PNG picture.");
    else
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED, "%s",
                    cairo_status_to_string(status));
    return NULL;
}

static void show_error(App *app, const char *message, const GError *error);
static void show_message(App *app, const char *message, const char *format, ...)
    G_GNUC_PRINTF(3, 4);

static void on_set_background(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    GtkFileChooserNative *chooser = gtk_file_chooser_native_new(
        "Choose Background Picture", GTK_WINDOW(app->window), GTK_FILE_CHOOSER_ACTION_OPEN,
        "_Choose", "_Cancel");
    GtkFileChooser *fc = GTK_FILE_CHOOSER(chooser);
    GtkFileFilter *png = gtk_file_filter_new();

    gtk_file_filter_set_name(png, "PNG pictures");
    gtk_file_filter_add_mime_type(png, "image/png");
    gtk_file_filter_add_pattern(png, "*.png");
    gtk_file_chooser_add_filter(fc, png);
    if (app->shot->background != NULL)
        gtk_file_chooser_set_filename(fc, app->shot->background);
    else if (app->path != NULL) {
        char *dir = g_path_get_dirname(app->path);
        gtk_file_chooser_set_current_folder(fc, dir);
        g_free(dir);
    }

    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(fc);
        GError *error = NULL;
        cairo_surface_t *picture = read_picture(path, &error);

        stop_playback(app);
        if (picture == NULL) {
            char *name = g_filename_display_name(path);
            char *message = g_strdup_printf("Couldn\u2019t use \u201c%s\u201d", name);
            show_error(app, message, error);
            g_free(message);
            g_free(name);
            g_error_free(error);
        } else {
            cairo_surface_destroy(picture);
            if (!shot_set_background(app->shot, path))
                refresh_background(app, TRUE); /* the same file, perhaps changed */
            show_current_drawing(app);
        }
        g_free(path);
    }
    g_object_unref(chooser);
}

static void on_remove_background(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_set_background(app->shot, NULL))
        show_current_drawing(app);
}

static void on_reload_background(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    refresh_background(app, TRUE);
    show_current_drawing(app);
}

static void on_set_sound(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    GtkFileChooserNative *chooser = gtk_file_chooser_native_new(
        "Choose Sound", GTK_WINDOW(app->window), GTK_FILE_CHOOSER_ACTION_OPEN, "_Choose",
        "_Cancel");
    GtkFileChooser *fc = GTK_FILE_CHOOSER(chooser);
    GtkFileFilter *wav = gtk_file_filter_new();

    gtk_file_filter_set_name(wav, "WAV recordings");
    gtk_file_filter_add_mime_type(wav, "audio/x-wav");
    gtk_file_filter_add_mime_type(wav, "audio/wav");
    gtk_file_filter_add_pattern(wav, "*.wav");
    gtk_file_filter_add_pattern(wav, "*.WAV");
    gtk_file_chooser_add_filter(fc, wav);
    if (app->shot->sound != NULL)
        gtk_file_chooser_set_filename(fc, app->shot->sound);
    else if (app->path != NULL) {
        char *dir = g_path_get_dirname(app->path);
        gtk_file_chooser_set_current_folder(fc, dir);
        g_free(dir);
    }

    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(fc);
        GError *error = NULL;
        Sound *sound = sound_load(path, &error);

        stop_playback(app);
        if (sound == NULL) {
            char *name = g_filename_display_name(path);
            char *message = g_strdup_printf("Couldn\u2019t use \u201c%s\u201d", name);
            show_error(app, message, error);
            g_free(message);
            g_free(name);
            g_error_free(error);
        } else {
            sound_free(sound);
            if (!shot_set_sound(app->shot, path))
                refresh_sound(app, TRUE); /* the same file, perhaps changed */
            show_current_drawing(app);
        }
        g_free(path);
    }
    g_object_unref(chooser);
}

static void on_remove_sound(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_set_sound(app->shot, NULL))
        show_current_drawing(app);
}

/* Asks what to label the sheet's frame with, to mark a sound there, showing the label it
 * has now; leaving the label empty takes it off. */
static void label_sound_frame(App *app, guint frame)
{
    if (frame >= shot_frame_count(app->shot)) {
        beep(app);
        return;
    }
    stop_playback(app);

    char *title = g_strdup_printf("Label Frame %u", frame + 1);
    GtkWidget *dialog = gtk_dialog_new_with_buttons(
        title, GTK_WINDOW(app->window), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel", GTK_RESPONSE_CANCEL, "_Label", GTK_RESPONSE_ACCEPT, NULL);
    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    GtkWidget *entry = gtk_entry_new();
    GtkWidget *hint = gtk_label_new("A sound or mouth shape, such as p or th. Leave it empty "
                                    "to take the label off.");
    const char *current = shot_sound_label_at(app->shot, frame);

    g_free(title);
    gtk_entry_set_max_length(GTK_ENTRY(entry), SOUND_LABEL_MAX_CHARS);
    gtk_entry_set_width_chars(GTK_ENTRY(entry), SOUND_LABEL_MAX_CHARS + 2);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    if (current != NULL)
        gtk_entry_set_text(GTK_ENTRY(entry), current);
    gtk_label_set_xalign(GTK_LABEL(hint), 0);
    gtk_box_set_spacing(GTK_BOX(area), 8);
    gtk_container_set_border_width(GTK_CONTAINER(area), 12);
    gtk_box_pack_start(GTK_BOX(area), entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(area), hint, FALSE, FALSE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_widget_show_all(area);

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        const char *text = gtk_entry_get_text(GTK_ENTRY(entry));

        if (shot_set_sound_label(app->shot, frame, text))
            show_current_drawing(app);
        else if (g_strcmp0(text, current != NULL ? current : "") != 0)
            beep(app);
    }
    gtk_widget_destroy(dialog);
}

static void on_label_sound_frame(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    label_sound_frame(app, app->shot->frame);
}

/* Puts the start of the sound on the frame the sheet is on, with the labels beside it
 * moving along. */
static void on_start_sound_here(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (app->shot->sound == NULL || app->shot->frame == app->shot->sound_start)
        return;
    if (!shot_can_move_sound_to(app->shot, app->shot->frame)) {
        beep(app);
        if (app->shot->frame < shot_frame_count(app->shot)) {
            guint first = G_MAXUINT;

            for (guint i = 0; i < app->shot->sound_labels->len; i++)
                first = MIN(first, g_array_index(app->shot->sound_labels, SoundLabel, i).frame);
            if (first < G_MAXUINT && first + app->shot->frame < app->shot->sound_start)
                show_message(app, "Couldn\u2019t move the sound there",
                             "The label on frame %u would be moved to before the first frame. "
                             "Move or take off the labels at the start first.", first + 1);
        }
        return;
    }
    if (shot_set_sound_start(app->shot, app->shot->frame))
        show_current_drawing(app);
}

static void on_remove_sound_label(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_set_sound_label(app->shot, app->shot->frame, NULL))
        show_current_drawing(app);
}

static void on_undo(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_undo(app->shot))
        show_current_drawing(app);
}

static void on_redo(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_redo(app->shot))
        show_current_drawing(app);
}

static void on_delete_drawing(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_delete_drawing(app->shot))
        show_current_drawing(app);
}

static void on_delete_frame(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_delete_frame(app->shot, app->shot->frame))
        show_current_drawing(app);
}

static void on_sound_muted_changed(GSimpleAction *action, GVariant *value, gpointer user_data)
{
    App *app = user_data;

    g_simple_action_set_state(action, value);
    app->sound_muted = g_variant_get_boolean(value);
    if (app->audio_loop != NULL)
        audio_loop_set_muted(app->audio_loop, app->sound_muted);
    update_title(app);
    gtk_widget_queue_draw(app->xsheet_header);
    gtk_widget_queue_draw(app->xsheet);
}

static void on_camera_view_changed(GSimpleAction *action, GVariant *value, gpointer user_data)
{
    App *app = user_data;

    g_simple_action_set_state(action, value);
    app->camera_view = g_variant_get_boolean(value);
    end_drag(app);
    app->cache_valid = FALSE;
    update_title(app);
    gtk_widget_queue_draw(app->canvas);
}

/* Marks the frame the sheet is on with the camera where it is on that frame, as a
 * position it stops at or passes through. */
static void set_camera_position(App *app, gboolean passing)
{
    stop_playback(app);
    if (shot_set_camera_passing(app->shot, app->shot->frame, passing)) {
        app->cache_valid = FALSE;
        update_title(app);
        gtk_widget_queue_draw(app->canvas);
        gtk_widget_queue_draw(app->xsheet);
    }
}

static void on_set_camera_position(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    set_camera_position(user_data, FALSE);
}

static void on_set_camera_passing(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    set_camera_position(user_data, TRUE);
}

/* Goes along the sheet to the next camera position, or the previous, of either kind. */
static void go_to_camera_position(App *app, gboolean forward)
{
    guint frame;

    stop_playback(app);
    app->entry_len = 0;
    if (!(forward ? shot_next_camera_key(app->shot, app->shot->frame, &frame)
                  : shot_previous_camera_key(app->shot, app->shot->frame, &frame))) {
        beep(app);
        return;
    }
    shot_select_frame(app->shot, frame);
    show_current_drawing(app);
}

static void on_next_camera_position(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    go_to_camera_position(user_data, TRUE);
}

static void on_previous_camera_position(GSimpleAction *action, GVariant *parameter,
                                        gpointer user_data)
{
    (void)action;
    (void)parameter;
    go_to_camera_position(user_data, FALSE);
}

static void on_remove_camera_position(GSimpleAction *action, GVariant *parameter,
                                      gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_remove_camera_key(app->shot, app->shot->frame)) {
        app->cache_valid = FALSE;
        update_title(app);
        gtk_widget_queue_draw(app->canvas);
        gtk_widget_queue_draw(app->xsheet);
    }
}

static void on_mark_first(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    if (shot_mark_first(app->shot, app->shot->frame)) {
        update_title(app);
        gtk_widget_queue_draw(app->xsheet);
    }
}

static void on_mark_last(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    if (shot_mark_last(app->shot, app->shot->frame)) {
        update_title(app);
        gtk_widget_queue_draw(app->xsheet);
    }
}

static void on_clear_marks(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    if (shot_clear_marks(app->shot)) {
        update_title(app);
        gtk_widget_queue_draw(app->xsheet);
    }
}

static void on_insert_frame(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    stop_playback(app);
    if (shot_insert_frame(app->shot, app->shot->frame))
        show_current_drawing(app);
}

static void show_error(App *app, const char *message, const GError *error)
{
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(app->window), GTK_DIALOG_MODAL,
                                               GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "%s",
                                               message);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", error->message);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

static void show_message(App *app, const char *message, const char *format, ...)
{
    va_list args;

    va_start(args, format);
    char *detail = g_strdup_vprintf(format, args);
    va_end(args);
    GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(app->window), GTK_DIALOG_MODAL,
                                               GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE, "%s",
                                               message);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", detail);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
    g_free(detail);
}

static void add_shot_filters(GtkFileChooser *chooser, gboolean include_all)
{
    GtkFileFilter *shots = gtk_file_filter_new();
    gtk_file_filter_set_name(shots, "Animation Studio shots");
    gtk_file_filter_add_pattern(shots, "*" SHOT_FILE_EXTENSION);
    gtk_file_chooser_add_filter(chooser, shots);

    if (include_all) {
        GtkFileFilter *all = gtk_file_filter_new();
        gtk_file_filter_set_name(all, "All files");
        gtk_file_filter_add_pattern(all, "*");
        gtk_file_chooser_add_filter(chooser, all);
    }
}

static gboolean save_to(App *app, const char *path)
{
    GError *error = NULL;

    if (!shot_save(app->shot, path, &error)) {
        char *name = g_filename_display_name(path);
        char *message = g_strdup_printf("Couldn\u2019t save \u201c%s\u201d", name);
        show_error(app, message, error);
        g_free(message);
        g_free(name);
        g_error_free(error);
        return FALSE;
    }
    if (path != app->path) {
        g_free(app->path);
        app->path = g_strdup(path);
    }
    app->saved_state = shot_edit_state(app->shot);
    /* Points dragged after this would change the saved stroke without a new
     * edit, so the shot would look saved when it isn't. End the stroke here. */
    end_drag(app);
    update_title(app);
    return TRUE;
}

/* Returns FALSE if the user cancelled or the save failed. */
static gboolean save_as(App *app)
{
    GtkFileChooserNative *chooser = gtk_file_chooser_native_new(
        "Save Shot", GTK_WINDOW(app->window), GTK_FILE_CHOOSER_ACTION_SAVE, "_Save", "_Cancel");
    GtkFileChooser *fc = GTK_FILE_CHOOSER(chooser);
    gboolean saved = FALSE;

    gtk_file_chooser_set_do_overwrite_confirmation(fc, TRUE);
    add_shot_filters(fc, FALSE);
    if (app->path != NULL)
        gtk_file_chooser_set_filename(fc, app->path);
    else
        gtk_file_chooser_set_current_name(fc, "Untitled" SHOT_FILE_EXTENSION);

    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(fc);
        saved = save_to(app, path);
        g_free(path);
    }
    g_object_unref(chooser);
    return saved;
}

static gboolean save(App *app)
{
    if (app->path == NULL)
        return save_as(app);
    return save_to(app, app->path);
}

/* Asks what to do with unsaved changes. Returns TRUE if it is fine to throw
 * the current shot away now: it was saved, or the user chose not to save. */
static gboolean ok_to_discard(App *app)
{
    if (!is_modified(app))
        return TRUE;

    char *name = app->path ? g_filename_display_basename(app->path) : g_strdup("Untitled");
    GtkWidget *dialog = gtk_message_dialog_new(
        GTK_WINDOW(app->window), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE,
        "Save changes to \u201c%s\u201d first?", name);
    g_free(name);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
                                             "If you don\u2019t save, your changes will be lost.");
    gtk_dialog_add_buttons(GTK_DIALOG(dialog), "_Don\u2019t Save", GTK_RESPONSE_REJECT,
                           "_Cancel", GTK_RESPONSE_CANCEL, "_Save", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    int response = gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);

    switch (response) {
    case GTK_RESPONSE_REJECT:
        return TRUE;
    case GTK_RESPONSE_ACCEPT:
        return save(app);
    default:
        return FALSE;
    }
}

/* If the file doesn't exist and missing_is_new is set, starts a blank shot
 * that will be saved there. */
static void open_path(App *app, const char *path, gboolean missing_is_new)
{
    GError *error = NULL;
    Shot *shot = shot_load(path, &error);

    if (shot != NULL) {
        replace_shot(app, shot, path);
        return;
    }
    if (missing_is_new && g_error_matches(error, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
        replace_shot(app, shot_new(), path);
    } else {
        char *name = g_filename_display_name(path);
        char *message = g_strdup_printf("Couldn\u2019t open \u201c%s\u201d", name);
        show_error(app, message, error);
        g_free(message);
        g_free(name);
    }
    g_error_free(error);
}

static void on_new(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    if (ok_to_discard(app))
        replace_shot(app, shot_new(), NULL);
}

static void on_open(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    if (!ok_to_discard(app))
        return;

    GtkFileChooserNative *chooser = gtk_file_chooser_native_new(
        "Open Shot", GTK_WINDOW(app->window), GTK_FILE_CHOOSER_ACTION_OPEN, "_Open", "_Cancel");
    add_shot_filters(GTK_FILE_CHOOSER(chooser), TRUE);
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
        open_path(app, path, FALSE);
        g_free(path);
    }
    g_object_unref(chooser);
}

static void on_save(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    save(user_data);
}

static void on_save_as(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    (void)action;
    (void)parameter;
    save_as(user_data);
}

static void on_quit(GSimpleAction *action, GVariant *parameter, gpointer user_data)
{
    App *app = user_data;
    (void)action;
    (void)parameter;

    if (ok_to_discard(app))
        gtk_widget_destroy(app->window);
}

static gboolean on_window_delete(GtkWidget *widget, GdkEvent *event, gpointer user_data)
{
    (void)widget;
    (void)event;
    return !ok_to_discard(user_data);
}

static GtkWidget *menu_button(const char *label, GMenu *menu)
{
    GtkWidget *button = gtk_menu_button_new();
    gtk_button_set_label(GTK_BUTTON(button), label);
    gtk_menu_button_set_use_popover(GTK_MENU_BUTTON(button), FALSE);
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(button), G_MENU_MODEL(menu));
    gtk_widget_set_can_focus(button, FALSE);
    return button;
}

static GtkWidget *edit_menu_button(void)
{
    GMenu *menu = g_menu_new();
    g_menu_append(menu, "_Undo", "win.undo");
    g_menu_append(menu, "_Redo", "win.redo");
    GMenu *frame = g_menu_new();
    g_menu_append(frame, "_Insert Frame", "win.insert-frame");
    g_menu_append(frame, "Delete _Frame", "win.delete-frame");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(frame));
    g_object_unref(frame);
    GMenu *camera = g_menu_new();
    g_menu_append(camera, "Camera _View", "win.camera-view");
    g_menu_append(camera, "_Next Camera Position", "win.next-camera-position");
    g_menu_append(camera, "Pre_vious Camera Position", "win.previous-camera-position");
    g_menu_append(camera, "Set Camera _Position", "win.set-camera-position");
    g_menu_append(camera, "Set Camera Position to Pass _Through", "win.set-camera-passing");
    g_menu_append(camera, "Remove Camera Positi_on", "win.remove-camera-position");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(camera));
    g_object_unref(camera);
    GMenu *marks = g_menu_new();
    g_menu_append(marks, "Mark _First Frame", "win.mark-first");
    g_menu_append(marks, "Mark _Last Frame", "win.mark-last");
    g_menu_append(marks, "_Clear Marks", "win.clear-marks");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(marks));
    g_object_unref(marks);
    GMenu *drawing = g_menu_new();
    g_menu_append(drawing, "_Delete Drawing", "win.delete-drawing");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(drawing));
    g_object_unref(drawing);
    GMenu *background = g_menu_new();
    g_menu_append(background, "Set _Background\u2026", "win.set-background");
    g_menu_append(background, "Reload Back_ground", "win.reload-background");
    g_menu_append(background, "Remove Backgrou_nd", "win.remove-background");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(background));
    g_object_unref(background);
    GMenu *sound = g_menu_new();
    g_menu_append(sound, "Set _Sound\u2026", "win.set-sound");
    g_menu_append(sound, "Remove Sou_nd", "win.remove-sound");
    g_menu_append(sound, "Start Sound _Here", "win.start-sound-here");
    g_menu_append(sound, "Mute Soun_d", "win.mute-sound");
    g_menu_append(sound, "Lab_el Sound Frame\u2026", "win.label-sound-frame");
    g_menu_append(sound, "Remove Sound _Label", "win.remove-sound-label");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(sound));
    g_object_unref(sound);
    GMenu *level = g_menu_new();
    g_menu_append(level, "Add _Level", "win.add-level");
    g_menu_append(level, "Delete L_evel", "win.delete-level");
    g_menu_append(level, "Move Level _Up", "win.move-level-up");
    g_menu_append(level, "Move Level _Down", "win.move-level-down");
    g_menu_append(level, "Hide or Sho_w Level", "win.toggle-level-visibility");
    g_menu_append(level, "Loc_k or Unlock Level", "win.toggle-level-lock");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(level));
    g_object_unref(level);
    GtkWidget *button = menu_button("Edit", menu);
    g_object_unref(menu);
    return button;
}

static GtkWidget *file_menu_button(void)
{
    GMenu *menu = g_menu_new();
    GMenu *files = g_menu_new();
    GMenu *quit = g_menu_new();

    g_menu_append(files, "_New", "win.new");
    g_menu_append(files, "_Open\u2026", "win.open");
    g_menu_append(files, "_Save", "win.save");
    g_menu_append(files, "Save _As\u2026", "win.save-as");
    g_menu_append(quit, "_Quit", "win.quit");
    g_menu_append_section(menu, NULL, G_MENU_MODEL(files));
    g_menu_append_section(menu, NULL, G_MENU_MODEL(quit));

    GtkWidget *button = menu_button("File", menu);

    g_object_unref(quit);
    g_object_unref(files);
    g_object_unref(menu);
    return button;
}

#define ENTRY_MAX_DIGITS 4

static gboolean type_digit(App *app, int digit)
{
    stop_playback(app);
    if (app->entry_len < ENTRY_MAX_DIGITS)
        app->entry[app->entry_len++] = (char)('0' + digit);
    gtk_widget_queue_draw(app->xsheet);
    return TRUE;
}

/* Shoots the drawing whose number was typed on the frame the sheet is on, and
 * on the frame after it too when on twos, then moves down past them so the next
 * number can be typed straight away. */
static void commit_entry(App *app)
{
    guint number = 0;

    if (app->entry_len == 0)
        return;
    for (guint i = 0; i < app->entry_len; i++)
        number = number * 10 + (guint)(app->entry[i] - '0');
    app->entry_len = 0;

    if (number < 1 || number > shot_count(app->shot) || shot_is_locked(app->shot)) {
        beep(app);
        gtk_widget_queue_draw(app->xsheet);
        return;
    }
    guint start = app->shot->frame;

    shot_shoot_drawing(app->shot, start, number - 1, app->step);
    shot_select_frame(app->shot, MIN(start + app->step, shot_frame_count(app->shot)));
    show_current_drawing(app);
}

static void on_step_toggled(GtkToggleButton *button, gpointer user_data)
{
    App *app = user_data;

    if (gtk_toggle_button_get_active(button))
        app->step = button == GTK_TOGGLE_BUTTON(app->twos_button) ? 2 : 1;
    if (app->xsheet != NULL)
        gtk_widget_queue_draw(app->xsheet);
}

static void set_tool(App *app, Tool tool)
{
    if (tool == app->tool)
        return;
    app->tool = tool;
    end_drag(app);
    if (tool != TOOL_FILL && app->take_colour_off)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->take_colour_off_button), FALSE);
    app->camera_cursor = NULL;
    set_canvas_cursor(app, tool == TOOL_ERASER ? "crosshair" : tool == TOOL_FILL ? "cell" : NULL);
    gtk_widget_queue_draw(app->canvas);
}

static void on_tool_toggled(GtkToggleButton *button, gpointer user_data)
{
    App *app = user_data;

    if (gtk_toggle_button_get_active(button))
        set_tool(app, button == GTK_TOGGLE_BUTTON(app->eraser_button) ? TOOL_ERASER
                      : button == GTK_TOGGLE_BUTTON(app->fill_button) ? TOOL_FILL
                      : button == GTK_TOGGLE_BUTTON(app->camera_button) ? TOOL_CAMERA
                                                                        : TOOL_PENCIL);
}

static void on_swatch_toggled(GtkToggleButton *button, gpointer user_data)
{
    App *app = user_data;

    for (guint i = 0; i < PALETTE_SIZE; i++) {
        gtk_widget_queue_draw(gtk_bin_get_child(GTK_BIN(app->swatches[i])));
        if (gtk_toggle_button_get_active(button) && app->swatches[i] == GTK_WIDGET(button))
            app->colour = i;
    }
}

/* Clicking a colour, even the one already picked, is to use it: not to take
 * colour out, and not to erase. */
static void on_swatch_clicked(GtkButton *button, gpointer user_data)
{
    App *app = user_data;
    (void)button;

    if (app->take_colour_off)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->take_colour_off_button), FALSE);
    if (app->tool == TOOL_ERASER)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->pencil_button), TRUE);
}

static void on_take_colour_off_toggled(GtkToggleButton *button, gpointer user_data)
{
    App *app = user_data;

    app->take_colour_off = gtk_toggle_button_get_active(button);
    if (app->take_colour_off)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->fill_button), TRUE);
}

static gboolean on_swatch_draw(GtkWidget *widget, cairo_t *cr, gpointer user_data)
{
    App *app = user_data;
    guint index = (guint)GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(widget), "colour"));
    double width = gtk_widget_get_allocated_width(widget);
    double height = gtk_widget_get_allocated_height(widget);
    guint32 rgb = PALETTE[index].rgb;

    cairo_rectangle(cr, 3, 3, width - 6, height - 6);
    cairo_set_source_rgb(cr, ((rgb >> 16) & 0xff) / 255.0, ((rgb >> 8) & 0xff) / 255.0,
                         (rgb & 0xff) / 255.0);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);
    if (app->colour == index) {
        cairo_rectangle(cr, 1, 1, width - 2, height - 2);
        cairo_set_source_rgb(cr, 1.0, 0.70, 0.15);
        cairo_set_line_width(cr, 2.5);
        cairo_stroke(cr);
    }
    return TRUE;
}

static gboolean on_window_key_press(GtkWidget *widget, GdkEventKey *event,
                                    gpointer user_data)
{
    App *app = user_data;
    GdkModifierType mods = event->state & gtk_accelerator_get_default_mod_mask();
    gboolean changed;
    (void)widget;

    /* + is Shift+= on many keyboards, so Shift doesn't count against the hold keys. */
    if ((mods & ~GDK_SHIFT_MASK) == 0) {
        int delta = 0;

        switch (event->keyval) {
        case GDK_KEY_plus:
        case GDK_KEY_equal:
        case GDK_KEY_KP_Add:
            delta = +1;
            break;
        case GDK_KEY_minus:
        case GDK_KEY_KP_Subtract:
            delta = -1;
            break;
        default:
            break;
        }
        if (delta != 0) {
            stop_playback(app);
            if (shot_is_locked(app->shot))
                beep(app);
            else if (delta > 0 ? shot_hold_more(app->shot, app->shot->frame)
                          : shot_hold_less(app->shot, app->shot->frame))
                refresh_after_frame_edit(app);
            return TRUE;
        }
    }
    if (mods != 0)
        return FALSE;

    if (event->keyval >= GDK_KEY_0 && event->keyval <= GDK_KEY_9)
        return type_digit(app, (int)(event->keyval - GDK_KEY_0));
    if (event->keyval >= GDK_KEY_KP_0 && event->keyval <= GDK_KEY_KP_9)
        return type_digit(app, (int)(event->keyval - GDK_KEY_KP_0));

    switch (event->keyval) {
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
        commit_entry(app);
        return TRUE;
    case GDK_KEY_BackSpace:
        if (app->entry_len == 0)
            return FALSE;
        app->entry_len--;
        gtk_widget_queue_draw(app->xsheet);
        return TRUE;
    case GDK_KEY_Up:
    case GDK_KEY_Down:
        stop_playback(app);
        app->entry_len = 0;
        if (event->keyval == GDK_KEY_Up) {
            if (app->shot->frame == 0)
                return TRUE;
            changed = shot_select_frame(app->shot, app->shot->frame - 1);
        } else {
            changed = shot_select_frame(app->shot, app->shot->frame + 1);
        }
        if (!changed)
            update_xsheet(app);
        break;
    case GDK_KEY_space:
        if (!app->space_down) {
            if (app->playing)
                stop_playback(app);
            else
                start_playback(app);
        }
        app->space_down = TRUE;
        return TRUE;
    case GDK_KEY_Escape:
        if (app->entry_len > 0) {
            app->entry_len = 0;
            gtk_widget_queue_draw(app->xsheet);
        } else {
            stop_playback(app);
        }
        return TRUE;
    case GDK_KEY_Left:
    case GDK_KEY_comma:
        stop_playback(app);
        changed = shot_step(app->shot, -1);
        break;
    case GDK_KEY_Right:
    case GDK_KEY_period:
        stop_playback(app);
        changed = shot_step(app->shot, +1);
        break;
    case GDK_KEY_Page_Up:
    case GDK_KEY_Page_Down:
        stop_playback(app);
        if (event->keyval == GDK_KEY_Page_Up)
            changed = shot_select_level(app->shot, app->shot->level + 1);
        else
            changed = app->shot->level > 0 && shot_select_level(app->shot, app->shot->level - 1);
        break;
    case GDK_KEY_Home:
        stop_playback(app);
        changed = shot_go_to(app->shot, 0);
        break;
    case GDK_KEY_End:
        stop_playback(app);
        changed = shot_go_to(app->shot, shot_count(app->shot) - 1);
        break;
    case GDK_KEY_t:
    case GDK_KEY_T:
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->step == 2 ? app->ones_button
                                                                      : app->twos_button),
                                     TRUE);
        return TRUE;
    case GDK_KEY_e:
    case GDK_KEY_E:
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->tool == TOOL_ERASER
                                                           ? app->pencil_button
                                                           : app->eraser_button),
                                     TRUE);
        return TRUE;
    case GDK_KEY_f:
    case GDK_KEY_F:
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->tool == TOOL_FILL
                                                           ? app->pencil_button
                                                           : app->fill_button),
                                     TRUE);
        return TRUE;
    case GDK_KEY_c:
    case GDK_KEY_C:
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->tool == TOOL_CAMERA
                                                           ? app->pencil_button
                                                           : app->camera_button),
                                     TRUE);
        return TRUE;
    case GDK_KEY_b:
    case GDK_KEY_B:
        app->wash_background = !app->wash_background;
        app->cache_valid = FALSE;
        update_title(app);
        gtk_widget_queue_draw(app->canvas);
        return TRUE;
    case GDK_KEY_l:
    case GDK_KEY_L:
        toggle_level_lock(app);
        return TRUE;
    case GDK_KEY_h:
    case GDK_KEY_H:
        toggle_level_visibility(app);
        return TRUE;
    case GDK_KEY_o:
    case GDK_KEY_O:
        app->light_box = !app->light_box;
        app->cache_valid = FALSE;
        update_title(app);
        gtk_widget_queue_draw(app->canvas);
        return TRUE;
    default:
        return FALSE;
    }

    if (changed)
        show_current_drawing(app);
    return TRUE;
}

static gboolean on_window_key_release(GtkWidget *widget, GdkEventKey *event,
                                      gpointer user_data)
{
    App *app = user_data;
    (void)widget;

    if (event->keyval == GDK_KEY_space)
        app->space_down = FALSE;
    return FALSE;
}

/* The row of colours under the paper, one radio button for each. */
static GtkWidget *palette_bar(App *app)
{
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GSList *group = NULL;

    gtk_widget_set_halign(bar, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_bottom(bar, 6);
    gtk_widget_set_margin_top(bar, 2);
    for (guint i = 0; i < PALETTE_SIZE; i++) {
        GtkWidget *button = gtk_radio_button_new(group);
        GtkWidget *swatch = gtk_drawing_area_new();

        group = gtk_radio_button_get_group(GTK_RADIO_BUTTON(button));
        app->swatches[i] = button;
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(button), FALSE);
        gtk_widget_set_can_focus(button, FALSE);
        char *tip = g_strdup_printf("%s\nThe pencil draws in the picked colour, and Fill pours it "
                                    "into the closed shape you click", PALETTE[i].name);
        gtk_widget_set_tooltip_text(button, tip);
        g_free(tip);
        gtk_widget_set_size_request(swatch, 26, 22);
        g_object_set_data(G_OBJECT(swatch), "colour", GUINT_TO_POINTER(i));
        g_signal_connect(swatch, "draw", G_CALLBACK(on_swatch_draw), app);
        gtk_container_add(GTK_CONTAINER(button), swatch);
        gtk_box_pack_start(GTK_BOX(bar), button, FALSE, FALSE, 0);
    }
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(app->swatches[app->colour]), TRUE);
    for (guint i = 0; i < PALETTE_SIZE; i++) {
        g_signal_connect(app->swatches[i], "toggled", G_CALLBACK(on_swatch_toggled), app);
        g_signal_connect(app->swatches[i], "clicked", G_CALLBACK(on_swatch_clicked), app);
    }

    app->take_colour_off_button = gtk_toggle_button_new_with_label("Take colour off");
    gtk_widget_set_can_focus(app->take_colour_off_button, FALSE);
    gtk_widget_set_margin_start(app->take_colour_off_button, 12);
    gtk_widget_set_tooltip_text(app->take_colour_off_button,
                                "With this on, clicking a coloured shape takes its colour back "
                                "out, the newest colour first; lines are left alone\n"
                                "With Fill, right-click or Shift+click does the same");
    g_signal_connect(app->take_colour_off_button, "toggled",
                     G_CALLBACK(on_take_colour_off_toggled), app);
    gtk_box_pack_start(GTK_BOX(bar), app->take_colour_off_button, FALSE, FALSE, 0);
    return bar;
}

static void create_window(App *app, GtkApplication *gtk_app)
{
    static const GActionEntry actions[] = {
        { .name = "new", .activate = on_new },
        { .name = "open", .activate = on_open },
        { .name = "save", .activate = on_save },
        { .name = "save-as", .activate = on_save_as },
        { .name = "quit", .activate = on_quit },
        { .name = "undo", .activate = on_undo },
        { .name = "redo", .activate = on_redo },
        { .name = "delete-drawing", .activate = on_delete_drawing },
        { .name = "set-background", .activate = on_set_background },
        { .name = "remove-background", .activate = on_remove_background },
        { .name = "reload-background", .activate = on_reload_background },
        { .name = "set-sound", .activate = on_set_sound },
        { .name = "remove-sound", .activate = on_remove_sound },
        { .name = "start-sound-here", .activate = on_start_sound_here },
        { .name = "label-sound-frame", .activate = on_label_sound_frame },
        { .name = "remove-sound-label", .activate = on_remove_sound_label },
        { .name = "toggle-level-visibility", .activate = on_toggle_level_visibility },
        { .name = "toggle-level-lock", .activate = on_toggle_level_lock },
        { .name = "add-level", .activate = on_add_level },
        { .name = "delete-level", .activate = on_delete_level },
        { .name = "move-level-up", .activate = on_move_level_up },
        { .name = "move-level-down", .activate = on_move_level_down },
        { .name = "delete-frame", .activate = on_delete_frame },
        { .name = "insert-frame", .activate = on_insert_frame },
        { .name = "camera-view", .state = "false", .change_state = on_camera_view_changed },
        { .name = "mute-sound", .state = "false", .change_state = on_sound_muted_changed },
        { .name = "next-camera-position", .activate = on_next_camera_position },
        { .name = "previous-camera-position", .activate = on_previous_camera_position },
        { .name = "set-camera-position", .activate = on_set_camera_position },
        { .name = "set-camera-passing", .activate = on_set_camera_passing },
        { .name = "remove-camera-position", .activate = on_remove_camera_position },
        { .name = "mark-first", .activate = on_mark_first },
        { .name = "mark-last", .activate = on_mark_last },
        { .name = "clear-marks", .activate = on_clear_marks },
    };
    static const struct {
        const char *action;
        const char *accels[3];
    } shortcuts[] = {
        { "win.new", { "<Control>n", NULL } },
        { "win.open", { "<Control>o", NULL } },
        { "win.save", { "<Control>s", NULL } },
        { "win.save-as", { "<Control><Shift>s", NULL } },
        { "win.quit", { "<Control>q", NULL } },
        { "win.undo", { "<Control>z", NULL } },
        { "win.redo", { "<Control><Shift>z", "<Control>y", NULL } },
        { "win.delete-drawing", { "<Control>Delete", NULL } },
        { "win.move-level-up", { "<Control>Page_Up", NULL } },
        { "win.move-level-down", { "<Control>Page_Down", NULL } },
        { "win.delete-frame", { "Delete", "KP_Delete", NULL } },
        { "win.insert-frame", { "Insert", "KP_Insert", NULL } },
        { "win.camera-view", { "v", NULL } },
        { "win.mute-sound", { "n", NULL } },
        { "win.next-camera-position", { "<Control>Down", NULL } },
        { "win.previous-camera-position", { "<Control>Up", NULL } },
        { "win.set-camera-position", { "k", NULL } },
        { "win.set-camera-passing", { "j", NULL } },
        { "win.remove-camera-position", { "<Shift>k", NULL } },
        { "win.start-sound-here", { "s", NULL } },
        { "win.label-sound-frame", { "m", NULL } },
        { "win.remove-sound-label", { "<Shift>m", NULL } },
        { "win.mark-first", { "bracketleft", NULL } },
        { "win.mark-last", { "bracketright", NULL } },
        { "win.clear-marks", { "backslash", NULL } },
    };

    app->window = gtk_application_window_new(gtk_app);
    g_action_map_add_action_entries(G_ACTION_MAP(app->window), actions, G_N_ELEMENTS(actions),
                                    app);
    for (gsize i = 0; i < G_N_ELEMENTS(shortcuts); i++)
        gtk_application_set_accels_for_action(gtk_app, shortcuts[i].action,
                                              shortcuts[i].accels);
    gtk_window_set_default_size(GTK_WINDOW(app->window), 1024, 800);

    app->header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(app->header), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(app->window), app->header);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(app->header), file_menu_button());
    gtk_header_bar_pack_start(GTK_HEADER_BAR(app->header), edit_menu_button());

    GtkWidget *add_button = gtk_button_new_with_label("Add Drawing");
    gtk_widget_set_tooltip_text(add_button,
                                "Add a blank drawing after this one\n"
                                "Step through drawings with \u2190 \u2192 or , .\n"
                                "The drawing before shows through in red, the one after in green;\n"
                                "press O to switch the light box on or off");
    /* Keep keyboard focus off the button so the arrow keys always flip drawings. */
    gtk_widget_set_can_focus(add_button, FALSE);
    g_signal_connect(add_button, "clicked", G_CALLBACK(on_add_drawing_clicked), app);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(app->header), add_button);

    GtkWidget *add_level_button = gtk_button_new_with_label("Add Level");
    gtk_widget_set_tooltip_text(add_level_button,
                                "Add a level above this one, with its own drawings and its own "
                                "column on the exposure sheet\n"
                                "Every level shows on the paper; you draw on the selected one\n"
                                "Click a level's column, or press Page Up or Page Down, to "
                                "select it\n"
                                "Ctrl+Page Up and Ctrl+Page Down move it up or down the stack, "
                                "in front of or behind the others");
    gtk_widget_set_can_focus(add_level_button, FALSE);
    g_signal_connect(add_level_button, "clicked", G_CALLBACK(on_add_level_clicked), app);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(app->header), add_level_button);

    /* Whether a number typed on the sheet fills one frame or two. */
    app->ones_button = gtk_radio_button_new_with_label(NULL, "Ones");
    app->twos_button = gtk_radio_button_new_with_label_from_widget(
        GTK_RADIO_BUTTON(app->ones_button), "Twos");
    GtkWidget *step_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(step_box), "linked");
    GtkWidget *step_buttons[] = { app->ones_button, app->twos_button };
    for (gsize i = 0; i < G_N_ELEMENTS(step_buttons); i++) {
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(step_buttons[i]), FALSE);
        gtk_widget_set_can_focus(step_buttons[i], FALSE);
        gtk_box_pack_start(GTK_BOX(step_box), step_buttons[i], FALSE, FALSE, 0);
        g_signal_connect(step_buttons[i], "toggled", G_CALLBACK(on_step_toggled), app);
    }
    gtk_widget_set_tooltip_text(step_box,
                                "Whether each drawing number typed on the sheet fills one frame "
                                "(ones) or two (twos)\nPress T to switch");
    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(app->step == 2 ? app->twos_button : app->ones_button), TRUE);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(app->header), step_box);

    /* Pencil or eraser, for the left mouse button on the paper. */
    app->pencil_button = gtk_radio_button_new_with_label(NULL, "Pencil");
    app->eraser_button = gtk_radio_button_new_with_label_from_widget(
        GTK_RADIO_BUTTON(app->pencil_button), "Eraser");
    app->fill_button = gtk_radio_button_new_with_label_from_widget(
        GTK_RADIO_BUTTON(app->pencil_button), "Fill");
    app->camera_button = gtk_radio_button_new_with_label_from_widget(
        GTK_RADIO_BUTTON(app->pencil_button), "Camera");
    GtkWidget *tool_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(tool_box), "linked");
    GtkWidget *tool_buttons[] = { app->pencil_button, app->eraser_button, app->fill_button,
                                  app->camera_button };
    for (gsize i = 0; i < G_N_ELEMENTS(tool_buttons); i++) {
        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(tool_buttons[i]), FALSE);
        gtk_widget_set_can_focus(tool_buttons[i], FALSE);
        gtk_box_pack_start(GTK_BOX(tool_box), tool_buttons[i], FALSE, FALSE, 0);
    }
    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(app->tool == TOOL_ERASER ? app->eraser_button
                          : app->tool == TOOL_FILL ? app->fill_button
                          : app->tool == TOOL_CAMERA ? app->camera_button
                                                     : app->pencil_button),
        TRUE);
    for (gsize i = 0; i < G_N_ELEMENTS(tool_buttons); i++)
        g_signal_connect(tool_buttons[i], "toggled", G_CALLBACK(on_tool_toggled), app);
    gtk_widget_set_tooltip_text(tool_box,
                                "Pencil draws lines; eraser rubs out parts of the lines on "
                                "this drawing, and only this drawing\nPress E to switch\n"
                                "Fill pours the picked colour into the closed shape you click, "
                                "under the lines; right-click or Shift+click takes colour back "
                                "out\nPress F to switch\n"
                                "Camera shows the part of the paper the camera sees on the frame the "
                                "sheet is on: drag the frame to move it, or drag a corner to make "
                                "it larger or smaller. That sets the camera's position on this "
                                "frame, marked in the camera column of the sheet, and the camera "
                                "travels between the frames it is set on, easing to a stop at each "
                                "unless it is a passing position (K sets a stop without moving the "
                                "camera, J a passing position, Shift+K takes the position away; "
                                "Ctrl+Down and Ctrl+Up go to the next and previous position)\n"
                                "Press C to switch\n"
                                "Press V to see only what the camera sees, filling the view, "
                                "while you play and step through the shot");
    gtk_header_bar_pack_start(GTK_HEADER_BAR(app->header), tool_box);

    app->canvas = gtk_drawing_area_new();
    gtk_widget_set_size_request(app->canvas, 320, 240);
    gtk_widget_add_events(app->canvas, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                                           GDK_BUTTON1_MOTION_MASK | GDK_POINTER_MOTION_MASK |
                                           GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(app->canvas, "enter-notify-event", G_CALLBACK(on_canvas_crossing), app);
    g_signal_connect(app->canvas, "leave-notify-event", G_CALLBACK(on_canvas_crossing), app);
    g_signal_connect(app->canvas, "draw", G_CALLBACK(on_canvas_draw), app);
    g_signal_connect(app->canvas, "size-allocate", G_CALLBACK(on_canvas_size_allocate), app);
    g_signal_connect(app->canvas, "realize", G_CALLBACK(on_canvas_realize), app);
    g_signal_connect(app->canvas, "notify::scale-factor", G_CALLBACK(on_canvas_scale_factor),
                     app);
    g_signal_connect(app->canvas, "button-press-event", G_CALLBACK(on_canvas_button_press), app);
    g_signal_connect(app->canvas, "motion-notify-event", G_CALLBACK(on_canvas_motion), app);
    g_signal_connect(app->canvas, "button-release-event",
                     G_CALLBACK(on_canvas_button_release), app);

    app->strip = gtk_drawing_area_new();
    gtk_widget_add_events(app->strip, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_tooltip_text(app->strip, "Click a drawing to go to it");
    g_signal_connect(app->strip, "draw", G_CALLBACK(on_strip_draw), app);
    g_signal_connect(app->strip, "button-press-event", G_CALLBACK(on_strip_button_press), app);

    app->strip_scroller = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app->strip_scroller), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(app->strip_scroller),
                                                    TRUE);
    gtk_container_add(GTK_CONTAINER(app->strip_scroller), app->strip);
    g_signal_connect(gtk_scrolled_window_get_vadjustment(
                         GTK_SCROLLED_WINDOW(app->strip_scroller)),
                     "changed", G_CALLBACK(on_strip_adjustment_changed), app);

    app->xsheet = gtk_drawing_area_new();
    gtk_widget_add_events(app->xsheet, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                                           GDK_BUTTON1_MOTION_MASK);
    gtk_widget_set_tooltip_text(app->xsheet,
                                "Exposure sheet: the drawing shot on each frame, a column for each level\n"
                                "Click a frame, type a drawing number and press Enter "
                                "to shoot that drawing there (on two frames when on twos)\n"
                                "\u2212 and + hold a run of frames for fewer or more "
                                "(or press - and +)\n"
                                "Press the space bar to play the shot at 24 frames a second\n"
                                "[ and ] mark the first and last frame to play, \\ clears the marks\n"
                                "Drag along the Sound column to hear the sound under the pointer, "
                                "and double-click it (or press M) to label a frame");
    g_signal_connect(app->xsheet, "draw", G_CALLBACK(on_xsheet_draw), app);
    g_signal_connect(app->xsheet, "button-press-event", G_CALLBACK(on_xsheet_button_press), app);
    g_signal_connect(app->xsheet, "button-release-event", G_CALLBACK(on_xsheet_button_release), app);
    g_signal_connect(app->xsheet, "motion-notify-event", G_CALLBACK(on_xsheet_motion), app);

    app->xsheet_header = gtk_drawing_area_new();
    gtk_widget_add_events(app->xsheet_header, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_tooltip_text(app->xsheet_header,
                                "Click a level to draw on it and edit its column\n"
                                "Click its eye, or press H, to hide the level or show it again; "
                                "a hidden level isn't shown on the paper or played\n"
                                "Click its lock, or press L, to lock the level or unlock it; "
                                "a locked level can't be drawn on or changed\n"
                                "Click the speaker under Sound, or press N, to mute the sound "
                                "(playing or not) or bring it back");
    g_signal_connect(app->xsheet_header, "draw", G_CALLBACK(on_xsheet_header_draw), app);
    g_signal_connect(app->xsheet_header, "button-press-event",
                     G_CALLBACK(on_xsheet_header_button_press), app);

    app->xsheet_scroller = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(app->xsheet_scroller), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(app->xsheet_scroller),
                                                    TRUE);
    gtk_container_add(GTK_CONTAINER(app->xsheet_scroller), app->xsheet);
    g_signal_connect(gtk_scrolled_window_get_vadjustment(
                         GTK_SCROLLED_WINDOW(app->xsheet_scroller)),
                     "changed", G_CALLBACK(on_xsheet_adjustment_changed), app);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(box), app->strip_scroller, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE, FALSE,
                       0);
    GtkWidget *paper_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(paper_box), app->canvas, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(paper_box), palette_bar(app), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), paper_box, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_VERTICAL), FALSE, FALSE,
                       0);
    GtkWidget *sheet_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(sheet_box), app->xsheet_header, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(sheet_box), app->xsheet_scroller, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), sheet_box, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(app->window), box);

    g_signal_connect(app->window, "key-press-event", G_CALLBACK(on_window_key_press), app);
    g_signal_connect(app->window, "key-release-event", G_CALLBACK(on_window_key_release), app);
    g_signal_connect(app->window, "delete-event", G_CALLBACK(on_window_delete), app);

    update_title(app);
    update_strip(app);
    update_xsheet(app);
    gtk_widget_show_all(app->window);
}

static void on_activate(GtkApplication *gtk_app, gpointer user_data)
{
    create_window(user_data, gtk_app);
}

/* Started with file names: open the first; a name that doesn't exist yet
 * starts a new shot to be saved under it. */
static void on_open_files(GApplication *gapp, GFile **files, int n_files, const char *hint,
                          gpointer user_data)
{
    App *app = user_data;
    (void)hint;

    create_window(app, GTK_APPLICATION(gapp));
    if (n_files > 1)
        g_printerr("animation-studio: opens one shot at a time; ignoring all but the first\n");

    char *path = g_file_get_path(files[0]);
    if (path == NULL) {
        char *uri = g_file_get_uri(files[0]);
        GError *error = g_error_new(G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                                    "Only files on this computer can be opened.");
        char *message = g_strdup_printf("Couldn\u2019t open \u201c%s\u201d", uri);
        show_error(app, message, error);
        g_free(message);
        g_error_free(error);
        g_free(uri);
        return;
    }
    open_path(app, path, TRUE);
    g_free(path);
}

int main(int argc, char **argv)
{
    App app = { 0 };
    app.shot = shot_new();
    app.light_box = TRUE;
    app.colour = PALETTE_BLACK;
    app.step = 2;

    /* Each run is its own process with its own window and shot. */
    GtkApplication *gtk_app = gtk_application_new(
        "org.example.AnimationStudio", G_APPLICATION_HANDLES_OPEN | G_APPLICATION_NON_UNIQUE);
    g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), &app);
    g_signal_connect(gtk_app, "open", G_CALLBACK(on_open_files), &app);
    int status = g_application_run(G_APPLICATION(gtk_app), argc, argv);
    g_object_unref(gtk_app);

    g_clear_pointer(&app.sheet_cache, cairo_surface_destroy);
    g_clear_pointer(&app.background, cairo_surface_destroy);
    g_free(app.background_path);
    audio_loop_free(app.audio_loop);
    scrubber_free(app.scrubber);
    sound_free(app.sound);
    g_free(app.sound_path);
    shot_free(app.shot);
    g_free(app.path);
    return status;
}
