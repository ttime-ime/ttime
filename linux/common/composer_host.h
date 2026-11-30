/* Owns the Rust composer and Shift-tap state for one input context.
 * The mode lock is shared by every context in the process, so a lock or the
 * last mode chosen carries over to other windows and applications, as on macOS.
 * The typing rules themselves live in ttime-core. */
#ifndef TTIME_COMPOSER_HOST_H
#define TTIME_COMPOSER_HOST_H

#include <stdbool.h>
#include <stdint.h>

#include "ttime.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ComposerHost {
    ttime_composer *composer;
    ttime_shift_tap *shift_tap;
    /* The key currently held down (0 for none), to recognise its auto-repeats. */
    uint32_t held_keyval;
    /* Letter key that opened the accent strip (Windows accentHeldVk_); 0 if none. */
    uint32_t accent_hold_keyval;
    bool accent_open;
    /* Latched by a right-Shift double tap; the engine consumes it with take_*. */
    bool symbols_toggle;
    /* Settings, read when a field gains focus (never per key). */
    bool accents_pref;
    bool sanskrit_pref;
    bool debug_keys;
    /* Whether the application can delete text before the caret (surrounding
     * text); accents and suggestions need it. sanskrit_on is the result for both. */
    bool can_replace;
    bool sanskrit_on;
} ComposerHost;

void composer_host_init(ComposerHost *h);
void composer_host_destroy(ComposerHost *h);

void composer_host_reset(ComposerHost *h);
/* A field gained focus: forget pending input and start in the locked mode, else the
 * mode last chosen anywhere, else Tibetan. */
void composer_host_on_activate(ComposerHost *h);
/* Apply the settings now (the input menu changed one) instead of at the next focus. */
void composer_host_reload_prefs(ComposerHost *h);
/* Caller frees the return value with ttime_string_free. */
char *composer_host_commit_all(ComposerHost *h);

bool composer_host_is_latin(const ComposerHost *h);

/* Toolbar (or any UI) mode click: uses ttime_mode_lock_choose so a lock follows.
 * Caller applies and frees the outcome (may commit a pending Tibetan run). */
ttime_outcome composer_host_set_latin(ComposerHost *h, bool latin);

/* The toolbar lock. The lock is shared by every field, so this does not need
 * one host in particular; `h` is the field whose mode gets locked. */
bool composer_host_is_locked(void);
void composer_host_toggle_lock(ComposerHost *h);

/* The application can (or cannot) delete text before the caret: turns accents and
 * Sanskrit suggestions on or off to match. */
void composer_host_set_can_replace(ComposerHost *h, bool can_replace);

/* True once after a right-Shift double tap; clears the latch. */
bool composer_host_take_symbols_toggle(ComposerHost *h);

/* Accent strip JSON from the composer, or NULL when closed. Free with ttime_string_free. */
char *composer_host_accent_json(const ComposerHost *h);

/* Click on accent variant `index`. */
ttime_outcome composer_host_choose_accent(ComposerHost *h, int index);

/* Suggestion list JSON, or NULL. Free with ttime_string_free. */
char *composer_host_suggestion_json(const ComposerHost *h);

/* Click on suggestion `index` (replaces the typed buffer). */
ttime_outcome composer_host_choose_suggestion(ComposerHost *h, int index);

/*
 * Maps one key event (press or release) into a ttime_outcome.
 * `keyval` and `modifiers` use linux/common/keynorm.h (XKB keysyms + TTIME_MOD_*).
 * Include TTIME_MOD_RELEASE for a release. Returns whether T-Time takes the key;
 * Shift is never taken. The caller applies out->insert / out->marked even when the
 * key is not taken (Return commits, then the application gets it), and frees `out`
 * with ttime_outcome_free.
 */
/* `keycode` is the X keycode (0 if unknown). Direct layouts use it, not the keysym. */
bool composer_host_handle_key(ComposerHost *h, uint32_t keyval, uint32_t keycode,
                              uint32_t modifiers, ttime_outcome *out);

#ifdef __cplusplus
}
#endif

#endif
