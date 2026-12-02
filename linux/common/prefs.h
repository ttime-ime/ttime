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

/* Defaults and the allowed values come from the shared schema
 * (ttime_settings_* in ttime.h). */
bool ttime_prefs_start_latin(void);
bool ttime_prefs_precomposed(void);
bool ttime_prefs_show_toolbar(void);
/* False is bubblegum (the default), true is brutalist or killme, which looks the same. */
bool ttime_prefs_brutal(void);
/* GreenTea (white and green). Brutal and GreenTea are never both true. */
bool ttime_prefs_greentea(void);
/* Vessel (cream, near-black and red). */
bool ttime_prefs_vessel(void);
/* killme: Brutalist, with its own logo and pictures. ttime_prefs_brutal() is also true. */
bool ttime_prefs_killme(void);
/* GreenTea or Vessel: the two looks that share one flat layout. */
bool ttime_prefs_consumer(void);
/* "bubblegum", "brutal", "greentea", "vessel" or "killme" for 0..4. */
const char *ttime_prefs_style_name(int style);
/* 0 bubblegum, 1 brutal, 2 greentea, 3 vessel, 4 killme. */
int ttime_prefs_style(void);
void ttime_prefs_set_style(int style);
bool ttime_prefs_accents(void);
bool ttime_prefs_sanskrit(void);
bool ttime_prefs_debug_keys(void);
/* 0 EWTS, 1 Tibetan QWERTY, 2 Tibetan Otani. */
int ttime_prefs_scheme(void);
void ttime_prefs_set_scheme(int scheme);
/* The interface language: "system" (follow the locale) or the tag of a shipped translation
 * ("fr"). Heap string; free with g_free. The choice applies the next time a T-Time program
 * starts. The index is the shared schema's: 0 system, then one per language. */
char *ttime_prefs_language(void);
int ttime_prefs_language_index(void);
void ttime_prefs_set_language_index(int index);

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
 * debug_keys, scheme, language. start values: tibetan|latin|0|1. style:
 * bubblegum|brutal|greentea|vessel|killme. Bools: 0/1, true/false, on/off. get: writes value +
 * newline to stdout; returns false if unknown. set: returns false if unknown name or bad value. */
bool ttime_prefs_get_text(const char *name, char **out_owned);
bool ttime_prefs_set_text(const char *name, const char *value);
void ttime_prefs_list_names(void);

#ifdef __cplusplus
}
#endif

#endif
