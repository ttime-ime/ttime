/* T-Time preferences, set from ttime-settings, the input-menu toolbar toggle,
 * or `ttime-settings --set` / `ibus-engine-ttime --set`.
 * File: $XDG_CONFIG_HOME/t-time/ibus.ini (same path the mode lock already uses). */
#ifndef TTIME_LINUX_PREFS_H
#define TTIME_LINUX_PREFS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Heap path; free with g_free. */
char *ttime_prefs_path(void);

/* Defaults: start Tibetan, precomposed off, show toolbar on, accents on,
 * Sanskrit suggestions on, debug keys off. */
bool ttime_prefs_start_latin(void);
bool ttime_prefs_precomposed(void);
bool ttime_prefs_show_toolbar(void);
/* False is bubblegum (the default), true is brutalist. Same names as macOS. */
bool ttime_prefs_brutal(void);
/* GreenTea (white and green). Brutal and GreenTea are never both true. */
bool ttime_prefs_greentea(void);
/* Vessel (cream, near-black and red). */
bool ttime_prefs_vessel(void);
/* GreenTea or Vessel: the two looks that share one flat layout. */
bool ttime_prefs_consumer(void);
/* "bubblegum", "brutal", "greentea" or "vessel" for 0..3. */
const char *ttime_prefs_style_name(int style);
/* 0 bubblegum, 1 brutal, 2 greentea, 3 vessel. */
int ttime_prefs_style(void);
void ttime_prefs_set_style(int style);
bool ttime_prefs_accents(void);
bool ttime_prefs_sanskrit(void);
bool ttime_prefs_debug_keys(void);
/* 0 EWTS, 1 Tibetan QWERTY, 2 Tibetan Otani. */
int ttime_prefs_scheme(void);
void ttime_prefs_set_scheme(int scheme);

void ttime_prefs_set_start_latin(bool latin);
void ttime_prefs_set_precomposed(bool on);
void ttime_prefs_set_show_toolbar(bool on);
void ttime_prefs_set_brutal(bool brutal);

/* Where the user last dragged the toolbar, in screen pixels. False if they
 * have never moved it (the toolbar then sits at the bottom-right). */
bool ttime_prefs_get_toolbar_origin(int *x, int *y);
void ttime_prefs_set_toolbar_origin(int x, int y);

/* Shared Symbols / Stacker / Dictionary window size. False if never resized. */
bool ttime_prefs_get_navigator_size(int *width, int *height);
void ttime_prefs_set_navigator_size(int width, int height);

void ttime_prefs_set_accents(bool on);
void ttime_prefs_set_sanskrit(bool on);
void ttime_prefs_set_debug_keys(bool on);

/* Call when the settings file changes (another process wrote Preferences).
 * Safe to call more than once; only the last callback is kept. */
typedef void (*TTimePrefsChangedFn)(void);
void ttime_prefs_watch(TTimePrefsChangedFn fn);

/* CLI helpers. Names: start, precomposed, show_toolbar, style, accents, sanskrit,
 * debug_keys. start values: tibetan|latin|0|1. style: bubblegum|brutal|greentea|vessel.
 * Bools: 0/1, true/false, on/off.
 * get: writes value + newline to stdout; returns false if unknown.
 * set: returns false if unknown name or bad value. */
bool ttime_prefs_get_text(const char *name, char **out_owned);
bool ttime_prefs_set_text(const char *name, const char *value);
void ttime_prefs_list_names(void);

#ifdef __cplusplus
}
#endif

#endif
