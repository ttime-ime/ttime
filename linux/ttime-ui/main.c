/* ttime-ui — out-of-process GTK chrome for Linux IMEs (toolbar, Symbols,
 * Stacker, Dictionary). Owns its own GLib/GTK main loop so fcitx5 does not.
 *
 * Speak NDJSON on a Unix socket ($XDG_RUNTIME_DIR/ttime/ui.sock). */
#include "composer_host.h"
#include "convert_cli.h"
#include "convert_window.h"
#include "dictionary_panel.h"
#include "host.h"
#include "keynorm.h"
#include "lexicon_host.h"
#include "mode_toolbar.h"
#include "navigator.h"
#include "panel_theme.h"
#include "prefs.h"
#include "stacker_panel.h"
#include "symbols_panel.h"
#include "ui_ipc.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

#include <gio/gio.h>
#include <gio/gunixsocketaddress.h>
#include <glib-unix.h>
#include <glib.h>
#include <gtk/gtk.h>

typedef struct CtxHost {
    TTimeHost base;
    char *id;
    int refcount;
} CtxHost;

/* One composer for Dictionary search typing in this process (engine has its own). */
static ComposerHost g_dict_composer;
static gboolean g_dict_composer_ready = FALSE;

static GHashTable *g_hosts = NULL; /* id → CtxHost* */

static void ensure_dict_composer(void) {
    if (g_dict_composer_ready) return;
    lexicon_host_ensure_loading();
    composer_host_init(&g_dict_composer);
    composer_host_set_can_replace(&g_dict_composer, FALSE);
    composer_host_on_activate(&g_dict_composer);
    g_dict_composer_ready = TRUE;
}

static void sync_dict_latin(bool latin) {
    ensure_dict_composer();
    if (composer_host_is_latin(&g_dict_composer) == latin) return;
    ttime_outcome out = composer_host_set_latin(&g_dict_composer, latin);
    ttime_outcome_free(&out);
}
static GSocketConnection *g_conn = NULL;
static GDataInputStream *g_in = NULL;
static GOutputStream *g_out = NULL;
static GMutex g_write_mu;
static GMainLoop *g_loop = NULL;
static guint g_idle_quit_id = 0;
static char *g_sock_path = NULL; /* removed on every way out */
static int g_lock_fd = -1;       /* held for the helper's lifetime */
/* Quit if the engine stays disconnected this long (no PID kill from fcitx5). */
static const guint kIdleQuitMs = 30 * 1000;

static gboolean on_idle_quit(gpointer data) {
    (void)data;
    g_idle_quit_id = 0;
    if (g_conn) return G_SOURCE_REMOVE;
    if (g_loop) g_main_loop_quit(g_loop);
    return G_SOURCE_REMOVE;
}

static void cancel_idle_quit(void) {
    if (g_idle_quit_id) {
        g_source_remove(g_idle_quit_id);
        g_idle_quit_id = 0;
    }
}

static void arm_idle_quit(void) {
    cancel_idle_quit();
    g_idle_quit_id = g_timeout_add(kIdleQuitMs, on_idle_quit, NULL);
}

static void send_msg(TTimeUiMsg *msg) {
    if (!msg || !g_out) {
        ttime_ui_msg_free(msg);
        return;
    }
    char *line = ttime_ui_msg_to_line(msg);
    ttime_ui_msg_free(msg);
    if (!line) return;
    g_mutex_lock(&g_write_mu);
    gsize written = 0;
    GError *err = NULL;
    if (!g_output_stream_write_all(g_out, line, strlen(line), &written, NULL, &err)) {
        g_warning("T-Time UI: write failed: %s", err ? err->message : "?");
        g_clear_error(&err);
    }
    g_mutex_unlock(&g_write_mu);
    g_free(line);
}

static CtxHost *host_from_base(TTimeHost *base) { return (CtxHost *)base; }

/* Hand queued Symbols/Stacker text to the engine as soon as the panel hides.
 * The engine defers commitString until the document IC has focus (Wayland). */
static void flush_queued_inserts(void) {
    TTimeHost *host = NULL;
    char *queued = symbols_panel_take_queued_any(&host);
    if (!queued) queued = stacker_panel_take_queued_any(&host);
    if (!queued) return;
    if (host) {
        CtxHost *h = host_from_base(host);
        TTimeUiMsg *out = ttime_ui_msg_new("insert");
        ttime_ui_msg_set_str(out, "ctx", h->id);
        ttime_ui_msg_set_str(out, "text", queued);
        send_msg(out);
        ttime_host_unref(host);
    }
    g_free(queued);
}

static void on_panel_visibility(bool visible) {
    if (!visible) flush_queued_inserts();
    TTimeUiMsg *msg = ttime_ui_msg_new("panel_visible");
    ttime_ui_msg_set_bool(msg, "visible", visible);
    send_msg(msg);
}

static void host_ref(TTimeHost *base) {
    CtxHost *h = host_from_base(base);
    h->refcount++;
}

static void host_unref(TTimeHost *base) {
    CtxHost *h = host_from_base(base);
    if (--h->refcount > 0) return;
    /* Keep the table entry until drop_ctx so a queued_host can still match. */
}

static void host_set_latin(TTimeHost *base, bool latin) {
    CtxHost *h = host_from_base(base);
    TTimeUiMsg *msg = ttime_ui_msg_new("set_latin");
    ttime_ui_msg_set_str(msg, "ctx", h->id);
    ttime_ui_msg_set_bool(msg, "latin", latin);
    send_msg(msg);
}

static void host_toggle_lock(TTimeHost *base) {
    CtxHost *h = host_from_base(base);
    TTimeUiMsg *msg = ttime_ui_msg_new("toggle_lock");
    ttime_ui_msg_set_str(msg, "ctx", h->id);
    send_msg(msg);
}

static void host_open_symbols(TTimeHost *base) {
    CtxHost *h = host_from_base(base);
    TTimeUiMsg *msg = ttime_ui_msg_new("request_open_symbols");
    ttime_ui_msg_set_str(msg, "ctx", h->id);
    send_msg(msg);
}

static void host_open_stacker(TTimeHost *base) {
    CtxHost *h = host_from_base(base);
    TTimeUiMsg *msg = ttime_ui_msg_new("request_open_stacker");
    ttime_ui_msg_set_str(msg, "ctx", h->id);
    send_msg(msg);
}

static void host_open_dictionary(TTimeHost *base) {
    CtxHost *h = host_from_base(base);
    TTimeUiMsg *msg = ttime_ui_msg_new("request_open_dictionary");
    ttime_ui_msg_set_str(msg, "ctx", h->id);
    send_msg(msg);
}

static void host_open_convert(TTimeHost *base) {
    CtxHost *h = host_from_base(base);
    TTimeUiMsg *msg = ttime_ui_msg_new("request_open_convert");
    ttime_ui_msg_set_str(msg, "ctx", h->id);
    send_msg(msg);
}

static bool host_compose_dictionary_key(TTimeHost *base, unsigned keyval, unsigned keycode,
                                        unsigned modifiers, char **insert, char **marked) {
    CtxHost *h = host_from_base(base);
    ensure_dict_composer();
    if (insert) *insert = NULL;
    if (marked) *marked = NULL;

    const bool was_latin = composer_host_is_latin(&g_dict_composer);
    ttime_outcome outcome = {0};
    const bool handled =
        composer_host_handle_key(&g_dict_composer, keyval, keycode, modifiers, &outcome);
    const bool has_insert = outcome.insert && outcome.insert[0];
    const bool has_marked = outcome.marked && outcome.marked[0];
    if (insert && outcome.insert) *insert = g_strdup(outcome.insert);
    if (marked) *marked = g_strdup(outcome.marked ? outcome.marked : "");
    ttime_outcome_free(&outcome);

    const bool now_latin = composer_host_is_latin(&g_dict_composer);
    if (was_latin != now_latin) {
        mode_toolbar_set_state(now_latin, composer_host_is_locked());
        host_set_latin(&h->base, now_latin);
    } else {
        mode_toolbar_set_state(now_latin, composer_host_is_locked());
    }
    (void)composer_host_take_symbols_toggle(&g_dict_composer);
    return handled || has_insert || has_marked;
}

static const TTimeHostClass kHostClass = {
    .ref = host_ref,
    .unref = host_unref,
    .set_latin = host_set_latin,
    .toggle_lock = host_toggle_lock,
    .open_symbols = host_open_symbols,
    .open_stacker = host_open_stacker,
    .open_dictionary = host_open_dictionary,
    .open_convert = host_open_convert,
    .compose_dictionary_key = host_compose_dictionary_key,
};

static CtxHost *ensure_host(const char *id) {
    if (!id || !id[0]) return NULL;
    if (!g_hosts) g_hosts = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    CtxHost *h = g_hash_table_lookup(g_hosts, id);
    if (h) return h;
    h = g_new0(CtxHost, 1);
    h->base.klass = &kHostClass;
    h->id = g_strdup(id);
    h->refcount = 1;
    g_hash_table_insert(g_hosts, g_strdup(id), h);
    return h;
}

/* Free one host. When hide_owned is TRUE, hide toolbar/panels only if they
 * still point at this host (closing another app's IC must not tear ours down). */
static void free_host(CtxHost *h, gboolean hide_owned) {
    if (!h) return;
    symbols_panel_drop_queued_for(&h->base);
    stacker_panel_drop_queued_for(&h->base);
    if (hide_owned) {
        if (navigator_owns_host(&h->base)) navigator_hide();
        if (mode_toolbar_owns_host(&h->base)) mode_toolbar_hide();
    }
    g_free(h->id);
    g_free(h);
}

static void drop_host(const char *id) {
    if (!g_hosts || !id) return;
    CtxHost *h = g_hash_table_lookup(g_hosts, id);
    if (!h) return;
    g_hash_table_remove(g_hosts, id);
    free_host(h, TRUE);
}

static void clear_all_hosts(void) {
    if (!g_hosts) return;
    GHashTableIter it;
    gpointer key, value;
    g_hash_table_iter_init(&it, g_hosts);
    while (g_hash_table_iter_next(&it, &key, &value)) {
        g_hash_table_iter_remove(&it);
        free_host(value, FALSE);
    }
}

static void hide_all_ui(void) {
    symbols_panel_hide();
    stacker_panel_hide();
    dictionary_panel_hide();
    mode_toolbar_hide();
}

static void handle_engine_msg(TTimeUiMsg *msg) {
    const char *op = ttime_ui_msg_op(msg);
    const char *ctx = ttime_ui_msg_get_str(msg, "ctx");
    if (!op) return;

    if (g_strcmp0(op, "hide_all") == 0) {
        hide_all_ui();
        return;
    }
    if (g_strcmp0(op, "toolbar_focus_out") == 0) {
        mode_toolbar_on_focus_out();
        return;
    }
    if (g_strcmp0(op, "drop_ctx") == 0) {
        drop_host(ctx);
        return;
    }
    if (g_strcmp0(op, "key") == 0) {
        navigator_handle_key((guint)ttime_ui_msg_get_int(msg, "keyval"),
                             (guint)ttime_ui_msg_get_int(msg, "keycode"),
                             (guint)ttime_ui_msg_get_int(msg, "modifiers"));
        return;
    }

    CtxHost *h = ensure_host(ctx);
    if (!h) return;

    if (g_strcmp0(op, "show_toolbar") == 0) {
        mode_toolbar_sync(&h->base, ttime_ui_msg_get_bool(msg, "latin"),
                          ttime_ui_msg_get_bool(msg, "locked"));
        return;
    }
    if (g_strcmp0(op, "sync_mode") == 0) {
        const bool latin = ttime_ui_msg_get_bool(msg, "latin");
        mode_toolbar_set_state(latin, ttime_ui_msg_get_bool(msg, "locked"));
        sync_dict_latin(latin);
        return;
    }
    if (g_strcmp0(op, "focus_in") == 0) {
        /* Backup flush if anything was queued without a visibility notify. */
        flush_queued_inserts();
        return;
    }
    if (g_strcmp0(op, "toggle_symbols") == 0) {
        symbols_panel_toggle(&h->base, ttime_ui_msg_get_int(msg, "caret_x"),
                             ttime_ui_msg_get_int(msg, "caret_y"));
        return;
    }
    if (g_strcmp0(op, "toggle_stacker") == 0) {
        stacker_panel_toggle(&h->base, ttime_ui_msg_get_int(msg, "caret_x"),
                             ttime_ui_msg_get_int(msg, "caret_y"));
        return;
    }
    if (g_strcmp0(op, "toggle_last_tab") == 0) {
        switch (navigator_last_tab()) {
        case NAV_STACKER:
            stacker_panel_toggle(&h->base, ttime_ui_msg_get_int(msg, "caret_x"),
                                 ttime_ui_msg_get_int(msg, "caret_y"));
            break;
        case NAV_DICTIONARY:
            dictionary_panel_toggle(&h->base, ttime_ui_msg_get_str(msg, "selection"),
                                    ttime_ui_msg_get_str(msg, "before"),
                                    ttime_ui_msg_get_str(msg, "after"));
            break;
        default:
            symbols_panel_toggle(&h->base, ttime_ui_msg_get_int(msg, "caret_x"),
                                 ttime_ui_msg_get_int(msg, "caret_y"));
            break;
        }
        return;
    }
    if (g_strcmp0(op, "toggle_dictionary") == 0) {
        dictionary_panel_toggle(&h->base, ttime_ui_msg_get_str(msg, "selection"),
                                ttime_ui_msg_get_str(msg, "before"),
                                ttime_ui_msg_get_str(msg, "after"));
        return;
    }
    if (g_strcmp0(op, "open_convert") == 0) {
        convert_window_show(&h->base, ttime_ui_msg_get_str(msg, "seed"));
        return;
    }
}

static void reset_connection(void) {
    if (g_in) {
        g_object_unref(g_in);
        g_in = NULL;
    }
    g_out = NULL; /* owned by the connection */
    if (g_conn) {
        g_object_unref(g_conn);
        g_conn = NULL;
    }
}

static void on_line(GObject *src, GAsyncResult *res, gpointer data);

static void read_next_line(void) {
    if (!g_in) return;
    g_data_input_stream_read_line_async(g_in, G_PRIORITY_DEFAULT, NULL, on_line, NULL);
}

static void on_line(GObject *src, GAsyncResult *res, gpointer data) {
    (void)src;
    (void)data;
    gsize len = 0;
    GError *err = NULL;
    char *line = g_data_input_stream_read_line_finish(g_in, res, &len, &err);
    if (err || !line) {
        if (err) {
            g_warning("T-Time UI: connection closed: %s", err->message);
            g_clear_error(&err);
        }
        hide_all_ui();
        clear_all_hosts();
        /* Stay alive briefly for reconnect; quit if the engine never returns. */
        reset_connection();
        arm_idle_quit();
        return;
    }
    TTimeUiMsg *msg = ttime_ui_msg_parse_line(line, len);
    g_free(line);
    if (msg) {
        handle_engine_msg(msg);
        ttime_ui_msg_free(msg);
    }
    read_next_line();
}

static gboolean on_incoming(GSocketService *service, GSocketConnection *conn, GObject *source,
                            gpointer user_data) {
    (void)service;
    (void)source;
    (void)user_data;
    if (g_conn) {
        /* One engine client at a time. Do not unref: the signal emission owns
         * `conn` for the duration of this callback. */
        g_warning("T-Time UI: rejecting extra client (helper already connected)");
        return TRUE;
    }
    cancel_idle_quit();
    g_conn = g_object_ref(conn);
    g_out = g_io_stream_get_output_stream(G_IO_STREAM(conn));
    GInputStream *raw = g_io_stream_get_input_stream(G_IO_STREAM(conn));
    g_in = g_data_input_stream_new(raw);
    send_msg(ttime_ui_msg_new("ready"));
    /* Sync current panel visibility in case the engine reconnects mid-session. */
    on_panel_visibility(navigator_is_visible());
    read_next_line();
    return TRUE;
}

/*
 * marinaMoji / mozc toolbar pattern: on Wayland (GNOME, KDE, ...), prefer the
 * X11 (XWayland) GDK backend when DISPLAY is set so floating chrome can use
 * override-redirect + InputHint=False without stealing keyboard focus (an
 * ordinary Wayland xdg_toplevel steals focus on show, triggers focus-out and
 * hides after the debounce, then repeats in a loop). Fall back to Wayland if
 * X11 cannot connect. Must run before gtk_init.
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

static void cleanup_socket(void) {
    if (g_sock_path) {
        unlink(g_sock_path);
        g_free(g_sock_path);
        g_sock_path = NULL;
    }
    if (g_lock_fd >= 0) {
        close(g_lock_fd);
        g_lock_fd = -1;
    }
}

static gboolean on_term_signal(gpointer data) {
    (void)data;
    if (g_loop) g_main_loop_quit(g_loop);
    return G_SOURCE_REMOVE;
}

/* One helper per user: an flock on ui.lock next to the socket. Unlike probing
 * the socket, this never shows up as a client of the helper that is running. */
static gboolean take_single_instance_lock(const char *sock_path) {
    char *dir = g_path_get_dirname(sock_path);
    char *lock = g_build_filename(dir, "ui.lock", NULL);
    g_free(dir);
    int fd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    g_free(lock);
    if (fd < 0) return FALSE;
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        close(fd);
        return FALSE;
    }
    g_lock_fd = fd;
    return TRUE;
}

int main(int argc, char **argv) {
    {
        const int cli = convert_run_cli(argc, argv);
        if (cli >= 0) return cli;
    }

    /* Never load fcitx/ibus IM modules inside the helper (recursion). */
    g_setenv("GTK_IM_MODULE", "gtk-im-context-simple", TRUE);
    maybe_prefer_x11_on_wayland();

    /* Bind the socket before gtk_init / panel construction so the engine can
     * connect during its short post-spawn poll (gtk_init can exceed 100 ms). */
    char *path = ttime_ui_socket_path();
    if (!path) {
        g_printerr("ttime-ui: XDG_RUNTIME_DIR is unset or unsafe; refusing to start\n");
        return 1;
    }
    if (!take_single_instance_lock(path)) {
        g_printerr("ttime-ui: already running (or cannot lock) for %s\n", path);
        g_free(path);
        return 0;
    }
    /* We hold the lock, so any socket file left here is stale. */
    unlink(path);
    g_sock_path = path;

    GError *err = NULL;
    GSocketService *svc = g_socket_service_new();
    GSocketAddress *addr = g_unix_socket_address_new(path);
    if (!g_socket_listener_add_address(G_SOCKET_LISTENER(svc), addr, G_SOCKET_TYPE_STREAM,
                                       G_SOCKET_PROTOCOL_DEFAULT, NULL, NULL, &err)) {
        g_printerr("ttime-ui: listen %s: %s\n", path, err ? err->message : "?");
        g_clear_error(&err);
        g_object_unref(addr);
        g_object_unref(svc);
        cleanup_socket();
        return 1;
    }
    g_object_unref(addr);
    /* Listening now so the engine's connect() can succeed while we still
     * build GTK chrome; do not start accepting until panels exist. */
    g_message("ttime-ui listening on %s", path);

    if (!gtk_init_check()) {
        g_printerr("ttime-ui: no display\n");
        g_socket_service_stop(svc);
        g_socket_listener_close(G_SOCKET_LISTENER(svc));
        g_object_unref(svc);
        cleanup_socket();
        return 1;
    }

    symbols_panel_ensure();
    stacker_panel_ensure();
    mode_toolbar_ensure();
    panel_theme_watch_prefs();
    navigator_set_visibility_notify(on_panel_visibility);

    g_signal_connect(svc, "incoming", G_CALLBACK(on_incoming), NULL);
    g_socket_service_start(svc);

    g_loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_term_signal, NULL);
    g_unix_signal_add(SIGINT, on_term_signal, NULL);
    /* A helper nobody ever connects to must not linger either. */
    arm_idle_quit();
    g_main_loop_run(g_loop);
    cancel_idle_quit();
    g_main_loop_unref(g_loop);
    g_loop = NULL;

    hide_all_ui();
    clear_all_hosts();
    if (g_hosts) {
        g_hash_table_destroy(g_hosts);
        g_hosts = NULL;
    }
    g_socket_service_stop(svc);
    g_socket_listener_close(G_SOCKET_LISTENER(svc));
    g_object_unref(svc);
    cleanup_socket();
    return 0;
}
