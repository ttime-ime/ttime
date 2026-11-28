#include "prefs.h"

#include <stdio.h>
#include <string.h>

#include <glib.h>

char *ttime_prefs_path(void) {
    return g_build_filename(g_get_user_config_dir(), "t-time", "ibus.ini", NULL);
}

static GKeyFile *load_keyfile(void) {
    GKeyFile *kf = g_key_file_new();
    char *path = ttime_prefs_path();
    g_key_file_load_from_file(kf, path, G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS,
                              NULL);
    g_free(path);
    return kf;
}

static bool save_keyfile(GKeyFile *kf) {
    char *path = ttime_prefs_path();
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    GError *err = NULL;
    const bool ok = g_key_file_save_to_file(kf, path, &err);
    if (!ok) {
        g_warning("T-Time: could not save %s: %s", path, err ? err->message : "");
        g_clear_error(&err);
    }
    g_free(dir);
    g_free(path);
    return ok;
}

bool ttime_prefs_start_latin(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const int start = g_key_file_get_integer(kf, "mode", "start", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return false;
    }
    return start == 1;
}

bool ttime_prefs_precomposed(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const gboolean on = g_key_file_get_boolean(kf, "output", "precomposed", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return false;
    }
    return on;
}

bool ttime_prefs_show_toolbar(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const gboolean on = g_key_file_get_boolean(kf, "ui", "show_toolbar", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return true; /* default on, like Windows */
    }
    return on;
}

bool ttime_prefs_accents(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const gboolean on = g_key_file_get_boolean(kf, "input", "accents", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return true; /* default on, like macOS */
    }
    return on;
}

bool ttime_prefs_sanskrit(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const gboolean on = g_key_file_get_boolean(kf, "input", "sanskrit", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return true; /* default on, like macOS */
    }
    return on;
}

bool ttime_prefs_debug_keys(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const gboolean on = g_key_file_get_boolean(kf, "debug", "keys", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return false;
    }
    return on;
}

void ttime_prefs_set_start_latin(bool latin) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_integer(kf, "mode", "start", latin ? 1 : 0);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

void ttime_prefs_set_precomposed(bool on) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_boolean(kf, "output", "precomposed", on);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

void ttime_prefs_set_show_toolbar(bool on) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_boolean(kf, "ui", "show_toolbar", on);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

void ttime_prefs_set_accents(bool on) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_boolean(kf, "input", "accents", on);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

void ttime_prefs_set_sanskrit(bool on) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_boolean(kf, "input", "sanskrit", on);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

void ttime_prefs_set_debug_keys(bool on) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_boolean(kf, "debug", "keys", on);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

static int parse_bool(const char *value, bool *out) {
    if (!value || !out) return 0;
    if (strcmp(value, "1") == 0 || g_ascii_strcasecmp(value, "true") == 0 ||
        g_ascii_strcasecmp(value, "on") == 0) {
        *out = true;
        return 1;
    }
    if (strcmp(value, "0") == 0 || g_ascii_strcasecmp(value, "false") == 0 ||
        g_ascii_strcasecmp(value, "off") == 0) {
        *out = false;
        return 1;
    }
    return 0;
}

bool ttime_prefs_get_text(const char *name, char **out_owned) {
    if (!name || !out_owned) return false;
    if (strcmp(name, "start") == 0) {
        *out_owned = g_strdup(ttime_prefs_start_latin() ? "latin" : "tibetan");
        return true;
    }
    if (strcmp(name, "precomposed") == 0) {
        *out_owned = g_strdup(ttime_prefs_precomposed() ? "true" : "false");
        return true;
    }
    if (strcmp(name, "show_toolbar") == 0) {
        *out_owned = g_strdup(ttime_prefs_show_toolbar() ? "true" : "false");
        return true;
    }
    if (strcmp(name, "accents") == 0) {
        *out_owned = g_strdup(ttime_prefs_accents() ? "true" : "false");
        return true;
    }
    if (strcmp(name, "sanskrit") == 0) {
        *out_owned = g_strdup(ttime_prefs_sanskrit() ? "true" : "false");
        return true;
    }
    if (strcmp(name, "debug_keys") == 0) {
        *out_owned = g_strdup(ttime_prefs_debug_keys() ? "true" : "false");
        return true;
    }
    return false;
}

bool ttime_prefs_set_text(const char *name, const char *value) {
    if (!name || !value) return false;
    if (strcmp(name, "start") == 0) {
        if (g_ascii_strcasecmp(value, "latin") == 0 || strcmp(value, "1") == 0) {
            ttime_prefs_set_start_latin(true);
            return true;
        }
        if (g_ascii_strcasecmp(value, "tibetan") == 0 || strcmp(value, "0") == 0) {
            ttime_prefs_set_start_latin(false);
            return true;
        }
        return false;
    }
    bool on = false;
    if (strcmp(name, "precomposed") == 0) {
        if (!parse_bool(value, &on)) return false;
        ttime_prefs_set_precomposed(on);
        return true;
    }
    if (strcmp(name, "show_toolbar") == 0) {
        if (!parse_bool(value, &on)) return false;
        ttime_prefs_set_show_toolbar(on);
        return true;
    }
    if (strcmp(name, "accents") == 0) {
        if (!parse_bool(value, &on)) return false;
        ttime_prefs_set_accents(on);
        return true;
    }
    if (strcmp(name, "sanskrit") == 0) {
        if (!parse_bool(value, &on)) return false;
        ttime_prefs_set_sanskrit(on);
        return true;
    }
    if (strcmp(name, "debug_keys") == 0) {
        if (!parse_bool(value, &on)) return false;
        ttime_prefs_set_debug_keys(on);
        return true;
    }
    return false;
}

void ttime_prefs_list_names(void) {
    puts("start");
    puts("precomposed");
    puts("show_toolbar");
    puts("accents");
    puts("sanskrit");
    puts("debug_keys");
}
