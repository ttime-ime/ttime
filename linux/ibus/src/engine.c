#include "engine.h"

#include "composer_host.h"
#include "lexicon_host.h"
#include "mode_toolbar.h"
#include "stacker_panel.h"
#include "symbols_panel.h"

#include <string.h>

#include <json-glib/json-glib.h>

typedef enum {
    LOOKUP_NONE = 0,
    LOOKUP_ACCENT,
    LOOKUP_SUGGESTION,
} LookupKind;

struct _TTimeEngine {
    IBusEngine parent;
    ComposerHost host;
    gboolean composing;
    /* Last caret from set_cursor_location (used by Symbols / Stacker only). */
    gint caret_x;
    gint caret_y;
    gint caret_h;
    LookupKind lookup_kind;
};

struct _TTimeEngineClass {
    IBusEngineClass parent;
};

G_DEFINE_TYPE(TTimeEngine, ttime_engine, IBUS_TYPE_ENGINE)

static void refresh_lookup(IBusEngine *engine, TTimeEngine *self);

static void commit_utf8(IBusEngine *engine, const char *utf8) {
    if (!utf8 || !utf8[0]) return;
    IBusText *text = ibus_text_new_from_string(utf8);
    ibus_engine_commit_text(engine, text);
}

static void clear_preedit(IBusEngine *engine, TTimeEngine *self) {
    IBusText *empty = ibus_text_new_from_string("");
    ibus_engine_update_preedit_text(engine, empty, 0, FALSE);
    self->composing = FALSE;
}

static void set_preedit(IBusEngine *engine, TTimeEngine *self, const char *utf8) {
    if (!utf8 || !utf8[0]) {
        clear_preedit(engine, self);
        return;
    }
    IBusText *text = ibus_text_new_from_string(utf8);
    const guint len = g_utf8_strlen(utf8, -1);
    ibus_text_append_attribute(text, IBUS_ATTR_TYPE_UNDERLINE, IBUS_ATTR_UNDERLINE_SINGLE, 0, len);
    ibus_engine_update_preedit_text(engine, text, len, TRUE);
    self->composing = TRUE;
}

static void apply_outcome(IBusEngine *engine, TTimeEngine *self, const ttime_outcome *out) {
    if (!out) return;

    if (out->insert && out->insert[0]) {
        clear_preedit(engine, self);
        /* Sanskrit accept / accent-with-suggester: replace the typed buffer. */
        if (out->replacing && out->replacing[0]) {
            const gint n = (gint)g_utf8_strlen(out->replacing, -1);
            if (n > 0) ibus_engine_delete_surrounding_text(engine, -n, n);
        }
        commit_utf8(engine, out->insert);
    }

    if (out->marked && out->marked[0]) {
        set_preedit(engine, self, out->marked);
    } else if (out->handled || (out->insert && out->insert[0])) {
        if (self->composing) clear_preedit(engine, self);
    }
}

static void commit_pending(IBusEngine *engine, TTimeEngine *self) {
    char *pending = composer_host_commit_all(&self->host);
    clear_preedit(engine, self);
    if (pending) {
        commit_utf8(engine, pending);
        ttime_string_free(pending);
    }
}

static void hide_lookup(IBusEngine *engine, TTimeEngine *self) {
    self->lookup_kind = LOOKUP_NONE;
    ibus_engine_hide_lookup_table(engine);
}

static void show_lookup_from_strings(IBusEngine *engine, TTimeEngine *self, LookupKind kind,
                                     char **items, int n_items, int selected, gboolean sel_valid,
                                     IBusOrientation orientation) {
    if (n_items <= 0) {
        hide_lookup(engine, self);
        return;
    }
    const guint page = (guint)(n_items > 9 ? 9 : n_items);
    IBusLookupTable *table = ibus_lookup_table_new(page, 0, TRUE, TRUE);
    ibus_lookup_table_set_orientation(table, orientation);
    for (int i = 0; i < n_items; i++) {
        IBusText *t = ibus_text_new_from_string(items[i] ? items[i] : "");
        ibus_lookup_table_append_candidate(table, t);
    }
    if (sel_valid && selected >= 0 && selected < n_items) {
        ibus_lookup_table_set_cursor_pos(table, (guint)selected);
        ibus_lookup_table_set_cursor_visible(table, TRUE);
    } else {
        ibus_lookup_table_set_cursor_pos(table, 0);
        /* Accents open with no highlight until arrows / Tab move onto one. */
        ibus_lookup_table_set_cursor_visible(table, kind != LOOKUP_ACCENT);
    }
    self->lookup_kind = kind;
    ibus_engine_update_lookup_table(engine, table, TRUE);
}

static gboolean parse_string_array(JsonObject *obj, const char *key, char ***out_items,
                                   int *out_n) {
    *out_items = NULL;
    *out_n = 0;
    if (!json_object_has_member(obj, key)) return FALSE;
    JsonArray *arr = json_object_get_array_member(obj, key);
    if (!arr) return FALSE;
    const guint n = json_array_get_length(arr);
    if (n == 0) return FALSE;
    char **items = g_new0(char *, n);
    for (guint i = 0; i < n; i++)
        items[i] = g_strdup(json_array_get_string_element(arr, i));
    *out_items = items;
    *out_n = (int)n;
    return TRUE;
}

static void free_string_array(char **items, int n) {
    if (!items) return;
    for (int i = 0; i < n; i++) g_free(items[i]);
    g_free(items);
}

static void refresh_lookup(IBusEngine *engine, TTimeEngine *self) {
    if (symbols_panel_is_visible() || stacker_panel_is_visible()) {
        hide_lookup(engine, self);
        return;
    }

    char *accent = composer_host_accent_json(&self->host);
    if (accent) {
        JsonParser *parser = json_parser_new();
        char **items = NULL;
        int n = 0;
        int selected = -1;
        gboolean sel_valid = FALSE;
        if (json_parser_load_from_data(parser, accent, -1, NULL)) {
            JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
            if (parse_string_array(obj, "options", &items, &n)) {
                if (json_object_has_member(obj, "selected") &&
                    !json_object_get_null_member(obj, "selected")) {
                    selected = (int)json_object_get_int_member(obj, "selected");
                    sel_valid = TRUE;
                }
            }
        }
        g_object_unref(parser);
        ttime_string_free(accent);
        show_lookup_from_strings(engine, self, LOOKUP_ACCENT, items, n, selected, sel_valid,
                                 IBUS_ORIENTATION_HORIZONTAL);
        free_string_array(items, n);
        return;
    }

    char *sug = composer_host_suggestion_json(&self->host);
    if (!sug) {
        hide_lookup(engine, self);
        return;
    }
    JsonParser *parser = json_parser_new();
    char **items = NULL;
    int n = 0;
    int selected = 0;
    gboolean sel_valid = TRUE;
    if (json_parser_load_from_data(parser, sug, -1, NULL)) {
        JsonObject *obj = json_node_get_object(json_parser_get_root(parser));
        if (parse_string_array(obj, "words", &items, &n)) {
            selected = (int)json_object_get_int_member_with_default(obj, "selected", 0);
            if (selected < 0 || selected >= n) selected = 0;
        }
    }
    g_object_unref(parser);
    ttime_string_free(sug);
    show_lookup_from_strings(engine, self, LOOKUP_SUGGESTION, items, n, selected, sel_valid,
                             IBUS_ORIENTATION_VERTICAL);
    free_string_array(items, n);
}

static void toggle_symbols(IBusEngine *engine, TTimeEngine *self) {
    hide_lookup(engine, self);
    if (!symbols_panel_is_visible()) commit_pending(engine, self);
    symbols_panel_toggle(engine, self->caret_x, self->caret_y);
}

static void toggle_stacker(IBusEngine *engine, TTimeEngine *self) {
    hide_lookup(engine, self);
    if (!stacker_panel_is_visible()) commit_pending(engine, self);
    stacker_panel_toggle(engine, self->caret_x, self->caret_y);
}

/* Called from mode_toolbar.c (extern). */
void ttime_engine_toolbar_set_latin(IBusEngine *engine, bool latin) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    ttime_outcome out = composer_host_set_latin(&self->host, latin);
    apply_outcome(engine, self, &out);
    ttime_outcome_free(&out);
    mode_toolbar_set_latin(composer_host_is_latin(&self->host));
    refresh_lookup(engine, self);
}

void ttime_engine_toolbar_open_symbols(IBusEngine *engine) {
    toggle_symbols(engine, TTIME_ENGINE(engine));
}

void ttime_engine_toolbar_open_stacker(IBusEngine *engine) {
    toggle_stacker(engine, TTIME_ENGINE(engine));
}

/* Alt+Shift+` — same chord as Windows/macOS Stacker (no Ctrl). */
static gboolean is_stacker_shortcut(guint keyval, guint modifiers) {
    if (modifiers & IBUS_RELEASE_MASK) return FALSE;
    if (keyval != IBUS_KEY_grave) return FALSE;
    if (!(modifiers & IBUS_MOD1_MASK) || !(modifiers & IBUS_SHIFT_MASK)) return FALSE;
    if (modifiers & (IBUS_CONTROL_MASK | IBUS_SUPER_MASK | IBUS_META_MASK)) return FALSE;
    return TRUE;
}

static gboolean ttime_engine_process_key_event(IBusEngine *engine, guint keyval, guint keycode,
                                               guint modifiers) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    (void)keycode;

    if (is_stacker_shortcut(keyval, modifiers)) {
        toggle_stacker(engine, self);
        return TRUE;
    }

    if (symbols_panel_is_visible() && symbols_panel_handle_key(keyval, modifiers)) {
        return TRUE;
    }
    if (stacker_panel_is_visible() && stacker_panel_handle_key(keyval, modifiers)) {
        return TRUE;
    }

    ttime_outcome out = {0};
    const bool handled = composer_host_handle_key(&self->host, keyval, modifiers, &out);

    const bool has_insert = out.insert && out.insert[0];
    const bool has_marked = out.marked && out.marked[0];
    if (handled || has_insert || has_marked || (out.handled && self->composing)) {
        apply_outcome(engine, self, &out);
    }
    ttime_outcome_free(&out);

    if (composer_host_take_symbols_toggle(&self->host)) {
        toggle_symbols(engine, self);
    }

    /* Left-Shift taps (and any other mode change) update the strip highlight. */
    mode_toolbar_set_latin(composer_host_is_latin(&self->host));
    refresh_lookup(engine, self);

    return handled ? TRUE : FALSE;
}

static void feed_nav_key(IBusEngine *engine, TTimeEngine *self, guint keyval) {
    ttime_outcome out = {0};
    composer_host_handle_key(&self->host, keyval, 0, &out);
    apply_outcome(engine, self, &out);
    ttime_outcome_free(&out);
    refresh_lookup(engine, self);
}

static void ttime_engine_candidate_clicked(IBusEngine *engine, guint index, guint button,
                                           guint state) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    (void)button;
    (void)state;
    ttime_outcome out = {0};
    if (self->lookup_kind == LOOKUP_ACCENT) {
        out = composer_host_choose_accent(&self->host, (int)index);
    } else if (self->lookup_kind == LOOKUP_SUGGESTION) {
        out = composer_host_choose_suggestion(&self->host, (int)index);
    } else {
        return;
    }
    apply_outcome(engine, self, &out);
    ttime_outcome_free(&out);
    refresh_lookup(engine, self);
}

static void ttime_engine_cursor_up(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    if (self->lookup_kind == LOOKUP_NONE) return;
    /* Accents: horizontal strip — left; suggestions: previous row. */
    const guint kv = self->lookup_kind == LOOKUP_ACCENT ? IBUS_KEY_Left : IBUS_KEY_Up;
    feed_nav_key(engine, self, kv);
}

static void ttime_engine_cursor_down(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    if (self->lookup_kind == LOOKUP_NONE) return;
    const guint kv = self->lookup_kind == LOOKUP_ACCENT ? IBUS_KEY_Right : IBUS_KEY_Down;
    feed_nav_key(engine, self, kv);
}

static void ttime_engine_page_up(IBusEngine *engine) {
    ttime_engine_cursor_up(engine);
}

static void ttime_engine_page_down(IBusEngine *engine) {
    ttime_engine_cursor_down(engine);
}

static void ttime_engine_set_cursor_location(IBusEngine *engine, gint x, gint y, gint w, gint h) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    (void)w;
    self->caret_x = x;
    self->caret_y = y;
    self->caret_h = h > 0 ? h : 20;
    /* Accents / suggestions use the native IBus panel, which follows the caret
     * via SetCursorLocationRelative (engines never see those coords on Wayland). */
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->set_cursor_location(engine, x, y, w, h);
}

static void flush_queued_inserts(IBusEngine *engine) {
    char *queued = symbols_panel_take_queued_insert();
    if (!queued) queued = stacker_panel_take_queued_insert();
    if (queued) {
        commit_utf8(engine, queued);
        g_free(queued);
    }
}

static void ttime_engine_focus_in(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    flush_queued_inserts(engine);
    composer_host_on_activate(&self->host);
    self->composing = FALSE;
    hide_lookup(engine, self);
    mode_toolbar_sync(engine, composer_host_is_latin(&self->host));
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->focus_in(engine);
}

static void ttime_engine_focus_out(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    hide_lookup(engine, self);
    commit_pending(engine, self);
    mode_toolbar_on_focus_out();
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->focus_out(engine);
}

static void ttime_engine_reset(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    hide_lookup(engine, self);
    commit_pending(engine, self);
    composer_host_reset(&self->host);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->reset(engine);
}

static void ttime_engine_disable(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    symbols_panel_hide();
    stacker_panel_hide();
    hide_lookup(engine, self);
    mode_toolbar_hide();
    commit_pending(engine, self);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->disable(engine);
}

static void ttime_engine_init(TTimeEngine *self) {
    lexicon_host_ensure_loading();
    composer_host_init(&self->host);
    self->composing = FALSE;
    self->caret_x = 0;
    self->caret_y = 0;
    self->caret_h = 20;
    self->lookup_kind = LOOKUP_NONE;
}

static void ttime_engine_finalize(GObject *object) {
    TTimeEngine *self = TTIME_ENGINE(object);
    composer_host_destroy(&self->host);
    G_OBJECT_CLASS(ttime_engine_parent_class)->finalize(object);
}

static void ttime_engine_class_init(TTimeEngineClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    IBusEngineClass *engine_class = IBUS_ENGINE_CLASS(klass);

    object_class->finalize = ttime_engine_finalize;
    engine_class->process_key_event = ttime_engine_process_key_event;
    engine_class->set_cursor_location = ttime_engine_set_cursor_location;
    engine_class->focus_in = ttime_engine_focus_in;
    engine_class->focus_out = ttime_engine_focus_out;
    engine_class->reset = ttime_engine_reset;
    engine_class->disable = ttime_engine_disable;
    engine_class->candidate_clicked = ttime_engine_candidate_clicked;
    engine_class->cursor_up = ttime_engine_cursor_up;
    engine_class->cursor_down = ttime_engine_cursor_down;
    engine_class->page_up = ttime_engine_page_up;
    engine_class->page_down = ttime_engine_page_down;
}
