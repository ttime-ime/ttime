#include "stacker_panel.h"

#include "navigator.h"
#include "panel_theme.h"
#include "prefs.h"
#include "ttime.h"

#include <string.h>

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>

typedef struct {
    char *key;
    char *example;
    gboolean subjoined_only;
} AlphaKey;

static struct {
    gboolean inited;
    GtkWidget *page;
    GtkWidget *top_row;   /* art | compose, like macOS */
    GtkWidget *compose;   /* preview + actions + hint */
    GtkWidget *banner;
    GtkWidget *preview;
    GtkWidget *hint;
    GtkWidget *cons_label;
    GtkWidget *vowel_label;
    GtkWidget *mark_label;
    GtkWidget *cons_grid;
    GtkWidget *vowel_box;
    GtkWidget *mark_box;
    ttime_stacker *stacker;
    AlphaKey *consonants;
    int n_consonants;
    AlphaKey *vowels;
    int n_vowels;
    AlphaKey *marks;
    int n_marks;
    IBusEngine *engine;
    char *queued_insert;
    IBusEngine *queued_engine; /* the field the queued text belongs to */
    char *built_text;          /* last result.text when kind==built */
    char *typed;
} g;

static void clear_engine_ref(void) {
    if (g.engine) {
        g_object_unref(g.engine);
        g.engine = NULL;
    }
}

static AlphaKey *parse_alpha_array(JsonArray *arr, int *out_n, gboolean subjoined_only) {
    const guint n = arr ? json_array_get_length(arr) : 0;
    AlphaKey *a = g_new0(AlphaKey, n);
    for (guint i = 0; i < n; i++) {
        JsonObject *o = json_array_get_object_element(arr, i);
        a[i].key = g_strdup(json_object_get_string_member_with_default(o, "key", ""));
        a[i].example = g_strdup(json_object_get_string_member_with_default(o, "example", a[i].key));
        a[i].subjoined_only = subjoined_only;
    }
    *out_n = (int)n;
    return a;
}

static void load_alphabet(void) {
    char *json = ttime_stack_alphabet_json();
    if (!json) return;
    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        ttime_string_free(json);
        g_object_unref(parser);
        return;
    }
    ttime_string_free(json);
    JsonObject *obj = json_node_get_object(json_parser_get_root(parser));

    int n_c = 0, n_s = 0;
    AlphaKey *c = parse_alpha_array(json_object_get_array_member(obj, "consonants"), &n_c, FALSE);
    AlphaKey *s = parse_alpha_array(json_object_get_array_member(obj, "subjoinedOnly"), &n_s, TRUE);
    g.consonants = g_new0(AlphaKey, n_c + n_s);
    memcpy(g.consonants, c, sizeof(AlphaKey) * (size_t)n_c);
    memcpy(g.consonants + n_c, s, sizeof(AlphaKey) * (size_t)n_s);
    g.n_consonants = n_c + n_s;
    g_free(c);
    g_free(s);

    g.vowels = parse_alpha_array(json_object_get_array_member(obj, "vowels"), &g.n_vowels, FALSE);
    g.marks = parse_alpha_array(json_object_get_array_member(obj, "marks"), &g.n_marks, FALSE);
    g_object_unref(parser);
}

static void queue_insert(const char *utf8) {
    if (!utf8 || !utf8[0]) return;
    g_free(g.queued_insert);
    g.queued_insert = g_strdup(utf8);
    /* Remember which field the panel was opened from: only that one gets the text. */
    g_clear_object(&g.queued_engine);
    if (g.engine) g.queued_engine = g_object_ref(g.engine);
    stacker_panel_hide();
}

static void try_consume(void) {
    if (!g.stacker) return;
    if (!g.built_text || !g.built_text[0]) return;
    char *text = ttime_stacker_consume(g.stacker);
    if (text && text[0]) {
        queue_insert(text);
    }
    ttime_string_free(text);
}

static void clear_box_children(GtkWidget *box) {
    GtkWidget *child = gtk_widget_get_first_child(box);
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        if (GTK_IS_GRID(box))
            gtk_grid_remove(GTK_GRID(box), child);
        else
            gtk_box_remove(GTK_BOX(box), child);
        child = next;
    }
}

static void on_cons_clicked(GtkButton *btn, gpointer user_data);
static void on_vowel_clicked(GtkButton *btn, gpointer user_data);
static void on_mark_clicked(GtkButton *btn, gpointer user_data);
static void reload_ui(void);

static int layer_count_from_state(JsonObject *obj) {
    JsonArray *layers = json_object_get_array_member(obj, "layers");
    return layers ? (int)json_array_get_length(layers) : 0;
}

static void reload_ui(void) {
    if (!g.stacker) return;
    char *json = ttime_stacker_state_json(g.stacker);
    if (!json) return;

    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        ttime_string_free(json);
        g_object_unref(parser);
        return;
    }
    ttime_string_free(json);

    JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
    const char *hint = json_object_get_string_member_with_default(obj, "hint", "");
    if (g.hint) gtk_label_set_text(GTK_LABEL(g.hint), hint && hint[0] ? hint : " ");

    g_free(g.typed);
    g.typed = g_strdup(json_object_get_string_member_with_default(obj, "typed", ""));

    g_free(g.built_text);
    g.built_text = NULL;
    if (json_object_has_member(obj, "result") && g.preview) {
        JsonObject *res = json_object_get_object_member(obj, "result");
        const char *kind = json_object_get_string_member_with_default(res, "kind", "");
        if (g_strcmp0(kind, "built") == 0) {
            g.built_text = g_strdup(json_object_get_string_member_with_default(res, "text", ""));
            const char *shortest = json_object_get_string_member_with_default(res, "shortest", "");
            char *line = g_strdup_printf("%s   (%s)", g.built_text ? g.built_text : "", shortest);
            gtk_label_set_text(GTK_LABEL(g.preview), line);
            g_free(line);
        } else if (g_strcmp0(kind, "failed") == 0) {
            gtk_label_set_text(GTK_LABEL(g.preview), json_object_get_string_member_with_default(
                                                         res, "error", "(invalid)"));
        } else {
            gtk_label_set_text(GTK_LABEL(g.preview), "—");
        }
    }

    const int layers = layer_count_from_state(obj);
    const gboolean typing = g.typed && g.typed[0];

    /* Rebuild consonant grid with enabled state */
    clear_box_children(g.cons_grid);
    const int cols = 10;
    const int cell_w = panel_theme_brutal() ? 40 : 42;
    const int cell_h = panel_theme_brutal() ? 36 : 38;
    for (int i = 0; i < g.n_consonants; i++) {
        const AlphaKey *ak = &g.consonants[i];
        GtkWidget *btn = gtk_button_new_with_label(ak->example);
        gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
        gtk_widget_add_css_class(btn, "ttime-cell");
        gtk_widget_set_size_request(btn, cell_w, cell_h);
        gtk_widget_set_tooltip_text(btn, ak->key);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_set_focus_on_click(btn, FALSE);
        gboolean ok = TRUE;
        if (ak->subjoined_only && layers == 0) ok = FALSE;
        if (typing && !ttime_stacker_matches(g.stacker, ak->key)) ok = FALSE;
        gtk_widget_set_sensitive(btn, ok);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_cons_clicked), GINT_TO_POINTER(i));
        gtk_grid_attach(GTK_GRID(g.cons_grid), btn, i % cols, i / cols, 1, 1);
    }

    clear_box_children(g.vowel_box);
    for (int i = 0; i < g.n_vowels; i++) {
        GtkWidget *btn = gtk_button_new_with_label(g.vowels[i].example);
        gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
        gtk_widget_add_css_class(btn, "ttime-cell");
        gtk_widget_set_size_request(btn, cell_w, cell_h);
        gtk_widget_set_tooltip_text(btn, g.vowels[i].key);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_set_focus_on_click(btn, FALSE);
        gtk_widget_set_sensitive(btn, layers > 0 && !typing);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_vowel_clicked), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(g.vowel_box), btn);
    }

    clear_box_children(g.mark_box);
    for (int i = 0; i < g.n_marks; i++) {
        GtkWidget *btn = gtk_button_new_with_label(g.marks[i].example);
        gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
        gtk_widget_add_css_class(btn, "ttime-cell");
        gtk_widget_set_size_request(btn, cell_w, cell_h);
        gtk_widget_set_tooltip_text(btn, g.marks[i].key);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_set_focus_on_click(btn, FALSE);
        gtk_widget_set_sensitive(btn, layers > 0 && !typing);
        g_signal_connect(btn, "clicked", G_CALLBACK(on_mark_clicked), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(g.mark_box), btn);
    }

    g_object_unref(parser);
}

static void on_cons_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    const int i = GPOINTER_TO_INT(user_data);
    if (i < 0 || i >= g.n_consonants || !g.stacker) return;
    ttime_stacker_add_layer(g.stacker, g.consonants[i].key);
    reload_ui();
}

static void on_vowel_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    const int i = GPOINTER_TO_INT(user_data);
    if (i < 0 || i >= g.n_vowels || !g.stacker) return;
    ttime_stacker_set_vowel(g.stacker, g.vowels[i].key);
    reload_ui();
}

static void on_mark_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    const int i = GPOINTER_TO_INT(user_data);
    if (i < 0 || i >= g.n_marks || !g.stacker) return;
    ttime_stacker_toggle_mark(g.stacker, g.marks[i].key);
    reload_ui();
}

static void on_insert_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    try_consume();
}

static void on_clear_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.stacker) return;
    ttime_stacker_clear(g.stacker);
    ttime_stacker_set_hint(g.stacker, "Build a stack, then Enter or Insert.");
    reload_ui();
}

static gboolean nav_key(guint keyval, GdkModifierType state) {
    if (!g.stacker) return FALSE;
    if (keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter) keyval = GDK_KEY_Return;

    if (keyval == GDK_KEY_Return) {
        if (g.typed && g.typed[0]) {
            ttime_stacker_confirm_typed(g.stacker);
            reload_ui();
            return TRUE;
        }
        try_consume();
        return TRUE;
    }
    if (keyval == GDK_KEY_BackSpace) {
        ttime_stacker_backspace(g.stacker);
        reload_ui();
        return TRUE;
    }

    /* Type-ahead: printable ASCII without Alt/Ctrl. */
    if (!(state & (GDK_ALT_MASK | GDK_CONTROL_MASK | GDK_SUPER_MASK)) && keyval >= 0x20 &&
        keyval <= 0x7e) {
        char buf[2] = {(char)keyval, 0};
        ttime_stacker_type(g.stacker, buf);
        reload_ui();
        return TRUE;
    }
    return FALSE;
}

static void page_hidden(void) { clear_engine_ref(); }

static void place_banner(void) {
    if (!g.top_row) return;
    if (g.banner) {
        gtk_box_remove(GTK_BOX(g.top_row), g.banner);
        g.banner = NULL;
    }
    const gboolean brutal = panel_theme_brutal();
    /* macOS 50:50 composition: art left of the stack result (not above it). */
    const int art_w = brutal ? 232 : 247;
    const int art_h = brutal ? 174 : 224;
    g.banner = panel_theme_banner(brutal ? "stacker-art-brutal.png" : "stacker-art.png", art_w,
                                  art_h, !brutal);
    if (!g.banner) return;
    gtk_widget_set_valign(g.banner, GTK_ALIGN_START);
    gtk_box_prepend(GTK_BOX(g.top_row), g.banner);
}

static GtkWidget *section_label(const char *plain) {
    GtkWidget *label = gtk_label_new(plain);
    gtk_widget_add_css_class(label, "ttime-section");
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    return label;
}

static void retitle_sections(void) {
    const gboolean brutal = panel_theme_brutal();
    if (g.cons_label)
        gtk_label_set_text(GTK_LABEL(g.cons_label), brutal ? "CONSONANTS" : "Consonants");
    if (g.vowel_label)
        gtk_label_set_text(GTK_LABEL(g.vowel_label), brutal ? "VOWELS" : "Vowels");
    if (g.mark_label) gtk_label_set_text(GTK_LABEL(g.mark_label), brutal ? "MARKS" : "Marks");
}

void stacker_panel_restyle(void) {
    if (!g.inited) return;
    place_banner();
    retitle_sections();
    const int gap = panel_theme_brutal() ? 2 : 4;
    gtk_grid_set_row_spacing(GTK_GRID(g.cons_grid), gap);
    gtk_grid_set_column_spacing(GTK_GRID(g.cons_grid), gap);
    gtk_box_set_spacing(GTK_BOX(g.vowel_box), gap);
    gtk_box_set_spacing(GTK_BOX(g.mark_box), gap);
    reload_ui();
}

void stacker_panel_ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    load_alphabet();
    g.stacker = ttime_stacker_new(ttime_prefs_precomposed());

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(outer, "ttime-sheet");
    g.page = outer;

    /* Top: illustration | stack result (macOS compact / compose layout). */
    g.top_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_halign(g.top_row, GTK_ALIGN_FILL);
    gtk_box_append(GTK_BOX(outer), g.top_row);

    g.compose = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_hexpand(g.compose, TRUE);
    gtk_widget_set_halign(g.compose, GTK_ALIGN_FILL);
    gtk_widget_set_valign(g.compose, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(g.top_row), g.compose);

    g.preview = gtk_label_new("—");
    gtk_widget_add_css_class(g.preview, "ttime-preview");
    gtk_widget_set_halign(g.preview, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(g.preview, TRUE);
    gtk_box_append(GTK_BOX(g.compose), g.preview);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(actions, GTK_ALIGN_CENTER);
    GtkWidget *ins = gtk_button_new_with_label("Insert");
    gtk_button_set_has_frame(GTK_BUTTON(ins), FALSE);
    gtk_widget_add_css_class(ins, "ttime-go");
    gtk_widget_set_can_focus(ins, FALSE);
    g_signal_connect(ins, "clicked", G_CALLBACK(on_insert_clicked), NULL);
    GtkWidget *clr = gtk_button_new_with_label("Clear");
    gtk_button_set_has_frame(GTK_BUTTON(clr), FALSE);
    gtk_widget_add_css_class(clr, "ttime-action");
    gtk_widget_set_can_focus(clr, FALSE);
    g_signal_connect(clr, "clicked", G_CALLBACK(on_clear_clicked), NULL);
    gtk_box_append(GTK_BOX(actions), ins);
    gtk_box_append(GTK_BOX(actions), clr);
    gtk_box_append(GTK_BOX(g.compose), actions);

    g.hint = gtk_label_new("");
    gtk_widget_add_css_class(g.hint, "ttime-hint");
    gtk_label_set_wrap(GTK_LABEL(g.hint), TRUE);
    gtk_widget_set_halign(g.hint, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(g.compose), g.hint);

    g.cons_label = section_label("Consonants");
    gtk_box_append(GTK_BOX(outer), g.cons_label);
    g.cons_grid = gtk_grid_new();
    gtk_box_append(GTK_BOX(outer), g.cons_grid);

    g.vowel_label = section_label("Vowels");
    gtk_box_append(GTK_BOX(outer), g.vowel_label);
    g.vowel_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_append(GTK_BOX(outer), g.vowel_box);

    g.mark_label = section_label("Marks");
    gtk_box_append(GTK_BOX(outer), g.mark_label);
    g.mark_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_box_append(GTK_BOX(outer), g.mark_box);

    /* Fill the letters now: the window takes its width from its widest tab. */
    stacker_panel_restyle();
    navigator_add_page(NAV_STACKER, g.page, nav_key, page_hidden);
}

bool stacker_panel_is_visible(void) { return navigator_is_showing(NAV_STACKER); }

void stacker_panel_hide(void) {
    if (stacker_panel_is_visible()) navigator_hide();
    clear_engine_ref();
}

char *stacker_panel_take_queued_insert(IBusEngine *engine) {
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
    (void)caret_x;
    (void)caret_y;
    stacker_panel_ensure();

    clear_engine_ref();
    g.engine = g_object_ref(engine);

    ttime_stacker_set_precomposed(g.stacker, ttime_prefs_precomposed());
    ttime_stacker_clear(g.stacker);
    ttime_stacker_set_hint(
        g.stacker, "Click letters or type EWTS. Enter inserts · Tab: next tab · Esc closes.");
    reload_ui();
    navigator_show(NAV_STACKER, engine);
}

void stacker_panel_toggle(IBusEngine *engine, int caret_x, int caret_y) {
    if (stacker_panel_is_visible())
        stacker_panel_hide();
    else
        show_near(engine, caret_x, caret_y);
}
