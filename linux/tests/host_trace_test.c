/* Scripted key traces through composer_host (the layer IBus and Fcitx5 share).
 *
 * Each .trace file is a list of commands, one per line; `#` starts a comment.
 *
 *   trace NAME              start a fresh composer host (settings reset first)
 *   scheme NAME             ewts | qwerty | otani | dzongkha | prc | prc-ascii
 *   precomposed 0|1         output form
 *   can_replace 0|1         whether the application can delete before the caret
 *   activate                focus arrives (applies the settings above, mode Tibetan)
 *   mode tibetan|latin      the toolbar mode button
 *   key SPEC [=> EXPECT]    send a key; with `=>`, check the outcome
 *   commit [=> insert="…"]  commit_all, and check the text
 *
 *   SPEC    [Mod+]...NAME   Mods: Shift Ctrl Alt AltGr Caps Super Release
 *           NAME            a US key label (a, 1, `, ;, space) or Return,
 *                           BackSpace, Escape, Tab, Left, Right, Up, Down,
 *                           Shift_L, Shift_R
 *   EXPECT  insert="…" marked="…" replacing="…" handled|unhandled
 *           A field left out is expected to be empty, unless no field is given at
 *           all, which checks only handled / unhandled. handled is the default.
 *
 * The keycode sent is the X keycode (evdev + 8) of the US key, so direct
 * layouts see the physical key, as Fcitx5 reports it. Exit status is non-zero
 * if any expectation fails. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <glib.h>

#include "composer_host.h"
#include "keynorm.h"
#include "prefs.h"

static int failures = 0;
static int checks = 0;
static const char *cur_file = "";
static int cur_line = 0;
static char cur_trace[128] = "";

static ComposerHost host;
static bool host_live = false;
static const char *scheme_name = "ewts";
static int precomposed = 0;
static int can_replace = 0;

static void fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "FAIL %s:%d [%s] ", cur_file, cur_line, cur_trace);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    failures++;
}

/* --- X keycode of a US key label --- */
static int x_keycode(char c) {
    static const char *rows[] = {"`1234567890-=", "qwertyuiop[]\\", "asdfghjkl;'", "zxcvbnm,./"};
    static const int first[] = {49, 24, 38, 52};
    /* The number row and the backslash key break the run of consecutive codes. */
    if (c == ' ') return 65;
    c = (char)tolower((unsigned char)c);
    if (c == 0) return 0;
    for (int r = 0; r < 4; r++) {
        const char *p = strchr(rows[r], c);
        if (!p) continue;
        int i = (int)(p - rows[r]);
        if (r == 0) return i == 0 ? 49 : 9 + i; /* ` is 49; 1..= are 10..21 */
        if (r == 1 && c == '\\') return 51;
        return first[r] + i;
    }
    return 0;
}

static void start_trace(const char *name) {
    if (host_live) composer_host_destroy(&host);
    snprintf(cur_trace, sizeof(cur_trace), "%s", name);
    scheme_name = "ewts";
    precomposed = 0;
    can_replace = 0;
    composer_host_init(&host);
    host_live = true;
}

static int scheme_id(const char *s) {
    static const char *names[] = {"ewts", "qwerty", "otani", "dzongkha", "prc", "prc-ascii"};
    for (int i = 0; i < 6; i++)
        if (strcmp(s, names[i]) == 0) return i;
    return -1;
}

static void set_mode(bool latin) {
    ttime_outcome o = composer_host_set_latin(&host, latin);
    ttime_outcome_free(&o);
}

static void activate(void) {
    int id = scheme_id(scheme_name);
    if (id < 0) {
        fail("unknown scheme '%s'", scheme_name);
        return;
    }
    ttime_prefs_set_scheme(id);
    ttime_prefs_set_precomposed(precomposed != 0);
    composer_host_set_can_replace(&host, can_replace != 0);
    composer_host_on_activate(&host);
    composer_host_reload_prefs(&host);
    /* The Tibetan/Latin mode last chosen is shared by every field in the process
     * (and so by every trace), so start each one in Tibetan. `mode latin` after
     * `activate` goes the other way. */
    set_mode(false);
}

/* Parses SPEC into keyval, keycode and modifiers. */
static int parse_spec(char *spec, uint32_t *keyval, uint32_t *keycode, uint32_t *mods) {
    *mods = 0;
    char *name = spec;
    for (;;) {
        char *plus = strchr(name, '+');
        if (!plus || plus == name || plus[1] == 0) break;
        *plus = 0;
        if (!strcmp(name, "Shift"))
            *mods |= TTIME_MOD_SHIFT;
        else if (!strcmp(name, "Ctrl"))
            *mods |= TTIME_MOD_CONTROL;
        else if (!strcmp(name, "Alt"))
            *mods |= TTIME_MOD_MOD1;
        else if (!strcmp(name, "AltGr"))
            *mods |= TTIME_MOD_MOD5;
        else if (!strcmp(name, "Caps"))
            *mods |= TTIME_MOD_LOCK;
        else if (!strcmp(name, "Super"))
            *mods |= TTIME_MOD_SUPER;
        else if (!strcmp(name, "Release"))
            *mods |= TTIME_MOD_RELEASE;
        else
            return -1;
        name = plus + 1;
    }
    static const struct {
        const char *n;
        uint32_t v;
    } named[] = {
        {"Return", TTIME_KEYVAL_Return},   {"BackSpace", TTIME_KEYVAL_BackSpace},
        {"Escape", TTIME_KEYVAL_Escape},   {"Tab", TTIME_KEYVAL_Tab},
        {"Left", TTIME_KEYVAL_Left},       {"Right", TTIME_KEYVAL_Right},
        {"Up", TTIME_KEYVAL_Up},           {"Down", TTIME_KEYVAL_Down},
        {"Shift_L", TTIME_KEYVAL_Shift_L}, {"Shift_R", TTIME_KEYVAL_Shift_R},
    };
    *keycode = 0;
    for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
        if (!strcmp(name, named[i].n)) {
            *keyval = named[i].v;
            return 0;
        }
    }
    if (!strcmp(name, "space")) {
        *keyval = ' ';
        *keycode = (uint32_t)x_keycode(' ');
        return 0;
    }
    if (name[0] && !name[1]) {
        char c = name[0];
        *keycode = (uint32_t)x_keycode(c);
        if (!*keycode) return -1;
        *keyval = (uint32_t)(((*mods & TTIME_MOD_SHIFT) && isalpha((unsigned char)c))
                                 ? toupper((unsigned char)c)
                                 : c);
        return 0;
    }
    return -1;
}

typedef struct {
    char insert[256], marked[256], replacing[256];
    bool handled;
    bool fields; /* any of insert/marked/replacing was given */
} Expect;

/* Reads `field="…"` pairs and handled|unhandled from the text after `=>`. */
static int parse_expect(const char *s, Expect *e) {
    memset(e, 0, sizeof(*e));
    e->handled = true;
    while (*s) {
        while (*s == ' ' || *s == '\t') s++;
        if (!*s) break;
        char *dest = NULL;
        size_t skip = 0;
        if (!strncmp(s, "insert=\"", 8))
            dest = e->insert, skip = 8, e->fields = true;
        else if (!strncmp(s, "marked=\"", 8))
            dest = e->marked, skip = 8, e->fields = true;
        else if (!strncmp(s, "replacing=\"", 11))
            dest = e->replacing, skip = 11, e->fields = true;
        else if (!strncmp(s, "handled", 7)) {
            e->handled = true;
            s += 7;
            continue;
        } else if (!strncmp(s, "unhandled", 9)) {
            e->handled = false;
            s += 9;
            continue;
        } else
            return -1;
        s += skip;
        size_t n = 0;
        while (*s && *s != '"' && n < 255) {
            if (*s == '\\' && s[1] == 'n') {
                dest[n++] = '\n';
                s += 2;
            } else {
                dest[n++] = *s++;
            }
        }
        if (*s != '"') return -1;
        s++;
        dest[n] = 0;
    }
    return 0;
}

static void check_str(const char *what, const char *want, const char *got) {
    checks++;
    if (strcmp(want, got ? got : "") != 0)
        fail("%s: expected \"%s\", got \"%s\"", what, want, got ? got : "");
}

static void do_key(char *rest) {
    char *arrow = strstr(rest, "=>");
    Expect want = {0};
    bool have = arrow != NULL;
    if (have) {
        *arrow = 0;
        if (parse_expect(arrow + 2, &want) != 0) {
            fail("cannot read expectation");
            return;
        }
    }
    char spec[64];
    if (sscanf(rest, "%63s", spec) != 1) {
        fail("key needs a SPEC");
        return;
    }
    char label[64];
    snprintf(label, sizeof(label), "%s", spec);
    uint32_t keyval, keycode, mods;
    if (parse_spec(spec, &keyval, &keycode, &mods) != 0) {
        fail("bad key spec '%s'", spec);
        return;
    }
    ttime_outcome out = {0};
    bool handled = composer_host_handle_key(&host, keyval, keycode, mods, &out);
    if (getenv("TRACE_VERBOSE")) {
        printf("%s:%d key %s => insert=\"%s\" marked=\"%s\" replacing=\"%s\" %s\n", cur_file,
               cur_line, label, out.insert ? out.insert : "", out.marked ? out.marked : "",
               out.replacing ? out.replacing : "", handled ? "handled" : "unhandled");
    }
    if (have) {
        /* A bare `handled` / `unhandled` checks only the flag. */
        if (want.fields) {
            check_str("insert", want.insert, out.insert);
            check_str("marked", want.marked, out.marked);
            check_str("replacing", want.replacing, out.replacing);
        }
        checks++;
        if (handled != want.handled) fail("handled: expected %d, got %d", want.handled, handled);
    }
    ttime_outcome_free(&out);
}

static void do_commit(char *rest) {
    char *text = composer_host_commit_all(&host);
    char *arrow = strstr(rest, "=>");
    if (arrow) {
        Expect want;
        if (parse_expect(arrow + 2, &want) != 0)
            fail("cannot read expectation");
        else
            check_str("commit", want.insert, text);
    }
    ttime_string_free(text);
}

static void run_file(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "cannot open %s\n", path);
        failures++;
        return;
    }
    cur_file = path;
    cur_line = 0;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        cur_line++;
        line[strcspn(line, "\r\n")] = 0;
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (!*s || *s == '#') continue;
        char *rest = strchr(s, ' ');
        if (rest)
            *rest++ = 0;
        else
            rest = s + strlen(s);
        while (*rest == ' ') rest++;
        if (!strcmp(s, "trace"))
            start_trace(rest);
        else if (!host_live)
            fail("'%s' before any 'trace'", s);
        else if (!strcmp(s, "scheme"))
            scheme_name = g_strdup(rest);
        else if (!strcmp(s, "precomposed"))
            precomposed = atoi(rest);
        else if (!strcmp(s, "can_replace"))
            can_replace = atoi(rest);
        else if (!strcmp(s, "activate"))
            activate();
        else if (!strcmp(s, "mode"))
            set_mode(!strcmp(rest, "latin"));
        else if (!strcmp(s, "key"))
            do_key(rest);
        else if (!strcmp(s, "commit"))
            do_commit(rest);
        else
            fail("unknown command '%s'", s);
    }
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s FILE.trace...\n", argv[0]);
        return 2;
    }
    /* Settings and the mode lock live under XDG_CONFIG_HOME: use a scratch one. */
    char *dir = g_dir_make_tmp("ttime-trace-XXXXXX", NULL);
    if (!dir) return 2;
    g_setenv("XDG_CONFIG_HOME", dir, TRUE);
    for (int i = 1; i < argc; i++) run_file(argv[i]);
    if (host_live) composer_host_destroy(&host);
    printf("host traces: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
