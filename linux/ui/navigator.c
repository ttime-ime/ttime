#include "navigator.h"

#include "i18n.h"
#include "keynorm.h"
#include "panel_theme.h"
#include "prefs.h"

#include <cairo.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#endif

/* One size for every tab, about the Stacker's; drag the corner grip to change it. */
enum {
    kWidth = 560,
    kHeight = 660,
    kMinWidth = 420,
    kMinHeight = 360,
    kMaxWidth = 900,
    kMaxHeight = 1400,
    kGripSize = 18
};

/* Internal names for the stack pages; what the user reads comes from the catalogue. */
static const char *const kPageNames[NAV_TAB_COUNT] = {"Symbols", "Stacker", "Dictionary"};
static const char *const kTitleKeys[NAV_TAB_COUNT] = {"tab.symbols", "tab.stacker",
                                                      "tab.dictionary"};

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *stack;
    GtkWidget *brand;
    GtkWidget *logo_slot; /* GreenTea: the teacup tile and wordmark, in place of the name */
    GtkWidget *logo;
    GtkWidget *rule;
    GtkWidget *tabs[NAV_TAB_COUNT];
    GtkWidget *close;
    GtkWidget *grip;
    GtkWidget *pages[NAV_TAB_COUNT];
    NavKeyFn keys[NAV_TAB_COUNT];
    NavHiddenFn hidden[NAV_TAB_COUNT];
    NavVisibilityFn visibility_notify;
    NavTab current;
    gboolean has_current;
    TTimeHost *host;  /* the field the window was opened from (strong ref) */
    gboolean syncing; /* setting the tab buttons ourselves */
    guint save_size_id;
    /* Corner-grip resize (width and height). */
    gboolean resizing;
    int resize_w0;
    int resize_h0;
    double press_x; /* where the drag started, in the window's coordinates */
    double press_y;
} g;

static void open_tab(NavTab tab) {
    if (!g.host) return;
    /* The host closes or opens; a tab that isn't on show is opened. */
    switch (tab) {
    case NAV_SYMBOLS:
        ttime_host_open_symbols(g.host);
        break;
    case NAV_STACKER:
        ttime_host_open_stacker(g.host);
        break;
    case NAV_DICTIONARY:
        ttime_host_open_dictionary(g.host);
        break;
    default:
        break;
    }
}

static void next_tab(void) {
    if (!g.has_current) return;
    open_tab((NavTab)((g.current + 1) % NAV_TAB_COUNT));
}

static void use_class(GtkWidget *widget, const char *name, gboolean on) {
    if (!widget) return;
    if (on)
        gtk_widget_add_css_class(widget, name);
    else
        gtk_widget_remove_css_class(widget, name);
}

static void sync_tabs(void) {
    g.syncing = TRUE;
    for (int i = 0; i < NAV_TAB_COUNT; i++) {
        const gboolean on = g.has_current && (int)g.current == i;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g.tabs[i]), on);
        use_class(g.tabs[i], "on", on);
    }
    g.syncing = FALSE;
}

static void on_tab_toggled(GtkToggleButton *btn, gpointer data) {
    if (g.syncing) return;
    const NavTab tab = (NavTab)GPOINTER_TO_INT(data);
    if (!gtk_toggle_button_get_active(btn)) {
        /* Clicking the tab on show: keep it selected. */
        if (g.has_current && g.current == tab) sync_tabs();
        return;
    }
    if (g.has_current && g.current == tab) return;
    open_tab(tab);
    sync_tabs();
}

static void leave_current(void) {
    if (g.has_current && g.hidden[g.current]) g.hidden[g.current]();
}

/* Keys in GDK terms, from the window or from IBus. */
static gboolean key(guint keyval, guint keycode, GdkModifierType state) {
    if (!g.has_current) return FALSE;
    if ((keyval == GDK_KEY_Tab || keyval == GDK_KEY_ISO_Left_Tab) &&
        !(state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))) {
        next_tab();
        return TRUE;
    }
    if (keyval == GDK_KEY_Escape) {
        navigator_hide();
        return TRUE;
    }
    return g.keys[g.current] ? g.keys[g.current](keyval, keycode, state) : FALSE;
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode,
                               GdkModifierType state, gpointer data) {
    (void)controller;
    (void)data;
    if (keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter) keyval = GDK_KEY_Return;
    return key(keyval, keycode, state);
}

static void on_close_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    (void)data;
    navigator_hide();
}

static gboolean on_close_request(GtkWindow *w, gpointer data) {
    (void)w;
    (void)data;
    navigator_hide();
    return TRUE;
}

void navigator_restyle(void) {
    if (!g.inited) return;
    /* Brutalist puts the name on the left of the tabs, GreenTea its logo. Bubblegum is just the
     * tabs. */
    const gboolean brutal = panel_theme_brutal();
    const gboolean greentea = panel_theme_greentea();
    gtk_widget_set_visible(g.brand, brutal);
    gtk_widget_set_visible(g.rule, brutal || greentea);
    /* GreenTea: the company mark (no slogan), 70 x 22, light or dark to match. */
    if (g.logo_slot) {
        if (g.logo) {
            gtk_box_remove(GTK_BOX(g.logo_slot), g.logo);
            g.logo = NULL;
        }
        if (greentea) {
            const gboolean vessel = panel_theme_vessel();
            g.logo = panel_theme_banner_width(
                vessel ? (panel_theme_dark() ? "toolbar-logo-vessel-dark.png"
                                             : "toolbar-logo-vessel.png")
                       : (panel_theme_dark() ? "toolbar-logo-greentea-dark.png"
                                             : "toolbar-logo-greentea.png"),
                70, FALSE);
            if (!g.logo)
                g.logo = gtk_label_new(ttime_tr("panel.logo.alt")); /* the picture is missing */
            gtk_widget_set_valign(g.logo, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(g.logo_slot), g.logo);
        }
        gtk_widget_set_visible(g.logo_slot, greentea);
    }
    if (g.grip) gtk_widget_queue_draw(g.grip);
}

static void clamp_size(int *width, int *height) {
    if (*width < kMinWidth) *width = kMinWidth;
    if (*height < kMinHeight) *height = kMinHeight;
    if (*width > kMaxWidth) *width = kMaxWidth;
    if (*height > kMaxHeight) *height = kMaxHeight;
}

static gboolean save_size_idle(gpointer user_data) {
    (void)user_data;
    g.save_size_id = 0;
    if (!g.win) return G_SOURCE_REMOVE;
    const int w = gtk_widget_get_width(g.win);
    const int h = gtk_widget_get_height(g.win);
    if (w >= kMinWidth && h >= kMinHeight) ttime_prefs_set_navigator_size(w, h);
    return G_SOURCE_REMOVE;
}

static void schedule_save_size(void) {
    if (g.save_size_id) g_source_remove(g.save_size_id);
    g.save_size_id = g_timeout_add(400, save_size_idle, NULL);
}

static void on_win_size(GObject *object, GParamSpec *pspec, gpointer user_data) {
    (void)object;
    (void)pspec;
    (void)user_data;
    schedule_save_size();
}

/* Three diagonal lines in the corner, like the macOS grip. */
static void grip_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer data) {
    (void)area;
    (void)data;
    if (panel_theme_vessel())
        cairo_set_source_rgba(cr, 0.47, 0.43, 0.38, 1); /* muted warm grey */
    else if (panel_theme_greentea())
        cairo_set_source_rgba(cr, 0.44, 0.50, 0.47, 1); /* muted green-grey */
    else if (panel_theme_brutal())
        cairo_set_source_rgba(cr, 0.46, 0.46, 0.46, 1); /* muted */
    else
        cairo_set_source_rgba(cr, 0.66, 0.27, 0.37, 1); /* plum */
    cairo_set_line_width(cr, 1.6);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    for (int i = 0; i < 3; i++) {
        const double o = 3.0 + i * 4.0;
        cairo_move_to(cr, width - o, height - 2.0);
        cairo_line_to(cr, width - 2.0, height - o);
    }
    cairo_stroke(cr);
}

static void apply_window_size(int width, int height) {
    clamp_size(&width, &height);
    gtk_window_set_default_size(GTK_WINDOW(g.win), width, height);
#ifdef GDK_WINDOWING_X11
    /* Mapped X11 windows often ignore default-size alone; resize the surface too. */
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    if (surface && GDK_IS_X11_SURFACE(surface)) {
        Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
        XResizeWindow(dpy, gdk_x11_surface_get_xid(surface), (unsigned)width, (unsigned)height);
        XFlush(dpy);
    }
#endif
    schedule_save_size();
}

/* Where the pointer is, in the window's own coordinates. The drag's offsets are in the
 * grip's coordinates, and the grip moves with the corner being dragged: as the window
 * grew, the offset shrank back, so the window followed the pointer only half way (and
 * stuttered). The window's top-left stays put while its bottom-right corner is dragged,
 * so its coordinates are a steady frame. */
static gboolean pointer_in_window(GtkGesture *gesture, double *x, double *y) {
    GdkEvent *event = gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(gesture));
    return event && gdk_event_get_position(event, x, y);
}

/* Manual corner drag: both width and height (compositor begin_resize was height-only
 * for us). Claims the sequence so the WindowHandle does not start a move. */
static void on_grip_drag_begin(GtkGestureDrag *gesture, double x, double y, gpointer user_data) {
    (void)x;
    (void)y;
    (void)user_data;
    if (!pointer_in_window(GTK_GESTURE(gesture), &g.press_x, &g.press_y)) return;
    g.resizing = TRUE;
    g.resize_w0 = gtk_widget_get_width(g.win);
    g.resize_h0 = gtk_widget_get_height(g.win);
    if (g.resize_w0 < kMinWidth) g.resize_w0 = kMinWidth;
    if (g.resize_h0 < kMinHeight) g.resize_h0 = kMinHeight;
    gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}

static void on_grip_drag_update(GtkGestureDrag *gesture, double offset_x, double offset_y,
                                gpointer user_data) {
    (void)offset_x;
    (void)offset_y;
    (void)user_data;
    double x = 0, y = 0;
    if (!g.resizing || !pointer_in_window(GTK_GESTURE(gesture), &x, &y)) return;
    apply_window_size(g.resize_w0 + (int)(x - g.press_x), g.resize_h0 + (int)(y - g.press_y));
}

static void on_grip_drag_end(GtkGestureDrag *gesture, double offset_x, double offset_y,
                             gpointer user_data) {
    (void)gesture;
    (void)offset_x;
    (void)offset_y;
    (void)user_data;
    if (g.resizing) {
        apply_window_size(gtk_widget_get_width(g.win), gtk_widget_get_height(g.win));
        const int w = gtk_widget_get_width(g.win);
        const int h = gtk_widget_get_height(g.win);
        if (w >= kMinWidth && h >= kMinHeight) ttime_prefs_set_navigator_size(w, h);
    }
    g.resizing = FALSE;
}

#ifdef GDK_WINDOWING_X11
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
/* The engine process shows this window from an IBus key event, so it has no user
 * timestamp. Mutter's focus-stealing prevention then maps it behind the focused
 * application (seen over LibreOffice on GNOME Xorg). Present with a fresh server
 * time, ask for _NET_WM_STATE_ABOVE (what the toolbar already has), and raise. */
static gboolean present_x11(void) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return FALSE;
    GdkDisplay *display = gdk_surface_get_display(surface);
    Display *dpy = gdk_x11_display_get_xdisplay(display);
    Window xid = gdk_x11_surface_get_xid(surface);

    gtk_window_present_with_time(GTK_WINDOW(g.win), gdk_x11_get_server_time(surface));

    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = xid;
    ev.xclient.message_type = XInternAtom(dpy, "_NET_WM_STATE", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 1; /* _NET_WM_STATE_ADD */
    ev.xclient.data.l[1] = (long)XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False);
    ev.xclient.data.l[3] = 1; /* source: normal application */
    XSendEvent(dpy, DefaultRootWindow(dpy), False,
               SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XRaiseWindow(dpy, xid);
    XFlush(dpy);
    return TRUE;
}
G_GNUC_END_IGNORE_DEPRECATIONS
#endif

static void ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    panel_theme_ensure();

    int width = kWidth, height = kHeight;
    ttime_prefs_get_navigator_size(&width, &height);
    clamp_size(&width, &height);

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time");
    gtk_window_set_decorated(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(g.win), TRUE);
    gtk_window_set_hide_on_close(GTK_WINDOW(g.win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(g.win), width, height);
    /* Minimum only — do not pin the natural size, or width cannot grow. */
    gtk_widget_set_size_request(g.win, kMinWidth, kMinHeight);
    gtk_widget_add_css_class(g.win, "ttime-nav");
    /* Take keyboard focus so keys work under Wayland (IBus no longer receives them
     * once the document loses focus). */
    gtk_widget_set_focusable(g.win, TRUE);
    g_signal_connect(g.win, "close-request", G_CALLBACK(on_close_request), NULL);
    g_signal_connect(g.win, "notify::default-width", G_CALLBACK(on_win_size), NULL);
    g_signal_connect(g.win, "notify::default-height", G_CALLBACK(on_win_size), NULL);

    GtkEventController *keys = gtk_event_controller_key_new();
    /* Capture before the page's buttons, so Enter or Tab cannot activate one. */
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key_pressed), NULL);
    gtk_widget_add_controller(g.win, keys);

    /* Transparent outer window + clipped inner rounded frame (matching macOS
     * NavigatorWindow + frameView), so desktop themes like Breeze cannot paint
     * dark window box-shadows into the corners outside border-radius. */
    GtkWidget *frame = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(frame, "ttime-frame");
    gtk_widget_set_overflow(frame, GTK_OVERFLOW_HIDDEN);
    gtk_widget_set_hexpand(frame, TRUE);
    gtk_widget_set_vexpand(frame, TRUE);
    gtk_window_set_child(GTK_WINDOW(g.win), frame);

    /* WindowHandle = drag the undecorated window (macOS DraggableView). Buttons
     * and the resize grip still get their own events. */
    GtkWidget *handle = gtk_window_handle_new();
    gtk_widget_set_hexpand(handle, TRUE);
    gtk_widget_set_vexpand(handle, TRUE);
    gtk_box_append(GTK_BOX(frame), handle);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(outer, "ttime-sheet");
    gtk_widget_set_margin_top(outer, 12);
    gtk_widget_set_margin_bottom(outer, 8);
    gtk_widget_set_margin_start(outer, 16);
    gtk_widget_set_margin_end(outer, 16);
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), outer);

    /* One header for every tab: the name (brutalist), the tabs, and close. */
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_add_css_class(header, "ttime-sheet");
    g.brand = gtk_label_new(ttime_tr("panel.logo.alt"));
    gtk_widget_add_css_class(g.brand, "ttime-brand");
    g.rule = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_add_css_class(g.rule, "ttime-rule");
    gtk_widget_set_size_request(g.rule, 1, 18);
    g.logo_slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_visible(g.logo_slot, FALSE);
    gtk_box_append(GTK_BOX(header), g.logo_slot);
    gtk_box_append(GTK_BOX(header), g.brand);
    gtk_box_append(GTK_BOX(header), g.rule);
    GtkWidget *tabbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    for (int i = 0; i < NAV_TAB_COUNT; i++) {
        g.tabs[i] = gtk_toggle_button_new_with_label(ttime_tr(kTitleKeys[i]));
        gtk_button_set_has_frame(GTK_BUTTON(g.tabs[i]), FALSE);
        gtk_widget_add_css_class(g.tabs[i], "ttime-tab");
        gtk_widget_set_focusable(g.tabs[i], FALSE);
        gtk_widget_set_focus_on_click(g.tabs[i], FALSE);
        if (i > 0)
            gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(g.tabs[i]), GTK_TOGGLE_BUTTON(g.tabs[0]));
        g_signal_connect(g.tabs[i], "toggled", G_CALLBACK(on_tab_toggled), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(tabbar), g.tabs[i]);
    }
    gtk_box_append(GTK_BOX(header), tabbar);
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(header), spacer);
    g.close = gtk_button_new_with_label("×");
    gtk_button_set_has_frame(GTK_BUTTON(g.close), FALSE);
    gtk_widget_add_css_class(g.close, "ttime-close");
    gtk_widget_set_size_request(g.close, 28, 28);
    gtk_widget_set_focusable(g.close, FALSE);
    gtk_widget_set_focus_on_click(g.close, FALSE);
    gtk_widget_set_tooltip_text(g.close, ttime_tr("panel.close.tip"));
    g_signal_connect(g.close, "clicked", G_CALLBACK(on_close_clicked), NULL);
    gtk_box_append(GTK_BOX(header), g.close);
    navigator_restyle();
    gtk_box_append(GTK_BOX(outer), header);

    /* The pages, one on show; no transition, so a tab change is just new content. */
    g.stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(g.stack), GTK_STACK_TRANSITION_TYPE_NONE);
    gtk_stack_set_hhomogeneous(GTK_STACK(g.stack), TRUE);
    gtk_stack_set_vhomogeneous(GTK_STACK(g.stack), TRUE);
    gtk_widget_set_vexpand(g.stack, TRUE);
    gtk_widget_set_hexpand(g.stack, TRUE);
    gtk_box_append(GTK_BOX(outer), g.stack);

    /* Corner grip: drag for width and height. */
    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *foot_spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(foot_spacer, TRUE);
    gtk_box_append(GTK_BOX(footer), foot_spacer);
    g.grip = gtk_drawing_area_new();
    gtk_widget_set_size_request(g.grip, kGripSize, kGripSize);
    gtk_widget_set_halign(g.grip, GTK_ALIGN_END);
    gtk_widget_set_valign(g.grip, GTK_ALIGN_END);
    gtk_widget_set_tooltip_text(g.grip, ttime_tr("panel.resize.tip"));
    gtk_widget_set_cursor_from_name(g.grip, "se-resize");
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(g.grip), grip_draw, NULL, NULL);
    GtkGesture *drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), GDK_BUTTON_PRIMARY);
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(drag), GTK_PHASE_CAPTURE);
    g_signal_connect(drag, "drag-begin", G_CALLBACK(on_grip_drag_begin), NULL);
    g_signal_connect(drag, "drag-update", G_CALLBACK(on_grip_drag_update), NULL);
    g_signal_connect(drag, "drag-end", G_CALLBACK(on_grip_drag_end), NULL);
    gtk_widget_add_controller(g.grip, GTK_EVENT_CONTROLLER(drag));
    gtk_box_append(GTK_BOX(footer), g.grip);
    gtk_box_append(GTK_BOX(outer), footer);

    g_object_ref_sink(g.win);
}

void navigator_add_page(NavTab tab, GtkWidget *page, NavKeyFn keyfn, NavHiddenFn hidden) {
    ensure();
    if (tab >= NAV_TAB_COUNT || g.pages[tab]) return;
    /* Content scrolls when taller/wider than the window; size is shared by every tab. */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), FALSE);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(scroll), FALSE);
    gtk_widget_add_css_class(scroll, "ttime-page");
    gtk_widget_add_css_class(page, "ttime-sheet");
    /* The page is as wide as the window (inside the margins), so pictures and
     * letter rows can follow that width when the corner grip moves. */
    gtk_widget_set_hexpand(page, TRUE);
    gtk_widget_set_halign(page, GTK_ALIGN_FILL);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), page);
    gtk_stack_add_named(GTK_STACK(g.stack), scroll, kPageNames[tab]);
    g.pages[tab] = scroll;
    g.keys[tab] = keyfn;
    g.hidden[tab] = hidden;
}

void navigator_show(NavTab tab, TTimeHost *host) {
    ensure();
    if (tab >= NAV_TAB_COUNT || !g.pages[tab]) return;
    if (g.has_current && g.current != tab && gtk_widget_get_visible(g.win)) leave_current();
    if (host && host != g.host) {
        if (g.host) ttime_host_unref(g.host);
        ttime_host_ref(host);
        g.host = host;
    }
    g.current = tab;
    g.has_current = TRUE;
    gtk_stack_set_visible_child(GTK_STACK(g.stack), g.pages[tab]);
    sync_tabs();
    const gboolean was_visible = gtk_widget_get_visible(g.win);
    gtk_widget_set_visible(g.win, TRUE);
#ifdef GDK_WINDOWING_X11
    if (!present_x11())
#endif
        gtk_window_present(GTK_WINDOW(g.win));
    gtk_widget_grab_focus(g.win);
    if (!was_visible && g.visibility_notify) g.visibility_notify(TRUE);
}

void navigator_hide(void) {
    if (!g.win || !gtk_widget_get_visible(g.win)) return;
    /* Remember the size before we go away. */
    const int w = gtk_widget_get_width(g.win);
    const int h = gtk_widget_get_height(g.win);
    if (w >= kMinWidth && h >= kMinHeight) ttime_prefs_set_navigator_size(w, h);
    gtk_widget_set_visible(g.win, FALSE);
    leave_current();
    if (g.visibility_notify) g.visibility_notify(FALSE);
}

bool navigator_is_visible(void) { return g.win && gtk_widget_get_visible(g.win); }

bool navigator_is_showing(NavTab tab) {
    return navigator_is_visible() && g.has_current && g.current == tab;
}

NavTab navigator_last_tab(void) { return g.has_current ? g.current : NAV_SYMBOLS; }

bool navigator_owns_host(TTimeHost *host) { return host && g.host && g.host == host; }

TTimeHost *navigator_host(void) { return g.host; }

void navigator_refocus(void) {
    if (g.win && gtk_widget_get_visible(g.win)) gtk_widget_grab_focus(g.win);
}

void navigator_set_visibility_notify(NavVisibilityFn fn) { g.visibility_notify = fn; }

gboolean navigator_handle_key(guint keyval, guint keycode, guint modifiers) {
    if (!navigator_is_visible()) return FALSE;
    if (modifiers & TTIME_MOD_RELEASE) return FALSE;
    GdkModifierType state = 0;
    if (modifiers & TTIME_MOD_SHIFT) state |= GDK_SHIFT_MASK;
    if (modifiers & TTIME_MOD_CONTROL) state |= GDK_CONTROL_MASK;
    if (modifiers & TTIME_MOD_MOD1) state |= GDK_ALT_MASK;
    if (keyval == TTIME_KEYVAL_Return || keyval == TTIME_KEYVAL_KP_Enter ||
        keyval == TTIME_KEYVAL_ISO_Enter)
        keyval = GDK_KEY_Return;
    return key(keyval, keycode, state);
}
