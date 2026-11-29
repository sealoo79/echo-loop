#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "clock.h"
#include "scene.h"
#include "session.h"
#include "sim.h"

#include <gtk/gtk.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

static cairo_t *canvas;
static cairo_surface_t *logo;
static volatile sig_atomic_t interrupted;
static GHashTable *pressed;
static gboolean focused;

static void set_color(unsigned rgb)
{
    cairo_set_source_rgb(canvas, ((rgb >> 16) & 255) / 255.0,
                         ((rgb >> 8) & 255) / 255.0, (rgb & 255) / 255.0);
}

void gfx_polygon(const double *xy, int n, unsigned color)
{
    if (n < 3)
        return;
    set_color(color);
    cairo_move_to(canvas, xy[0], xy[1]);
    for (int i = 1; i < n; i++)
        cairo_line_to(canvas, xy[2*i], xy[2*i + 1]);
    cairo_close_path(canvas);
    cairo_fill(canvas);
}

void gfx_oval(double x, double y, double w, double h, unsigned color)
{
    if (w <= 0 || h <= 0)
        return;
    set_color(color);
    cairo_save(canvas);
    cairo_translate(canvas, x + w/2, y + h/2);
    cairo_scale(canvas, w/2, h/2);
    cairo_new_sub_path(canvas);
    cairo_arc(canvas, 0, 0, 1, 0, 2 * G_PI);
    cairo_restore(canvas);
    cairo_fill(canvas);
}

void gfx_begin_group(void)
{
    cairo_push_group(canvas);
}

void gfx_end_group(double opacity)
{
    cairo_pop_group_to_source(canvas);
    cairo_paint_with_alpha(canvas, fmax(0, fmin(1, opacity)));
}

void gfx_veil(double x, double y, double w, double h, unsigned color, double opacity)
{
    if (w <= 0 || h <= 0)
        return;
    cairo_set_source_rgba(canvas, ((color >> 16) & 255) / 255.0,
                          ((color >> 8) & 255) / 255.0, (color & 255) / 255.0, opacity);
    cairo_rectangle(canvas, x, y, w, h);
    cairo_fill(canvas);
}

/* 모든 글자는 왼쪽 위 STAGE 표시와 같은 굵은 sans 글꼴을 쓴다. */
static void use_font(double size)
{
    cairo_select_font_face(canvas, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(canvas, size);
}

double gfx_text_width(double size, const char *s)
{
    cairo_text_extents_t extents;
    use_font(size);
    cairo_text_extents(canvas, s, &extents);
    return extents.x_advance;
}

void gfx_text(double x, double y, double size, unsigned color, const char *s, int bold)
{
    (void)bold;
    set_color(color);
    use_font(size);
    cairo_move_to(canvas, x, y);
    cairo_show_text(canvas, s);
    cairo_new_path(canvas);
}

void gfx_logo(double x, double y, double w, double h, double opacity)
{
    if (!logo || cairo_surface_status(logo) != CAIRO_STATUS_SUCCESS) {
        gfx_text(x + w/2 - 120, y + h/2, 36, 0x76f5d6, "ECHO LOOP", 1);
        return;
    }
    int iw = cairo_image_surface_get_width(logo);
    int ih = cairo_image_surface_get_height(logo);
    double scale = fmin(w/iw, h/ih);
    cairo_save(canvas);
    cairo_translate(canvas, x + (w - iw*scale)/2, y + (h - ih*scale)/2);
    cairo_scale(canvas, scale, scale);
    cairo_set_source_surface(canvas, logo, 0, 0);
    cairo_paint_with_alpha(canvas, fmax(0, fmin(1, opacity)));
    cairo_restore(canvas);
}

static gboolean draw(GtkWidget *area, cairo_t *cr, gpointer unused)
{
    (void)unused;
    double w = gtk_widget_get_allocated_width(area), h = gtk_widget_get_allocated_height(area);
    double scale = fmin(w / SCENE_W, h / SCENE_H);
    canvas = cr;
    cairo_save(cr);
    set_color(0x07111d);
    cairo_paint(cr);
    cairo_translate(cr, (w - SCENE_W * scale) / 2, (h - SCENE_H * scale) / 2);
    cairo_scale(cr, scale, scale);
    cairo_rectangle(cr, 0, 0, SCENE_W, SCENE_H);
    cairo_clip(cr);
    scene_paint();
    cairo_restore(cr);
    canvas = NULL;
    return FALSE;
}

static int game_key(guint keyval)
{
    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter)
        return '\n';
    if (keyval == GDK_KEY_Escape)
        return 27;
    gunichar ch = gdk_keyval_to_unicode(gdk_keyval_to_lower(keyval));
    return ch > 0 && ch < 128 ? (int)ch : 0;
}

static gboolean key_event(GtkWidget *window, GdkEventKey *event, gpointer unused)
{
    (void)unused;
    gpointer code = GUINT_TO_POINTER(event->hardware_keycode);
    int key = GPOINTER_TO_INT(g_hash_table_lookup(pressed, code));
    if (event->type == GDK_KEY_RELEASE) {
        if (key) {
            app_key_up(key);
            g_hash_table_remove(pressed, code);
        }
    } else if (focused && !key) {
        key = game_key(event->keyval);
        if (!key)
            return FALSE;
        g_hash_table_insert(pressed, code, GINT_TO_POINTER(key));
        if (is_action(key))
            app_key_down(key);
        else
            app_input(key);
        if (app.closed)
            gtk_widget_destroy(window);
    }
    return TRUE;
}

static gboolean focus_event(GtkWidget *window, GdkEventFocus *event, gpointer unused)
{
    (void)window;
    (void)unused;
    focused = event->in;
    g_hash_table_remove_all(pressed);
    app_pause();
    return FALSE;
}

static gboolean tick(gpointer data)
{
    GtkWidget *window = data;
    if (interrupted || app.closed)
        gtk_widget_destroy(window);
    else if (focused) {
        app_advance(clock_now_ms());
        gtk_widget_queue_draw(window);
    }
    return G_SOURCE_CONTINUE;
}

static void quit_signal(int sig)
{
    (void)sig;
    interrupted = 1;
}

int main(int argc, char **argv)
{
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "--no-fork") != 0)) {
        fprintf(stderr, "Usage: %s [--no-fork]\n", argv[0]);
        return 1;
    }
    session_set_no_fork(argc == 2);
    if (!gtk_init_check(&argc, &argv)) {
        fputs("Cannot initialize GTK display.\n", stderr);
        return 1;
    }
    if (!app_boot()) {
        fputs("Cannot load stage maps.\n", stderr);
        return 1;
    }
    logo = cairo_image_surface_create_from_png("assets/echo-loop-logo.png");
    if (cairo_surface_status(logo) != CAIRO_STATUS_SUCCESS)
        fputs("Cannot load startup logo; using text title.\n", stderr);
    struct sigaction sa = {.sa_handler = quit_signal};
    if (sigemptyset(&sa.sa_mask) < 0 || sigaction(SIGINT, &sa, NULL) < 0 ||
        sigaction(SIGTERM, &sa, NULL) < 0) {
        perror("sigaction");
        cairo_surface_destroy(logo);
        return 1;
    }

    pressed = g_hash_table_new(g_direct_hash, g_direct_equal);
    GtkWidget *window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(window), "Echo Loop");
    gtk_window_set_default_size(GTK_WINDOW(window), 1100, 654);
    gtk_widget_set_size_request(window, 700, 460);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_container_add(GTK_CONTAINER(window), area);
    g_signal_connect(area, "draw", G_CALLBACK(draw), NULL);
    g_signal_connect(window, "key-press-event", G_CALLBACK(key_event), NULL);
    g_signal_connect(window, "key-release-event", G_CALLBACK(key_event), NULL);
    g_signal_connect(window, "focus-in-event", G_CALLBACK(focus_event), NULL);
    g_signal_connect(window, "focus-out-event", G_CALLBACK(focus_event), NULL);
    g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    app_begin_splash(clock_now_ms());
    gtk_widget_show_all(window);
    guint timer = g_timeout_add(35, tick, window);
    gtk_main();
    g_source_remove(timer);
    session_stop_echoes();
    g_hash_table_destroy(pressed);
    cairo_surface_destroy(logo);
    return 0;
}
