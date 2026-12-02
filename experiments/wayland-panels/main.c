/*
 * Spike #38: native-Wayland panel surfaces (throwaway).
 *
 * Forces GDK_BACKEND=wayland and exercises ordinary toplevels, utility-ish
 * toplevels, a GtkPopover list, and a transient GtkWindow. Layer-shell is
 * optional at build time (see Makefile); Mutter does not implement it.
 *
 * Logs focus changes so we can see whether showing chrome would trip the
 * production hide-on-focus-out loop (mode_toolbar_on_focus_out).
 */

#include <gtk/gtk.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#endif
#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#endif

#ifdef HAVE_GTK4_LAYER_SHELL
#include <gtk4-layer-shell.h>
#endif

typedef enum {
    STYLE_TOPLEVEL = 0,
    STYLE_UTILITY,
    STYLE_POPOVER,
    STYLE_TRANSIENT,
    STYLE_LAYER,
} PanelStyle;

static GtkApplication *g_app;
static GtkWidget *g_host;
static GtkWidget *g_panel;
static GtkWidget *g_popover;
static GtkWidget *g_anchor;
static guint g_auto_step;
static gboolean g_auto;
static FILE *g_log_file;

static void log_line(const char *fmt, ...) G_GNUC_PRINTF(1, 2);

static void log_line(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
    fputc('\n', stdout);
    fflush(stdout);
    if (g_log_file) {
        va_start(ap, fmt);
        vfprintf(g_log_file, fmt, ap);
        va_end(ap);
        fputc('\n', g_log_file);
        fflush(g_log_file);
    }
}

static const char *style_name(PanelStyle s) {
    switch (s) {
        case STYLE_TOPLEVEL:
            return "toplevel";
        case STYLE_UTILITY:
            return "toplevel_utility";
        case STYLE_POPOVER:
            return "popover_list";
        case STYLE_TRANSIENT:
            return "transient_window";
        case STYLE_LAYER:
            return "layer_shell";
        default:
            return "?";
    }
}

static void on_focus(GtkWindow *win, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    const char *tag = data;
    const gboolean active = gtk_window_is_active(win);
    log_line("FOCUS %s is_active=%d title=%s", tag, active ? 1 : 0,
             gtk_window_get_title(win) ? gtk_window_get_title(win) : "(null)");
    if (g_strcmp0(tag, "host") == 0 && !active && g_panel &&
        gtk_widget_get_visible(g_panel)) {
        log_line("WOULD_HIDE host lost focus while panel visible "
                 "(production mode_toolbar_on_focus_out would schedule hide)");
    }
}

static void destroy_panel(void) {
    if (g_popover) {
        gtk_popover_popdown(GTK_POPOVER(g_popover));
        gtk_widget_unparent(g_popover);
        g_popover = NULL;
    }
    if (g_panel) {
        gtk_window_destroy(GTK_WINDOW(g_panel));
        g_panel = NULL;
    }
}

static GtkWidget *make_list_box(void) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_top(box, 12);
    gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 12);
    gtk_widget_set_margin_end(box, 12);
    const char *rows[] = {"ka", "kha", "ga", "nga", "ca", NULL};
    for (int i = 0; rows[i]; i++) {
        GtkWidget *btn = gtk_button_new_with_label(rows[i]);
        gtk_box_append(GTK_BOX(box), btn);
    }
    return box;
}

static void show_toplevel(PanelStyle style) {
    destroy_panel();
    g_panel = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g_panel),
                         style == STYLE_UTILITY ? "ttime-spike-utility"
                                                : "ttime-spike-toplevel");
    gtk_window_set_default_size(GTK_WINDOW(g_panel), 280, 220);
    gtk_window_set_decorated(GTK_WINDOW(g_panel), style != STYLE_UTILITY);
    gtk_window_set_resizable(GTK_WINDOW(g_panel), TRUE);
    /* Best-effort “utility chrome” under GTK4 (type hints were removed). */
    if (style == STYLE_UTILITY) {
        gtk_window_set_deletable(GTK_WINDOW(g_panel), FALSE);
    }
    gtk_window_set_child(GTK_WINDOW(g_panel), make_list_box());
    g_signal_connect(g_panel, "notify::is-active", G_CALLBACK(on_focus),
                     (gpointer) "panel");
    log_line("SHOW %s", style_name(style));
    gtk_window_present(GTK_WINDOW(g_panel));
}

static void show_transient(void) {
    destroy_panel();
    g_panel = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g_panel), "ttime-spike-transient");
    gtk_window_set_default_size(GTK_WINDOW(g_panel), 220, 180);
    gtk_window_set_transient_for(GTK_WINDOW(g_panel), GTK_WINDOW(g_host));
    gtk_window_set_destroy_with_parent(GTK_WINDOW(g_panel), TRUE);
    gtk_window_set_modal(GTK_WINDOW(g_panel), FALSE);
    gtk_window_set_child(GTK_WINDOW(g_panel), make_list_box());
    g_signal_connect(g_panel, "notify::is-active", G_CALLBACK(on_focus),
                     (gpointer) "panel");
    log_line("SHOW %s", style_name(STYLE_TRANSIENT));
    gtk_window_present(GTK_WINDOW(g_panel));
}

static void show_popover(void) {
    destroy_panel();
    g_popover = gtk_popover_new();
    gtk_popover_set_autohide(GTK_POPOVER(g_popover), FALSE);
    gtk_popover_set_has_arrow(GTK_POPOVER(g_popover), TRUE);
    gtk_popover_set_child(GTK_POPOVER(g_popover), make_list_box());
    gtk_widget_set_parent(g_popover, g_anchor);
    log_line("SHOW %s", style_name(STYLE_POPOVER));
    gtk_popover_popup(GTK_POPOVER(g_popover));
    /* Popovers are not GtkWindows; note host activity after a tick. */
    log_line("NOTE popover is not a GtkWindow; check whether host stayed active");
}

static void show_layer(void) {
#ifdef HAVE_GTK4_LAYER_SHELL
    destroy_panel();
    g_panel = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g_panel), "ttime-spike-layer");
    gtk_window_set_default_size(GTK_WINDOW(g_panel), 280, 220);
    gtk_layer_init_for_window(GTK_WINDOW(g_panel));
    gtk_layer_set_layer(GTK_WINDOW(g_panel), GTK_LAYER_SHELL_LAYER_TOP);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(g_panel),
                                GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    gtk_layer_set_anchor(GTK_WINDOW(g_panel), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(g_panel), GTK_LAYER_SHELL_EDGE_BOTTOM, 48);
    gtk_window_set_child(GTK_WINDOW(g_panel), make_list_box());
    g_signal_connect(g_panel, "notify::is-active", G_CALLBACK(on_focus),
                     (gpointer) "panel");
    log_line("SHOW %s", style_name(STYLE_LAYER));
    gtk_window_present(GTK_WINDOW(g_panel));
#else
    log_line("SHOW layer_shell SKIPPED (not built with gtk4-layer-shell; "
             "Mutter also lacks wlr-layer-shell)");
#endif
}

static void on_btn(GtkButton *btn, gpointer data) {
    (void)btn;
    PanelStyle style = GPOINTER_TO_INT(data);
    switch (style) {
        case STYLE_TOPLEVEL:
        case STYLE_UTILITY:
            show_toplevel(style);
            break;
        case STYLE_POPOVER:
            show_popover();
            break;
        case STYLE_TRANSIENT:
            show_transient();
            break;
        case STYLE_LAYER:
            show_layer();
            break;
    }
}

static gboolean auto_tick(gpointer data) {
    (void)data;
    /* Steps: show each style, then destroy, then quit. */
    switch (g_auto_step) {
        case 0:
            log_line("AUTO step0 host alone");
            break;
        case 1:
            show_toplevel(STYLE_TOPLEVEL);
            break;
        case 2:
            destroy_panel();
            log_line("AUTO closed toplevel");
            break;
        case 3:
            show_toplevel(STYLE_UTILITY);
            break;
        case 4:
            destroy_panel();
            log_line("AUTO closed utility");
            break;
        case 5:
            show_popover();
            break;
        case 6:
            destroy_panel();
            log_line("AUTO closed popover");
            break;
        case 7:
            show_transient();
            break;
        case 8:
            destroy_panel();
            log_line("AUTO closed transient");
            break;
        case 9:
            show_layer();
            break;
        case 10:
            destroy_panel();
            log_line("AUTO done");
            g_application_quit(G_APPLICATION(g_app));
            return G_SOURCE_REMOVE;
        default:
            return G_SOURCE_REMOVE;
    }
    g_auto_step++;
    return G_SOURCE_CONTINUE;
}

static void add_btn(GtkWidget *box, const char *label, PanelStyle style) {
    GtkWidget *b = gtk_button_new_with_label(label);
    g_signal_connect(b, "clicked", G_CALLBACK(on_btn), GINT_TO_POINTER(style));
    gtk_box_append(GTK_BOX(box), b);
}

static void activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;
    GdkDisplay *display = gdk_display_get_default();
    const char *backend = "unknown";
#ifdef GDK_WINDOWING_WAYLAND
    if (display && GDK_IS_WAYLAND_DISPLAY(display)) backend = "wayland";
#endif
#ifdef GDK_WINDOWING_X11
    if (display && GDK_IS_X11_DISPLAY(display)) backend = "x11";
#endif
    log_line("BACKEND %s", backend);
    log_line("ENV GDK_BACKEND=%s XDG_SESSION_TYPE=%s WAYLAND_DISPLAY=%s DISPLAY=%s",
             g_getenv("GDK_BACKEND") ? g_getenv("GDK_BACKEND") : "(unset)",
             g_getenv("XDG_SESSION_TYPE") ? g_getenv("XDG_SESSION_TYPE") : "(unset)",
             g_getenv("WAYLAND_DISPLAY") ? g_getenv("WAYLAND_DISPLAY") : "(unset)",
             g_getenv("DISPLAY") ? g_getenv("DISPLAY") : "(unset)");
#ifdef HAVE_GTK4_LAYER_SHELL
    log_line("LAYER_SHELL built-in=yes");
#else
    log_line("LAYER_SHELL built-in=no");
#endif

    g_host = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(g_host), "ttime-spike-host");
    gtk_window_set_default_size(GTK_WINDOW(g_host), 360, 280);
    g_signal_connect(g_host, "notify::is-active", G_CALLBACK(on_focus),
                     (gpointer) "host");

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_box_append(GTK_BOX(box),
                   gtk_label_new("Spike #38 host (stand-in for the document). "
                                 "Open a panel and watch FOCUS / WOULD_HIDE logs."));
    g_anchor = gtk_button_new_with_label("popover anchor");
    gtk_box_append(GTK_BOX(box), g_anchor);
    add_btn(box, "1. Ordinary toplevel", STYLE_TOPLEVEL);
    add_btn(box, "2. Undecorated / utility-ish toplevel", STYLE_UTILITY);
    add_btn(box, "3. Popover list (small list)", STYLE_POPOVER);
    add_btn(box, "4. Transient window", STYLE_TRANSIENT);
    add_btn(box, "5. Layer-shell (if built)", STYLE_LAYER);
    GtkWidget *close_panel = gtk_button_new_with_label("Close panel");
    g_signal_connect_swapped(close_panel, "clicked", G_CALLBACK(destroy_panel),
                             NULL);
    gtk_box_append(GTK_BOX(box), close_panel);

    gtk_window_set_child(GTK_WINDOW(g_host), box);
    gtk_window_present(GTK_WINDOW(g_host));
    log_line("SHOW host");

    if (g_auto) {
        g_auto_step = 0;
        g_timeout_add(700, auto_tick, NULL);
    }
}

int main(int argc, char **argv) {
    /* Must run before gtk / GdkDisplay setup. */
    g_setenv("GDK_BACKEND", "wayland", TRUE);
    g_setenv("GTK_IM_MODULE", "gtk-im-context-simple", TRUE);

    for (int i = 1; i < argc; i++) {
        if (g_strcmp0(argv[i], "--auto") == 0) g_auto = TRUE;
        if (g_strcmp0(argv[i], "--log") == 0 && i + 1 < argc) {
            g_log_file = fopen(argv[++i], "w");
            if (!g_log_file) {
                perror("fopen log");
                return 1;
            }
        }
    }

    g_app = gtk_application_new("org.ttime.experiments.wayland_panels",
                                G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(g_app, "activate", G_CALLBACK(activate), NULL);
    /* Do not pass spike flags to GApplication. */
    char *av0 = argv[0];
    char *av[] = {av0, NULL};
    const int status = g_application_run(G_APPLICATION(g_app), 1, av);
    g_object_unref(g_app);
    if (g_log_file) fclose(g_log_file);
    return status;
}
