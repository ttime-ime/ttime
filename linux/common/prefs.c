#include "prefs.h"

#include <stdio.h>
#include <string.h>

#include <gio/gio.h>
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

int ttime_prefs_scheme(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    char *s = g_key_file_get_string(kf, "input", "scheme", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return 0;
    }
    int scheme = 0;
    if (s && (g_ascii_strcasecmp(s, "qwerty") == 0 || g_ascii_strcasecmp(s, "tibetan-qwerty") == 0))
        scheme = 1;
    else if (s &&
             (g_ascii_strcasecmp(s, "otani") == 0 || g_ascii_strcasecmp(s, "tibetan-otani") == 0))
        scheme = 2;
    else if (s && g_ascii_strcasecmp(s, "dzongkha") == 0)
        scheme = 3;
    else if (s && (g_ascii_strcasecmp(s, "prc") == 0 || g_ascii_strcasecmp(s, "tibetan-prc") == 0))
        scheme = 4;
    else if (s && (g_ascii_strcasecmp(s, "prc-ascii") == 0 ||
                   g_ascii_strcasecmp(s, "tibetan-prc-ascii") == 0))
        scheme = 5;
    g_free(s);
    return scheme;
}

static const char *scheme_name(int scheme) {
    switch (scheme) {
    case 1:
        return "qwerty";
    case 2:
        return "otani";
    case 3:
        return "dzongkha";
    case 4:
        return "prc";
    case 5:
        return "prc-ascii";
    default:
        return "ewts";
    }
}

void ttime_prefs_set_scheme(int scheme) {
    const char *name = scheme_name(scheme);
    GKeyFile *kf = load_keyfile();
    g_key_file_set_string(kf, "input", "scheme", name);
    save_keyfile(kf);
    g_key_file_unref(kf);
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

int ttime_prefs_style(void) {
    GKeyFile *kf = load_keyfile();
    char *style = g_key_file_get_string(kf, "ui", "style", NULL);
    g_key_file_unref(kf);
    int result = 0;
    if (style &&
        (g_ascii_strcasecmp(style, "brutal") == 0 || g_ascii_strcasecmp(style, "brutalist") == 0))
        result = 1;
    else if (style && (g_ascii_strcasecmp(style, "greentea") == 0 ||
                       g_ascii_strcasecmp(style, "green") == 0))
        result = 2;
    else if (style && g_ascii_strcasecmp(style, "vessel") == 0)
        result = 3;
    g_free(style);
    return result;
}

bool ttime_prefs_brutal(void) { return ttime_prefs_style() == 1; }

bool ttime_prefs_greentea(void) { return ttime_prefs_style() == 2; }

bool ttime_prefs_vessel(void) { return ttime_prefs_style() == 3; }

bool ttime_prefs_consumer(void) {
    const int style = ttime_prefs_style();
    return style == 2 || style == 3;
}

const char *ttime_prefs_style_name(int style) {
    return style == 1 ? "brutal" : style == 2 ? "greentea" : style == 3 ? "vessel" : "bubblegum";
}

void ttime_prefs_set_style(int style) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_string(kf, "ui", "style", ttime_prefs_style_name(style));
    save_keyfile(kf);
    g_key_file_unref(kf);
}

void ttime_prefs_set_brutal(bool brutal) { ttime_prefs_set_style(brutal ? 1 : 0); }

void ttime_prefs_set_show_toolbar(bool on) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_boolean(kf, "ui", "show_toolbar", on);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

bool ttime_prefs_get_toolbar_origin(int *x, int *y) {
    if (!x || !y) return false;
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const int ox = g_key_file_get_integer(kf, "ui", "toolbar_x", &err);
    if (err) {
        g_error_free(err);
        g_key_file_unref(kf);
        return false;
    }
    const int oy = g_key_file_get_integer(kf, "ui", "toolbar_y", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return false;
    }
    *x = ox;
    *y = oy;
    return true;
}

void ttime_prefs_set_toolbar_origin(int x, int y) {
    GKeyFile *kf = load_keyfile();
    g_key_file_set_integer(kf, "ui", "toolbar_x", x);
    g_key_file_set_integer(kf, "ui", "toolbar_y", y);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

bool ttime_prefs_get_navigator_size(int *width, int *height) {
    if (!width || !height) return false;
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    const int w = g_key_file_get_integer(kf, "ui", "navigator_width", &err);
    if (err) {
        g_error_free(err);
        g_key_file_unref(kf);
        return false;
    }
    const int h = g_key_file_get_integer(kf, "ui", "navigator_height", &err);
    g_key_file_unref(kf);
    if (err) {
        g_error_free(err);
        return false;
    }
    if (w < 200 || h < 200) return false;
    *width = w;
    *height = h;
    return true;
}

void ttime_prefs_set_navigator_size(int width, int height) {
    if (width < 200 || height < 200) return;
    GKeyFile *kf = load_keyfile();
    g_key_file_set_integer(kf, "ui", "navigator_width", width);
    g_key_file_set_integer(kf, "ui", "navigator_height", height);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

static TTimePrefsChangedFn prefs_changed_fn = NULL;
static GFileMonitor *prefs_monitor = NULL;
static guint prefs_debounce_id = 0;

static gboolean prefs_changed_idle(gpointer user_data) {
    (void)user_data;
    prefs_debounce_id = 0;
    if (prefs_changed_fn) prefs_changed_fn();
    return G_SOURCE_REMOVE;
}

static void on_prefs_file_changed(GFileMonitor *monitor, GFile *file, GFile *other,
                                  GFileMonitorEvent event, gpointer user_data) {
    (void)monitor;
    (void)file;
    (void)other;
    (void)user_data;
    if (event != G_FILE_MONITOR_EVENT_CHANGED && event != G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT &&
        event != G_FILE_MONITOR_EVENT_CREATED)
        return;
    /* Preferences and the engine both write this file; coalesce bursts. */
    if (prefs_debounce_id) g_source_remove(prefs_debounce_id);
    prefs_debounce_id = g_timeout_add(150, prefs_changed_idle, NULL);
}

void ttime_prefs_watch(TTimePrefsChangedFn fn) {
    prefs_changed_fn = fn;
    if (prefs_monitor) return;
    char *path = ttime_prefs_path();
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    /* Touch the file so the monitor has something to watch before the first save. */
    if (!g_file_test(path, G_FILE_TEST_EXISTS)) {
        GKeyFile *kf = g_key_file_new();
        save_keyfile(kf);
        g_key_file_unref(kf);
    }
    GFile *file = g_file_new_for_path(path);
    prefs_monitor = g_file_monitor_file(file, G_FILE_MONITOR_NONE, NULL, NULL);
    g_object_unref(file);
    if (prefs_monitor)
        g_signal_connect(prefs_monitor, "changed", G_CALLBACK(on_prefs_file_changed), NULL);
    g_free(dir);
    g_free(path);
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
    if (strcmp(name, "style") == 0) {
        const int style = ttime_prefs_style();
        *out_owned = g_strdup(ttime_prefs_style_name(style));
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
    if (strcmp(name, "scheme") == 0) {
        const int scheme = ttime_prefs_scheme();
        *out_owned = g_strdup(scheme_name(scheme));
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
    if (strcmp(name, "style") == 0) {
        if (g_ascii_strcasecmp(value, "brutal") == 0 ||
            g_ascii_strcasecmp(value, "brutalist") == 0) {
            ttime_prefs_set_brutal(true);
            return true;
        }
        if (g_ascii_strcasecmp(value, "greentea") == 0 || g_ascii_strcasecmp(value, "green") == 0) {
            ttime_prefs_set_style(2);
            return true;
        }
        if (g_ascii_strcasecmp(value, "vessel") == 0) {
            ttime_prefs_set_style(3);
            return true;
        }
        if (g_ascii_strcasecmp(value, "bubblegum") == 0 || g_ascii_strcasecmp(value, "pink") == 0) {
            ttime_prefs_set_brutal(false);
            return true;
        }
        return false;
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
    if (strcmp(name, "scheme") == 0) {
        if (g_ascii_strcasecmp(value, "ewts") == 0) {
            ttime_prefs_set_scheme(0);
            return true;
        }
        if (g_ascii_strcasecmp(value, "qwerty") == 0 ||
            g_ascii_strcasecmp(value, "tibetan-qwerty") == 0) {
            ttime_prefs_set_scheme(1);
            return true;
        }
        if (g_ascii_strcasecmp(value, "otani") == 0 ||
            g_ascii_strcasecmp(value, "tibetan-otani") == 0) {
            ttime_prefs_set_scheme(2);
            return true;
        }
        if (g_ascii_strcasecmp(value, "dzongkha") == 0) {
            ttime_prefs_set_scheme(3);
            return true;
        }
        if (g_ascii_strcasecmp(value, "prc") == 0 ||
            g_ascii_strcasecmp(value, "tibetan-prc") == 0) {
            ttime_prefs_set_scheme(4);
            return true;
        }
        if (g_ascii_strcasecmp(value, "prc-ascii") == 0 ||
            g_ascii_strcasecmp(value, "tibetan-prc-ascii") == 0) {
            ttime_prefs_set_scheme(5);
            return true;
        }
        return false;
    }
    return false;
}

void ttime_prefs_list_names(void) {
    puts("start");
    puts("precomposed");
    puts("show_toolbar");
    puts("style");
    puts("accents");
    puts("sanskrit");
    puts("debug_keys");
    puts("scheme");
}
