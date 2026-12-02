#include "engine.h"

#include "lexicon_host.h"
#include "mode_toolbar.h"
#include "panel_theme.h"
#include "prefs.h"
#include "stacker_panel.h"
#include "symbols_panel.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gtk/gtk.h>

static IBusBus *bus = NULL;
static IBusFactory *factory = NULL;

/*
 * marinaMoji / mozc toolbar pattern: on Wayland (GNOME, KDE, ...), prefer the
 * X11 (XWayland) GDK backend when DISPLAY is set so floating chrome can use
 * override-redirect + InputHint=False without stealing keyboard focus (an
 * ordinary Wayland xdg_toplevel steals focus on show, triggers focus-out and
 * hides after the debounce, then repeats in a loop). Overwrite a session-wide
 * GDK_BACKEND=wayland, falling back to Wayland if X11 cannot connect. Must run
 * before gtk_init.
 */
static void maybe_prefer_x11_on_wayland(void) {
    const char *session = g_getenv("XDG_SESSION_TYPE");
    const char *wayland = g_getenv("WAYLAND_DISPLAY");
    const gboolean on_wayland =
        (session && g_ascii_strcasecmp(session, "wayland") == 0) || (wayland && wayland[0]);
    if (!on_wayland) return;
    const char *display = g_getenv("DISPLAY");
    if (!display || !display[0]) return;
    g_setenv("GDK_BACKEND", "x11,wayland", TRUE);
#ifdef GDK_WINDOWING_X11
    gdk_set_allowed_backends("x11,wayland");
#endif
}

/* Executed as a component: ibus-daemon starts us with --ibus. */
static void ibus_disconnected_cb(IBusBus *b, gpointer user_data) {
    (void)b;
    (void)user_data;
    symbols_panel_hide();
    stacker_panel_hide();
    mode_toolbar_hide();
    ibus_quit();
}

static void start_component(void) {
    maybe_prefer_x11_on_wayland();
    /* Converter (and any other GTK entry) must not load the IBus IM module: that
     * would call back into this same engine process (recursion / crash). Match
     * ttime-ui; convert_window also pins gtk-im-context-simple per text view. */
    g_setenv("GTK_IM_MODULE", "gtk-im-context-simple", TRUE);
    /* GTK shares the GLib loop with IBus (toolbar + Symbols / Stacker). Without a
     * display (ibus-daemon started before the session's, or on a console) gtk_init
     * would abort the engine; carry on without the toolbar and palettes instead. */
    const gboolean ui = gtk_init_check();
    if (!ui) g_warning("T-Time: no display for GTK; toolbar and palettes are off");
    ttime_engine_set_ui_available(ui);
    lexicon_host_ensure_loading();
    if (ui) {
        symbols_panel_ensure();
        stacker_panel_ensure();
        mode_toolbar_ensure();
        /* Preferences writes the same ini from another process; pick up style. */
        panel_theme_watch_prefs();
    }

    ibus_init();
    bus = ibus_bus_new();
    g_object_ref_sink(bus);

    if (!ibus_bus_is_connected(bus)) {
        g_warning("T-Time: not connected to IBus daemon");
        exit(1);
    }

    g_signal_connect(bus, "disconnected", G_CALLBACK(ibus_disconnected_cb), NULL);

    factory = ibus_factory_new(ibus_bus_get_connection(bus));
    g_object_ref_sink(factory);
    ibus_factory_add_engine(factory, "ttime", TTIME_TYPE_ENGINE);

    if (ibus_bus_request_name(bus, "org.freedesktop.IBus.TTime", 0) == 0) {
        g_warning("T-Time: could not request IBus bus name");
        exit(1);
    }

    ibus_main();
}

/* Settings from a terminal or a script; the input menu edits the same file. */
static void print_usage(void) {
    fprintf(stderr,
            "ibus-engine-ttime: the T-Time IBus engine (IBus starts it with --ibus).\n"
            "Settings are in the input menu; from a terminal (~/.config/t-time/ibus.ini):\n"
            "\n"
            "  ibus-engine-ttime --list             list setting names\n"
            "  ibus-engine-ttime --get NAME         print a setting\n"
            "  ibus-engine-ttime --set NAME=VALUE   change a setting\n"
            "\n"
            "start: tibetan|latin. Others: on/off, true/false, 1/0.\n");
}

static int run_cli(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        ttime_prefs_list_names();
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--get") == 0) {
        char *value = NULL;
        if (!ttime_prefs_get_text(argv[2], &value)) {
            fprintf(stderr, "unknown setting: %s\n", argv[2]);
            return 1;
        }
        printf("%s\n", value);
        g_free(value);
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--set") == 0) {
        char *eq = strchr(argv[2], '=');
        if (!eq || eq == argv[2]) {
            fprintf(stderr, "expected NAME=VALUE\n");
            return 1;
        }
        *eq = '\0';
        if (!ttime_prefs_set_text(argv[2], eq + 1)) {
            fprintf(stderr, "could not set %s (unknown name or bad value)\n", argv[2]);
            return 1;
        }
        return 0;
    }
    print_usage();
    return (argc == 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) ? 0 : 1;
}

int main(int argc, char **argv) {
    gboolean ibus = FALSE;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ibus") == 0) ibus = TRUE;
    }

    if (ibus) {
        start_component();
        return 0;
    }

    return run_cli(argc, argv);
}
