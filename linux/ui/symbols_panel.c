#include "symbols_panel.h"

#include "dictionary_panel.h"
#include "stacker_panel.h"
#include "ttime.h"

#include <string.h>

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>

enum { kCols = 8, kCellW = 52, kCellH = 48 };

typedef struct {
    char *text;
    char *display;
    char *name;
} SymEntry;

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *title;
    GtkWidget *hint;
    GtkWidget *grid;
    ttime_symbols_model *model;
    SymEntry *entries;
    int n_entries;
    int selected;
    IBusEngine *engine; /* strong ref while open */
    int caret_x;
    int caret_y;
    char *queued_insert;       /* handed to the engine on next focus_in */
    IBusEngine *queued_engine; /* the field the queued text belongs to */
} g;

static void free_entries(void) {
    for (int i = 0; i < g.n_entries; i++) {
        g_free(g.entries[i].text);
        g_free(g.entries[i].display);
        g_free(g.entries[i].name);
    }
    g_free(g.entries);
    g.entries = NULL;
    g.n_entries = 0;
}

static void clear_engine_ref(void) {
    if (g.engine) {
        g_object_unref(g.engine);
        g.engine = NULL;
    }
}

static void rebuild_grid(void);

static void queue_insert(const char *utf8) {
    if (!utf8 || !utf8[0]) return;
    g_free(g.queued_insert);
    g.queued_insert = g_strdup(utf8);
    /* Remember which field the panel was opened from: only that one gets the text. */
    g_clear_object(&g.queued_engine);
    if (g.engine) g.queued_engine = g_object_ref(g.engine);
    /* Hide so focus returns to the document; engine focus_in commits the queue.
     * (Immediate commit_text after FocusOut is dropped on GNOME Wayland.) */
    symbols_panel_hide();
}

static void insert_selected(void) {
    if (g.selected < 0 || g.selected >= g.n_entries) return;
    ttime_symbols_model_select(g.model, g.selected);
    queue_insert(g.entries[g.selected].text);
}

static void reload_state(void) {
    free_entries();
    char *json = ttime_symbols_model_state_json(g.model);
    if (!json) return;

    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        ttime_string_free(json);
        g_object_unref(parser);
        return;
    }
    ttime_string_free(json);

    JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
    g.selected = (int)json_object_get_int_member_with_default(obj, "selected", 0);

    const char *hint = json_object_get_string_member_with_default(obj, "hint", "");
    if (g.hint) gtk_label_set_text(GTK_LABEL(g.hint), hint);

    const char *cat = NULL;
    if (json_object_has_member(obj, "category") && !json_object_get_null_member(obj, "category"))
        cat = json_object_get_string_member(obj, "category");
    char *title = g_strdup_printf("Symbols — %s", cat && cat[0] ? cat : "all");
    if (g.title) gtk_label_set_text(GTK_LABEL(g.title), title);
    g_free(title);

    JsonArray *results = json_object_get_array_member(obj, "results");
    const guint n = results ? json_array_get_length(results) : 0;
    g.entries = g_new0(SymEntry, n);
    g.n_entries = (int)n;
    for (guint i = 0; i < n; i++) {
        JsonObject *e = json_array_get_object_element(results, i);
        g.entries[i].text = g_strdup(json_object_get_string_member_with_default(e, "text", ""));
        g.entries[i].display =
            g_strdup(json_object_get_string_member_with_default(e, "display", g.entries[i].text));
        g.entries[i].name = g_strdup(json_object_get_string_member_with_default(e, "name", ""));
    }
    g_object_unref(parser);

    if (g.selected >= g.n_entries) g.selected = g.n_entries > 0 ? g.n_entries - 1 : 0;
    rebuild_grid();
}

static gboolean nav_key(guint keyval) {
    if (!g.model) return FALSE;
    switch (keyval) {
    case GDK_KEY_Escape:
        symbols_panel_hide();
        return TRUE;
    case GDK_KEY_Left:
        ttime_symbols_model_move(g.model, -1);
        reload_state();
        return TRUE;
    case GDK_KEY_Right:
        ttime_symbols_model_move(g.model, 1);
        reload_state();
        return TRUE;
    case GDK_KEY_Up:
        ttime_symbols_model_move(g.model, -kCols);
        reload_state();
        return TRUE;
    case GDK_KEY_Down:
        ttime_symbols_model_move(g.model, kCols);
        reload_state();
        return TRUE;
    case GDK_KEY_Tab:
    case GDK_KEY_ISO_Left_Tab:
        ttime_symbols_model_next_category(g.model);
        reload_state();
        return TRUE;
    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter:
        insert_selected();
        return TRUE;
    default:
        return FALSE;
    }
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode,
                               GdkModifierType state, gpointer user_data) {
    (void)controller;
    (void)keycode;
    (void)state;
    (void)user_data;
    /* Normalize keypad and rare Enter variants. */
    if (keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter) keyval = GDK_KEY_Return;
    return nav_key(keyval) ? TRUE : FALSE;
}

static void on_cell_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    const int index = GPOINTER_TO_INT(user_data);
    if (index < 0 || index >= g.n_entries) return;
    g.selected = index;
    ttime_symbols_model_select(g.model, index);
    insert_selected();
}

static void clear_grid_children(GtkWidget *grid) {
    GtkWidget *child = gtk_widget_get_first_child(grid);
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_grid_remove(GTK_GRID(grid), child);
        child = next;
    }
}

static void rebuild_grid(void) {
    if (!g.grid) return;
    clear_grid_children(g.grid);

    for (int i = 0; i < g.n_entries; i++) {
        const int row = i / kCols;
        const int col = i % kCols;
        const char *label =
            (g.entries[i].display && g.entries[i].display[0]) ? g.entries[i].display : "·";
        GtkWidget *btn = gtk_button_new_with_label(label);
        gtk_widget_set_size_request(btn, kCellW, kCellH);
        /* Keep focus on the window so Enter is handled by nav_key, not as
         * “activate focused button” (which often fired the × close control). */
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_set_focus_on_click(btn, FALSE);
        if (g.entries[i].name && g.entries[i].name[0])
            gtk_widget_set_tooltip_text(btn, g.entries[i].name);
        if (i == g.selected) gtk_widget_add_css_class(btn, "suggested-action");
        g_signal_connect(btn, "clicked", G_CALLBACK(on_cell_clicked), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(g.grid), btn, col, row, 1, 1);
    }
}

static void on_close_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    symbols_panel_hide();
}

static gboolean on_close_request(GtkWindow *win, gpointer user_data) {
    (void)win;
    (void)user_data;
    symbols_panel_hide();
    return TRUE;
}

void symbols_panel_ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    g.model = ttime_symbols_model_new();

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time Symbols");
    gtk_window_set_decorated(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_hide_on_close(GTK_WINDOW(g.win), TRUE);
    /* Take keyboard focus so arrows/Enter work under Wayland (IBus no longer
     * receives keys once the document loses focus). */
    gtk_widget_set_focusable(g.win, TRUE);
    g_signal_connect(g.win, "close-request", G_CALLBACK(on_close_request), NULL);

    GtkEventController *keys = gtk_event_controller_key_new();
    /* Capture before child buttons so Enter cannot activate × / a cell. */
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key_pressed), NULL);
    gtk_widget_add_controller(g.win, keys);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_set_margin_top(outer, 8);
    gtk_widget_set_margin_bottom(outer, 8);
    gtk_widget_set_margin_start(outer, 8);
    gtk_widget_set_margin_end(outer, 8);
    gtk_window_set_child(GTK_WINDOW(g.win), outer);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    g.title = gtk_label_new("Symbols");
    gtk_widget_set_halign(g.title, GTK_ALIGN_START);
    gtk_widget_set_hexpand(g.title, TRUE);
    gtk_box_append(GTK_BOX(header), g.title);

    GtkWidget *close = gtk_button_new_with_label("×");
    gtk_widget_set_can_focus(close, FALSE);
    gtk_widget_set_focus_on_click(close, FALSE);
    g_signal_connect(close, "clicked", G_CALLBACK(on_close_clicked), NULL);
    gtk_box_append(GTK_BOX(header), close);
    gtk_box_append(GTK_BOX(outer), header);

    g.grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(g.grid), 4);
    gtk_grid_set_column_spacing(GTK_GRID(g.grid), 4);
    gtk_box_append(GTK_BOX(outer), g.grid);

    g.hint = gtk_label_new("←→↑↓ move · Tab category · Enter / click insert · Esc close");
    gtk_widget_add_css_class(g.hint, "dim-label");
    gtk_widget_set_halign(g.hint, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(outer), g.hint);

    g_object_ref_sink(g.win);
}

bool symbols_panel_is_visible(void) { return g.win && gtk_widget_get_visible(g.win); }

void symbols_panel_hide(void) {
    if (g.win) gtk_widget_set_visible(g.win, FALSE);
    clear_engine_ref();
}

char *symbols_panel_take_queued_insert(IBusEngine *engine) {
    char *s = g.queued_insert;
    const gboolean same_field = g.queued_engine && g.queued_engine == engine;
    g.queued_insert = NULL;
    g_clear_object(&g.queued_engine);
    if (!same_field) {
        /* Focus went somewhere else first: drop the text rather than type it there. */
        g_free(s);
        return NULL;
    }
    return s;
}

static void show_near(IBusEngine *engine, int caret_x, int caret_y) {
    symbols_panel_ensure();
    stacker_panel_hide(); /* mutual exclusion */
    dictionary_panel_hide();
    clear_engine_ref();
    g.engine = g_object_ref(engine);
    g.caret_x = caret_x;
    g.caret_y = caret_y;
    (void)g.caret_x;
    (void)g.caret_y;

    ttime_symbols_model_clear_query(g.model);
    ttime_symbols_model_set_category(g.model, NULL);
    ttime_symbols_model_select(g.model, 0);
    ttime_symbols_model_set_hint(g.model,
                                 "←→↑↓ move · Tab category · Enter / click insert · Esc close");
    reload_state();

    const int rows = g.n_entries > 0 ? (g.n_entries + kCols - 1) / kCols : 1;
    const int w = 16 + kCols * kCellW + (kCols - 1) * 4;
    const int h = 56 + rows * kCellH + (rows - 1) * 4 + 36;
    gtk_window_set_default_size(GTK_WINDOW(g.win), w, h);

    gtk_widget_set_visible(g.win, TRUE);
    gtk_window_present(GTK_WINDOW(g.win));
    gtk_widget_grab_focus(g.win);
}

void symbols_panel_toggle(IBusEngine *engine, int caret_x, int caret_y) {
    if (symbols_panel_is_visible())
        symbols_panel_hide();
    else
        show_near(engine, caret_x, caret_y);
}

gboolean symbols_panel_handle_key(guint keyval, guint modifiers) {
    if (!symbols_panel_is_visible() || !g.model) return FALSE;
    if (modifiers & IBUS_RELEASE_MASK) return FALSE;
    if (keyval == IBUS_KEY_Return || keyval == IBUS_KEY_KP_Enter || keyval == IBUS_KEY_ISO_Enter)
        keyval = GDK_KEY_Return;
    return nav_key(keyval) ? TRUE : FALSE;
}
