#include "engine.h"

#include "accent_panel.h"
#include "composer_host.h"
#include "mode_toolbar.h"
#include "stacker_panel.h"
#include "symbols_panel.h"

#include <string.h>

struct _TTimeEngine {
    IBusEngine parent;
    ComposerHost host;
    gboolean composing;
    /* Last caret from set_cursor_location (screen coordinates + height). */
    gint caret_x;
    gint caret_y;
    gint caret_h;
};

struct _TTimeEngineClass {
    IBusEngineClass parent;
};

G_DEFINE_TYPE(TTimeEngine, ttime_engine, IBUS_TYPE_ENGINE)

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

static void toggle_symbols(IBusEngine *engine, TTimeEngine *self) {
    accent_panel_hide();
    if (!symbols_panel_is_visible()) commit_pending(engine, self);
    symbols_panel_toggle(engine, self->caret_x, self->caret_y);
}

static void toggle_stacker(IBusEngine *engine, TTimeEngine *self) {
    accent_panel_hide();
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
}

void ttime_engine_toolbar_open_symbols(IBusEngine *engine) {
    toggle_symbols(engine, TTIME_ENGINE(engine));
}

void ttime_engine_toolbar_open_stacker(IBusEngine *engine) {
    toggle_stacker(engine, TTIME_ENGINE(engine));
}

/* Called from accent_panel.c (extern). */
void ttime_engine_accent_pick(IBusEngine *engine, int index) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    ttime_outcome out = composer_host_choose_accent(&self->host, index);
    apply_outcome(engine, self, &out);
    ttime_outcome_free(&out);
    accent_panel_hide();
}

static void refresh_accents(IBusEngine *engine, TTimeEngine *self) {
    if (symbols_panel_is_visible() || stacker_panel_is_visible()) {
        accent_panel_hide();
        return;
    }
    char *json = composer_host_accent_json(&self->host);
    accent_panel_sync(engine, json, self->caret_x, self->caret_y, self->caret_h);
    ttime_string_free(json);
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
    refresh_accents(engine, self);

    return handled ? TRUE : FALSE;
}

static void ttime_engine_set_cursor_location(IBusEngine *engine, gint x, gint y, gint w, gint h) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    (void)w;
    self->caret_x = x;
    self->caret_y = y;
    self->caret_h = h > 0 ? h : 20;
    /* Accents often open before the first caret update; chase the caret. */
    if (accent_panel_is_visible())
        accent_panel_reposition(self->caret_x, self->caret_y, self->caret_h);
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
    mode_toolbar_sync(engine, composer_host_is_latin(&self->host));
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->focus_in(engine);
}

static void ttime_engine_focus_out(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    accent_panel_hide();
    commit_pending(engine, self);
    mode_toolbar_on_focus_out();
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->focus_out(engine);
}

static void ttime_engine_reset(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    accent_panel_hide();
    commit_pending(engine, self);
    composer_host_reset(&self->host);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->reset(engine);
}

static void ttime_engine_disable(IBusEngine *engine) {
    TTimeEngine *self = TTIME_ENGINE(engine);
    symbols_panel_hide();
    stacker_panel_hide();
    accent_panel_hide();
    mode_toolbar_hide();
    commit_pending(engine, self);
    IBUS_ENGINE_CLASS(ttime_engine_parent_class)->disable(engine);
}

static void ttime_engine_init(TTimeEngine *self) {
    composer_host_init(&self->host);
    self->composing = FALSE;
    self->caret_x = 0;
    self->caret_y = 0;
    self->caret_h = 20;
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
}
