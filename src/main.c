#include <gtk/gtk.h>

#include "render.h"
#include "shot.h"

typedef struct {
    Shot *shot;
    GtkWidget *window;
    GtkWidget *header;
    GtkWidget *canvas;

    /* The current drawing as it looks on screen, so a stroke in progress only
     * has to paint its newest segment. Rebuilt when the size or drawing changes. */
    cairo_surface_t *sheet_cache;
    int cache_width;
    int cache_height;
    int cache_scale;
    gboolean cache_valid;

    Stroke *stroke; /* stroke being drawn, or NULL */

    gboolean light_box; /* show the previous drawing through the paper */
} App;

static PaperRect canvas_paper_rect(App *app)
{
    return paper_rect_fit(gtk_widget_get_allocated_width(app->canvas),
                          gtk_widget_get_allocated_height(app->canvas));
}

static void update_title(App *app)
{
    char *subtitle = g_strdup_printf("Drawing %u of %u%s", app->shot->current + 1,
                                     shot_count(app->shot),
                                     app->light_box ? "" : " \u00b7 light box off");
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(app->header), subtitle);
    g_free(subtitle);
}

static void show_current_drawing(App *app)
{
    app->stroke = NULL;
    app->cache_valid = FALSE;
    update_title(app);
    gtk_widget_queue_draw(app->canvas);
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
    render_sheet(cr, &rect, shot_current_drawing(app->shot),
                 app->light_box ? shot_previous_drawing(app->shot) : NULL);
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
    return TRUE;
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

static gboolean on_canvas_button_press(GtkWidget *widget, GdkEventButton *event,
                                       gpointer user_data)
{
    App *app = user_data;
    double px, py;

    if (event->button != GDK_BUTTON_PRIMARY || event->type != GDK_BUTTON_PRESS)
        return FALSE;

    PaperRect rect = canvas_paper_rect(app);
    area_to_paper(&rect, event->x, event->y, &px, &py);
    if (px < 0 || py < 0 || px > PAPER_WIDTH || py > PAPER_HEIGHT)
        return FALSE;

    app->stroke = drawing_begin_stroke(shot_current_drawing(app->shot), px, py);

    Point p = { px, py };
    if (app->cache_valid) {
        cairo_t *cr = cairo_create(app->sheet_cache);
        render_pencil_segment(cr, &rect, p, p);
        cairo_destroy(cr);
    }
    int x, y, w, h;
    pencil_segment_extent(&rect, p, p, &x, &y, &w, &h);
    gtk_widget_queue_draw_area(widget, x, y, w, h);
    return TRUE;
}

static gboolean on_canvas_motion(GtkWidget *widget, GdkEventMotion *event,
                                 gpointer user_data)
{
    App *app = user_data;
    Point from, to;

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
    render_pencil_segment(cr, &rect, from, to);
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
    app->stroke = NULL;
    return TRUE;
}

static void on_add_drawing_clicked(GtkButton *button, gpointer user_data)
{
    App *app = user_data;
    (void)button;

    shot_add_drawing(app->shot);
    show_current_drawing(app);
}

static gboolean on_window_key_press(GtkWidget *widget, GdkEventKey *event,
                                    gpointer user_data)
{
    App *app = user_data;
    GdkModifierType mods = event->state & gtk_accelerator_get_default_mod_mask();
    gboolean changed;
    (void)widget;

    if (mods != 0)
        return FALSE;

    switch (event->keyval) {
    case GDK_KEY_Left:
    case GDK_KEY_comma:
        changed = shot_step(app->shot, -1);
        break;
    case GDK_KEY_Right:
    case GDK_KEY_period:
        changed = shot_step(app->shot, +1);
        break;
    case GDK_KEY_Home:
        changed = shot_go_to(app->shot, 0);
        break;
    case GDK_KEY_End:
        changed = shot_go_to(app->shot, shot_count(app->shot) - 1);
        break;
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

static void on_activate(GtkApplication *gtk_app, gpointer user_data)
{
    App *app = user_data;

    if (app->window != NULL) {
        gtk_window_present(GTK_WINDOW(app->window));
        return;
    }

    app->window = gtk_application_window_new(gtk_app);
    gtk_window_set_default_size(GTK_WINDOW(app->window), 1024, 800);

    app->header = gtk_header_bar_new();
    gtk_header_bar_set_title(GTK_HEADER_BAR(app->header), "Animation Studio");
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(app->header), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(app->window), app->header);

    GtkWidget *add_button = gtk_button_new_with_label("Add Drawing");
    gtk_widget_set_tooltip_text(add_button,
                                "Add a blank drawing after this one\n"
                                "Step through drawings with \u2190 \u2192 or , .\n"
                                "Press O to switch the light box on or off");
    /* Keep keyboard focus off the button so the arrow keys always flip drawings. */
    gtk_widget_set_can_focus(add_button, FALSE);
    g_signal_connect(add_button, "clicked", G_CALLBACK(on_add_drawing_clicked), app);
    gtk_header_bar_pack_start(GTK_HEADER_BAR(app->header), add_button);

    app->canvas = gtk_drawing_area_new();
    gtk_widget_set_size_request(app->canvas, 320, 240);
    gtk_widget_add_events(app->canvas, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                                           GDK_BUTTON1_MOTION_MASK);
    g_signal_connect(app->canvas, "draw", G_CALLBACK(on_canvas_draw), app);
    g_signal_connect(app->canvas, "size-allocate", G_CALLBACK(on_canvas_size_allocate), app);
    g_signal_connect(app->canvas, "realize", G_CALLBACK(on_canvas_realize), app);
    g_signal_connect(app->canvas, "notify::scale-factor", G_CALLBACK(on_canvas_scale_factor),
                     app);
    g_signal_connect(app->canvas, "button-press-event", G_CALLBACK(on_canvas_button_press), app);
    g_signal_connect(app->canvas, "motion-notify-event", G_CALLBACK(on_canvas_motion), app);
    g_signal_connect(app->canvas, "button-release-event",
                     G_CALLBACK(on_canvas_button_release), app);
    gtk_container_add(GTK_CONTAINER(app->window), app->canvas);

    g_signal_connect(app->window, "key-press-event", G_CALLBACK(on_window_key_press), app);

    update_title(app);
    gtk_widget_show_all(app->window);
}

int main(int argc, char **argv)
{
    App app = { 0 };
    app.shot = shot_new();
    app.light_box = TRUE;

    GtkApplication *gtk_app =
        gtk_application_new("org.example.AnimationStudio", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), &app);
    int status = g_application_run(G_APPLICATION(gtk_app), argc, argv);
    g_object_unref(gtk_app);

    g_clear_pointer(&app.sheet_cache, cairo_surface_destroy);
    shot_free(app.shot);
    return status;
}
