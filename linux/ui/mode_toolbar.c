#include "mode_toolbar.h"

#include "prefs.h"
#include "stacker_panel.h"
#include "symbols_panel.h"

#include <stdlib.h>
#include <string.h>

#include <gtk/gtk.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

/* Bound from engine.c so the toolbar can flip mode / open panels. */
extern void ttime_engine_toolbar_set_latin(IBusEngine *engine, bool latin);
extern void ttime_engine_toolbar_open_symbols(IBusEngine *engine);
extern void ttime_engine_toolbar_open_stacker(IBusEngine *engine);
extern void ttime_engine_toolbar_open_dictionary(IBusEngine *engine);

enum { kToolbarMargin = 24, kHideDelayMs = 300 };

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *tibetan;
    GtkWidget *latin;
    IBusEngine *engine; /* strong ref while shown */
    guint hide_timeout_id;
    gboolean positioned;
    gboolean user_moved;
    /* X11 drag: pointer and window origin (root coordinates) when it began. */
    gboolean dragging;
    int drag_pointer_x, drag_pointer_y;
    int drag_window_x, drag_window_y;
} g;

static void clear_engine_ref(void) {
    if (g.engine) {
        g_object_unref(g.engine);
        g.engine = NULL;
    }
}

static void cancel_pending_hide(void) {
    if (g.hide_timeout_id) {
        g_source_remove(g.hide_timeout_id);
        g.hide_timeout_id = 0;
    }
}

static gboolean is_x11_display(void) {
#ifdef GDK_WINDOWING_X11
    GdkDisplay *d = gdk_display_get_default();
    return d && GDK_IS_X11_DISPLAY(d);
#else
    return FALSE;
#endif
}

static void refresh_mode_buttons(bool latin) {
    if (!g.tibetan || !g.latin) return;
    if (latin) {
        gtk_widget_remove_css_class(g.tibetan, "suggested-action");
        gtk_widget_add_css_class(g.latin, "suggested-action");
    } else {
        gtk_widget_add_css_class(g.tibetan, "suggested-action");
        gtk_widget_remove_css_class(g.latin, "suggested-action");
    }
}

#ifdef GDK_WINDOWING_X11
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static void move_x11(GtkWindow *win, int x, int y) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    Window xid = gdk_x11_surface_get_xid(surface);
    XMoveWindow(dpy, xid, x, y);
    XFlush(dpy);
}

/*
 * mozc/marinaMoji on X11: override-redirect so the WM never focuses the strip
 * (GTK4 has no accept_focus). Also UTILITY + ABOVE + InputHint=False.
 * Must run on realize, before the first map.
 */
static void apply_x11_dock_hints(GtkWidget *win) {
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

    Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom above = XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False);
    XChangeProperty(dpy, xid, state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&above, 1);

    XWMHints *hints = XAllocWMHints();
    if (hints) {
        hints->flags = InputHint;
        hints->input = False;
        XSetWMHints(dpy, xid, hints);
        XFree(hints);
    }

    XFlush(dpy);
}

/* The pointer in root coordinates. */
static gboolean pointer_x11(Display *dpy, int *x, int *y) {
    Window root, child;
    int wx, wy;
    unsigned int mask;
    return XQueryPointer(dpy, DefaultRootWindow(dpy), &root, &child, x, y, &wx, &wy, &mask);
}

/*
 * The window manager ignores an override-redirect window, so GtkWindowHandle's
 * move request does nothing on X11: the strip follows the pointer itself. The
 * gesture claims the press only once the pointer has moved, so a click still
 * reaches the button under it.
 */
static void on_drag_begin(GtkGestureDrag *gesture, double x, double y, gpointer user_data) {
    (void)gesture;
    (void)x;
    (void)y;
    (void)user_data;
    g.dragging = FALSE;
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    Window child;
    if (!pointer_x11(dpy, &g.drag_pointer_x, &g.drag_pointer_y)) return;
    XTranslateCoordinates(dpy, gdk_x11_surface_get_xid(surface), DefaultRootWindow(dpy), 0, 0,
                          &g.drag_window_x, &g.drag_window_y, &child);
}

static void on_drag_update(GtkGestureDrag *gesture, double dx, double dy, gpointer user_data) {
    (void)dx;
    (void)dy;
    (void)user_data;
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    int px, py;
    if (!pointer_x11(dpy, &px, &py)) return;
    const int mx = px - g.drag_pointer_x, my = py - g.drag_pointer_y;
    if (!g.dragging) {
        if (mx * mx + my * my < 16) return; /* under 4 px: still a click */
        g.dragging = TRUE;
        gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    }
    g.user_moved = TRUE;
    XMoveWindow(dpy, gdk_x11_surface_get_xid(surface), g.drag_window_x + mx, g.drag_window_y + my);
    XFlush(dpy);
}

static void on_drag_end(GtkGestureDrag *gesture, double dx, double dy, gpointer user_data) {
    (void)gesture;
    (void)dx;
    (void)dy;
    (void)user_data;
    g.dragging = FALSE;
}

static void raise_x11(GtkWindow *win) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    XRaiseWindow(dpy, gdk_x11_surface_get_xid(surface));
    XFlush(dpy);
}
G_GNUC_END_IGNORE_DEPRECATIONS
#endif

static void move_to_bottom_right(void) {
    if (!g.win || g.user_moved) return;

    GdkDisplay *display = gdk_display_get_default();
    if (!display) return;
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    GdkMonitor *monitor = surface ? gdk_display_get_monitor_at_surface(display, surface) : NULL;
    gboolean owned = FALSE;
    if (!monitor) {
        GListModel *monitors = gdk_display_get_monitors(display);
        if (g_list_model_get_n_items(monitors) > 0) {
            monitor = g_list_model_get_item(monitors, 0); /* floating ref */
            owned = TRUE;
        }
    }
    if (!monitor) return;

    GdkRectangle geo;
    gdk_monitor_get_geometry(monitor, &geo);
    if (owned) g_object_unref(monitor);

    int ww = gtk_widget_get_width(g.win);
    int wh = gtk_widget_get_height(g.win);
    if (ww <= 1) ww = 440;
    if (wh <= 1) wh = 44;

    const int x = geo.x + geo.width - ww - kToolbarMargin;
    const int y = geo.y + geo.height - wh - kToolbarMargin;

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        move_x11(GTK_WINDOW(g.win), x, y);
        g.positioned = TRUE;
        return;
    }
#endif
    (void)x;
    (void)y;
    /* Pure Wayland: the compositor places TOPLEVEL windows; user can drag. */
    g.positioned = TRUE;
}

static void on_realize(GtkWidget *widget, gpointer user_data) {
    (void)user_data;
#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) apply_x11_dock_hints(widget);
#else
    (void)widget;
#endif
}

static gboolean on_map_idle(gpointer user_data) {
    (void)user_data;
    move_to_bottom_right();
    return G_SOURCE_REMOVE;
}

static void on_map(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    (void)user_data;
    if (!g.positioned || !g.user_moved) g_idle_add(on_map_idle, NULL);
}

static void on_tibetan(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.engine) return;
    ttime_engine_toolbar_set_latin(g.engine, false);
}

static void on_latin(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.engine) return;
    ttime_engine_toolbar_set_latin(g.engine, true);
}

static void on_symbols(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.engine) return;
    cancel_pending_hide();
    ttime_engine_toolbar_open_symbols(g.engine);
}

static void on_stacker(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.engine) return;
    cancel_pending_hide();
    ttime_engine_toolbar_open_stacker(g.engine);
}

static void on_dictionary(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.engine) return;
    cancel_pending_hide();
    ttime_engine_toolbar_open_dictionary(g.engine);
}

static GtkWidget *make_tool_button(const char *label, GCallback cb) {
    GtkWidget *btn = gtk_button_new_with_label(label);
    /* marinaMoji-style: never take keyboard focus from the document. */
    gtk_widget_set_can_focus(btn, FALSE);
    gtk_widget_set_focus_on_click(btn, FALSE);
    gtk_widget_set_focusable(btn, FALSE);
    g_signal_connect(btn, "clicked", cb, NULL);
    return btn;
}

static void ensure_css(void) {
    static gboolean loaded = FALSE;
    if (loaded) return;
    loaded = TRUE;
    GtkCssProvider *provider = gtk_css_provider_new();
    gtk_css_provider_load_from_string(provider,
                                      "window.ttime-toolbar-window {"
                                      "  background: transparent;"
                                      "}"
                                      ".ttime-toolbar {"
                                      "  background: rgba(255,255,255,0.97);"
                                      "  color: #203758;"
                                      "  border-radius: 10px;"
                                      "  border: 1px solid rgba(32,55,88,0.18);"
                                      "  padding: 4px 8px;"
                                      "}"
                                      ".ttime-toolbar button {"
                                      "  background: transparent;"
                                      "  box-shadow: none;"
                                      "  border: none;"
                                      "  min-height: 28px;"
                                      "}"
                                      ".ttime-toolbar button.suggested-action {"
                                      "  background: rgba(32,55,88,0.12);"
                                      "}");
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                               GTK_STYLE_PROVIDER(provider),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}

void mode_toolbar_ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    ensure_css();

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time");
    gtk_window_set_decorated(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_hide_on_close(GTK_WINDOW(g.win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(g.win), 440, 44);
    gtk_widget_add_css_class(g.win, "ttime-toolbar-window");
    /* marinaMoji: strip must not accept keyboard focus. */
    gtk_widget_set_can_focus(g.win, FALSE);
    gtk_widget_set_focusable(g.win, FALSE);

    g_signal_connect(g.win, "realize", G_CALLBACK(on_realize), NULL);
    g_signal_connect(g.win, "map", G_CALLBACK(on_map), NULL);

    /* GtkWindowHandle = draggable titlebar region (GTK4 stand-in for begin_move_drag). */
    GtkWidget *handle = gtk_window_handle_new();
    gtk_window_set_child(GTK_WINDOW(g.win), handle);
#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        GtkGesture *drag = gtk_gesture_drag_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(drag), GTK_PHASE_CAPTURE);
        g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), NULL);
        g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), NULL);
        g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), NULL);
        gtk_widget_add_controller(handle, GTK_EVENT_CONTROLLER(drag));
    }
#endif

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(bar, "ttime-toolbar");
    gtk_widget_set_can_focus(bar, FALSE);
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), bar);

    GtkWidget *brand = gtk_label_new("T-Time");
    gtk_widget_add_css_class(brand, "heading");
    gtk_widget_set_can_focus(brand, FALSE);
    gtk_box_append(GTK_BOX(bar), brand);

    g.tibetan = make_tool_button("Tibetan", G_CALLBACK(on_tibetan));
    gtk_box_append(GTK_BOX(bar), g.tibetan);

    g.latin = make_tool_button("Latin", G_CALLBACK(on_latin));
    gtk_box_append(GTK_BOX(bar), g.latin);

    gtk_box_append(GTK_BOX(bar), make_tool_button("Symbols", G_CALLBACK(on_symbols)));
    gtk_box_append(GTK_BOX(bar), make_tool_button("Stacker", G_CALLBACK(on_stacker)));
    gtk_box_append(GTK_BOX(bar), make_tool_button("Dictionary", G_CALLBACK(on_dictionary)));

    g_object_ref_sink(g.win);
}

void mode_toolbar_set_latin(bool latin) { refresh_mode_buttons(latin); }

void mode_toolbar_hide(void) {
    cancel_pending_hide();
    if (g.win) {
        gtk_widget_set_visible(g.win, FALSE);
#ifdef GDK_WINDOWING_X11
        /* Override-redirect: also unmap explicitly so XWayland drops it at once. */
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
    g.user_moved = FALSE; /* marinaMoji: next show returns to bottom-right */
    g.positioned = FALSE;
}

static gboolean pending_hide_cb(gpointer user_data) {
    (void)user_data;
    g.hide_timeout_id = 0;
    /* Keep the strip while a palette holds the pointer/keyboard. */
    if (symbols_panel_is_visible() || stacker_panel_is_visible()) return G_SOURCE_REMOVE;
    mode_toolbar_hide();
    return G_SOURCE_REMOVE;
}

void mode_toolbar_on_focus_out(void) {
    if (!g.win || !gtk_widget_get_visible(g.win)) return;
    if (g.hide_timeout_id) return;
    /* Short delay so a brief focus blip can be cancelled by the next focus_in.
     * Leaving T-Time (or the field) with no focus_in → strip hides. */
    g.hide_timeout_id = g_timeout_add(kHideDelayMs, pending_hide_cb, NULL);
}

void mode_toolbar_sync(IBusEngine *engine, bool latin) {
    mode_toolbar_ensure();
    cancel_pending_hide();
    if (!ttime_prefs_show_toolbar()) {
        mode_toolbar_hide();
        return;
    }
    clear_engine_ref();
    if (engine) g.engine = g_object_ref(engine);
    refresh_mode_buttons(latin);

    const gboolean was_visible = gtk_widget_get_visible(g.win);

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        /* Realize first so override-redirect / InputHint apply before MapWindow. */
        gtk_widget_realize(g.win);
        apply_x11_dock_hints(g.win);
    }
#endif

    gtk_widget_set_visible(g.win, TRUE);
    if (!was_visible) {
        g.positioned = FALSE;
        move_to_bottom_right();
    }

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        /* Never gtk_window_present on X11 — it activates the strip and IBus
         * focus_out hides it. Raise + place ourselves (override-redirect). */
        raise_x11(GTK_WINDOW(g.win));
        g_idle_add(on_map_idle, NULL);
        return;
    }
#endif
    /* Pure Wayland: present is required for the compositor to map the surface. */
    gtk_window_present(GTK_WINDOW(g.win));
}
