#include "engine.h"

#include "composer_host.h"
#include "dictionary_panel.h"
#include "lexicon_host.h"
#include "mode_toolbar.h"
#include "prefs.h"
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
    /* Index of the first candidate on the page IBus shows: clicks count from it. */
    guint lookup_page_start;
    /* The input menu (GNOME top bar, IBus panel) holds every setting. */
    IBusPropList *props;
    IBusProperty *toggles[4]; /* one per kToggles entry */
    IBusProperty *start_tibetan;
    IBusProperty *start_latin;
};

/* On/off settings, in menu order. They live in ~/.config/t-time/ibus.ini (prefs.c);
 * debug_keys has no menu item: `ibus-engine-ttime --set debug_keys=1`. */
static const struct {
    const char *key;
    const char *label;
    bool (*get)(void);
    void (*set)(bool);
} kToggles[] = {
    {"ttime-toolbar", "Show Toolbar", ttime_prefs_show_toolbar, ttime_prefs_set_show_toolbar},
    {"ttime-precomposed", "Precomposed Letters", ttime_prefs_precomposed,
     ttime_prefs_set_precomposed},
    {"ttime-accents", "Accents on Long Press", ttime_prefs_accents, ttime_prefs_set_accents},
    {"ttime-sanskrit", "Sanskrit Suggestions", ttime_prefs_sanskrit, ttime_prefs_set_sanskrit},
};
enum { kToggleCount = G_N_ELEMENTS(kToggles) };

static const char kPropStart[] = "ttime-start";
static const char kPropStartTibetan[] = "ttime-start-tibetan";
static const char kPropStartLatin[] = "ttime-start-latin";

/* False when GTK could not open a display: typing still works, without the
 * toolbar and the Symbols / Stacker palettes. Set once by main.c. */
static gboolean ui_available = FALSE;

void ttime_engine_set_ui_available(gboolean available) { ui_available = available; }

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

enum { kPageSize = 9 };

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
    const guint page = (guint)(n_items > kPageSize ? kPageSize : n_items);
    IBusLookupTable *table = ibus_lookup_table_new(page, 0, TRUE, TRUE);
    ibus_lookup_table_set_orientation(table, orientation);
    for (int i = 0; i < n_items; i++) {
        IBusText *t = ibus_text_new_from_string(items[i] ? items[i] : "");
        ibus_lookup_table_append_candidate(table, t);
    }
    guint cursor = 0;
    if (sel_valid && selected >= 0 && selected < n_items) {
        cursor = (guint)selected;
        ibus_lookup_table_set_cursor_pos(table, cursor);
        ibus_lookup_table_set_cursor_visible(table, TRUE);
    } else {
        ibus_lookup_table_set_cursor_pos(table, 0);
        /* Accents open with no highlight until arrows / Tab move onto one. */
        ibus_lookup_table_set_cursor_visible(table, kind != LOOKUP_ACCENT);
    }
    /* IBus shows the page holding the cursor. */
    self->lookup_page_start = cursor - cursor % page;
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
    for (guint i = 0; i < n; i++) items[i] = g_strdup(json_array_get_string_element(arr, i));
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
    if (symbols_panel_is_visible() || stacker_panel_is_visible() || dictionary_panel_is_visible()) {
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
    if (!ui_available) return;
    hide_lookup(engine, self);
    if (!symbols_panel_is_visible()) commit_pending(engine, self);
    symbols_panel_toggle(engine, self->caret_x, self->caret_y);
}

static void toggle_stacker(IBusEngine *engine, TTimeEngine *self) {
    if (!ui_available) return;
    hide_lookup(engine, self);
    if (!stacker_panel_is_visible()) commit_pending(engine, self);
    stacker_panel_toggle(engine, self->caret_x, self->caret_y);
}

static gboolean can_replace(IBusEngine *engine);

/* Up to `n` characters of `text` (UTF-8) from character `from` to `to`, as a new string. */
static char *utf8_slice(const char *text, glong from, glong to) {
    const glong len = g_utf8_strlen(text, -1);
    from = CLAMP(from, 0, len);
    to = CLAMP(to, from, len);
    const char *a = g_utf8_offset_to_pointer(text, from);
    const char *b = g_utf8_offset_to_pointer(text, to);
    return g_strndup(a, (gsize)(b - a));
}

/* Opens the Dictionary on the word at the caret: the selection, or the text either
 * side of the caret (IBus surrounding text, when the application gives it). */
static void toggle_dictionary(IBusEngine *engine, TTimeEngine *self) {
    if (!ui_available) return;
    hide_lookup(engine, self);
    if (dictionary_panel_is_visible()) {
        dictionary_panel_hide();
        return;
    }
    commit_pending(engine, self);
    char *selection = NULL, *before = NULL, *after = NULL;
    if (can_replace(engine)) {
        IBusText *text = NULL;
        guint cursor = 0, anchor = 0;
        ibus_engine_get_surrounding_text(engine, &text, &cursor, &anchor);
        const char *t = text ? ibus_text_get_text(text) : NULL;
        if (t && t[0]) {
            const glong lo = MIN(cursor, anchor), hi = MAX(cursor, anchor);
            if (hi > lo) selection = utf8_slice(t, lo, hi);
            before = utf8_slice(t, lo - 40, lo);
            after = utf8_slice(t, hi, hi + 40);
        }
    }
    dictionary_panel_toggle(selection, before, after);
    g_free(selection);
    g_free(before);
    g_free(after);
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

void ttime_engine_toolbar_open_dictionary(IBusEngine *engine) {
    toggle_dictionary(engine, TTIME_ENGINE(engine));
}

static IBusPropState prop_state(bool on) { return on ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED; }

/* Menu items show the settings file; `update` also tells the panel (after registration). */
static void sync_props(IBusEngine *engine, TTimeEngine *self, gboolean update) {
    for (int i = 0; i < kToggleCount; i++) {
        ibus_property_set_state(self->toggles[i], prop_state(kToggles[i].get()));
        if (update) ibus_engine_update_property(engine, self->toggles[i]);
    }
    const bool latin = ttime_prefs_start_latin();
    ibus_property_set_state(self->start_tibetan, prop_state(!latin));
    ibus_property_set_state(self->start_latin, prop_state(latin));
    if (update) {
        ibus_engine_update_property(engine, self->start_tibetan);
        ibus_engine_update_property(engine, self->start_latin);
    }
}

static void ttime_engine_property_activate(IBusEngine *engine, const gchar *name, guint state) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    const bool on = state == PROP_STATE_CHECKED;
    bool toolbar = false;
    if (g_strcmp0(name, kPropStartTibetan) == 0 || g_strcmp0(name, kPropStartLatin) == 0) {
        if (!on) return; /* a radio item reports only the one chosen */
        ttime_prefs_set_start_latin(g_strcmp0(name, kPropStartLatin) == 0);
    } else {
        int i = 0;
        while (i < kToggleCount && g_strcmp0(name, kToggles[i].key) != 0) i++;
        if (i == kToggleCount) return;
        kToggles[i].set(on);
        toolbar = i == 0;
    }
    composer_host_reload_prefs(&self->host);
    if (toolbar && ui_available) mode_toolbar_sync(engine, composer_host_is_latin(&self->host));
    sync_props(engine, self, TRUE);
    refresh_lookup(engine, self);
}

/* Alt+Shift+` — same chord as Windows/macOS Stacker (no Ctrl). */
static gboolean is_stacker_shortcut(guint keyval, guint modifiers) {
    if (modifiers & IBUS_RELEASE_MASK) return FALSE;
    if (keyval != IBUS_KEY_grave) return FALSE;
    if (!(modifiers & IBUS_MOD1_MASK) || !(modifiers & IBUS_SHIFT_MASK)) return FALSE;
    if (modifiers & (IBUS_CONTROL_MASK | IBUS_SUPER_MASK | IBUS_META_MASK)) return FALSE;
    return TRUE;
}

/* Control+Shift+F — the Dictionary, as on macOS and Windows. */
static gboolean is_dictionary_shortcut(guint keyval, guint modifiers) {
    if (modifiers & IBUS_RELEASE_MASK) return FALSE;
    if (keyval != IBUS_KEY_f && keyval != IBUS_KEY_F) return FALSE;
    if (!(modifiers & IBUS_CONTROL_MASK) || !(modifiers & IBUS_SHIFT_MASK)) return FALSE;
    if (modifiers & (IBUS_MOD1_MASK | IBUS_SUPER_MASK | IBUS_META_MASK)) return FALSE;
    return TRUE;
}

static gboolean ttime_engine_process_key_event(IBusEngine *engine, guint keyval, guint keycode,
                                               guint modifiers) {
    TTimeEngine *self = TTIME_ENGINE(engine);

    if (self->host.debug_keys) {
        g_message("T-Time key: keyval 0x%04x (%s) keycode %u modifiers 0x%x%s", keyval,
                  ibus_keyval_name(keyval) ? ibus_keyval_name(keyval) : "?", keycode, modifiers,
                  (modifiers & IBUS_RELEASE_MASK) ? " release" : "");
    }

    if (is_stacker_shortcut(keyval, modifiers)) {
        toggle_stacker(engine, self);
        return TRUE;
    }
    if (is_dictionary_shortcut(keyval, modifiers)) {
        toggle_dictionary(engine, self);
        return TRUE;
    }
    if (dictionary_panel_is_visible() && dictionary_panel_handle_key(keyval, modifiers)) {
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
    /* IBus gives the index within the page it shows. */
    const int item = (int)(self->lookup_page_start + index);
    ttime_outcome out = {0};
    if (self->lookup_kind == LOOKUP_ACCENT) {
        out = composer_host_choose_accent(&self->host, item);
    } else if (self->lookup_kind == LOOKUP_SUGGESTION) {
        out = composer_host_choose_suggestion(&self->host, item);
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

static void ttime_engine_page_up(IBusEngine *engine) { ttime_engine_cursor_up(engine); }

static void ttime_engine_page_down(IBusEngine *engine) { ttime_engine_cursor_down(engine); }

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
    char *queued = symbols_panel_take_queued_insert(engine);
    if (!queued) queued = stacker_panel_take_queued_insert(engine);
    if (queued) {
        commit_utf8(engine, queued);
        g_free(queued);
    }
}

static gboolean can_replace(IBusEngine *engine) {
    return (engine->client_capabilities & IBUS_CAP_SURROUNDING_TEXT) != 0;
}

static void ttime_engine_set_capabilities(IBusEngine *engine, guint caps) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->set_capabilities(engine, caps);
    composer_host_set_can_replace(&self->host, can_replace(engine));
    refresh_lookup(engine, self);
}

static void ttime_engine_focus_in(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    flush_queued_inserts(engine);
    composer_host_set_can_replace(&self->host, can_replace(engine));
    composer_host_on_activate(&self->host);
    self->composing = FALSE;
    hide_lookup(engine, self);
    if (ui_available) mode_toolbar_sync(engine, composer_host_is_latin(&self->host));
    /* IBus wants the menu registered on every focus_in; another field's menu may
     * have changed a setting meanwhile. */
    sync_props(engine, self, FALSE);
    ibus_engine_register_properties(engine, self->props);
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
    dictionary_panel_hide();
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
    self->lookup_page_start = 0;

    self->props = g_object_ref_sink(ibus_prop_list_new());
    for (int i = 0; i < kToggleCount; i++) {
        self->toggles[i] = g_object_ref_sink(ibus_property_new(
            kToggles[i].key, PROP_TYPE_TOGGLE, ibus_text_new_from_static_string(kToggles[i].label),
            NULL, NULL, TRUE, TRUE, PROP_STATE_UNCHECKED, NULL));
    }
    /* Without a display there is no toolbar to show. */
    ibus_property_set_visible(self->toggles[0], ui_available);

    IBusPropList *start = ibus_prop_list_new();
    self->start_tibetan = g_object_ref_sink(ibus_property_new(
        kPropStartTibetan, PROP_TYPE_RADIO, ibus_text_new_from_static_string("Tibetan"), NULL, NULL,
        TRUE, TRUE, PROP_STATE_UNCHECKED, NULL));
    self->start_latin = g_object_ref_sink(ibus_property_new(
        kPropStartLatin, PROP_TYPE_RADIO, ibus_text_new_from_static_string("Latin"), NULL, NULL,
        TRUE, TRUE, PROP_STATE_UNCHECKED, NULL));
    ibus_prop_list_append(start, self->start_tibetan);
    ibus_prop_list_append(start, self->start_latin);

    /* Show Toolbar, Start In > Tibetan / Latin, then the typing options. */
    ibus_prop_list_append(self->props, self->toggles[0]);
    ibus_prop_list_append(
        self->props,
        ibus_property_new(kPropStart, PROP_TYPE_MENU, ibus_text_new_from_static_string("Start In"),
                          NULL, NULL, TRUE, TRUE, PROP_STATE_UNCHECKED, start));
    for (int i = 1; i < kToggleCount; i++) ibus_prop_list_append(self->props, self->toggles[i]);
}

static void ttime_engine_finalize(GObject *object) {
    TTimeEngine *self = TTIME_ENGINE(object);
    composer_host_destroy(&self->host);
    for (int i = 0; i < kToggleCount; i++) g_clear_object(&self->toggles[i]);
    g_clear_object(&self->start_tibetan);
    g_clear_object(&self->start_latin);
    g_clear_object(&self->props);
    G_OBJECT_CLASS(ttime_engine_parent_class)->finalize(object);
}

static void ttime_engine_class_init(TTimeEngineClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    IBusEngineClass *engine_class = IBUS_ENGINE_CLASS(klass);

    object_class->finalize = ttime_engine_finalize;
    engine_class->process_key_event = ttime_engine_process_key_event;
    engine_class->set_cursor_location = ttime_engine_set_cursor_location;
    engine_class->set_capabilities = ttime_engine_set_capabilities;
    engine_class->focus_in = ttime_engine_focus_in;
    engine_class->focus_out = ttime_engine_focus_out;
    engine_class->reset = ttime_engine_reset;
    engine_class->disable = ttime_engine_disable;
    engine_class->candidate_clicked = ttime_engine_candidate_clicked;
    engine_class->cursor_up = ttime_engine_cursor_up;
    engine_class->cursor_down = ttime_engine_cursor_down;
    engine_class->page_up = ttime_engine_page_up;
    engine_class->page_down = ttime_engine_page_down;
    engine_class->property_activate = ttime_engine_property_activate;
}
