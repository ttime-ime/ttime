#include "dictionary_panel.h"

#include "host.h"
#include "i18n.h"
#include "keynorm.h"
#include "navigator.h"
#include "panel_theme.h"
#include "ttime.h"

#include <string.h>

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <libsoup/soup.h>
#include <webkit/webkit.h>

/* Dictionary tab: shared dictionary.html in WebKitGTK, Steinert via libsoup,
 * personal lexicon via ttime_user_* (SQLite under ~/.local/share/ttime/). */

static struct {
    gboolean inited;
    GtkWidget *page;
    GtkWidget *spinner;
    WebKitWebView *web;
    gboolean page_ready;
    char *pending_message;
    SoupSession *session;
    GCancellable *cancel;
    GCancellable *primary_cancel;
    GdkClipboard *primary_wait_clip;
    gulong primary_changed_id;
    guint primary_timeout_id;
    gpointer primary_wait_pf;
    gpointer wl_pf; /* request running wl-paste (not owned; see on_wl_paste_done) */
    guint generation;
    gboolean showed_something;
    char *last_key;
    char *last_term;
    char *html_path; /* dictionary.html on disk; the style is added when we load it */
    /* Raw Steinert API bodies (before compose). */
    GHashTable *picks;   /* check body -> GINT_TO_POINTER(index + 1) */
    GHashTable *entries; /* key -> raw API JSON */
    /* Search-field text already committed (preedit is shown after it). */
    GString *committed;
} g;

static char *take(char *p) {
    char *s = g_strdup(p ? p : "");
    if (p) ttime_string_free(p);
    return s;
}

static char *json_escape(const char *s) {
    GString *out = g_string_new("\"");
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        switch (*p) {
        case '"':
            g_string_append(out, "\\\"");
            break;
        case '\\':
            g_string_append(out, "\\\\");
            break;
        case '\n':
            g_string_append(out, "\\n");
            break;
        case '\r':
            g_string_append(out, "\\r");
            break;
        case '\t':
            g_string_append(out, "\\t");
            break;
        default:
            if (*p < 0x20)
                g_string_append_printf(out, "\\u%04x", *p);
            else
                g_string_append_c(out, (char)*p);
        }
    }
    g_string_append_c(out, '"');
    return g_string_free(out, FALSE);
}

static void open_lexicon(void) {
    char *dir = g_build_filename(g_get_user_data_dir(), "ttime", NULL);
    g_mkdir_with_parents(dir, 0755);
    char *path = g_build_filename(dir, "user-lexicon.sqlite", NULL);
    ttime_user_lexicon_open(path);
    g_free(path);
    g_free(dir);
}

static char *find_dictionary_html(void) {
    /* Prefer installed share, then build tree next to the engine, then source assets. */
    const char *home = g_get_home_dir();
    char *candidates[] = {
        g_build_filename(home, ".local", "share", "ttime", "dictionary", "dictionary.html", NULL),
        g_strdup("/usr/share/ttime/dictionary/dictionary.html"),
        g_build_filename(g_get_current_dir(), "build", "linux", "dictionary", "dictionary.html",
                         NULL),
        g_build_filename(g_get_current_dir(), "assets", "dictionary", "dictionary.html", NULL),
        NULL,
    };
    char *found = NULL;
    for (int i = 0; candidates[i]; i++) {
        if (!found && g_file_test(candidates[i], G_FILE_TEST_IS_REGULAR))
            found = g_strdup(candidates[i]);
        g_free(candidates[i]);
    }
    return found;
}

static void post_to_page(const char *json) {
    if (!g.web) return;
    if (!g.page_ready) {
        g_free(g.pending_message);
        g.pending_message = g_strdup(json);
        return;
    }
    char *esc = json_escape(json);
    char *js = g_strdup_printf("window.ttimeShow && window.ttimeShow(JSON.parse(%s))", esc);
    g_free(esc);
    webkit_web_view_evaluate_javascript(g.web, js, -1, NULL, NULL, NULL, NULL, NULL);
    g_free(js);
}

static char *compose_message(const char *type, const char *term, const char *key,
                             const char *entry_json, gboolean can_add) {
    char *site = take(ttime_dictionary_url(term && term[0] ? term : ""));
    if (!site[0]) {
        g_free(site);
        site = take(ttime_dictionary_site());
    }
    char *t = json_escape(term ? term : "");
    char *k = json_escape(key ? key : "");
    char *s = json_escape(site);
    GString *m = g_string_new(NULL);
    g_string_printf(m, "{\"type\":\"%s\",\"term\":%s,\"key\":%s,\"site\":%s,\"canAddUserEntry\":%s",
                    type, t, k, s, can_add ? "true" : "false");
    if (entry_json && entry_json[0]) g_string_append_printf(m, ",\"entry\":%s", entry_json);
    g_string_append_c(m, '}');
    g_free(t);
    g_free(k);
    g_free(s);
    g_free(site);
    return g_string_free(m, FALSE);
}

static char *not_found_or_user(const char *term, const char *key) {
    char *composed = take(ttime_dictionary_compose_json(NULL, key, term));
    if (ttime_dictionary_has_content(NULL, key)) {
        char *msg = compose_message("entry", term, key, composed, FALSE);
        g_free(composed);
        return msg;
    }
    g_free(composed);
    return compose_message("notFound", term, key, NULL, TRUE);
}

static char *recompose(void) {
    if (!g.last_key || !g.last_key[0]) return g_strdup("{\"type\":\"empty\"}");
    const char *raw = g_hash_table_lookup(g.entries, g.last_key);
    if (!ttime_dictionary_has_content(raw, g.last_key)) {
        return compose_message("notFound", g.last_term, g.last_key, NULL, TRUE);
    }
    char *composed =
        take(ttime_dictionary_compose_json(raw, g.last_key, g.last_term ? g.last_term : ""));
    gboolean can_add = TRUE;
    JsonParser *p = json_parser_new();
    if (json_parser_load_from_data(p, composed, -1, NULL)) {
        JsonObject *o = json_node_get_object(json_parser_get_root(p));
        can_add = json_object_get_boolean_member_with_default(o, "canAddUserEntry", TRUE);
    }
    g_object_unref(p);
    char *msg = compose_message("entry", g.last_term, g.last_key, composed, can_add);
    g_free(composed);
    return msg;
}

static void remember_headword(const char *term, const char *key) {
    if (!key || !key[0]) return;
    g_free(g.last_key);
    g_free(g.last_term);
    g.last_key = g_strdup(key);
    g.last_term = g_strdup(term ? term : "");
    /* Keep compose state aligned with the box (page shows term, not EWTS key). */
    if (!g.committed) g.committed = g_string_new(NULL);
    g_string_assign(g.committed, g.last_term);
}

typedef struct {
    guint generation;
    char *check_body;
    char *user_agent;
    JsonArray *candidates;
    JsonParser *parser;
} Lookup;

static void lookup_free(Lookup *l) {
    g_free(l->check_body);
    g_free(l->user_agent);
    if (l->parser) g_object_unref(l->parser);
    g_free(l);
}

static void finish(Lookup *l, const char *message_json) {
    if (l->generation == g.generation) {
        gtk_spinner_stop(GTK_SPINNER(g.spinner));
        if (message_json) post_to_page(message_json);
    }
    lookup_free(l);
}

static void show_page_message(Lookup *l, const char *json) {
    JsonParser *p = json_parser_new();
    if (json_parser_load_from_data(p, json, -1, NULL)) {
        JsonObject *o = json_node_get_object(json_parser_get_root(p));
        remember_headword(json_object_get_string_member_with_default(o, "term", ""),
                          json_object_get_string_member_with_default(o, "key", ""));
    }
    g_object_unref(p);
    gtk_spinner_stop(GTK_SPINNER(g.spinner));
    post_to_page(json);
    lookup_free(l);
}

static void on_entry_answer(GObject *source, GAsyncResult *res, gpointer data);

static void fetch_entry(Lookup *l, int index) {
    JsonObject *cand = json_array_get_object_element(l->candidates, (guint)index);
    const char *key = json_object_get_string_member_with_default(cand, "key", "");
    const char *term = json_object_get_string_member_with_default(cand, "term", "");
    const char *cached = g_hash_table_lookup(g.entries, key);
    if (cached) {
        char *composed = take(ttime_dictionary_compose_json(cached, key, term));
        gboolean can_add = TRUE;
        JsonParser *p = json_parser_new();
        if (json_parser_load_from_data(p, composed, -1, NULL)) {
            JsonObject *o = json_node_get_object(json_parser_get_root(p));
            can_add = json_object_get_boolean_member_with_default(o, "canAddUserEntry", TRUE);
            if (!json_array_get_length(json_object_get_array_member(o, "sections"))) {
                g_object_unref(p);
                g_free(composed);
                char *msg = not_found_or_user(term, key);
                show_page_message(l, msg);
                g_free(msg);
                return;
            }
        }
        g_object_unref(p);
        char *msg = compose_message("entry", term, key, composed, can_add);
        g_free(composed);
        show_page_message(l, msg);
        g_free(msg);
        return;
    }
    char *url = take(ttime_dictionary_entry_url(key));
    SoupMessage *msg = url[0] ? soup_message_new("GET", url) : NULL;
    g_free(url);
    if (!msg) {
        if (ttime_dictionary_has_content(NULL, key)) {
            char *composed = take(ttime_dictionary_compose_json(NULL, key, term));
            char *out = compose_message("entry", term, key, composed, FALSE);
            g_free(composed);
            show_page_message(l, out);
            g_free(out);
        } else {
            char *t = json_escape(term);
            char *k = json_escape(key);
            char *out = g_strdup_printf(
                "{\"type\":\"failed\",\"term\":%s,\"key\":%s,\"canAddUserEntry\":true}", t, k);
            g_free(t);
            g_free(k);
            show_page_message(l, out);
            g_free(out);
        }
        return;
    }
    g_object_set_data(G_OBJECT(msg), "index", GINT_TO_POINTER(index));
    soup_session_send_and_read_async(g.session, msg, G_PRIORITY_DEFAULT, g.cancel, on_entry_answer,
                                     l);
    g_object_unref(msg);
}

static void on_entry_answer(GObject *source, GAsyncResult *res, gpointer data) {
    Lookup *l = data;
    SoupMessage *msg = soup_session_get_async_result_message(SOUP_SESSION(source), res);
    const int index = msg ? GPOINTER_TO_INT(g_object_get_data(G_OBJECT(msg), "index")) : 0;
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, NULL);
    if (l->generation != g.generation) {
        if (bytes) g_bytes_unref(bytes);
        lookup_free(l);
        return;
    }
    JsonObject *cand = json_array_get_object_element(l->candidates, (guint)index);
    const char *key = json_object_get_string_member_with_default(cand, "key", "");
    const char *term = json_object_get_string_member_with_default(cand, "term", "");
    const guint status = msg ? soup_message_get_status(msg) : 0;
    if (!bytes || status < 200 || status >= 300) {
        if (bytes) g_bytes_unref(bytes);
        if (ttime_dictionary_has_content(NULL, key)) {
            char *composed = take(ttime_dictionary_compose_json(NULL, key, term));
            char *out = compose_message("entry", term, key, composed, FALSE);
            g_free(composed);
            show_page_message(l, out);
            g_free(out);
        } else {
            char *t = json_escape(term);
            char *k = json_escape(key);
            char *out = g_strdup_printf(
                "{\"type\":\"failed\",\"term\":%s,\"key\":%s,\"canAddUserEntry\":true}", t, k);
            g_free(t);
            g_free(k);
            show_page_message(l, out);
            g_free(out);
        }
        return;
    }
    gsize len = 0;
    const char *raw = g_bytes_get_data(bytes, &len);
    char *body = g_strndup(raw, len);
    g_bytes_unref(bytes);
    if (g_hash_table_size(g.entries) > 200) g_hash_table_remove_all(g.entries);
    g_hash_table_replace(g.entries, g_strdup(key), g_strdup(body));
    char *composed = take(ttime_dictionary_compose_json(body, key, term));
    g_free(body);
    gboolean can_add = TRUE;
    gboolean empty = FALSE;
    JsonParser *p = json_parser_new();
    if (json_parser_load_from_data(p, composed, -1, NULL)) {
        JsonObject *o = json_node_get_object(json_parser_get_root(p));
        can_add = json_object_get_boolean_member_with_default(o, "canAddUserEntry", TRUE);
        JsonArray *secs = json_object_get_array_member(o, "sections");
        empty = !secs || json_array_get_length(secs) == 0;
    }
    g_object_unref(p);
    if (empty) {
        g_free(composed);
        char *out = not_found_or_user(term, key);
        show_page_message(l, out);
        g_free(out);
        return;
    }
    char *out = compose_message("entry", term, key, composed, can_add);
    g_free(composed);
    show_page_message(l, out);
    g_free(out);
}

static void picked(Lookup *l, int index) {
    if (index < 0 || (guint)index >= json_array_get_length(l->candidates)) {
        JsonObject *first = json_array_get_object_element(l->candidates, 0);
        char *out = not_found_or_user(json_object_get_string_member_with_default(first, "term", ""),
                                      json_object_get_string_member_with_default(first, "key", ""));
        show_page_message(l, out);
        g_free(out);
    } else {
        fetch_entry(l, index);
    }
}

static void on_check_answer(GObject *source, GAsyncResult *res, gpointer data) {
    Lookup *l = data;
    SoupMessage *msg = soup_session_get_async_result_message(SOUP_SESSION(source), res);
    GBytes *bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, NULL);
    if (l->generation != g.generation) {
        if (bytes) g_bytes_unref(bytes);
        lookup_free(l);
        return;
    }
    const guint status = msg ? soup_message_get_status(msg) : 0;
    if (!bytes || status < 200 || status >= 300) {
        if (bytes) g_bytes_unref(bytes);
        JsonObject *first = json_array_get_object_element(l->candidates, 0);
        const char *key = json_object_get_string_member_with_default(first, "key", "");
        const char *term = json_object_get_string_member_with_default(first, "term", "");
        if (ttime_dictionary_has_content(NULL, key)) {
            char *composed = take(ttime_dictionary_compose_json(NULL, key, term));
            char *out = compose_message("entry", term, key, composed, FALSE);
            g_free(composed);
            show_page_message(l, out);
            g_free(out);
        } else {
            char *t = json_escape(term);
            char *k = json_escape(key);
            char *out = g_strdup_printf(
                "{\"type\":\"failed\",\"term\":%s,\"key\":%s,\"canAddUserEntry\":true}", t, k);
            g_free(t);
            g_free(k);
            show_page_message(l, out);
            g_free(out);
        }
        return;
    }
    gsize len = 0;
    const char *raw = g_bytes_get_data(bytes, &len);
    char *answer = g_strndup(raw, len);
    g_bytes_unref(bytes);
    const int index = ttime_dictionary_pick(answer);
    if (strchr(answer, '[')) {
        if (g_hash_table_size(g.picks) > 500) g_hash_table_remove_all(g.picks);
        g_hash_table_replace(g.picks, g_strdup(l->check_body), GINT_TO_POINTER(index + 1));
    }
    g_free(answer);
    picked(l, index);
}

struct PrimaryFallback {
    guint generation;
    char *before;
    char *after;
    gboolean timed_out;
    guint wl_timeout_id; /* this request's own wl-paste timeout */
    GSubprocess *proc;   /* this request's wl-paste, killed if it is abandoned */
};

typedef struct PrimaryFallback PrimaryFallback;
static void primary_fallback_free(PrimaryFallback *pf);

static void clear_primary_wait(void) {
    if (g.primary_timeout_id) {
        g_source_remove(g.primary_timeout_id);
        g.primary_timeout_id = 0;
    }
    if (g.primary_wait_clip && g.primary_changed_id) {
        g_signal_handler_disconnect(g.primary_wait_clip, g.primary_changed_id);
        g.primary_changed_id = 0;
    }
    if (g.primary_wait_clip) {
        g_object_unref(g.primary_wait_clip);
        g.primary_wait_clip = NULL;
    }
    if (g.primary_wait_pf) {
        primary_fallback_free(g.primary_wait_pf);
        g.primary_wait_pf = NULL;
    }
}

static void abandon_wl_paste(void) {
    PrimaryFallback *pf = g.wl_pf;
    g.wl_pf = NULL;
    if (!pf) return;
    /* pf itself stays owned by on_wl_paste_done, which frees it once the
     * cancelled read returns. */
    if (pf->wl_timeout_id) {
        g_source_remove(pf->wl_timeout_id);
        pf->wl_timeout_id = 0;
    }
    if (pf->proc) g_subprocess_force_exit(pf->proc);
}

static void cancel_primary_read(void) {
    clear_primary_wait();
    abandon_wl_paste();
    if (g.primary_cancel) {
        g_cancellable_cancel(g.primary_cancel);
        g_object_unref(g.primary_cancel);
        g.primary_cancel = NULL;
    }
}

static void look_up(const char *selection, const char *before, const char *after) {
    cancel_primary_read();
    g.generation++;
    if (g.cancel) {
        g_cancellable_cancel(g.cancel);
        g_object_unref(g.cancel);
    }
    g.cancel = g_cancellable_new();
    post_to_page("{\"type\":\"loading\"}");

    char *query = take(ttime_dictionary_lookup_json(selection, before, after));
    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, query, -1, NULL)) {
        g_free(query);
        g_object_unref(parser);
        return;
    }
    g_free(query);
    JsonObject *q = json_node_get_object(json_parser_get_root(parser));
    JsonArray *cands = json_object_get_array_member(q, "candidates");
    if (!cands || json_array_get_length(cands) == 0) {
        g_object_unref(parser);
        post_to_page("{\"type\":\"empty\"}");
        return;
    }
    g.showed_something = TRUE;
    Lookup *l = g_new0(Lookup, 1);
    l->generation = g.generation;
    l->parser = parser;
    l->candidates = cands;
    l->check_body = g_strdup(json_object_get_string_member_with_default(q, "checkBody", ""));
    l->user_agent = g_strdup(json_object_get_string_member_with_default(q, "userAgent", ""));
    soup_session_set_user_agent(g.session, l->user_agent);
    gtk_spinner_start(GTK_SPINNER(g.spinner));

    gpointer cached = NULL;
    if (g_hash_table_lookup_extended(g.picks, l->check_body, NULL, &cached)) {
        picked(l, GPOINTER_TO_INT(cached) - 1);
        return;
    }
    SoupMessage *msg =
        soup_message_new("POST", json_object_get_string_member_with_default(q, "checkUrl", ""));
    if (!msg) {
        finish(l, "{\"type\":\"failed\"}");
        return;
    }
    GBytes *body = g_bytes_new(l->check_body, strlen(l->check_body));
    soup_message_set_request_body_from_bytes(msg, "application/json", body);
    g_bytes_unref(body);
    soup_session_send_and_read_async(g.session, msg, G_PRIORITY_DEFAULT, g.cancel, on_check_answer,
                                     l);
    g_object_unref(msg);
}

static void look_up_wylie(const char *wylie) {
    char *tib = take(ttime_convert(wylie, false));
    look_up(tib, NULL, NULL);
    g_free(tib);
}

static gboolean has_tibetan(const char *s) {
    if (!s) return FALSE;
    for (const char *p = s; *p; p = g_utf8_next_char(p)) {
        const gunichar c = g_utf8_get_char(p);
        if (c >= 0x0F00 && c <= 0x0FFF) return TRUE;
    }
    return FALSE;
}

static gboolean has_tibetan_letter(const char *s) {
    if (!s) return FALSE;
    for (const char *p = s; *p; p = g_utf8_next_char(p)) {
        const gunichar c = g_utf8_get_char(p);
        if (c >= 0x0F40 && c <= 0x0FBC) return TRUE;
    }
    return FALSE;
}

/* Decide whether Linux PRIMARY selection belongs to the current caret rather
 * than a stale selection left over from another window or earlier edit. */
static gboolean primary_matches_caret(const char *primary, const char *before, const char *after) {
    if (!primary || !primary[0]) return FALSE;
    if (before && before[0]) {
        if (g_str_has_suffix(before, primary)) return TRUE;
        if (has_tibetan_letter(before) && g_str_has_suffix(primary, before)) return TRUE;
        if (strstr(before, primary)) return TRUE;
    }
    if (after && after[0]) {
        if (g_str_has_prefix(after, primary)) return TRUE;
        if (has_tibetan_letter(after) && g_str_has_prefix(primary, after)) return TRUE;
        if (strstr(after, primary)) return TRUE;
    }
    if (before && before[0] && after && after[0]) {
        char *joined = g_strconcat(before, after, NULL);
        const gboolean hit = strstr(joined, primary) != NULL;
        g_free(joined);
        if (hit) return TRUE;
    }
    return FALSE;
}

static void flush_pending_message(void) {
    if (!g.pending_message) return;
    char *m = g.pending_message;
    g.pending_message = NULL;
    post_to_page(m);
    g_free(m);
}

static void handle_page_object(JsonObject *o) {
    if (json_object_has_member(o, "ready")) {
        g.page_ready = TRUE;
        flush_pending_message();
        return;
    }
    if (json_object_has_member(o, "search")) {
        const char *s = json_object_get_string_member(o, "search");
        if (has_tibetan(s))
            look_up(s, NULL, NULL);
        else
            look_up_wylie(s);
        return;
    }
    if (json_object_has_member(o, "lookup")) {
        look_up_wylie(json_object_get_string_member(o, "lookup"));
        return;
    }
    if (json_object_has_member(o, "open")) {
        /* Web links only (the dictionary's site, or a link in your own note), never
         * files or other applications' schemes. */
        const char *url = json_object_get_string_member(o, "open");
        if (url && (g_str_has_prefix(url, "https://") || g_str_has_prefix(url, "http://"))) {
            GtkUriLauncher *launcher = gtk_uri_launcher_new(url);
            gtk_uri_launcher_launch(launcher, GTK_WINDOW(gtk_widget_get_root(g.page)), NULL, NULL,
                                    NULL);
            g_object_unref(launcher);
        }
        return;
    }
    if (json_object_has_member(o, "saveUserEntry")) {
        JsonObject *s = json_object_get_object_member(o, "saveUserEntry");
        const char *key = json_object_get_string_member_with_default(s, "key", "");
        const char *term = json_object_get_string_member_with_default(s, "term", "");
        const char *md = json_object_get_string_member_with_default(s, "markdown", "");
        ttime_user_entry_set(key, term, md);
        remember_headword(term, key);
        char *msg = recompose();
        post_to_page(msg);
        g_free(msg);
        return;
    }
    if (json_object_has_member(o, "deleteUserEntry")) {
        JsonObject *s = json_object_get_object_member(o, "deleteUserEntry");
        ttime_user_entry_delete(json_object_get_string_member_with_default(s, "key", g.last_key));
        char *msg = recompose();
        post_to_page(msg);
        g_free(msg);
        return;
    }
    if (json_object_has_member(o, "saveNote")) {
        JsonObject *s = json_object_get_object_member(o, "saveNote");
        ttime_user_note_set(json_object_get_string_member_with_default(s, "key", g.last_key),
                            json_object_get_string_member_with_default(s, "dictionaryId", ""),
                            json_object_get_string_member_with_default(s, "markdown", ""));
        char *msg = recompose();
        post_to_page(msg);
        g_free(msg);
        return;
    }
    if (json_object_has_member(o, "deleteNote")) {
        JsonObject *s = json_object_get_object_member(o, "deleteNote");
        ttime_user_note_delete(json_object_get_string_member_with_default(s, "key", g.last_key),
                               json_object_get_string_member_with_default(s, "dictionaryId", ""));
        char *msg = recompose();
        post_to_page(msg);
        g_free(msg);
        return;
    }
}

static void on_script_message(WebKitUserContentManager *mgr, JSCValue *value, gpointer data) {
    (void)mgr;
    (void)data;
    if (!value || !jsc_value_is_string(value)) return;
    char *json = jsc_value_to_string(value);
    if (!json) return;
    JsonParser *p = json_parser_new();
    if (json_parser_load_from_data(p, json, -1, NULL)) {
        JsonNode *root = json_parser_get_root(p);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) handle_page_object(json_node_get_object(root));
    }
    g_object_unref(p);
    g_free(json);
}

static void on_load_changed(WebKitWebView *web, WebKitLoadEvent event, gpointer data) {
    (void)web;
    (void)data;
    if (event == WEBKIT_LOAD_FINISHED) {
        g.page_ready = TRUE;
        flush_pending_message();
    }
}

/* Inject into the page's search field. WebKit's IM is off (recursion); keys are
 * composed by T-Time and written here as UTF-8. */
static void eval_js(const char *js) {
    if (g.web) webkit_web_view_evaluate_javascript(g.web, js, -1, NULL, NULL, NULL, NULL, NULL);
}

static void sync_search_field(const char *preedit) {
    if (!g.committed) g.committed = g_string_new(NULL);
    const char *pre = preedit ? preedit : "";
    char *esc_c = json_escape(g.committed->str);
    char *esc_p = json_escape(pre);
    char *js = g_strdup_printf(
        "(function(){var e=document.getElementById('q');if(!e)return;e.focus();"
        "var c=%s,p=%s;e.value=c+p;"
        "e.selectionStart=c.length;e.selectionEnd=(c+p).length;})()",
        esc_c, esc_p);
    g_free(esc_c);
    g_free(esc_p);
    eval_js(js);
    g_free(js);
}

static void apply_compose(const char *insert, const char *marked) {
    if (!g.committed) g.committed = g_string_new(NULL);
    if (insert && insert[0]) g_string_append(g.committed, insert);
    /* marked "" clears preedit; NULL means clear too after an insert-only step. */
    sync_search_field(marked && marked[0] ? marked : "");
}

static void run_search(void) {
    eval_js(
        "(function(){var e=document.getElementById('q');if(!e)return;e.focus();"
        "var v=(e.value||'').trim();if(v&&window.webkit&&window.webkit.messageHandlers&&"
        "window.webkit.messageHandlers.ttime)"
        "window.webkit.messageHandlers.ttime.postMessage(JSON.stringify({search:v}));})()");
}

static unsigned gdk_to_ttime_mods(GdkModifierType state) {
    unsigned m = 0;
    if (state & GDK_SHIFT_MASK) m |= TTIME_MOD_SHIFT;
    if (state & GDK_LOCK_MASK) m |= TTIME_MOD_LOCK;
    if (state & GDK_CONTROL_MASK) m |= TTIME_MOD_CONTROL;
    if (state & GDK_ALT_MASK) m |= TTIME_MOD_MOD1;
    if (state & GDK_SUPER_MASK) m |= TTIME_MOD_SUPER;
    return m;
}

static gboolean key(guint keyval, guint keycode, GdkModifierType state) {
    navigator_refocus();

    TTimeHost *host = navigator_host();
    char *insert = NULL;
    char *marked = NULL;
    const bool composed = ttime_host_compose_dictionary_key(
        host, (unsigned)keyval, (unsigned)keycode, gdk_to_ttime_mods(state), &insert, &marked);
    if (composed) {
        apply_compose(insert, marked);
        g_free(insert);
        g_free(marked);
        if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) run_search();
        return TRUE;
    }
    g_free(insert);
    g_free(marked);

    /* Fallback when the host has no composer (should be rare): edit #q as Latin. */
    if (!g.committed) g.committed = g_string_new(NULL);
    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
        run_search();
        return TRUE;
    }
    if (keyval == GDK_KEY_BackSpace) {
        if (g.committed->len > 0) {
            const char *s = g.committed->str;
            const char *end = s + g.committed->len;
            const char *prev = g_utf8_prev_char(end);
            g_string_truncate(g.committed, (gsize)(prev - s));
            sync_search_field("");
        }
        return TRUE;
    }
    if (!(state & (GDK_ALT_MASK | GDK_CONTROL_MASK | GDK_SUPER_MASK))) {
        const guint32 ch = gdk_keyval_to_unicode(keyval);
        if (ch && ch >= 0x20 && ch != 0x7f) {
            char utf8[8];
            const int n = g_unichar_to_utf8(ch, utf8);
            utf8[n] = '\0';
            g_string_append(g.committed, utf8);
            sync_search_field("");
            return TRUE;
        }
    }
    return FALSE;
}

static void load_styled_page(void) {
    if (!g.web || !g.html_path) return;
    char *uri = g_filename_to_uri(g.html_path, NULL, NULL);
    if (!uri) return;
    char *styled =
        g_strdup_printf("%s?style=%s&dark=%d", uri,
                        panel_theme_greentea() ? panel_theme_stem()
                                               : (panel_theme_brutal() ? "brutal" : "bubblegum"),
                        panel_theme_dark() ? 1 : 0);
    g_free(uri);
    GdkRGBA paper;
    if (gdk_rgba_parse(&paper, panel_theme_paper()))
        webkit_web_view_set_background_color(g.web, &paper);
    g.page_ready = FALSE;
    webkit_web_view_load_uri(g.web, styled);
    g_free(styled);
    if (g.last_term && g.last_term[0]) look_up(g.last_term, NULL, NULL);
}

void dictionary_panel_restyle(void) {
    if (!g.inited) return;
    load_styled_page();
}

static void ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    open_lexicon();
    g.picks = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g.entries = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    g.session = soup_session_new_with_options("timeout", 12, NULL);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_add_css_class(outer, "ttime-sheet");
    g.page = outer;

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    g.spinner = gtk_spinner_new();
    gtk_widget_set_halign(g.spinner, GTK_ALIGN_END);
    gtk_widget_set_hexpand(bar, TRUE);
    gtk_box_append(GTK_BOX(bar), gtk_label_new(""));
    gtk_box_append(GTK_BOX(bar), g.spinner);
    gtk_box_append(GTK_BOX(outer), bar);

    WebKitUserContentManager *mgr = webkit_user_content_manager_new();
    webkit_user_content_manager_register_script_message_handler(mgr, "ttime", NULL);
    g_signal_connect(mgr, "script-message-received::ttime", G_CALLBACK(on_script_message), NULL);
    /* The page's interface text, in the current language, before its own script runs. */
    char *strings_js = ttime_i18n_page_script("dictionary.");
    if (strings_js) {
        WebKitUserScript *strings =
            webkit_user_script_new(strings_js, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
                                   WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
        webkit_user_content_manager_add_script(mgr, strings);
        webkit_user_script_unref(strings);
        ttime_string_free(strings_js);
    }

    g.web = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "user-content-manager", mgr, NULL));
    g_object_unref(mgr);
    /* No IM inside the page — that would call back into T-Time and crash. Keys are
     * composed by the host (compose_dictionary_key) and written into #q. Keep the
     * WebView from taking GTK focus so the navigator window still receives keys. */
    webkit_web_view_set_input_method_context(g.web, NULL);
    gtk_widget_set_focusable(GTK_WIDGET(g.web), FALSE);
    gtk_widget_set_can_focus(GTK_WIDGET(g.web), FALSE);
    g_signal_connect(g.web, "load-changed", G_CALLBACK(on_load_changed), NULL);
    gtk_widget_set_vexpand(GTK_WIDGET(g.web), TRUE);
    gtk_widget_set_hexpand(GTK_WIDGET(g.web), TRUE);
    gtk_box_append(GTK_BOX(outer), GTK_WIDGET(g.web));
    g.committed = g_string_new(NULL);

    g.html_path = find_dictionary_html();
    if (g.html_path) {
        load_styled_page();
    } else {
        char *missing =
            g_markup_printf_escaped("<p style='font:14px sans-serif;padding:12px'>%s</p>",
                                    ttime_tr("dictionary.page_missing"));
        webkit_web_view_load_html(g.web, missing, NULL);
        g_free(missing);
    }

    navigator_add_page(NAV_DICTIONARY, g.page, key, NULL);
}

bool dictionary_panel_is_visible(void) { return navigator_is_showing(NAV_DICTIONARY); }

void dictionary_panel_hide(void) {
    cancel_primary_read();
    if (dictionary_panel_is_visible()) navigator_hide();
}

static void primary_fallback_free(PrimaryFallback *pf) {
    if (!pf) return;
    if (pf->wl_timeout_id) g_source_remove(pf->wl_timeout_id);
    if (pf->proc) {
        g_subprocess_force_exit(pf->proc);
        g_object_unref(pf->proc);
    }
    g_free(pf->before);
    g_free(pf->after);
    g_free(pf);
}

static void finish_without_selection(const char *before, const char *after) {
    const gboolean nothing = !(before && before[0]) && !(after && after[0]);
    if (nothing && g.showed_something) return;
    look_up(NULL, before, after);
}

static void apply_primary_result(PrimaryFallback *pf, const char *raw_primary) {
    char *primary = raw_primary ? g_strstrip(g_strdup(raw_primary)) : NULL;
    const gboolean has_caret_ctx = (pf->before && pf->before[0]) || (pf->after && pf->after[0]);
    const gboolean valid_primary =
        primary && primary[0] && strlen(primary) <= 1024 && has_tibetan(primary);
    const gboolean use_primary =
        valid_primary && (!has_caret_ctx || primary_matches_caret(primary, pf->before, pf->after));

    if (use_primary) {
        /* Show what is about to be looked up, so a stale selection is noticed
         * (and can be edited) rather than being sent silently. */
        if (!g.committed) g.committed = g_string_new(NULL);
        g_string_assign(g.committed, primary);
        sync_search_field("");
        look_up(primary, pf->before, pf->after);
    } else {
        finish_without_selection(pf->before, pf->after);
    }

    g_free(primary);
}

static void on_primary_read(GObject *src, GAsyncResult *res, gpointer data) {
    PrimaryFallback *pf = data;
    GError *err = NULL;
    char *primary = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(src), res, &err);
    const gboolean cancelled = g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    g_clear_error(&err);
    if (cancelled || pf->generation != g.generation || !dictionary_panel_is_visible()) {
        g_free(primary);
        primary_fallback_free(pf);
        return;
    }
    apply_primary_result(pf, primary);
    g_free(primary);
    primary_fallback_free(pf);
}

static gboolean on_primary_wait_timeout(gpointer data) {
    (void)data;
    g.primary_timeout_id = 0;
    PrimaryFallback *pf = g.primary_wait_pf;
    g.primary_wait_pf = NULL;
    clear_primary_wait();
    if (pf) {
        if (pf->generation == g.generation && dictionary_panel_is_visible())
            finish_without_selection(pf->before, pf->after);
        primary_fallback_free(pf);
    }
    return G_SOURCE_REMOVE;
}

/* GTK4 has no gdk_content_formats_is_empty(): the clipboard offers something
 * when it lists at least one MIME type or GType. */
static gboolean clipboard_has_formats(GdkClipboard *clip) {
    GdkContentFormats *formats = gdk_clipboard_get_formats(clip);
    if (!formats) return FALSE;
    gsize n = 0;
    gdk_content_formats_get_mime_types(formats, &n);
    if (n > 0) return TRUE;
    n = 0;
    gdk_content_formats_get_gtypes(formats, &n);
    return n > 0;
}

static void on_primary_changed(GdkClipboard *clip, gpointer data) {
    (void)data;
    if (!clipboard_has_formats(clip)) return;
    PrimaryFallback *pf = g.primary_wait_pf;
    g.primary_wait_pf = NULL;
    clear_primary_wait();
    if (!pf) return;
    if (pf->generation != g.generation || !dictionary_panel_is_visible() || !g.primary_cancel) {
        primary_fallback_free(pf);
        return;
    }
    gdk_clipboard_read_text_async(clip, g.primary_cancel, on_primary_read, pf);
}

static void start_gdk_primary_read(GdkClipboard *primary, PrimaryFallback *pf) {
    if (!primary) {
        finish_without_selection(pf->before, pf->after);
        primary_fallback_free(pf);
        return;
    }
    if (clipboard_has_formats(primary)) {
        gdk_clipboard_read_text_async(primary, g.primary_cancel, on_primary_read, pf);
        return;
    }
    /* On Wayland, zwp_primary_selection_device_v1 only delivers an offer after
     * the newly presented window receives wl_keyboard.enter. Wait briefly for
     * GdkClipboard::changed instead of failing synchronously on an empty offer. */
    g.primary_wait_clip = g_object_ref(primary);
    g.primary_wait_pf = pf;
    g.primary_changed_id =
        g_signal_connect(primary, "changed", G_CALLBACK(on_primary_changed), NULL);
    g.primary_timeout_id = g_timeout_add(200, on_primary_wait_timeout, NULL);
}

static gboolean on_wl_paste_timeout(gpointer data) {
    PrimaryFallback *pf = data;
    pf->wl_timeout_id = 0;
    pf->timed_out = TRUE;
    if (pf->proc) g_subprocess_force_exit(pf->proc);
    if (g.primary_cancel) g_cancellable_cancel(g.primary_cancel);
    return G_SOURCE_REMOVE;
}

static void on_wl_paste_done(GObject *src, GAsyncResult *res, gpointer data) {
    PrimaryFallback *pf = data;
    /* Only this request's own timer: a newer request has its own. */
    if (pf->wl_timeout_id) {
        g_source_remove(pf->wl_timeout_id);
        pf->wl_timeout_id = 0;
    }
    if (g.wl_pf == pf) g.wl_pf = NULL;
    GSubprocess *proc = G_SUBPROCESS(src);
    char *stdout_buf = NULL;
    GError *err = NULL;
    const gboolean ok = g_subprocess_communicate_utf8_finish(proc, res, &stdout_buf, NULL, &err);
    const gboolean cancelled = g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    g_clear_error(&err);

    if ((cancelled && !pf->timed_out) || pf->generation != g.generation ||
        !dictionary_panel_is_visible()) {
        g_free(stdout_buf);
        primary_fallback_free(pf);
        return;
    }

    if (ok && g_subprocess_get_successful(proc) && stdout_buf && stdout_buf[0]) {
        apply_primary_result(pf, stdout_buf);
        g_free(stdout_buf);
        primary_fallback_free(pf);
        return;
    }
    g_free(stdout_buf);

    /* If wl-paste failed (for example on a compositor without wlr-data-control)
     * and did not time out, still try GTK4's primary clipboard. */
    if (!pf->timed_out) {
        GdkDisplay *display = gdk_display_get_default();
        GdkClipboard *primary = display ? gdk_display_get_primary_clipboard(display) : NULL;
        if (primary) {
            start_gdk_primary_read(primary, pf);
            return;
        }
    }
    finish_without_selection(pf->before, pf->after);
    primary_fallback_free(pf);
}

void dictionary_panel_toggle(TTimeHost *host, const char *selection, const char *before,
                             const char *after) {
    if (dictionary_panel_is_visible()) {
        dictionary_panel_hide();
        return;
    }
    ensure();
    if (g.committed) g_string_assign(g.committed, "");
    navigator_show(NAV_DICTIONARY, host);
    if (selection && selection[0]) {
        look_up(selection, before, after);
        return;
    }

    /* Fall back to Linux PRIMARY selection for apps without SurroundingText
     * (Firefox GTK3 im-wayland, XWayland/Electron, read-only views) and
     * multi-line selections where SurroundingText cannot span lines. */
    GdkDisplay *display = gdk_display_get_default();
    GdkClipboard *primary = display ? gdk_display_get_primary_clipboard(display) : NULL;
    cancel_primary_read();
    g.generation++;
    g.primary_cancel = g_cancellable_new();
    PrimaryFallback *pf = g_new0(PrimaryFallback, 1);
    pf->generation = g.generation;
    pf->before = g_strdup(before);
    pf->after = g_strdup(after);

    /* On Wayland, ttime-ui often does not hold Wayland keyboard focus when
     * opened via the right-Shift double tap (the engine forwards keys over IPC), so KWin
     * never sends zwp_primary_selection_v1 offers to GTK4. Prefer wl-paste on
     * Wayland to read the live compositor PRIMARY selection without requiring
     * focus, falling back to GTK4's primary clipboard when unavailable. */
    if (g_getenv("WAYLAND_DISPLAY") != NULL) {
        char *wl_paste = g_find_program_in_path("wl-paste");
        if (wl_paste) {
            GError *spawn_err = NULL;
            const char *argv[] = {wl_paste, "--primary", "--no-newline", NULL};
            GSubprocess *proc = g_subprocess_newv(
                argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE,
                &spawn_err);
            g_free(wl_paste);
            if (proc) {
                pf->proc = proc; /* pf owns it; freed (and killed if alive) with pf */
                pf->wl_timeout_id = g_timeout_add(400, on_wl_paste_timeout, pf);
                g.wl_pf = pf;
                g_subprocess_communicate_utf8_async(proc, NULL, g.primary_cancel, on_wl_paste_done,
                                                    pf);
                return;
            }
            g_clear_error(&spawn_err);
        }
    }

    start_gdk_primary_read(primary, pf);
}
