#include "navigator.h"

/* Opening a tab goes through the engine, which knows the field and what to show
 * (the Dictionary reads the word at the caret there). Defined in engine.c. */
extern void ttime_engine_toolbar_open_symbols(IBusEngine *engine);
extern void ttime_engine_toolbar_open_stacker(IBusEngine *engine);
extern void ttime_engine_toolbar_open_dictionary(IBusEngine *engine);

/* One size for every tab, about the Stacker's; the user may resize it. */
enum { kWidth = 560, kHeight = 660 };

static const char *const kTitles[NAV_TAB_COUNT] = {"Symbols", "Stacker", "Dictionary"};

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *stack;
    GtkWidget *tabs[NAV_TAB_COUNT];
    GtkWidget *pages[NAV_TAB_COUNT];
    NavKeyFn keys[NAV_TAB_COUNT];
    NavHiddenFn hidden[NAV_TAB_COUNT];
    NavTab current;
    gboolean has_current;
    IBusEngine *engine; /* the field the window was opened from (strong ref) */
    gboolean syncing;   /* setting the tab buttons ourselves */
} g;

static void open_tab(NavTab tab) {
    if (!g.engine) return;
    /* The engine closes or opens; a tab that isn't on show is opened. */
    switch (tab) {
    case NAV_SYMBOLS:
        ttime_engine_toolbar_open_symbols(g.engine);
        break;
    case NAV_STACKER:
        ttime_engine_toolbar_open_stacker(g.engine);
        break;
    case NAV_DICTIONARY:
        ttime_engine_toolbar_open_dictionary(g.engine);
        break;
    default:
        break;
    }
}

static void next_tab(void) {
    if (!g.has_current) return;
    open_tab((NavTab)((g.current + 1) % NAV_TAB_COUNT));
}

static void sync_tabs(void) {
    g.syncing = TRUE;
    for (int i = 0; i < NAV_TAB_COUNT; i++) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g.tabs[i]),
                                     g.has_current && (int)g.current == i);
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
static gboolean key(guint keyval, GdkModifierType state) {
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
    return g.keys[g.current] ? g.keys[g.current](keyval, state) : FALSE;
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode,
                               GdkModifierType state, gpointer data) {
    (void)controller;
    (void)keycode;
    (void)data;
    if (keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter) keyval = GDK_KEY_Return;
    return key(keyval, state);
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

static void ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time");
    gtk_window_set_decorated(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_hide_on_close(GTK_WINDOW(g.win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(g.win), kWidth, kHeight);
    /* Take keyboard focus so keys work under Wayland (IBus no longer receives them
     * once the document loses focus). */
    gtk_widget_set_focusable(g.win, TRUE);
    g_signal_connect(g.win, "close-request", G_CALLBACK(on_close_request), NULL);

    GtkEventController *keys = gtk_event_controller_key_new();
    /* Capture before the page's buttons, so Enter or Tab cannot activate one. */
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key_pressed), NULL);
    gtk_widget_add_controller(g.win, keys);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(outer, 10);
    gtk_widget_set_margin_bottom(outer, 10);
    gtk_widget_set_margin_start(outer, 10);
    gtk_widget_set_margin_end(outer, 10);
    gtk_window_set_child(GTK_WINDOW(g.win), outer);

    /* One header for every tab: the tabs, and the close button. */
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *tabbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(tabbar, "linked");
    for (int i = 0; i < NAV_TAB_COUNT; i++) {
        g.tabs[i] = gtk_toggle_button_new_with_label(kTitles[i]);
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
    GtkWidget *close = gtk_button_new_with_label("×");
    gtk_widget_set_focusable(close, FALSE);
    gtk_widget_set_focus_on_click(close, FALSE);
    gtk_widget_set_tooltip_text(close, "Close (Esc)");
    g_signal_connect(close, "clicked", G_CALLBACK(on_close_clicked), NULL);
    gtk_box_append(GTK_BOX(header), close);
    gtk_box_append(GTK_BOX(outer), header);

    /* The pages, one on show; no transition, so a tab change is just new content. */
    g.stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(g.stack), GTK_STACK_TRANSITION_TYPE_NONE);
    gtk_stack_set_hhomogeneous(GTK_STACK(g.stack), TRUE);
    gtk_stack_set_vhomogeneous(GTK_STACK(g.stack), TRUE);
    gtk_widget_set_vexpand(g.stack, TRUE);
    gtk_box_append(GTK_BOX(outer), g.stack);

    g_object_ref_sink(g.win);
}

void navigator_add_page(NavTab tab, GtkWidget *page, NavKeyFn keyfn, NavHiddenFn hidden) {
    ensure();
    if (tab >= NAV_TAB_COUNT || g.pages[tab]) return;
    /* Taller content scrolls: the window keeps one size for every tab. */
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll), FALSE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), page);
    gtk_stack_add_named(GTK_STACK(g.stack), scroll, kTitles[tab]);
    g.pages[tab] = scroll;
    g.keys[tab] = keyfn;
    g.hidden[tab] = hidden;
}

void navigator_show(NavTab tab, IBusEngine *engine) {
    ensure();
    if (tab >= NAV_TAB_COUNT || !g.pages[tab]) return;
    if (g.has_current && g.current != tab && gtk_widget_get_visible(g.win)) leave_current();
    if (engine && engine != g.engine) {
        g_clear_object(&g.engine);
        g.engine = g_object_ref(engine);
    }
    g.current = tab;
    g.has_current = TRUE;
    gtk_stack_set_visible_child(GTK_STACK(g.stack), g.pages[tab]);
    sync_tabs();
    gtk_widget_set_visible(g.win, TRUE);
    gtk_window_present(GTK_WINDOW(g.win));
    gtk_widget_grab_focus(g.win);
}

void navigator_hide(void) {
    if (!g.win || !gtk_widget_get_visible(g.win)) return;
    gtk_widget_set_visible(g.win, FALSE);
    leave_current();
}

bool navigator_is_visible(void) { return g.win && gtk_widget_get_visible(g.win); }

bool navigator_is_showing(NavTab tab) {
    return navigator_is_visible() && g.has_current && g.current == tab;
}

gboolean navigator_handle_key(guint keyval, guint modifiers) {
    if (!navigator_is_visible()) return FALSE;
    if (modifiers & IBUS_RELEASE_MASK) return FALSE;
    GdkModifierType state = 0;
    if (modifiers & IBUS_SHIFT_MASK) state |= GDK_SHIFT_MASK;
    if (modifiers & IBUS_CONTROL_MASK) state |= GDK_CONTROL_MASK;
    if (modifiers & IBUS_MOD1_MASK) state |= GDK_ALT_MASK;
    if (keyval == IBUS_KEY_Return || keyval == IBUS_KEY_KP_Enter || keyval == IBUS_KEY_ISO_Enter)
        keyval = GDK_KEY_Return;
    return key(keyval, state);
}
