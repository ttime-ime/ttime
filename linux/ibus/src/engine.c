#include "engine.h"

#include "composer_host.h"
#include "convert_window.h"
#include "dictionary_panel.h"
#include "host.h"
#include "i18n.h"
#include "keynorm.h"
#include "lexicon_host.h"
#include "mode_toolbar.h"
#include "navigator.h"
#include "prefs.h"
#include "stacker_panel.h"
#include "symbols_panel.h"

#include <ttime.h>

#include <stddef.h>
#include <string.h>

#include <json-glib/json-glib.h>

typedef enum {
    LOOKUP_NONE = 0,
    LOOKUP_ACCENT,
    LOOKUP_SUGGESTION,
} LookupKind;

struct _TTimeEngine {
    IBusEngine parent;
    /* First field after parent so UI can hold TTimeHost* without seeing IBus. */
    TTimeHost ui_host;
    ComposerHost host;
    gboolean composing;
    /* Last caret from set_cursor_location (used by Symbols / Stacker only). */
    gint caret_x;
    gint caret_y;
    gint caret_h;
    LookupKind lookup_kind;
    /* Index of the first candidate on the page IBus shows: clicks count from it. */
    guint lookup_page_start;
    /* Input menu: Preferences + Show Toolbar. Other settings live in the
     * Preferences window (ttime-settings; also IBus <setup> / desktop entry). */
    IBusPropList *props;
    IBusProperty *preferences;
    IBusProperty *show_toolbar;
    /* True once the client has sent set_surrounding_text for this focus: some
     * clients (VTE through ibus-gtk3 on X11) claim IBUS_CAP_SURROUNDING_TEXT but
     * never supply or edit the text. */
    gboolean surrounding_seen;
    /* A key release held back briefly; see ttime_engine_process_key_event. */
    guint pending_release_id;
    guint pending_keyval;
    guint pending_keycode;
    guint pending_modifiers;
    /* A Symbols/Stacker insert waiting for the field to settle after focus_in. */
    char *deferred_text;
    guint deferred_id;
    gint64 deferred_expires; /* monotonic µs; the text is dropped after this */
    gboolean focused;
};

static TTimeEngine *engine_from_host(TTimeHost *host) {
    return (TTimeEngine *)((char *)host - offsetof(TTimeEngine, ui_host));
}

static IBusEngine *ibus_from_host(TTimeHost *host) { return IBUS_ENGINE(engine_from_host(host)); }

static const char kPropPreferences[] = "ttime-preferences";
static const char kPropToolbar[] = "ttime-toolbar";

/* Open the Preferences window. The binary sits next to the engine after install. */
static void launch_preferences(void) {
    char *path = NULL;
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe) {
        char *dir = g_path_get_dirname(exe);
        path = g_build_filename(dir, "ttime-settings", NULL);
        g_free(dir);
        g_free(exe);
        if (!g_file_test(path, G_FILE_TEST_IS_EXECUTABLE)) {
            g_free(path);
            path = NULL;
        }
    }
    char *argv[2];
    argv[0] = path ? path : (char *)"ttime-settings";
    argv[1] = NULL;
    GError *err = NULL;
    if (!g_spawn_async(NULL, argv, NULL, path ? G_SPAWN_DEFAULT : G_SPAWN_SEARCH_PATH, NULL, NULL,
                       NULL, &err)) {
        g_warning("T-Time: could not open Preferences: %s", err ? err->message : "?");
        g_clear_error(&err);
    }
    g_free(path);
}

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
    if (navigator_is_visible()) {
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
    symbols_panel_toggle(&self->ui_host, self->caret_x, self->caret_y);
}

static void toggle_stacker(IBusEngine *engine, TTimeEngine *self) {
    if (!ui_available) return;
    hide_lookup(engine, self);
    if (!stacker_panel_is_visible()) commit_pending(engine, self);
    stacker_panel_toggle(&self->ui_host, self->caret_x, self->caret_y);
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
    dictionary_panel_toggle(&self->ui_host, selection, before, after);
    g_free(selection);
    g_free(before);
    g_free(after);
}

/* Toolbar Convert: replace the selection in place when surrounding text allows
 * it; otherwise open the converter window (empty seed when there is no selection). */
static void convert_selection_in_place(IBusEngine *engine, TTimeEngine *self) {
    if (!ui_available) return;
    hide_lookup(engine, self);

    /* Read the selection first: committing pending text changes the document, and the
     * surrounding text the app reported would then be stale. */
    char *selection = NULL;
    glong lo = 0, hi = 0, cursor = 0;
    if (can_replace(engine)) {
        IBusText *text = NULL;
        guint cursor_u = 0, anchor_u = 0;
        ibus_engine_get_surrounding_text(engine, &text, &cursor_u, &anchor_u);
        const char *t = text ? ibus_text_get_text(text) : NULL;
        if (t && t[0]) {
            cursor = (glong)cursor_u;
            lo = MIN((glong)cursor_u, (glong)anchor_u);
            hi = MAX((glong)cursor_u, (glong)anchor_u);
            if (hi > lo) selection = utf8_slice(t, lo, hi);
        }
    }

    char *pending = composer_host_commit_all(&self->host);
    const gboolean had_pending = pending && pending[0];
    clear_preedit(engine, self);
    if (pending) {
        commit_utf8(engine, pending);
        ttime_string_free(pending);
    }

    /* With pending text the offsets above no longer match the document: do not edit
     * in place; hand the selection to the window instead. */
    if (!selection || !selection[0] || had_pending) {
        convert_window_show(&self->ui_host, selection);
        g_free(selection);
        return;
    }

    int used = 0;
    char *converted =
        ttime_convert_directed(selection, ttime_prefs_precomposed(), /*auto*/ 0, &used);
    const gboolean ok = converted && converted[0];
    if (ok) {
        const glong n = hi - lo;
        const gint offset = (gint)(lo - cursor);
        ibus_engine_delete_surrounding_text(engine, offset, (gint)n);
        commit_utf8(engine, converted);
    } else {
        convert_window_show(&self->ui_host, selection);
    }
    if (converted) ttime_string_free(converted);
    g_free(selection);
}

/* TTimeHost vtable — floating UI calls these instead of IBusEngine APIs. */
static void host_ref(TTimeHost *host) { g_object_ref(ibus_from_host(host)); }

static void host_unref(TTimeHost *host) { g_object_unref(ibus_from_host(host)); }

static void host_set_latin(TTimeHost *host, bool latin) {
    TTimeEngine *self = engine_from_host(host);
    IBusEngine *engine = IBUS_ENGINE(self);
    ttime_outcome out = composer_host_set_latin(&self->host, latin);
    apply_outcome(engine, self, &out);
    ttime_outcome_free(&out);
    mode_toolbar_set_state(composer_host_is_latin(&self->host), composer_host_is_locked());
    refresh_lookup(engine, self);
}

static void host_toggle_lock(TTimeHost *host) {
    TTimeEngine *self = engine_from_host(host);
    composer_host_toggle_lock(&self->host);
    mode_toolbar_set_state(composer_host_is_latin(&self->host), composer_host_is_locked());
}

static void host_open_symbols(TTimeHost *host) {
    TTimeEngine *self = engine_from_host(host);
    toggle_symbols(IBUS_ENGINE(self), self);
}

static void host_open_stacker(TTimeHost *host) {
    TTimeEngine *self = engine_from_host(host);
    toggle_stacker(IBUS_ENGINE(self), self);
}

static void host_open_dictionary(TTimeHost *host) {
    TTimeEngine *self = engine_from_host(host);
    toggle_dictionary(IBUS_ENGINE(self), self);
}

static void host_open_convert(TTimeHost *host) {
    TTimeEngine *self = engine_from_host(host);
    convert_selection_in_place(IBUS_ENGINE(self), self);
}

/* Compose for Dictionary / Converter UI fields — never commit into the document. */
static bool host_compose_dictionary_key(TTimeHost *host, unsigned keyval, unsigned keycode,
                                        unsigned modifiers, char **insert, char **marked) {
    TTimeEngine *self = engine_from_host(host);
    IBusEngine *engine = IBUS_ENGINE(self);
    if (insert) *insert = NULL;
    if (marked) *marked = NULL;

    ttime_outcome outcome = {0};
    const bool handled =
        composer_host_handle_key(&self->host, keyval, keycode, modifiers, &outcome);
    const bool has_insert = outcome.insert && outcome.insert[0];
    const bool has_marked = outcome.marked && outcome.marked[0];
    if (insert && outcome.insert) *insert = g_strdup(outcome.insert);
    if (marked) *marked = g_strdup(outcome.marked ? outcome.marked : "");
    ttime_outcome_free(&outcome);

    if (composer_host_take_symbols_toggle(&self->host)) {
        switch (navigator_last_tab()) {
        case NAV_STACKER:
            toggle_stacker(engine, self);
            break;
        case NAV_DICTIONARY:
            toggle_dictionary(engine, self);
            break;
        default:
            toggle_symbols(engine, self);
            break;
        }
    }
    mode_toolbar_set_state(composer_host_is_latin(&self->host), composer_host_is_locked());
    /* Accents / Sanskrit stay off here: the search field is not surrounding-text. */
    hide_lookup(engine, self);

    return handled || has_insert || has_marked;
}

static const TTimeHostClass kHostClass = {
    .ref = host_ref,
    .unref = host_unref,
    .set_latin = host_set_latin,
    .toggle_lock = host_toggle_lock,
    .open_symbols = host_open_symbols,
    .open_stacker = host_open_stacker,
    .open_dictionary = host_open_dictionary,
    .open_convert = host_open_convert,
    .compose_dictionary_key = host_compose_dictionary_key,
};

static IBusPropState prop_state(bool on) { return on ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED; }

static void sync_props(IBusEngine *engine, TTimeEngine *self, gboolean update) {
    ibus_property_set_state(self->show_toolbar, prop_state(ttime_prefs_show_toolbar()));
    if (update) ibus_engine_update_property(engine, self->show_toolbar);
}

static void ttime_engine_property_activate(IBusEngine *engine, const gchar *name, guint state) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    if (g_strcmp0(name, kPropPreferences) == 0) {
        launch_preferences();
        return;
    }
    if (g_strcmp0(name, kPropToolbar) != 0) return;
    ttime_prefs_set_show_toolbar(state == PROP_STATE_CHECKED);
    composer_host_reload_prefs(&self->host);
    if (ui_available)
        mode_toolbar_sync(&self->ui_host, composer_host_is_latin(&self->host),
                          composer_host_is_locked());
    sync_props(engine, self, TRUE);
}

static gboolean process_key_now(IBusEngine *engine, guint keyval, guint keycode, guint modifiers) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    /* Belt and braces: a nested call (e.g. old WebKit IM → IBus → here) must not
     * compose again. Dictionary disables its IM context; this still catches others. */
    static gboolean in_key = FALSE;
    if (in_key) return TRUE;
    in_key = TRUE;

    if (self->host.debug_keys) {
        g_message("T-Time key: keyval 0x%04x (%s) keycode %u modifiers 0x%x%s", keyval,
                  ibus_keyval_name(keyval) ? ibus_keyval_name(keyval) : "?", keycode, modifiers,
                  (modifiers & TTIME_MOD_RELEASE) ? " release" : "");
    }

    gboolean result = FALSE;
    /* Symbols, Stacker or Dictionary on show: they own the keyboard. Do not fall
     * through to EWTS composition into the document. */
    if (navigator_is_visible()) {
        if (!(modifiers & TTIME_MOD_RELEASE)) navigator_handle_key(keyval, keycode, modifiers);
        result = TRUE;
        goto done;
    }

    ttime_outcome outcome = {0};
    /* IBus clients send the evdev key code (the X keycode minus 8); the core and
     * Fcitx5 use the X keycode. 0 stays 0, for a key with no hardware code. */
    const uint32_t x_keycode = keycode ? keycode + 8 : 0;
    const bool handled =
        composer_host_handle_key(&self->host, keyval, x_keycode, modifiers, &outcome);

    const bool has_insert = outcome.insert && outcome.insert[0];
    const bool has_marked = outcome.marked && outcome.marked[0];
    if (handled || has_insert || has_marked || (outcome.handled && self->composing)) {
        apply_outcome(engine, self, &outcome);
    }
    ttime_outcome_free(&outcome);

    if (composer_host_take_symbols_toggle(&self->host)) {
        /* A right-Shift double tap opens the tab you last used. */
        switch (navigator_last_tab()) {
        case NAV_STACKER:
            toggle_stacker(engine, self);
            break;
        case NAV_DICTIONARY:
            toggle_dictionary(engine, self);
            break;
        default:
            toggle_symbols(engine, self);
            break;
        }
    }

    /* Left-Shift taps (and any other mode change) update the toolbar. */
    mode_toolbar_set_state(composer_host_is_latin(&self->host), composer_host_is_locked());
    refresh_lookup(engine, self);

    result = handled ? TRUE : FALSE;
done:
    in_key = FALSE;
    return result;
}

/* Qt on X11 (xcb) reports a held key's auto-repeat as release, press, release, press…
 * (the X server's repeat is not "detectable" to the IBus plugin). The composer tells
 * a long press by a press of the key that is already down, so a release immediately
 * followed by a press of the same key would never look like a hold, and the accent
 * strip (and the hold-to-pick release) would not work. Hold a plain key's release
 * back for a few milliseconds: if the same key is pressed again first, the release was
 * a repeat artefact and is dropped. */
enum { kRepeatGapMs = 25 };

static gboolean is_plain_key_release(guint keyval, guint modifiers) {
    return (modifiers & TTIME_MOD_RELEASE) && keyval >= 0x20 && keyval < 0xff00;
}

static void cancel_pending_release(TTimeEngine *self) {
    if (!self->pending_release_id) return;
    g_source_remove(self->pending_release_id);
    self->pending_release_id = 0;
    g_object_unref(self);
}

static void flush_pending_release(TTimeEngine *self) {
    if (!self->pending_release_id) return;
    const guint kv = self->pending_keyval, kc = self->pending_keycode;
    const guint mods = self->pending_modifiers;
    cancel_pending_release(self);
    g_object_ref(self);
    process_key_now(IBUS_ENGINE(self), kv, kc, mods);
    g_object_unref(self);
}

static gboolean pending_release_timeout(gpointer data) {
    TTimeEngine *self = data;
    self->pending_release_id = 0;
    const guint kv = self->pending_keyval, kc = self->pending_keycode;
    const guint mods = self->pending_modifiers;
    process_key_now(IBUS_ENGINE(self), kv, kc, mods);
    g_object_unref(self);
    return G_SOURCE_REMOVE;
}

static gboolean ttime_engine_process_key_event(IBusEngine *engine, guint keyval, guint keycode,
                                               guint modifiers) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    if (self->pending_release_id) {
        if (!(modifiers & TTIME_MOD_RELEASE) && keyval == self->pending_keyval) {
            cancel_pending_release(self);
        } else {
            flush_pending_release(self);
        }
    }
    if (is_plain_key_release(keyval, modifiers) && !navigator_is_visible()) {
        self->pending_keyval = keyval;
        self->pending_keycode = keycode;
        self->pending_modifiers = modifiers;
        self->pending_release_id =
            g_timeout_add(kRepeatGapMs, pending_release_timeout, g_object_ref(self));
        return self->host.accent_hold_keyval == keyval;
    }
    return process_key_now(engine, keyval, keycode, modifiers);
}

static void feed_nav_key(IBusEngine *engine, TTimeEngine *self, guint keyval) {
    ttime_outcome out = {0};
    composer_host_handle_key(&self->host, keyval, 0, 0, &out);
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
    const guint kv = self->lookup_kind == LOOKUP_ACCENT ? TTIME_KEYVAL_Left : TTIME_KEYVAL_Up;
    feed_nav_key(engine, self, kv);
}

static void ttime_engine_cursor_down(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    if (self->lookup_kind == LOOKUP_NONE) return;
    const guint kv = self->lookup_kind == LOOKUP_ACCENT ? TTIME_KEYVAL_Right : TTIME_KEYVAL_Down;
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

/* Some clients (Chromium on X11) hand focus back and forth between input contexts for
 * several milliseconds around a focus_in, and ignore a commit sent in that window. A panel
 * insert is therefore committed kInsertDelayMs after focus_in, and only if the field still
 * has focus. If focus is lost first the text is kept and retried on the next focus_in of
 * this field, until kInsertMaxAgeMs after that first focus_in, so that it is never typed into
 * another field much later. */
enum { kInsertDelayMs = 40, kInsertMaxAgeMs = 600 };

static void cancel_deferred_timer(TTimeEngine *self) {
    if (!self->deferred_id) return;
    g_source_remove(self->deferred_id);
    self->deferred_id = 0;
    g_object_unref(self);
}

static void clear_deferred(TTimeEngine *self) {
    cancel_deferred_timer(self);
    g_clear_pointer(&self->deferred_text, g_free);
}

static gboolean deferred_insert_timeout(gpointer data) {
    TTimeEngine *self = data;
    self->deferred_id = 0;
    if (self->deferred_text && self->focused && g_get_monotonic_time() < self->deferred_expires) {
        commit_utf8(IBUS_ENGINE(self), self->deferred_text);
    }
    g_clear_pointer(&self->deferred_text, g_free);
    g_object_unref(self);
    return G_SOURCE_REMOVE;
}

static void flush_queued_inserts(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    char *queued = symbols_panel_take_queued_insert(&self->ui_host);
    if (!queued) queued = stacker_panel_take_queued_insert(&self->ui_host);
    if (queued) {
        clear_deferred(self);
        self->deferred_text = queued;
        self->deferred_expires = g_get_monotonic_time() + kInsertMaxAgeMs * 1000;
    }
    if (self->deferred_text) {
        cancel_deferred_timer(self);
        self->deferred_id =
            g_timeout_add(kInsertDelayMs, deferred_insert_timeout, g_object_ref(self));
    }
}

static gboolean can_replace(IBusEngine *engine) {
    return (engine->client_capabilities & IBUS_CAP_SURROUNDING_TEXT) != 0 &&
           TTIME_ENGINE(engine)->surrounding_seen;
}

static void ttime_engine_set_capabilities(IBusEngine *engine, guint caps) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->set_capabilities(engine, caps);
    composer_host_set_can_replace(&self->host, can_replace(engine));
    refresh_lookup(engine, self);
}

static void ttime_engine_set_surrounding_text(IBusEngine *engine, IBusText *text, guint cursor_pos,
                                              guint anchor_pos) {
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)
        ->set_surrounding_text(engine, text, cursor_pos, anchor_pos);
    TTimeEngine *self = TTIME_ENGINE(engine);
    if (!self->surrounding_seen) {
        self->surrounding_seen = TRUE;
        composer_host_set_can_replace(&self->host, can_replace(engine));
        refresh_lookup(engine, self);
    }
}

static void ttime_engine_focus_in(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    self->focused = TRUE;
    flush_queued_inserts(engine);
    self->surrounding_seen = FALSE;
    {
        /* Asks the client to send its surrounding text (clients only do after this). */
        IBusText *probe = NULL;
        guint c = 0, a = 0;
        ibus_engine_get_surrounding_text(engine, &probe, &c, &a);
    }
    composer_host_set_can_replace(&self->host, can_replace(engine));
    composer_host_on_activate(&self->host);
    self->composing = FALSE;
    hide_lookup(engine, self);
    if (ui_available)
        mode_toolbar_sync(&self->ui_host, composer_host_is_latin(&self->host),
                          composer_host_is_locked());
    /* IBus wants the menu registered on every focus_in; another field's menu may
     * have changed a setting meanwhile. */
    sync_props(engine, self, FALSE);
    ibus_engine_register_properties(engine, self->props);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->focus_in(engine);
}

static void ttime_engine_focus_out(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    self->focused = FALSE;
    cancel_deferred_timer(self);
    flush_pending_release(self);
    hide_lookup(engine, self);
    commit_pending(engine, self);
    mode_toolbar_on_focus_out();
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->focus_out(engine);
}

static void ttime_engine_reset(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    cancel_pending_release(self);
    hide_lookup(engine, self);
    commit_pending(engine, self);
    composer_host_reset(&self->host);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->reset(engine);
}

static void ttime_engine_disable(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    cancel_pending_release(self);
    clear_deferred(self);
    symbols_panel_hide();
    stacker_panel_hide();
    dictionary_panel_hide();
    hide_lookup(engine, self);
    mode_toolbar_hide();
    commit_pending(engine, self);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->disable(engine);
}

static void ttime_engine_init(TTimeEngine *self) {
    self->ui_host.klass = &kHostClass;
    lexicon_host_ensure_loading();
    composer_host_init(&self->host);
    self->composing = FALSE;
    self->caret_x = 0;
    self->caret_y = 0;
    self->caret_h = 20;
    self->lookup_kind = LOOKUP_NONE;
    self->lookup_page_start = 0;

    self->props = g_object_ref_sink(ibus_prop_list_new());
    /* GNOME's input menu shows engine properties; <setup> alone is easy to miss. */
    self->preferences = g_object_ref_sink(ibus_property_new(
        kPropPreferences, PROP_TYPE_NORMAL, ibus_text_new_from_string(ttime_tr("menu.preferences")),
        NULL, NULL, TRUE, TRUE, PROP_STATE_UNCHECKED, NULL));
    self->show_toolbar = g_object_ref_sink(ibus_property_new(
        kPropToolbar, PROP_TYPE_TOGGLE, ibus_text_new_from_string(ttime_tr("menu.toolbar.show")),
        NULL, NULL, TRUE, TRUE, PROP_STATE_UNCHECKED, NULL));
    ibus_property_set_visible(self->show_toolbar, ui_available);
    ibus_prop_list_append(self->props, self->preferences);
    ibus_prop_list_append(self->props, self->show_toolbar);
}

static void ttime_engine_finalize(GObject *object) {
    TTimeEngine *self = TTIME_ENGINE(object);
    g_clear_pointer(&self->deferred_text, g_free);
    composer_host_destroy(&self->host);
    g_clear_object(&self->preferences);
    g_clear_object(&self->show_toolbar);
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
    engine_class->set_surrounding_text = ttime_engine_set_surrounding_text;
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
