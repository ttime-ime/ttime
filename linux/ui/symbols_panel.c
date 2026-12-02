#include "symbols_panel.h"

#include "i18n.h"
#include "navigator.h"
#include "panel_theme.h"
#include "ttime.h"

#include <string.h>

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>

static void cell_size(int *width, int *height) {
    if (panel_theme_brutal() || panel_theme_greentea()) {
        *width = 52;
        *height = 48;
    } else {
        *width = 56;
        *height = 50;
    }
}

/* Tiles keep one size. A wider window means more of them on a line. */
static int cell_gap(void) { return panel_theme_brutal() ? 4 : (panel_theme_greentea() ? 6 : 8); }

static int columns_for_width(int width) {
    int cell_w = 0, cell_h = 0;
    cell_size(&cell_w, &cell_h);
    const int gap = cell_gap();
    if (width < cell_w || cell_w < 1) return 1;
    int cols = (width + gap) / (cell_w + gap);
    if (cols < 1) cols = 1;
    return cols;
}

typedef struct {
    char *text;
    char *display;
    char *name;
} SymEntry;

static struct {
    gboolean inited;
    GtkWidget *page;
    GtkWidget *banner;
    GtkWidget *title;
    GtkWidget *hint;
    GtkWidget *grid;
    ttime_symbols_model *model;
    SymEntry *entries;
    int n_entries;
    int selected;
    int cols;        /* how many tiles fit on the current line */
    TTimeHost *host; /* strong ref while open */
    int caret_x;
    int caret_y;
    char *queued_insert;    /* handed to the engine on next focus_in */
    TTimeHost *queued_host; /* the field the queued text belongs to */
} g;

static int column_count(void) { return g.cols > 0 ? g.cols : columns_for_width(480); }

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

static void clear_host_ref(void) {
    if (g.host) {
        ttime_host_unref(g.host);
        g.host = NULL;
    }
}

static void rebuild_grid(void);

static void queue_insert(const char *utf8) {
    if (!utf8 || !utf8[0]) return;
    g_free(g.queued_insert);
    g.queued_insert = g_strdup(utf8);
    /* Remember which field the panel was opened from: only that one gets the text. */
    if (g.queued_host) {
        ttime_host_unref(g.queued_host);
        g.queued_host = NULL;
    }
    if (g.host) {
        ttime_host_ref(g.host);
        g.queued_host = g.host;
    }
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
    /* The title is in the interface language; "category" is the stable name to filter by. */
    if (json_object_has_member(obj, "categoryTitle") &&
        !json_object_get_null_member(obj, "categoryTitle"))
        cat = json_object_get_string_member(obj, "categoryTitle");
    char *title = ttime_trf("symbols.category", "name",
                            cat && cat[0] ? cat : ttime_tr("symbols.category.all"), NULL);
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
    case GDK_KEY_Left:
        ttime_symbols_model_move(g.model, -1);
        reload_state();
        return TRUE;
    case GDK_KEY_Right:
        ttime_symbols_model_move(g.model, 1);
        reload_state();
        return TRUE;
    case GDK_KEY_Up:
        ttime_symbols_model_move(g.model, -column_count());
        reload_state();
        return TRUE;
    case GDK_KEY_Down:
        ttime_symbols_model_move(g.model, column_count());
        reload_state();
        return TRUE;
    /* Tab moves to the next tab of the window; Page Down/Up go through the categories. */
    case GDK_KEY_Page_Down:
    case GDK_KEY_Page_Up:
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

static gboolean page_key(guint keyval, guint keycode, GdkModifierType state) {
    (void)keycode;
    (void)state;
    return nav_key(keyval);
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

    const int cols = column_count();
    int cell_w = 0, cell_h = 0;
    cell_size(&cell_w, &cell_h);
    for (int i = 0; i < g.n_entries; i++) {
        const int row = i / cols;
        const int col = i % cols;
        const char *label =
            (g.entries[i].display && g.entries[i].display[0]) ? g.entries[i].display : "·";
        GtkWidget *btn = gtk_button_new_with_label(label);
        gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
        gtk_widget_add_css_class(btn, "ttime-cell");
        if (i == g.selected) gtk_widget_add_css_class(btn, "on");
        gtk_widget_set_size_request(btn, cell_w, cell_h);
        /* Keep focus on the window so Enter is handled by nav_key, not as
         * “activate focused button” (which often fired the × close control). */
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_set_focus_on_click(btn, FALSE);
        if (g.entries[i].name && g.entries[i].name[0])
            gtk_widget_set_tooltip_text(btn, g.entries[i].name);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_cell_clicked), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(g.grid), btn, col, row, 1, 1);
    }
}

static void place_banner(void) {
    if (!g.page) return;
    if (g.banner) {
        gtk_box_remove(GTK_BOX(g.page), g.banner);
        g.banner = NULL;
    }
    const gboolean brutal = panel_theme_brutal();
    /* Full width of the page. Height follows the picture, so it is not stretched. */
    const gboolean greentea = panel_theme_greentea();
    g.banner = panel_theme_banner_flex(panel_theme_vessel()   ? "symbols-vessel.png"
                                       : greentea             ? "symbols-greentea.png"
                                       : panel_theme_killme() ? "symbols-killme.png"
                                       : brutal               ? "symbols-brutal.png"
                                                              : "symbols-art.png",
                                       !brutal);
    if (!g.banner) return;
    /* Sit under the category title, above the grid. */
    if (g.title)
        gtk_box_insert_child_after(GTK_BOX(g.page), g.banner, g.title);
    else
        gtk_box_prepend(GTK_BOX(g.page), g.banner);
}

static void reflow_symbols(void) {
    const int width = panel_theme_content_width(g.page);
    const int cols = width > 2 ? columns_for_width(width) : columns_for_width(480);
    if (cols == g.cols && g.grid && gtk_widget_get_first_child(g.grid)) return;
    g.cols = cols;
    rebuild_grid();
}

/* GTK does not tell us when a widget's width changes, so look once per frame
 * while the palette is on screen. Counting columns is cheap; the grid is only
 * rebuilt when the number of columns actually changes. */
static gboolean watch_page_width(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
    (void)widget;
    (void)clock;
    (void)user_data;
    if (panel_theme_content_width(g.page) > 2) reflow_symbols();
    return G_SOURCE_CONTINUE;
}

void symbols_panel_restyle(void) {
    if (!g.inited) return;
    place_banner();
    gtk_grid_set_row_spacing(GTK_GRID(g.grid),
                             panel_theme_brutal() ? 2 : (panel_theme_greentea() ? 3 : 6));
    gtk_grid_set_column_spacing(GTK_GRID(g.grid), cell_gap());
    g.cols = 0;
    reflow_symbols();
}

static void page_hidden(void) { clear_host_ref(); }

void symbols_panel_ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    g.model = ttime_symbols_model_new();

    g.page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(g.page, "ttime-sheet");

    char *first_title =
        ttime_trf("symbols.category", "name", ttime_tr("symbols.category.all"), NULL);
    g.title = gtk_label_new(first_title);
    g_free(first_title);
    gtk_widget_add_css_class(g.title, "ttime-section");
    gtk_widget_set_halign(g.title, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(g.page), g.title);

    g.grid = gtk_grid_new();
    gtk_widget_set_halign(g.grid, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(g.page), g.grid);
    gtk_widget_set_hexpand(g.page, TRUE);
    gtk_widget_set_halign(g.page, GTK_ALIGN_FILL);
    gtk_widget_add_tick_callback(g.page, watch_page_width, NULL, NULL);

    g.hint = gtk_label_new(ttime_tr("symbols.hint.linux"));
    gtk_widget_add_css_class(g.hint, "ttime-hint");
    gtk_widget_set_halign(g.hint, GTK_ALIGN_START);
    gtk_widget_set_hexpand(g.hint, TRUE);
    gtk_label_set_wrap(GTK_LABEL(g.hint), TRUE);
    gtk_box_append(GTK_BOX(g.page), g.hint);

    /* Fill the table now: the window takes its width from its widest tab. */
    reload_state();
    symbols_panel_restyle();
    navigator_add_page(NAV_SYMBOLS, g.page, page_key, page_hidden);
}

bool symbols_panel_is_visible(void) { return navigator_is_showing(NAV_SYMBOLS); }

void symbols_panel_hide(void) {
    if (symbols_panel_is_visible()) navigator_hide();
    clear_host_ref();
}

char *symbols_panel_take_queued_insert(TTimeHost *host) {
    char *s = g.queued_insert;
    const gboolean same_field = g.queued_host && g.queued_host == host;
    g.queued_insert = NULL;
    if (g.queued_host) {
        ttime_host_unref(g.queued_host);
        g.queued_host = NULL;
    }
    if (!same_field) {
        /* Focus went somewhere else first: drop the text rather than type it there. */
        g_free(s);
        return NULL;
    }
    return s;
}

char *symbols_panel_take_queued_any(TTimeHost **out_host) {
    if (out_host) *out_host = NULL;
    if (!g.queued_insert || !g.queued_host) {
        g_clear_pointer(&g.queued_insert, g_free);
        if (g.queued_host) {
            ttime_host_unref(g.queued_host);
            g.queued_host = NULL;
        }
        return NULL;
    }
    char *s = g.queued_insert;
    g.queued_insert = NULL;
    if (out_host)
        *out_host = g.queued_host;
    else
        ttime_host_unref(g.queued_host);
    g.queued_host = NULL;
    return s;
}

void symbols_panel_drop_queued_for(TTimeHost *host) {
    if (!host || g.queued_host != host) return;
    g_clear_pointer(&g.queued_insert, g_free);
    ttime_host_unref(g.queued_host);
    g.queued_host = NULL;
}

static void show_near(TTimeHost *host, int caret_x, int caret_y) {
    symbols_panel_ensure();
    clear_host_ref();
    if (host) {
        ttime_host_ref(host);
        g.host = host;
    }
    g.caret_x = caret_x;
    g.caret_y = caret_y;
    (void)g.caret_x;
    (void)g.caret_y;

    ttime_symbols_model_clear_query(g.model);
    ttime_symbols_model_set_category(g.model, NULL);
    ttime_symbols_model_select(g.model, 0);
    ttime_symbols_model_set_hint(g.model, ttime_tr("symbols.hint.linux"));
    reload_state();
    navigator_show(NAV_SYMBOLS, host);
}

void symbols_panel_toggle(TTimeHost *host, int caret_x, int caret_y) {
    if (symbols_panel_is_visible())
        symbols_panel_hide();
    else
        show_near(host, caret_x, caret_y);
}
