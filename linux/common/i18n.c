#include "i18n.h"

#include "prefs.h"
#include "ttime.h"

#include <glib.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static GHashTable *cache;
static gboolean language_chosen;
G_LOCK_DEFINE_STATIC(lock);

/* "bo_CN.UTF-8" -> "bo-CN"; the core normalises the rest. */
static char *language_tag(const char *spec) {
    char *tag = g_strdup(spec);
    char *cut = strpbrk(tag, ".@:");
    if (cut) *cut = '\0';
    for (char *p = tag; *p; p++)
        if (*p == '_') *p = '-';
    return tag;
}

static void choose_language(void) {
    if (language_chosen) return;
    language_chosen = TRUE;
    /* A language chosen in Settings wins over the locale. */
    char *pref = ttime_prefs_language();
    const gboolean chosen = strcmp(pref, "system") != 0 && ttime_i18n_set_language(pref);
    g_free(pref);
    if (chosen) return;
    static const char *const vars[] = {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"};
    for (size_t i = 0; i < G_N_ELEMENTS(vars); i++) {
        const char *v = g_getenv(vars[i]);
        if (!v || !v[0] || strcmp(v, "C") == 0 || strcmp(v, "POSIX") == 0) continue;
        gchar **parts = g_strsplit(v, ":", 0); /* LANGUAGE is a preference list */
        for (int j = 0; parts[j]; j++) {
            char *tag = language_tag(parts[j]);
            gboolean ok = tag[0] && ttime_i18n_set_language(tag);
            g_free(tag);
            if (ok) {
                g_strfreev(parts);
                return;
            }
        }
        g_strfreev(parts);
    }
}

const char *ttime_tr(const char *key) {
    G_LOCK(lock);
    choose_language();
    if (!cache) cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    const char *hit = g_hash_table_lookup(cache, key);
    if (!hit) {
        char *text = ttime_i18n_get(key);
        char *copy = g_strdup(text ? text : key);
        if (text) ttime_string_free(text);
        g_hash_table_insert(cache, g_strdup(key), copy);
        hit = copy;
    }
    G_UNLOCK(lock);
    return hit;
}

char *ttime_trf(const char *key, ...) {
    GString *out = g_string_new(ttime_tr(key));
    va_list ap;
    va_start(ap, key);
    for (const char *name = va_arg(ap, const char *); name; name = va_arg(ap, const char *)) {
        const char *value = va_arg(ap, const char *);
        char *needle = g_strdup_printf("{%s}", name);
        g_string_replace(out, needle, value ? value : "", 0);
        g_free(needle);
    }
    va_end(ap);
    return g_string_free(out, FALSE);
}
