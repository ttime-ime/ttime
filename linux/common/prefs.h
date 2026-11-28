/* T-Time preferences, set from the IBus input menu or `ibus-engine-ttime --set`.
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
bool ttime_prefs_accents(void);
bool ttime_prefs_sanskrit(void);
bool ttime_prefs_debug_keys(void);

void ttime_prefs_set_start_latin(bool latin);
void ttime_prefs_set_precomposed(bool on);
void ttime_prefs_set_show_toolbar(bool on);
void ttime_prefs_set_accents(bool on);
void ttime_prefs_set_sanskrit(bool on);
void ttime_prefs_set_debug_keys(bool on);

/* CLI helpers. Names: start, precomposed, show_toolbar, accents, sanskrit, debug_keys.
 * start values: tibetan|latin|0|1. Bools: 0/1, true/false, on/off.
 * get: writes value + newline to stdout; returns false if unknown.
 * set: returns false if unknown name or bad value. */
bool ttime_prefs_get_text(const char *name, char **out_owned);
bool ttime_prefs_set_text(const char *name, const char *value);
void ttime_prefs_list_names(void);

#ifdef __cplusplus
}
#endif

#endif
