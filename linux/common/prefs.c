#include "prefs.h"

#include <stdio.h>
#include <string.h>

#include <gio/gio.h>
#include <glib.h>

#include "ttime.h"

/* The shared schema's name for a missing boolean. */
static bool default_is_true(const char *name) {
    const char *d = ttime_settings_default(name);
    return d && strcmp(d, "true") == 0;
}

/* Writes the schema's canonical spelling. False if the value is not allowed. */
static bool canonical(const char *name, const char *value, char *buf, size_t n) {
    return value && ttime_settings_canonical(name, value, buf, (int)n) == 1;
}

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
    /* Stamp the schema version the first time we save. An older file has no
     * version key and still loads. Keys this program does not know stay put,
     * because the whole file is loaded and written back. */
    if (!g_key_file_has_key(kf, "meta", "version", NULL))
        g_key_file_set_integer(kf, "meta", "version", ttime_settings_version());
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
        const char *d = ttime_settings_default("start");
        return d && strcmp(d, "latin") == 0;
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
        return default_is_true("precomposed");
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
        return default_is_true("show_toolbar");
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
        return default_is_true("accents");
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
        return default_is_true("sanskrit");
    }
    return on;
}

int ttime_prefs_scheme(void) {
    GKeyFile *kf = load_keyfile();
    GError *err = NULL;
    char *s = g_key_file_get_string(kf, "input", "scheme", &err);
    g_key_file_unref(kf);
    if (err || !s) {
        g_clear_error(&err);
        g_free(s);
        const char *d = ttime_settings_default("scheme");
        const int i = d ? ttime_settings_index("scheme", d) : 0;
        return i < 0 ? 0 : i;
    }
    char canon[32];
    const int scheme =
        canonical("scheme", s, canon, sizeof canon) ? ttime_settings_index("scheme", canon) : 0;
    g_free(s);
    return scheme < 0 ? 0 : scheme;
}

static const char *scheme_name(int scheme) {
    const char *name = ttime_settings_value("scheme", scheme);
    return name ? name : "ewts";
}

void ttime_prefs_set_scheme(int scheme) {
    const char *name = scheme_name(scheme);
    GKeyFile *kf = load_keyfile();
    g_key_file_set_string(kf, "input", "scheme", name);
    save_keyfile(kf);
    g_key_file_unref(kf);
}

int ttime_prefs_language_index(void) {
    GKeyFile *kf = load_keyfile();
    char *s = g_key_file_get_string(kf, "ui", "language", NULL);
    g_key_file_unref(kf);
    char canon[32];
    int index = 0; /* system */
    if (s && canonical("language", s, canon, sizeof canon)) {
        const int i = ttime_settings_index("language", canon);
        if (i >= 0) index = i;
    }
    g_free(s);
    return index;
}

char *ttime_prefs_language(void) {
    const char *name = ttime_settings_value("language", ttime_prefs_language_index());
    return g_strdup(name ? name : "system");
}

void ttime_prefs_set_language_index(int index) {
    const char *name = ttime_settings_value("language", index);
    GKeyFile *kf = load_keyfile();
    g_key_file_set_string(kf, "ui", "language", name ? name : "system");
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
        return default_is_true("debug_keys");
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
    char canon[32];
    if (style && canonical("style", style, canon, sizeof canon)) {
        const int i = ttime_settings_index("style", canon);
        if (i >= 0) result = i;
    } else {
        const char *d = ttime_settings_default("style");
        const int i = d ? ttime_settings_index("style", d) : 0;
        if (i >= 0) result = i;
    }
    g_free(style);
    return result;
}

/* killme (4) is Brutalist in every respect but its logo and pictures. */
bool ttime_prefs_brutal(void) {
    const int style = ttime_prefs_style();
    return style == 1 || style == 4;
}

bool ttime_prefs_greentea(void) { return ttime_prefs_style() == 2; }

bool ttime_prefs_vessel(void) { return ttime_prefs_style() == 3; }

bool ttime_prefs_killme(void) { return ttime_prefs_style() == 4; }

bool ttime_prefs_consumer(void) {
    const int style = ttime_prefs_style();
    return style == 2 || style == 3;
}

const char *ttime_prefs_style_name(int style) {
    const char *name = ttime_settings_value("style", style);
    if (name) return name;
    const char *d = ttime_settings_default("style");
    return d ? d : "bubblegum";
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

static int parse_bool(const char *name, const char *value, bool *out) {
    char canon[16];
    if (!out || !canonical(name, value, canon, sizeof canon)) return 0;
    *out = strcmp(canon, "true") == 0;
    return 1;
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
    if (strcmp(name, "language") == 0) {
        *out_owned = ttime_prefs_language();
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
        char canon[16];
        if (canonical("start", value, canon, sizeof canon)) {
            ttime_prefs_set_start_latin(strcmp(canon, "latin") == 0);
            return true;
        }
        /* The digits are this shell's own: `--set start 1` has always meant Latin,
         * and the core's list only has the words. */
        if (strcmp(value, "1") == 0 || strcmp(value, "0") == 0) {
            ttime_prefs_set_start_latin(value[0] == '1');
            return true;
        }
        return false;
    }
    bool on = false;
    if (strcmp(name, "precomposed") == 0) {
        if (!parse_bool("precomposed", value, &on)) return false;
        ttime_prefs_set_precomposed(on);
        return true;
    }
    if (strcmp(name, "show_toolbar") == 0) {
        if (!parse_bool("show_toolbar", value, &on)) return false;
        ttime_prefs_set_show_toolbar(on);
        return true;
    }
    if (strcmp(name, "style") == 0) {
        char canon[32];
        if (!canonical("style", value, canon, sizeof canon)) return false;
        const int i = ttime_settings_index("style", canon);
        if (i < 0) return false;
        ttime_prefs_set_style(i);
        return true;
    }
    if (strcmp(name, "accents") == 0) {
        if (!parse_bool("accents", value, &on)) return false;
        ttime_prefs_set_accents(on);
        return true;
    }
    if (strcmp(name, "sanskrit") == 0) {
        if (!parse_bool("sanskrit", value, &on)) return false;
        ttime_prefs_set_sanskrit(on);
        return true;
    }
    if (strcmp(name, "debug_keys") == 0) {
        if (!parse_bool("debug_keys", value, &on)) return false;
        ttime_prefs_set_debug_keys(on);
        return true;
    }
    if (strcmp(name, "language") == 0) {
        char canon[32];
        if (!canonical("language", value, canon, sizeof canon)) return false;
        const int i = ttime_settings_index("language", canon);
        if (i < 0) return false;
        ttime_prefs_set_language_index(i);
        return true;
    }
    if (strcmp(name, "scheme") == 0) {
        char canon[32];
        if (!canonical("scheme", value, canon, sizeof canon)) return false;
        const int i = ttime_settings_index("scheme", canon);
        if (i < 0) return false;
        ttime_prefs_set_scheme(i);
        return true;
    }
    return false;
}

void ttime_prefs_list_names(void) {
    const int n = ttime_settings_count();
    for (int i = 0; i < n; i++) {
        const char *name = ttime_settings_name(i);
        if (name) puts(name);
    }
}
