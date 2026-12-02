#include "convert_cli.h"

#include "prefs.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <glib.h>
#include <ttime.h>

enum { DIR_AUTO = 0, DIR_TO_TIBETAN = 1, DIR_TO_WYLIE = 2 };

static const char kUsage[] =
    "Usage: --convert [--to-tibetan|--to-wylie] < infile > outfile\n"
    "Reads UTF-8 from stdin and writes UTF-8 to stdout. Default direction: Auto\n"
    "(Tibetan script -> Wylie, otherwise Wylie -> Tibetan).\n";

static char *read_stdin_all(gsize *len_out) {
    GString *s = g_string_new(NULL);
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, stdin)) > 0) g_string_append_len(s, buf, (gssize)n);
    *len_out = s->len;
    return g_string_free(s, FALSE);
}

int convert_run_cli(int argc, char **argv) {
    gboolean is_convert = FALSE;
    gboolean want_help = FALSE;
    for (int i = 1; i < argc; i++) {
        if (g_strcmp0(argv[i], "--convert") == 0) is_convert = TRUE;
        if (g_strcmp0(argv[i], "--help") == 0) want_help = TRUE;
    }

    int direction = DIR_AUTO;
    gboolean have_direction = FALSE;
    gboolean bad = FALSE;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (g_strcmp0(a, "--convert") == 0 || g_strcmp0(a, "--help") == 0) {
            continue;
        } else if (g_strcmp0(a, "--to-tibetan") == 0 || g_strcmp0(a, "--to-wylie") == 0) {
            const int d = g_strcmp0(a, "--to-tibetan") == 0 ? DIR_TO_TIBETAN : DIR_TO_WYLIE;
            if (have_direction && d != direction) {
                fprintf(stderr, "--to-tibetan and --to-wylie cannot be combined\n");
                bad = TRUE;
            }
            direction = d;
            have_direction = TRUE;
            if (!is_convert) {
                fprintf(stderr, "%s needs --convert\n", a);
                bad = TRUE;
            }
        } else if (is_convert) {
            fprintf(stderr, "unknown option for --convert: %s\n", a);
            bad = TRUE;
        }
    }
    if (!is_convert && !bad) return -1;
    if (bad) {
        fputs(kUsage, stderr);
        return 2;
    }
    if (want_help) {
        fputs(kUsage, stdout);
        return 0;
    }
    if (isatty(STDIN_FILENO)) {
        fprintf(stderr, "--convert reads stdin; pipe or redirect input.\n");
        fputs(kUsage, stderr);
        return 2;
    }

    gsize len = 0;
    char *in = read_stdin_all(&len);
    if (strlen(in) != len || !g_utf8_validate(in, (gssize)len, NULL)) {
        fprintf(stderr, "input is not valid UTF-8 (or contains a NUL byte)\n");
        g_free(in);
        return 1;
    }
    int used = 0;
    char *out = ttime_convert_directed(in, ttime_prefs_precomposed(), direction, &used);
    g_free(in);
    if (!out) {
        fprintf(stderr, "conversion failed\n");
        return 1;
    }
    fputs(out, stdout);
    ttime_string_free(out);
    return 0;
}
