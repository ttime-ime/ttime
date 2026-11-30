/* ttime-ui — out-of-process GTK chrome for Linux IMEs (toolbar, Symbols,
 * Stacker, Dictionary). Owns its own GLib/GTK main loop so fcitx5 does not.
 *
 * Speak NDJSON on a Unix socket ($XDG_RUNTIME_DIR/ttime/ui.sock). */
#include "dictionary_panel.h"
#include "host.h"
#include "mode_toolbar.h"
#include "navigator.h"
#include "panel_theme.h"
#include "prefs.h"
#include "stacker_panel.h"
#include "symbols_panel.h"
#include "ui_ipc.h"

#include <errno.h>
#include <string.h>
#include <unistd.h>

#include <gio/gio.h>
#include <gio/gunixsocketaddress.h>
#include <glib.h>
#include <gtk/gtk.h>

typedef struct CtxHost {
    TTimeHost base;
    char *id;
    int refcount;
} CtxHost;

static GHashTable *g_hosts = NULL; /* id → CtxHost* */
static GSocketConnection *g_conn = NULL;
static GDataInputStream *g_in = NULL;
static GOutputStream *g_out = NULL;
static GMutex g_write_mu;
static GMainLoop *g_loop = NULL;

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

static void on_panel_visibility(bool visible) {
    TTimeUiMsg *msg = ttime_ui_msg_new("panel_visible");
    ttime_ui_msg_set_bool(msg, "visible", visible);
    send_msg(msg);
}

static CtxHost *host_from_base(TTimeHost *base) { return (CtxHost *)base; }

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

static const TTimeHostClass kHostClass = {
    .ref = host_ref,
    .unref = host_unref,
    .set_latin = host_set_latin,
    .toggle_lock = host_toggle_lock,
    .open_symbols = host_open_symbols,
    .open_stacker = host_open_stacker,
    .open_dictionary = host_open_dictionary,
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
    char *queued = symbols_panel_take_queued_insert(&h->base);
    g_free(queued);
    queued = stacker_panel_take_queued_insert(&h->base);
    g_free(queued);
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
        mode_toolbar_set_state(ttime_ui_msg_get_bool(msg, "latin"),
                               ttime_ui_msg_get_bool(msg, "locked"));
        return;
    }
    if (g_strcmp0(op, "focus_in") == 0) {
        /* Hand any queued Symbols/Stacker text back to the engine. */
        char *queued = symbols_panel_take_queued_insert(&h->base);
        if (!queued) queued = stacker_panel_take_queued_insert(&h->base);
        if (queued) {
            TTimeUiMsg *out = ttime_ui_msg_new("insert");
            ttime_ui_msg_set_str(out, "ctx", h->id);
            ttime_ui_msg_set_str(out, "text", queued);
            send_msg(out);
            g_free(queued);
        }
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
    if (g_strcmp0(op, "toggle_dictionary") == 0) {
        dictionary_panel_toggle(&h->base, ttime_ui_msg_get_str(msg, "selection"),
                                ttime_ui_msg_get_str(msg, "before"),
                                ttime_ui_msg_get_str(msg, "after"));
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
        /* Stay alive and accept the next engine connection. */
        reset_connection();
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

static void maybe_force_x11_on_gnome_wayland(void) {
    const char *session = g_getenv("XDG_SESSION_TYPE");
    if (!session || g_ascii_strcasecmp(session, "wayland") != 0) return;
    const char *desktop = g_getenv("XDG_CURRENT_DESKTOP");
    if (!desktop || !strstr(desktop, "GNOME")) return;
    const char *backend = g_getenv("GDK_BACKEND");
    if (backend && g_ascii_strcasecmp(backend, "x11") == 0) return;
    g_setenv("GDK_BACKEND", "x11", TRUE);
#ifdef GDK_WINDOWING_X11
    gdk_set_allowed_backends("x11");
#endif
}

/* True if another helper is already answering on `path`. */
static gboolean peer_helper_alive(const char *path) {
    GError *err = NULL;
    GSocketClient *client = g_socket_client_new();
    g_socket_client_set_timeout(client, 1);
    GSocketAddress *addr = g_unix_socket_address_new(path);
    GSocketConnection *conn = g_socket_client_connect(client, addr, NULL, &err);
    g_object_unref(addr);
    g_object_unref(client);
    if (conn) {
        g_object_unref(conn);
        return TRUE;
    }
    g_clear_error(&err);
    return FALSE;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    /* Never load fcitx/ibus IM modules inside the helper (recursion). */
    g_setenv("GTK_IM_MODULE", "gtk-im-context-simple", TRUE);
    maybe_force_x11_on_gnome_wayland();

    if (!gtk_init_check()) {
        g_printerr("ttime-ui: no display\n");
        return 1;
    }

    symbols_panel_ensure();
    stacker_panel_ensure();
    mode_toolbar_ensure();
    panel_theme_watch_prefs();
    navigator_set_visibility_notify(on_panel_visibility);

    char *path = ttime_ui_socket_path();
    if (!path) {
        g_printerr("ttime-ui: XDG_RUNTIME_DIR is unset or unsafe; refusing to start\n");
        return 1;
    }

    if (g_file_test(path, G_FILE_TEST_EXISTS)) {
        if (peer_helper_alive(path)) {
            g_printerr("ttime-ui: already running on %s\n", path);
            g_free(path);
            return 0;
        }
        /* Stale socket left by a crashed helper. */
        unlink(path);
    }

    GError *err = NULL;
    GSocketService *svc = g_socket_service_new();
    GSocketAddress *addr = g_unix_socket_address_new(path);
    if (!g_socket_listener_add_address(G_SOCKET_LISTENER(svc), addr, G_SOCKET_TYPE_STREAM,
                                       G_SOCKET_PROTOCOL_DEFAULT, NULL, NULL, &err)) {
        g_printerr("ttime-ui: listen %s: %s\n", path, err ? err->message : "?");
        g_clear_error(&err);
        g_object_unref(addr);
        g_free(path);
        return 1;
    }
    g_object_unref(addr);
    g_signal_connect(svc, "incoming", G_CALLBACK(on_incoming), NULL);
    g_socket_service_start(svc);

    g_message("ttime-ui listening on %s", path);
    g_free(path);

    g_loop = g_main_loop_new(NULL, FALSE);
    g_main_loop_run(g_loop);
    g_main_loop_unref(g_loop);
    g_loop = NULL;

    hide_all_ui();
    clear_all_hosts();
    if (g_hosts) {
        g_hash_table_destroy(g_hosts);
        g_hosts = NULL;
    }
    return 0;
}
