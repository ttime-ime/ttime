/* An old Linux preferences file still loads, and a save does not drop keys
 * this program does not know. Build and run from scripts/test-host-traces.sh.
 *
 * The file has no version key, a style alias (brutalist), and two keys that are
 * not settings. After one save the alias is still readable, the unknown keys
 * are still there, and meta/version has been added. */
#include "prefs.h"
#include "ttime.h"

#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fail(const char *msg) {
    fprintf(stderr, "prefs-roundtrip: %s\n", msg);
    return 1;
}

int main(void) {
    char dir[] = "/tmp/ttime-prefs-XXXXXX";
    if (!mkdtemp(dir)) return fail("could not make a temp directory");
    if (setenv("XDG_CONFIG_HOME", dir, 1) != 0) return fail("setenv");

    char path[512];
    snprintf(path, sizeof path, "%s/t-time", dir);
    if (g_mkdir_with_parents(path, 0700) != 0) return fail("mkdir");
    snprintf(path, sizeof path, "%s/t-time/ibus.ini", dir);
    FILE *f = fopen(path, "w");
    if (!f) return fail("could not write the old file");
    fputs("[ui]\nstyle=brutalist\ncustom_note=keep-me\n[extra]\nhello=world\n", f);
    fclose(f);

    if (ttime_prefs_style() != 1) return fail("brutalist did not read as brutal");
    if (ttime_prefs_precomposed()) return fail("missing precomposed should be off");
    ttime_prefs_set_precomposed(true);
    if (!ttime_prefs_precomposed()) return fail("precomposed did not stick");

    GKeyFile *kf = g_key_file_new();
    if (!g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        g_key_file_unref(kf);
        return fail("could not re-read the file");
    }
    char *note = g_key_file_get_string(kf, "ui", "custom_note", NULL);
    char *hello = g_key_file_get_string(kf, "extra", "hello", NULL);
    char *style = g_key_file_get_string(kf, "ui", "style", NULL);
    int version = g_key_file_get_integer(kf, "meta", "version", NULL);
    const int ok = note && strcmp(note, "keep-me") == 0 && hello && strcmp(hello, "world") == 0 &&
                   style && strcmp(style, "brutalist") == 0 && version == ttime_settings_version();
    g_free(note);
    g_free(hello);
    g_free(style);
    g_key_file_unref(kf);
    if (!ok) return fail("save dropped a key, rewrote the style, or skipped the version");

    if (!ttime_prefs_set_text("style", "pink")) return fail("pink was refused");
    if (ttime_prefs_style() != 0) return fail("pink did not become bubblegum");
    if (!ttime_prefs_set_text("style", "killme")) return fail("killme was refused");
    if (ttime_prefs_style() != 4 || !ttime_prefs_killme())
        return fail("killme did not read back as style 4");
    if (!ttime_prefs_brutal() || ttime_prefs_consumer())
        return fail("killme must be brutal in colours and layout, not the flat family");
    if (!ttime_prefs_set_text("scheme", "tibetan-prc-ascii")) return fail("scheme alias refused");
    if (ttime_prefs_scheme() != 5) return fail("scheme id");
    if (ttime_prefs_set_text("scheme", "sambhota")) return fail("unknown scheme was stored");

    if (!ttime_prefs_set_text("start", "Latin") || !ttime_prefs_start_latin())
        return fail("start Latin was not stored");
    if (!ttime_prefs_set_text("start", "tibetan") || ttime_prefs_start_latin())
        return fail("start tibetan was not stored");
    if (!ttime_prefs_set_text("start", "1") || !ttime_prefs_start_latin())
        return fail("the digit 1 no longer means Latin");
    if (ttime_prefs_set_text("start", "maybe")) return fail("an unknown start was stored");

    printf("prefs-roundtrip: ok\n");
    return 0;
}
