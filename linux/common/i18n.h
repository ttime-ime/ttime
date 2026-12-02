/* Interface text for the Linux programs, read from the shared catalogue in ttime-core
 * (crates/ttime-core/data/i18n/en.po) through the C ABI. No sentence belongs in a C file:
 * ask for it by key. See docs/reference/localisation.md. */
#ifndef TTIME_LINUX_I18N_H
#define TTIME_LINUX_I18N_H

#ifdef __cplusplus
extern "C" {
#endif

/* The text for a key in the current language (English until a translation is added).
 * The pointer stays valid for the life of the process, so it can go straight into a
 * widget call. An unknown key returns the key itself. The language is taken from
 * LANGUAGE, LC_ALL, LC_MESSAGES or LANG the first time any function here is called. */
const char *ttime_tr(const char *key);

/* Like ttime_tr, with each {name} in the text replaced. Pass name, value pairs and end
 * with NULL: ttime_trf("about.version", "version", v, NULL). Free the result with g_free. */
char *ttime_trf(const char *key, ...) __attribute__((sentinel));

#ifdef __cplusplus
}
#endif

#endif
