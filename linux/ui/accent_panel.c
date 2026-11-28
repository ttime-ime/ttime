#include "accent_panel.h"

#include <stdlib.h>
#include <string.h>

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

/* Bound from engine.c — click picks a variant without taking keyboard focus. */
extern void ttime_engine_accent_pick(IBusEngine *engine, int index);

enum { kCellW = 40, kCellH = 52, kPad = 4 };

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *box;
    IBusEngine *engine;
    char **options;
    int n_options;
    int selected; /* -1 when none highlighted */
    int last_x;
    int last_y;
    int last_h;
} g;

static void clear_engine_ref(void) {
    if (g.engine) {
        g_object_unref(g.engine);
        g.engine = NULL;
    }
}

static void free_options(void) {
    for (int i = 0; i < g.n_options; i++) g_free(g.options[i]);
    g_free(g.options);
    g.options = NULL;
    g.n_options = 0;
    g.selected = -1;
}

static gboolean is_x11_display(void) {
#ifdef GDK_WINDOWING_X11
    GdkDisplay *d = gdk_display_get_default();
    return d && GDK_IS_X11_DISPLAY(d);
#else
    return FALSE;
#endif
}

#ifdef GDK_WINDOWING_X11
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static void apply_x11_hints(GtkWidget *win) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    gdk_x11_surface_set_skip_taskbar_hint(surface, TRUE);
    gdk_x11_surface_set_skip_pager_hint(surface, TRUE);
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    Window xid = gdk_x11_surface_get_xid(surface);
    XSetWindowAttributes swa;
    swa.override_redirect = True;
    XChangeWindowAttributes(dpy, xid, CWOverrideRedirect, &swa);
    Atom wm_type = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    Atom utility = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    XChangeProperty(dpy, xid, wm_type, XA_ATOM, 32, PropModeReplace, (unsigned char *)&utility, 1);
    XWMHints *hints = XAllocWMHints();
    if (hints) {
        hints->flags = InputHint;
        hints->input = False;
        XSetWMHints(dpy, xid, hints);
        XFree(hints);
    }
    XFlush(dpy);
}

static void move_x11(GtkWindow *win, int x, int y) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    XMoveWindow(dpy, gdk_x11_surface_get_xid(surface), x, y);
    XRaiseWindow(dpy, gdk_x11_surface_get_xid(surface));
    XFlush(dpy);
}
G_GNUC_END_IGNORE_DEPRECATIONS
#endif

static void on_realize(GtkWidget *widget, gpointer user_data) {
    (void)user_data;
#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) apply_x11_hints(widget);
#else
    (void)widget;
#endif
}

static void on_pick_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    const int index = GPOINTER_TO_INT(user_data);
    if (!g.engine || index < 0 || index >= g.n_options) return;
    ttime_engine_accent_pick(g.engine, index);
}

static void rebuild_cells(void) {
    GtkWidget *child = gtk_widget_get_first_child(g.box);
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_box_remove(GTK_BOX(g.box), child);
        child = next;
    }

    for (int i = 0; i < g.n_options; i++) {
        const gboolean on = i == g.selected;
        char *label = g_strdup_printf("%s\n%d", g.options[i], i + 1);
        GtkWidget *btn = gtk_button_new_with_label(label);
        g_free(label);
        gtk_widget_set_size_request(btn, kCellW, kCellH);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_set_focus_on_click(btn, FALSE);
        gtk_widget_set_focusable(btn, FALSE);
        if (on) gtk_widget_add_css_class(btn, "suggested-action");
        g_signal_connect(btn, "clicked", G_CALLBACK(on_pick_clicked), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(g.box), btn);
    }
}

#ifdef GDK_WINDOWING_X11
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static Display *xdisplay(void) {
    GdkDisplay *gd = gdk_display_get_default();
    return gd ? gdk_x11_display_get_xdisplay(gd) : NULL;
}
G_GNUC_END_IGNORE_DEPRECATIONS

/* Focused app window — better than the pointer when Wayland omits the caret. */
static gboolean active_window_anchor(int *out_x, int *out_y, int *out_h) {
    if (!is_x11_display()) return FALSE;
    Display *dpy = xdisplay();
    if (!dpy) return FALSE;
    Atom net_active = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", True);
    if (net_active == None) return FALSE;
    Atom type = None;
    int format = 0;
    unsigned long n = 0, bytes = 0;
    unsigned char *prop = NULL;
    Window root = DefaultRootWindow(dpy);
    if (XGetWindowProperty(dpy, root, net_active, 0, 1, False, XA_WINDOW, &type, &format, &n,
                           &bytes, &prop) != Success ||
        !prop || n < 1) {
        if (prop) XFree(prop);
        return FALSE;
    }
    Window win = *(Window *)prop;
    XFree(prop);
    if (!win || win == root) return FALSE;

    Window child = 0;
    int x = 0, y = 0;
    XWindowAttributes attrs;
    if (!XGetWindowAttributes(dpy, win, &attrs)) return FALSE;
    if (!XTranslateCoordinates(dpy, win, root, 0, 0, &x, &y, &child)) return FALSE;
    /* Mid-width, a bit below the top third — near typical text fields. */
    *out_x = x + attrs.width / 3;
    *out_y = y + attrs.height / 3;
    *out_h = 24;
    return TRUE;
}

static gboolean pointer_root_xy(int *out_x, int *out_y) {
    if (!is_x11_display()) return FALSE;
    Display *dpy = xdisplay();
    if (!dpy) return FALSE;
    Window root = DefaultRootWindow(dpy), root_ret, child;
    int root_x = 0, root_y = 0, win_x = 0, win_y = 0;
    unsigned mask = 0;
    if (!XQueryPointer(dpy, root, &root_ret, &child, &root_x, &root_y, &win_x, &win_y, &mask))
        return FALSE;
    *out_x = root_x;
    *out_y = root_y;
    return TRUE;
}
#else
static gboolean active_window_anchor(int *out_x, int *out_y, int *out_h) {
    (void)out_x;
    (void)out_y;
    (void)out_h;
    return FALSE;
}
static gboolean pointer_root_xy(int *out_x, int *out_y) {
    (void)out_x;
    (void)out_y;
    return FALSE;
}
#endif

static void clamp_to_monitors(int *x, int *y, int ww, int wh) {
    GdkDisplay *display = gdk_display_get_default();
    if (!display) return;
    GListModel *monitors = gdk_display_get_monitors(display);
    const guint n = g_list_model_get_n_items(monitors);
    GdkRectangle geo = {0, 0, 1920, 1080};
    gboolean found = FALSE;
    for (guint i = 0; i < n; i++) {
        GdkMonitor *mon = g_list_model_get_item(monitors, i);
        GdkRectangle g;
        gdk_monitor_get_geometry(mon, &g);
        g_object_unref(mon);
        if (*x >= g.x && *x < g.x + g.width && *y >= g.y && *y < g.y + g.height) {
            geo = g;
            found = TRUE;
            break;
        }
        if (i == 0) geo = g;
    }
    if (!found && n > 0) {
        /* Caret/pointer may be off every monitor; use the first. */
    }
    if (*x + ww > geo.x + geo.width - 8) *x = geo.x + geo.width - ww - 8;
    if (*x < geo.x + 8) *x = geo.x + 8;
    if (*y + wh > geo.y + geo.height - 8) *y = geo.y + geo.height - wh - 8;
    if (*y < geo.y + 8) *y = geo.y + 8;
}

static void place_near_caret(int caret_x, int caret_y, int caret_h) {
    if (!g.win || g.n_options <= 0) return;

    const int ww = g.n_options * kCellW + 2 * kPad;
    const int wh = kCellH + 2 * kPad;
    if (caret_h < 8) caret_h = 20;

    int anchor_x = caret_x;
    int anchor_y = caret_y;
    int anchor_h = caret_h;
    /*
     * On GNOME Wayland, GTK sends IBus relative caret coords to the panel only;
     * this engine often sees (0,0). Prefer the pointer when it sits inside the
     * focused window (usual after clicking a field), else that window's content
     * area.
     */
    if ((anchor_x == 0 && anchor_y == 0) || anchor_x < 0 || anchor_y < 0) {
        int ax = 0, ay = 0, ah = 20;
        int px = 0, py = 0;
        /* Pointer first: after click-to-focus it is usually near the caret. */
        if (pointer_root_xy(&px, &py)) {
            anchor_x = px;
            anchor_y = py;
            anchor_h = 20;
        } else if (active_window_anchor(&ax, &ay, &ah)) {
            anchor_x = ax;
            anchor_y = ay;
            anchor_h = ah;
        }
    }

    g.last_x = caret_x;
    g.last_y = caret_y;
    g.last_h = caret_h;

    /* Prefer above the caret (macOS); if that clips, put it just below. */
    int x = anchor_x;
    int y = anchor_y - wh - 8;
    if (y < 8) y = anchor_y + anchor_h + 8;

    clamp_to_monitors(&x, &y, ww, wh);

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        move_x11(GTK_WINDOW(g.win), x, y);
        return;
    }
#endif
    (void)x;
    (void)y;
}

static gboolean place_idle(gpointer user_data) {
    (void)user_data;
    if (accent_panel_is_visible()) place_near_caret(g.last_x, g.last_y, g.last_h);
    return G_SOURCE_REMOVE;
}

static void ensure_css(void) {
    static gboolean loaded = FALSE;
    if (loaded) return;
    loaded = TRUE;
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(
        provider,
        "window.ttime-accent-window { background: transparent; }"
        ".ttime-accent {"
        "  background: rgba(255,255,255,0.98);"
        "  color: #203758;"
        "  border-radius: 8px;"
        "  border: 1px solid rgba(0,0,0,0.2);"
        "  padding: 4px;"
        "}"
        ".ttime-accent button {"
        "  background: transparent;"
        "  box-shadow: none;"
        "  border: none;"
        "  font-size: 18px;"
        "}"
        ".ttime-accent button.suggested-action {"
        "  background: rgba(32,55,88,0.85);"
        "  color: white;"
        "}");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

void accent_panel_ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    ensure_css();

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time Accents");
    gtk_window_set_decorated(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_hide_on_close(GTK_WINDOW(g.win), TRUE);
    gtk_widget_add_css_class(g.win, "ttime-accent-window");
    gtk_widget_set_can_focus(g.win, FALSE);
    gtk_widget_set_focusable(g.win, FALSE);
    g_signal_connect(g.win, "realize", G_CALLBACK(on_realize), NULL);

    g.box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(g.box, "ttime-accent");
    gtk_widget_set_can_focus(g.box, FALSE);
    gtk_window_set_child(GTK_WINDOW(g.win), g.box);

    g_object_ref_sink(g.win);
}

bool accent_panel_is_visible(void) {
    return g.win && gtk_widget_get_visible(g.win);
}

void accent_panel_hide(void) {
    if (g.win) {
        gtk_widget_set_visible(g.win, FALSE);
#ifdef GDK_WINDOWING_X11
        if (is_x11_display()) {
            GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
            if (surface && GDK_IS_X11_SURFACE(surface)) {
                G_GNUC_BEGIN_IGNORE_DEPRECATIONS
                Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
                XUnmapWindow(dpy, gdk_x11_surface_get_xid(surface));
                XFlush(dpy);
                G_GNUC_END_IGNORE_DEPRECATIONS
            }
        }
#endif
    }
    clear_engine_ref();
    free_options();
}

void accent_panel_reposition(int caret_x, int caret_y, int caret_h) {
    if (!accent_panel_is_visible()) return;
    place_near_caret(caret_x, caret_y, caret_h);
}

void accent_panel_sync(IBusEngine *engine, const char *json, int caret_x, int caret_y,
                       int caret_h) {
    if (!json) {
        accent_panel_hide();
        return;
    }

    accent_panel_ensure();
    free_options();

    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        g_object_unref(parser);
        accent_panel_hide();
        return;
    }
    JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
    JsonArray *opts = json_object_get_array_member(obj, "options");
    const guint n = opts ? json_array_get_length(opts) : 0;
    if (n == 0) {
        g_object_unref(parser);
        accent_panel_hide();
        return;
    }
    g.options = g_new0(char *, n);
    g.n_options = (int)n;
    for (guint i = 0; i < n; i++)
        g.options[i] = g_strdup(json_array_get_string_element(opts, i));

    g.selected = -1;
    if (json_object_has_member(obj, "selected") && !json_object_get_null_member(obj, "selected"))
        g.selected = (int)json_object_get_int_member(obj, "selected");
    g_object_unref(parser);

    clear_engine_ref();
    if (engine) g.engine = g_object_ref(engine);

    rebuild_cells();
    gtk_window_set_default_size(GTK_WINDOW(g.win), n * kCellW + 2 * kPad, kCellH + 2 * kPad);

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        gtk_widget_realize(g.win);
        apply_x11_hints(g.win);
    }
#endif
    gtk_widget_set_visible(g.win, TRUE);
    place_near_caret(caret_x, caret_y, caret_h);
    /* Map/size settle asynchronously; place again next idle tick. */
    g_idle_add(place_idle, NULL);
#ifdef GDK_WINDOWING_X11
    if (!is_x11_display())
#endif
        gtk_window_present(GTK_WINDOW(g.win));
}
