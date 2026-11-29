#include "dictionary_panel.h"

#include "stacker_panel.h"
#include "symbols_panel.h"
#include "ttime.h"

#include <string.h>

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <libsoup/soup.h>

/* Fonts for Tibetan, best first; whichever is installed draws it. */
#define TIBETAN_FONTS "Noto Serif Tibetan, Jomolhari, Tibetan Machine Uni, Noto Sans Tibetan, serif"

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *query; /* the search line (typed through the engine) */
    GtkWidget *spinner;
    GtkWidget *view; /* GtkTextView, read-only */
    GtkTextBuffer *buf;
    GString *typed;
    SoupSession *session;
    GCancellable *cancel;
    guint generation;
    gboolean showed_something;
    /* The last entry, to draw again with every dictionary. */
    char *entry_json;
    char *entry_term;
    char *entry_key;
    /* Answers seen while the engine runs (no disk). */
    GHashTable *picks;   /* check body -> GINT_TO_POINTER(index + 1), 0 for none */
    GHashTable *entries; /* key -> ttime-core entry JSON */
} g;

static char *take(char *p) {
    char *s = g_strdup(p ? p : "");
    if (p) ttime_string_free(p);
    return s;
}

/* ---- Drawing ---- */

static void insert_with(GtkTextIter *at, const char *text, const char *tag) {
    gtk_text_buffer_insert_with_tags_by_name(g.buf, at, text, -1, tag, NULL);
}

/* A link: Tibetan to look up (wylie), the website (url), or "more". */
static void insert_link(GtkTextIter *at, const char *text, const char *style, const char *key,
                        const char *value) {
    GtkTextTag *t = gtk_text_buffer_create_tag(g.buf, NULL, NULL);
    g_object_set_data_full(G_OBJECT(t), key, g_strdup(value), g_free);
    gtk_text_buffer_insert_with_tags(
        g.buf, at, text, -1, t,
        gtk_text_tag_table_lookup(gtk_text_buffer_get_tag_table(g.buf), style), NULL);
}

static void draw_message(const char *text) {
    GtkTextIter at;
    gtk_text_buffer_set_text(g.buf, "", -1);
    gtk_text_buffer_get_end_iter(g.buf, &at);
    insert_with(&at, text, "note");
}

static void draw_headword(GtkTextIter *at, const char *term, const char *key) {
    insert_with(at, term, "headword");
    insert_with(at, "   ", "key");
    insert_with(at, key, "key");
    insert_with(at, "\n", "key");
}

static void draw_site_link(GtkTextIter *at, const char *text, const char *term) {
    char *url = take(ttime_dictionary_url(term));
    if (url[0]) insert_link(at, text, "link", "url", url);
    g_free(url);
}

static void draw_entry(gboolean all) {
    gtk_text_buffer_set_text(g.buf, "", -1);
    GtkTextIter at;
    gtk_text_buffer_get_end_iter(g.buf, &at);
    draw_headword(&at, g.entry_term, g.entry_key);

    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, g.entry_json, -1, NULL)) {
        g_object_unref(parser);
        return;
    }
    JsonObject *entry = json_node_get_object(json_parser_get_root(parser));
    JsonArray *sections = json_object_get_array_member(entry, "sections");
    const guint n = sections ? json_array_get_length(sections) : 0;
    const guint shown =
        all ? n : MIN(n, (guint)json_object_get_int_member_with_default(entry, "shownAtFirst", 8));
    for (guint i = 0; i < shown; i++) {
        JsonObject *sec = json_array_get_object_element(sections, i);
        insert_with(&at, json_object_get_string_member_with_default(sec, "title", ""), "heading");
        insert_with(&at, "\n", "body");
        if (g_strcmp0(json_object_get_string_member_with_default(sec, "kind", ""), "scan") == 0) {
            insert_with(&at, "A scanned page. ", "note");
            draw_site_link(&at, "See it on the website", g.entry_term);
            insert_with(&at, "\n", "body");
            continue;
        }
        JsonArray *senses = json_object_get_array_member(sec, "senses");
        const guint ns = senses ? json_array_get_length(senses) : 0;
        for (guint s = 0; s < ns; s++) {
            if (ns > 1) {
                char *num = g_strdup_printf("%u. ", s + 1);
                insert_with(&at, num, "number");
                g_free(num);
            }
            JsonArray *segs = json_array_get_array_element(senses, s);
            const guint nseg = segs ? json_array_get_length(segs) : 0;
            for (guint k = 0; k < nseg; k++) {
                JsonObject *seg = json_array_get_object_element(segs, k);
                if (json_object_has_member(seg, "tibetan")) {
                    insert_link(&at, json_object_get_string_member(seg, "tibetan"), "tibetan",
                                "wylie",
                                json_object_get_string_member_with_default(seg, "wylie", ""));
                } else if (json_object_has_member(seg, "label")) {
                    char *up = g_utf8_strup(json_object_get_string_member(seg, "label"), -1);
                    insert_with(&at, up, "label");
                    insert_with(&at, "  ", "body");
                    g_free(up);
                } else {
                    insert_with(&at, json_object_get_string_member_with_default(seg, "text", ""),
                                "body");
                }
            }
            insert_with(&at, "\n", "body");
        }
    }
    if (shown < n) {
        char *more = g_strdup_printf("\n%u more %s\n", n - shown,
                                     n - shown == 1 ? "dictionary" : "dictionaries");
        insert_link(&at, more, "link", "more", "1");
        g_free(more);
    }
    insert_with(&at,
                "\nFrom Christian Steinert’s Tibetan–English dictionary; each "
                "dictionary’s text belongs to its author. ",
                "credit");
    draw_site_link(&at, "Open this entry on the website", g.entry_term);
    g_object_unref(parser);

    GtkTextIter start;
    gtk_text_buffer_get_start_iter(g.buf, &start);
    if (!all) gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(g.view), &start, 0, FALSE, 0, 0);
}

static void show_query(const char *text) {
    gtk_label_set_text(GTK_LABEL(g.query), text && text[0] ? text : "");
}

/* ---- Looking up ---- */

typedef struct {
    guint generation;
    char *check_body;
    char *user_agent;
    JsonArray *candidates; /* owned ref */
    JsonParser *parser;
} Lookup;

static void lookup_free(Lookup *l) {
    g_free(l->check_body);
    g_free(l->user_agent);
    if (l->parser) g_object_unref(l->parser);
    g_free(l);
}

static void finish(Lookup *l, const char *message) {
    if (l->generation == g.generation) {
        gtk_spinner_stop(GTK_SPINNER(g.spinner));
        if (message) draw_message(message);
    }
    lookup_free(l);
}

static void show_entry(Lookup *l, JsonObject *cand, const char *entry_json) {
    gtk_spinner_stop(GTK_SPINNER(g.spinner));
    g_free(g.entry_json);
    g_free(g.entry_term);
    g_free(g.entry_key);
    g.entry_json = g_strdup(entry_json);
    g.entry_term = g_strdup(json_object_get_string_member_with_default(cand, "term", ""));
    g.entry_key = g_strdup(json_object_get_string_member_with_default(cand, "key", ""));
    show_query(g.entry_key);
    g_string_assign(g.typed, g.entry_key);
    draw_entry(FALSE);
    lookup_free(l);
}

static void show_not_found(Lookup *l, JsonObject *cand) {
    gtk_spinner_stop(GTK_SPINNER(g.spinner));
    const char *term = json_object_get_string_member_with_default(cand, "term", "");
    const char *key = json_object_get_string_member_with_default(cand, "key", "");
    show_query(key);
    g_string_assign(g.typed, key);
    gtk_text_buffer_set_text(g.buf, "", -1);
    GtkTextIter at;
    gtk_text_buffer_get_end_iter(g.buf, &at);
    draw_headword(&at, term, key);
    insert_with(&at, "\nNo entry in the dictionary for this word.\n", "note");
    draw_site_link(&at, "Search the dictionary website", term);
    lookup_free(l);
}

static void on_entry_answer(GObject *source, GAsyncResult *res, gpointer data);

static void fetch_entry(Lookup *l, int index) {
    JsonObject *cand = json_array_get_object_element(l->candidates, (guint)index);
    const char *key = json_object_get_string_member_with_default(cand, "key", "");
    const char *cached = g_hash_table_lookup(g.entries, key);
    if (cached) {
        show_entry(l, cand, cached);
        return;
    }
    char *url = take(ttime_dictionary_entry_url(key));
    SoupMessage *msg = url[0] ? soup_message_new("GET", url) : NULL;
    g_free(url);
    if (!msg) {
        finish(l, "The dictionary could not be reached. It needs an internet connection.");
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
    const guint status = msg ? soup_message_get_status(msg) : 0;
    if (!bytes || status < 200 || status >= 300) {
        if (bytes) g_bytes_unref(bytes);
        finish(l, "The dictionary could not be reached. It needs an internet connection.");
        return;
    }
    gsize len = 0;
    const char *raw = g_bytes_get_data(bytes, &len);
    char *body = g_strndup(raw, len);
    g_bytes_unref(bytes);
    char *entry = take(ttime_dictionary_entry_json(body));
    g_free(body);
    JsonObject *cand = json_array_get_object_element(l->candidates, (guint)index);
    if (!entry[0]) {
        g_free(entry);
        finish(l, "The dictionary could not be reached. It needs an internet connection.");
        return;
    }
    if (g_hash_table_size(g.entries) > 200) g_hash_table_remove_all(g.entries);
    g_hash_table_replace(g.entries,
                         g_strdup(json_object_get_string_member_with_default(cand, "key", "")),
                         g_strdup(entry));
    if (strstr(entry, "\"sections\":[]")) {
        show_not_found(l, cand);
    } else {
        show_entry(l, cand, entry);
    }
    g_free(entry);
}

static void picked(Lookup *l, int index) {
    if (index < 0 || (guint)index >= json_array_get_length(l->candidates)) {
        show_not_found(l, json_array_get_object_element(l->candidates, 0));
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
        finish(l, "The dictionary could not be reached. It needs an internet connection.");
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

static void look_up(const char *selection, const char *before, const char *after) {
    g.generation++;
    if (g.cancel) {
        g_cancellable_cancel(g.cancel);
        g_object_unref(g.cancel);
    }
    g.cancel = g_cancellable_new();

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
        draw_message(
            "Select Tibetan text, or put the caret in a word, then open the dictionary. "
            "Or type a word in Wylie and press Return.");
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
        finish(l, "The dictionary could not be reached. It needs an internet connection.");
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

/* The search line: Wylie typed through the engine. */
static void search(void) {
    char *s = g_strstrip(g_strdup(g.typed->str));
    if (s[0]) look_up_wylie(s);
    g_free(s);
}

/* ---- Clicks ---- */

static void on_click(GtkGestureClick *gesture, int n_press, double x, double y, gpointer data) {
    (void)gesture;
    (void)n_press;
    (void)data;
    int bx = 0, by = 0;
    gtk_text_view_window_to_buffer_coords(GTK_TEXT_VIEW(g.view), GTK_TEXT_WINDOW_WIDGET, (int)x,
                                          (int)y, &bx, &by);
    GtkTextIter at;
    if (!gtk_text_view_get_iter_at_location(GTK_TEXT_VIEW(g.view), &at, bx, by)) return;
    GSList *tags = gtk_text_iter_get_tags(&at);
    for (GSList *t = tags; t; t = t->next) {
        GObject *tag = G_OBJECT(t->data);
        const char *wylie = g_object_get_data(tag, "wylie");
        const char *url = g_object_get_data(tag, "url");
        if (wylie) {
            g_string_assign(g.typed, wylie);
            show_query(wylie);
            look_up_wylie(wylie);
            break;
        }
        if (url) {
            /* Only the dictionary's own site. */
            char *site = take(ttime_dictionary_site());
            if (g_str_has_prefix(url, site)) {
                GtkUriLauncher *launcher = gtk_uri_launcher_new(url);
                gtk_uri_launcher_launch(launcher, GTK_WINDOW(g.win), NULL, NULL, NULL);
                g_object_unref(launcher);
            }
            g_free(site);
            break;
        }
        if (g_object_get_data(tag, "more")) {
            draw_entry(TRUE);
            break;
        }
    }
    g_slist_free(tags);
}

/* ---- Window ---- */

static void on_close_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    (void)data;
    dictionary_panel_hide();
}

static gboolean on_close_request(GtkWindow *w, gpointer data) {
    (void)w;
    (void)data;
    dictionary_panel_hide();
    return TRUE;
}

static gboolean key(guint keyval, GdkModifierType state) {
    if (keyval == GDK_KEY_Escape) {
        dictionary_panel_hide();
        return TRUE;
    }
    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
        search();
        return TRUE;
    }
    if (keyval == GDK_KEY_BackSpace) {
        if (g.typed->len > 0) {
            /* Drop the last character (Wylie is ASCII, but be safe). */
            const char *end = g.typed->str + g.typed->len;
            const char *prev = g_utf8_find_prev_char(g.typed->str, end);
            g_string_truncate(g.typed, prev ? (gsize)(prev - g.typed->str) : 0);
            show_query(g.typed->str);
        }
        return TRUE;
    }
    if (!(state & (GDK_ALT_MASK | GDK_CONTROL_MASK | GDK_SUPER_MASK)) && keyval >= 0x20 &&
        keyval <= 0x7e) {
        g_string_append_c(g.typed, (char)keyval);
        show_query(g.typed->str);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode,
                               GdkModifierType state, gpointer data) {
    (void)controller;
    (void)keycode;
    (void)data;
    return key(keyval, state);
}

static void add_tags(void) {
    gtk_text_buffer_create_tag(g.buf, "body", "pixels-below-lines", 2, NULL);
    gtk_text_buffer_create_tag(g.buf, "headword", "family", TIBETAN_FONTS, "size-points", 26.0,
                               "pixels-below-lines", 4, NULL);
    gtk_text_buffer_create_tag(g.buf, "key", "foreground", "#888888", NULL);
    gtk_text_buffer_create_tag(g.buf, "heading", "weight", PANGO_WEIGHT_BOLD, "scale",
                               PANGO_SCALE_SMALL, "pixels-above-lines", 12, NULL);
    gtk_text_buffer_create_tag(g.buf, "number", "foreground", "#888888", NULL);
    gtk_text_buffer_create_tag(g.buf, "label", "foreground", "#888888", "scale",
                               PANGO_SCALE_X_SMALL, "weight", PANGO_WEIGHT_SEMIBOLD, NULL);
    gtk_text_buffer_create_tag(g.buf, "tibetan", "family", TIBETAN_FONTS, "foreground", "#2a6fbb",
                               NULL);
    gtk_text_buffer_create_tag(g.buf, "link", "foreground", "#2a6fbb", "underline",
                               PANGO_UNDERLINE_SINGLE, NULL);
    gtk_text_buffer_create_tag(g.buf, "note", "foreground", "#777777", NULL);
    gtk_text_buffer_create_tag(g.buf, "credit", "foreground", "#888888", "scale", PANGO_SCALE_SMALL,
                               "pixels-above-lines", 12, NULL);
}

static void ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    g.typed = g_string_new("");
    g.picks = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    g.entries = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    g.session = soup_session_new_with_options("timeout", 12, NULL);

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time Dictionary");
    gtk_window_set_decorated(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_hide_on_close(GTK_WINDOW(g.win), TRUE);
    gtk_widget_set_focusable(g.win, TRUE);
    g_signal_connect(g.win, "close-request", G_CALLBACK(on_close_request), NULL);

    GtkEventController *keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key_pressed), NULL);
    gtk_widget_add_controller(g.win, keys);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_top(outer, 10);
    gtk_widget_set_margin_bottom(outer, 10);
    gtk_widget_set_margin_start(outer, 10);
    gtk_widget_set_margin_end(outer, 10);
    gtk_window_set_child(GTK_WINDOW(g.win), outer);

    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *title = gtk_label_new("Dictionary");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_widget_set_hexpand(title, TRUE);
    gtk_box_append(GTK_BOX(header), title);
    GtkWidget *close = gtk_button_new_with_label("×");
    gtk_widget_set_can_focus(close, FALSE);
    g_signal_connect(close, "clicked", G_CALLBACK(on_close_clicked), NULL);
    gtk_box_append(GTK_BOX(header), close);
    gtk_box_append(GTK_BOX(outer), header);

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *prompt = gtk_label_new("Look up:");
    gtk_widget_add_css_class(prompt, "dim-label");
    gtk_box_append(GTK_BOX(bar), prompt);
    g.query = gtk_label_new("");
    gtk_widget_set_hexpand(g.query, TRUE);
    gtk_widget_set_halign(g.query, GTK_ALIGN_START);
    gtk_label_set_selectable(GTK_LABEL(g.query), FALSE);
    gtk_box_append(GTK_BOX(bar), g.query);
    g.spinner = gtk_spinner_new();
    gtk_box_append(GTK_BOX(bar), g.spinner);
    gtk_box_append(GTK_BOX(outer), bar);

    g.view = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(g.view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(g.view), FALSE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(g.view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(g.view), 6);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(g.view), 6);
    gtk_widget_set_can_focus(g.view, FALSE);
    g.buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(g.view));
    add_tags();
    GtkGesture *click = gtk_gesture_click_new();
    g_signal_connect(click, "released", G_CALLBACK(on_click), NULL);
    gtk_widget_add_controller(g.view, GTK_EVENT_CONTROLLER(click));

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), g.view);
    gtk_widget_set_vexpand(scroll, TRUE);
    gtk_box_append(GTK_BOX(outer), scroll);

    g_object_ref_sink(g.win);
}

bool dictionary_panel_is_visible(void) { return g.win && gtk_widget_get_visible(g.win); }

void dictionary_panel_hide(void) {
    if (g.win) gtk_widget_set_visible(g.win, FALSE);
}

void dictionary_panel_toggle(const char *selection, const char *before, const char *after) {
    if (dictionary_panel_is_visible()) {
        dictionary_panel_hide();
        return;
    }
    ensure();
    symbols_panel_hide();
    stacker_panel_hide();
    gtk_window_set_default_size(GTK_WINDOW(g.win), 520, 640);
    gtk_widget_set_visible(g.win, TRUE);
    gtk_window_present(GTK_WINDOW(g.win));
    const gboolean nothing =
        !(selection && selection[0]) && !(before && before[0]) && !(after && after[0]);
    /* Nothing at the caret: keep what you were reading. */
    if (nothing && g.showed_something) return;
    look_up(selection, before, after);
}

gboolean dictionary_panel_handle_key(guint keyval, guint modifiers) {
    if (!dictionary_panel_is_visible()) return FALSE;
    if (modifiers & IBUS_RELEASE_MASK) return FALSE;
    GdkModifierType state = 0;
    if (modifiers & IBUS_SHIFT_MASK) state |= GDK_SHIFT_MASK;
    if (modifiers & IBUS_CONTROL_MASK) state |= GDK_CONTROL_MASK;
    if (modifiers & IBUS_MOD1_MASK) state |= GDK_ALT_MASK;
    if (keyval == IBUS_KEY_Return || keyval == IBUS_KEY_KP_Enter) keyval = GDK_KEY_Return;
    if (keyval == IBUS_KEY_BackSpace) keyval = GDK_KEY_BackSpace;
    if (keyval == IBUS_KEY_Escape) keyval = GDK_KEY_Escape;
    return key(keyval, state);
}
