#define _GNU_SOURCE /* dladdr */
#include "lexicon_host.h"

#include <dlfcn.h>

#include <stdio.h>
#include <string.h>

#include <glib.h>

static GMutex g_mu;
static ttime_lexicon *g_lex = NULL;
static gboolean g_started = FALSE;

static gchar *find_lexicon_path(void) {
    /* 1) Next to the engine binary (IBus dev build tree). */
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe) {
        char *dir = g_path_get_dirname(exe);
        char *cand = g_build_filename(dir, "iast-lexicon.tsv", NULL);
        g_free(dir);
        g_free(exe);
        if (g_file_test(cand, G_FILE_TEST_IS_REGULAR)) return cand;
        g_free(cand);
    }
    /* 1b) Next to the loaded module (the Fcitx5 addon lives in ttime.so, so the
     * executable above is fcitx5 itself). */
    {
        Dl_info info;
        if (dladdr((void *)find_lexicon_path, &info) && info.dli_fname) {
            char *dir = g_path_get_dirname(info.dli_fname);
            char *cand = g_build_filename(dir, "iast-lexicon.tsv", NULL);
            g_free(dir);
            if (g_file_test(cand, G_FILE_TEST_IS_REGULAR)) return cand;
            g_free(cand);
        }
    }
    /* 2) User install: ~/.local/share/ttime/iast-lexicon.tsv */
    {
        char *cand = g_build_filename(g_get_user_data_dir(), "ttime", "iast-lexicon.tsv", NULL);
        if (g_file_test(cand, G_FILE_TEST_IS_REGULAR)) return cand;
        g_free(cand);
    }
    /* 3) System package: /usr/share/ttime/… (and other XDG data dirs). */
    {
        const gchar *const *dirs = g_get_system_data_dirs();
        for (guint i = 0; dirs && dirs[i]; i++) {
            char *cand = g_build_filename(dirs[i], "ttime", "iast-lexicon.tsv", NULL);
            if (g_file_test(cand, G_FILE_TEST_IS_REGULAR)) return cand;
            g_free(cand);
        }
    }
    /* 4) Source tree relative to cwd (developers). */
    if (g_file_test("data/sanskrit/iast-lexicon.tsv", G_FILE_TEST_IS_REGULAR))
        return g_strdup("data/sanskrit/iast-lexicon.tsv");
    return NULL;
}

static gpointer load_thread(gpointer data) {
    (void)data;
    char *path = find_lexicon_path();
    if (!path) {
        g_warning("T-Time: iast-lexicon.tsv not found (Sanskrit suggestions off until installed)");
        return NULL;
    }
    gchar *bytes = NULL;
    gsize len = 0;
    GError *err = NULL;
    if (!g_file_get_contents(path, &bytes, &len, &err)) {
        g_warning("T-Time: could not read %s: %s", path, err ? err->message : "");
        g_clear_error(&err);
        g_free(path);
        return NULL;
    }
    g_free(path);
    if (len == 0 || len > 64 * 1024 * 1024) {
        g_free(bytes);
        return NULL;
    }

    ttime_lexicon *lex = ttime_lexicon_new((const uint8_t *)bytes, len);
    g_free(bytes);
    if (!lex) return NULL;

    g_mutex_lock(&g_mu);
    if (!g_lex) {
        g_lex = lex;
        lex = NULL;
    }
    g_mutex_unlock(&g_mu);
    if (lex) ttime_lexicon_free(lex);
    return NULL;
}

void lexicon_host_ensure_loading(void) {
    g_mutex_lock(&g_mu);
    if (g_started) {
        g_mutex_unlock(&g_mu);
        return;
    }
    g_started = TRUE;
    g_mutex_unlock(&g_mu);
    g_thread_new("ttime-lexicon", load_thread, NULL);
}

const ttime_lexicon *lexicon_host_get(void) {
    g_mutex_lock(&g_mu);
    ttime_lexicon *lex = g_lex;
    g_mutex_unlock(&g_mu);
    return lex;
}
