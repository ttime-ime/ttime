#include "composer_host.h"

#include "keynorm.h"
#include "lexicon_host.h"
#include "prefs.h"

#include <glib.h>

/* --- The shared mode lock -------------------------------------------------------
 * One per process: each frontend creates one composer host per input context.
 * The lock and the last mode are also saved, so they survive restarts
 * (macOS keeps its lock the same way), in $XDG_CONFIG_HOME/t-time/ibus.ini. */

static ttime_mode_lock *mode_lock = NULL;

static ttime_mode_lock *shared_mode_lock(void) {
    if (mode_lock) return mode_lock;
    mode_lock = ttime_mode_lock_new();
    char *path = ttime_prefs_path();
    GKeyFile *kf = g_key_file_new();
    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        GError *err = NULL;
        int lock = g_key_file_get_integer(kf, "mode", "lock", &err);
        if (!err) ttime_mode_lock_set(mode_lock, lock);
        g_clear_error(&err);
        int last = g_key_file_get_integer(kf, "mode", "last", &err);
        if (!err) ttime_mode_lock_set_last(mode_lock, last);
        g_clear_error(&err);
    }
    g_key_file_unref(kf);
    g_free(path);
    /* start comes from prefs (input menu); apply every time we create the lock */
    ttime_mode_lock_set_start_latin(mode_lock, ttime_prefs_start_latin());
    return mode_lock;
}

/* Accents and Sanskrit suggestions replace text already in the document (the letter
 * given an accent, the word being completed), so they are on only where the
 * application can delete text before the caret; elsewhere (most terminals) the
 * replacement would land next to the original instead of over it. */
static void apply_features(ComposerHost *h) {
    ttime_composer_set_accents(h->composer, h->accents_pref && h->can_replace);
    h->sanskrit_on = h->sanskrit_pref && h->can_replace;
    if (h->sanskrit_on) {
        lexicon_host_ensure_loading();
        ttime_composer_set_lexicon(h->composer, lexicon_host_get()); /* NULL until loaded */
    } else {
        ttime_composer_set_lexicon(h->composer, NULL);
    }
}

/* Re-read the settings (the input menu of another field may have changed them).
 * Called when a field gains focus, so key handling itself never reads the file. */
static void reload_prefs_into_host(ComposerHost *h) {
    ttime_mode_lock_set_start_latin(shared_mode_lock(), ttime_prefs_start_latin());
    ttime_composer_set_precomposed(h->composer, ttime_prefs_precomposed());
    ttime_composer_set_scheme(h->composer, ttime_prefs_scheme());
    h->accents_pref = ttime_prefs_accents();
    h->sanskrit_pref = ttime_prefs_sanskrit();
    h->debug_keys = ttime_prefs_debug_keys();
    apply_features(h);
}

static void refresh_accent_state(ComposerHost *h, uint32_t opening_keyval) {
    const bool was = h->accent_open;
    char *json = ttime_composer_accent_json(h->composer);
    h->accent_open = json != NULL;
    ttime_string_free(json);
    if (h->accent_open && !was) h->accent_hold_keyval = opening_keyval;
    if (!h->accent_open) h->accent_hold_keyval = 0;
}

/* Values are -1 none, 0 Tibetan, 1 Latin, as in ttime.h. */
static void save_mode(void) {
    char *path = ttime_prefs_path();
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    GKeyFile *kf = g_key_file_new();
    g_key_file_load_from_file(kf, path, G_KEY_FILE_KEEP_COMMENTS, NULL); /* keep start / output */
    g_key_file_set_integer(kf, "mode", "lock", ttime_mode_lock_get(mode_lock));
    g_key_file_set_integer(kf, "mode", "last", ttime_mode_lock_get_last(mode_lock));
    if (!g_key_file_save_to_file(kf, path, NULL)) g_warning("T-Time: could not save %s", path);
    g_key_file_unref(kf);
    g_free(dir);
    g_free(path);
}

/* --- Keys ---------------------------------------------------------------------- */

static double now_sec(void) { return (double)g_get_monotonic_time() / 1e6; }

/* Modifier and lock keys on their own: they change no text and must not commit. */
static bool is_modifier_only(uint32_t keyval) {
    switch (keyval) {
    case TTIME_KEYVAL_Control_L:
    case TTIME_KEYVAL_Control_R:
    case TTIME_KEYVAL_Alt_L:
    case TTIME_KEYVAL_Alt_R:
    case TTIME_KEYVAL_Meta_L:
    case TTIME_KEYVAL_Meta_R:
    case TTIME_KEYVAL_Super_L:
    case TTIME_KEYVAL_Super_R:
    case TTIME_KEYVAL_Hyper_L:
    case TTIME_KEYVAL_Hyper_R:
    case TTIME_KEYVAL_ISO_Level3_Shift:
    case TTIME_KEYVAL_Caps_Lock:
    case TTIME_KEYVAL_Num_Lock:
    case TTIME_KEYVAL_Scroll_Lock:
        return true;
    default:
        return false;
    }
}

static const uint32_t kChordMask =
    TTIME_MOD_CONTROL | TTIME_MOD_MOD1 | TTIME_MOD_MOD4 | TTIME_MOD_SUPER | TTIME_MOD_META;

/* Maps a keysym to a TTIME_KEY_* kind; for TTIME_KEY_TEXT writes one character. */
static int map_key(uint32_t keyval, uint32_t modifiers, char *utf8, int utf8_cap) {
    switch (keyval) {
    case TTIME_KEYVAL_BackSpace:
        return TTIME_KEY_BACKSPACE;
    case TTIME_KEYVAL_Escape:
        return TTIME_KEY_ESCAPE;
    case TTIME_KEYVAL_Return:
    case TTIME_KEYVAL_KP_Enter:
        return TTIME_KEY_ENTER;
    case TTIME_KEYVAL_Tab:
    case TTIME_KEYVAL_ISO_Left_Tab:
        return TTIME_KEY_TAB;
    case TTIME_KEYVAL_Up:
        return TTIME_KEY_UP;
    case TTIME_KEYVAL_Down:
        return TTIME_KEY_DOWN;
    case TTIME_KEYVAL_Left:
        return TTIME_KEY_LEFT;
    case TTIME_KEYVAL_Right:
        return TTIME_KEY_RIGHT;
    default:
        break;
    }

    /* Shortcuts belong to the application. Ctrl+Alt together is AltGr on some
     * layouts, which types characters, so it is judged by the keysym. */
    const bool ctrl = (modifiers & TTIME_MOD_CONTROL) != 0;
    const bool alt = (modifiers & TTIME_MOD_MOD1) != 0;
    if (modifiers & (TTIME_MOD_MOD4 | TTIME_MOD_SUPER | TTIME_MOD_META)) return TTIME_KEY_OTHER;
    if ((ctrl || alt) && !(ctrl && alt)) return TTIME_KEY_OTHER;

    /* EWTS is ASCII, and an ASCII keysym is its own code point. Anything else (other
     * layouts' letters, keypad keys, Delete) commits and goes to the application. */
    if (keyval >= 0x20 && keyval <= 0x7e && utf8_cap >= 2) {
        utf8[0] = (char)keyval;
        utf8[1] = 0;
        return TTIME_KEY_TEXT;
    }
    return TTIME_KEY_OTHER;
}

void composer_host_init(ComposerHost *h) {
    h->composer = ttime_composer_new(ttime_prefs_precomposed());
    h->can_replace = false; /* until the application reports its capabilities */
    reload_prefs_into_host(h);
    h->shift_tap = ttime_shift_tap_new();
    h->held_keyval = 0;
    h->accent_hold_keyval = 0;
    h->accent_open = false;
    h->symbols_toggle = false;
    (void)shared_mode_lock();
}

void composer_host_destroy(ComposerHost *h) {
    ttime_composer_free(h->composer);
    ttime_shift_tap_free(h->shift_tap);
    h->composer = NULL;
    h->shift_tap = NULL;
    /* The shared mode lock lives as long as the process. */
}

void composer_host_reset(ComposerHost *h) {
    ttime_composer_reset(h->composer);
    ttime_shift_tap_reset(h->shift_tap);
    h->held_keyval = 0;
    h->accent_hold_keyval = 0;
    h->accent_open = false;
    /* Keep symbols_toggle: a double-tap may arrive just as focus settles. */
}

void composer_host_set_can_replace(ComposerHost *h, bool can_replace) {
    if (h->can_replace == can_replace) return;
    h->can_replace = can_replace;
    apply_features(h);
}

bool composer_host_take_symbols_toggle(ComposerHost *h) {
    const bool on = h->symbols_toggle;
    h->symbols_toggle = false;
    return on;
}

void composer_host_reload_prefs(ComposerHost *h) { reload_prefs_into_host(h); }

void composer_host_on_activate(ComposerHost *h) {
    reload_prefs_into_host(h);
    composer_host_reset(h);
    ttime_outcome o =
        ttime_composer_set_latin(h->composer, ttime_mode_lock_mode_on_focus(shared_mode_lock()));
    ttime_outcome_free(&o);
}

char *composer_host_commit_all(ComposerHost *h) { return ttime_composer_commit_all(h->composer); }

bool composer_host_is_latin(const ComposerHost *h) { return ttime_composer_is_latin(h->composer); }

ttime_outcome composer_host_set_latin(ComposerHost *h, bool latin) {
    const bool want = ttime_mode_lock_choose(shared_mode_lock(), latin);
    save_mode();
    ttime_outcome out = ttime_composer_set_latin(h->composer, want);
    refresh_accent_state(h, 0);
    return out;
}

bool composer_host_is_locked(void) { return ttime_mode_lock_get(shared_mode_lock()) >= 0; }

void composer_host_toggle_lock(ComposerHost *h) {
    ttime_mode_lock_toggle_lock(shared_mode_lock(), ttime_composer_is_latin(h->composer));
    save_mode();
}

char *composer_host_accent_json(const ComposerHost *h) {
    return ttime_composer_accent_json(h->composer);
}

ttime_outcome composer_host_choose_accent(ComposerHost *h, int index) {
    ttime_outcome out = ttime_composer_choose_accent(h->composer, index);
    refresh_accent_state(h, 0);
    return out;
}

char *composer_host_suggestion_json(const ComposerHost *h) {
    return ttime_composer_suggestion_json(h->composer);
}

ttime_outcome composer_host_choose_suggestion(ComposerHost *h, int index) {
    return ttime_composer_choose_suggestion(h->composer, index);
}

static bool handle_shift(ComposerHost *h, bool left, bool is_key_down, uint32_t modifiers,
                         ttime_outcome *out) {
    const int side = left ? 0 : 1;
    const bool chord = (modifiers & kChordMask) != 0;
    const double t = now_sec();
    if (is_key_down) {
        /* An auto-repeat of a Shift already down is not a new press. */
        if (!ttime_shift_tap_held(h->shift_tap, side)) {
            ttime_shift_tap_press(h->shift_tap, side, t, chord,
                                  ttime_shift_tap_held(h->shift_tap, 1 - side));
        }
        return false;
    }
    const int kind = ttime_shift_tap_release(h->shift_tap, side, t, chord);
    if (kind != 0 && left) {
        ttime_mode_lock *lock = shared_mode_lock();
        const int want = ttime_mode_lock_left_tap(lock, kind, ttime_composer_is_latin(h->composer));
        if (want >= 0) *out = ttime_composer_set_latin(h->composer, want == 1);
        save_mode(); /* the last mode, and a lock set or cleared by a double tap */
    } else if (!left && kind == 2) {
        /* Right-Shift double tap opens or closes the Symbols panel (macOS/Windows). */
        h->symbols_toggle = true;
    }
    return false; /* the application sees every Shift event */
}

static int direct_layer(uint32_t modifiers) {
    const bool shift = (modifiers & TTIME_MOD_SHIFT) != 0;
    const bool option = (modifiers & (TTIME_MOD_MOD1 | TTIME_MOD_MOD5)) != 0;
    const bool caps = (modifiers & TTIME_MOD_LOCK) != 0;
    if (option && shift) return TTIME_LAYER_OPTION_SHIFT;
    if (option) return TTIME_LAYER_OPTION;
    if (caps && shift) return TTIME_LAYER_CAPS_SHIFT;
    if (caps) return TTIME_LAYER_CAPS;
    if (shift) return TTIME_LAYER_SHIFT;
    return TTIME_LAYER_BASE;
}

bool composer_host_handle_key(ComposerHost *h, uint32_t keyval, uint32_t keycode,
                              uint32_t modifiers, ttime_outcome *out) {
    *out = (ttime_outcome){0};
    const bool is_key_down = (modifiers & TTIME_MOD_RELEASE) == 0;

    /* Attach the lexicon once the background load finishes. */
    if (h->sanskrit_on && !ttime_composer_has_suggester(h->composer)) {
        const ttime_lexicon *lex = lexicon_host_get();
        if (lex) ttime_composer_set_lexicon(h->composer, lex);
    }

    if (keyval == TTIME_KEYVAL_Shift_L || keyval == TTIME_KEYVAL_Shift_R) {
        return handle_shift(h, keyval == TTIME_KEYVAL_Shift_L, is_key_down, modifiers, out);
    }
    if (!is_key_down) {
        /* Held letter released while the accent strip is open: pick the highlight
         * if the user moved onto one (arrows / Tab), same as Windows/macOS. */
        if (h->accent_hold_keyval && keyval == h->accent_hold_keyval) {
            h->accent_hold_keyval = 0;
            *out = ttime_composer_choose_highlighted_accent(h->composer);
            refresh_accent_state(h, 0);
            if (keyval == h->held_keyval) h->held_keyval = 0;
            return out->handled;
        }
        if (keyval == h->held_keyval) h->held_keyval = 0;
        return false;
    }

    /* Any other key, modifiers included, means a Shift held now is a chord. */
    ttime_shift_tap_key_down(h->shift_tap);
    if (is_modifier_only(keyval)) return false;

    /* No reliable repeat flag on every frontend: a press of the key already held,
     * with no release in between, is an auto-repeat (a long press, which opens the
     * accent palette). */
    const bool repeat = keyval == h->held_keyval;
    h->held_keyval = keyval;

    /* Positional layouts read the hardware key. EWTS keeps using the keysym.
     * A left-Shift tap means Latin from the user's own keyboard, so the key
     * falls through to the text path. Caps Lock on QWERTY and Otani stays a
     * table lookup: that layer is US Latin, and the core adds accents and
     * Sanskrit suggestions. */
    const int scheme = ttime_composer_scheme(h->composer);
    const bool latin = ttime_composer_is_latin(h->composer);
    const bool caps = (modifiers & TTIME_MOD_LOCK) != 0;
    const bool option = (modifiers & (TTIME_MOD_MOD1 | TTIME_MOD_MOD5)) != 0;
    const bool caps_latin = (scheme == 1 || scheme == 2) && caps && !option;
    if (scheme != 0 && (!latin || caps_latin)) {
        const int hw = ttime_hardware_key_from_x((int)keycode);
        const bool ctrl = (modifiers & TTIME_MOD_CONTROL) != 0;
        const bool super = (modifiers & (TTIME_MOD_MOD4 | TTIME_MOD_SUPER | TTIME_MOD_META)) != 0;
        if (hw >= 0 && !ctrl && !super && !is_modifier_only(keyval)) {
            *out = ttime_composer_handle_physical(h->composer, hw, direct_layer(modifiers), repeat);
            refresh_accent_state(h, keyval);
            return out->handled;
        }
    }

    char utf8[8] = {0};
    const int kind = map_key(keyval, modifiers, utf8, (int)sizeof(utf8));
    *out = ttime_composer_handle(h->composer, kind, kind == TTIME_KEY_TEXT ? utf8 : NULL, repeat);
    refresh_accent_state(h, keyval);
    return out->handled;
}
