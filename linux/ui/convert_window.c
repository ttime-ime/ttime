#include "convert_window.h"

#include "i18n.h"
#include "keynorm.h"
#include "panel_palette.h"
#include "panel_theme.h"
#include "prefs.h"

#include <string.h>

#include <ttime.h>

enum { DIR_AUTO = 0, DIR_TO_TIBETAN = 1, DIR_TO_WYLIE = 2 };

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *input_view;
    GtkTextBuffer *input;
    GtkTextBuffer *output;
    GtkWidget *output_view;
    GtkWidget *direction;
    GtkWidget *used_label;
    GtkCssProvider *css;
    TTimeHost *host;
    GString *committed;
    gboolean applying;
} g;

static int direction_from_combo(void) {
    if (!g.direction) return DIR_AUTO;
    return gtk_drop_down_get_selected(GTK_DROP_DOWN(g.direction));
}

static void set_used_label(int used) {
    if (!g.used_label) return;
    char *text = ttime_trf("converter.used", "direction",
                           ttime_tr(used == DIR_TO_WYLIE ? "converter.direction.to_wylie"
                                                         : "converter.direction.to_tibetan"),
                           NULL);
    gtk_label_set_text(GTK_LABEL(g.used_label), text);
    g_free(text);
}

static void run_convert(void) {
    if (!g.input || !g.output) return;
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(g.input, &start, &end);
    char *src = gtk_text_buffer_get_text(g.input, &start, &end, FALSE);
    int used = 0;
    char *out = ttime_convert_directed(src ? src : "", ttime_prefs_precomposed(),
                                       direction_from_combo(), &used);
    gtk_text_buffer_set_text(g.output, out ? out : "", -1);
    if (src && src[0])
        set_used_label(used);
    else
        gtk_label_set_text(GTK_LABEL(g.used_label), "");
    if (g.output_view) {
        if (out && ttime_contains_tibetan_script(out))
            gtk_widget_add_css_class(g.output_view, "ttime-convert-tibetan");
        else
            gtk_widget_remove_css_class(g.output_view, "ttime-convert-tibetan");
    }
    g_free(src);
    if (out) ttime_string_free(out);
}

/* Write committed (+ optional preedit) into the Input buffer without treating it
 * as an external edit. */
static void sync_input_view(const char *marked) {
    if (!g.input || !g.committed) return;
    const char *pre = marked && marked[0] ? marked : "";
    char *full = g_strconcat(g.committed->str, pre, NULL);
    g.applying = TRUE;
    gtk_text_buffer_set_text(g.input, full, -1);
    if (pre[0]) {
        GtkTextIter start, end;
        const glong off = g_utf8_strlen(g.committed->str, -1);
        gtk_text_buffer_get_iter_at_offset(g.input, &start, (gint)off);
        gtk_text_buffer_get_end_iter(g.input, &end);
        gtk_text_buffer_select_range(g.input, &start, &end);
    } else {
        GtkTextIter end;
        gtk_text_buffer_get_end_iter(g.input, &end);
        gtk_text_buffer_place_cursor(g.input, &end);
    }
    g.applying = FALSE;
    g_free(full);
    run_convert();
}

static void adopt_buffer_as_committed(void) {
    if (!g.input || !g.committed) return;
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(g.input, &start, &end);
    char *text = gtk_text_buffer_get_text(g.input, &start, &end, FALSE);
    g_string_assign(g.committed, text ? text : "");
    g_free(text);
}

static void on_input_changed(GtkTextBuffer *buf, gpointer data) {
    (void)buf;
    (void)data;
    if (g.applying) return;
    /* Paste / cut / undo from GTK — take the buffer as committed Latin/Tibetan. */
    adopt_buffer_as_committed();
    run_convert();
}

static void on_direction_changed(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)obj;
    (void)pspec;
    (void)data;
    run_convert();
}

static void on_copy(GtkButton *btn, gpointer data) {
    (void)btn;
    (void)data;
    if (!g.output) return;
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(g.output, &start, &end);
    char *text = gtk_text_buffer_get_text(g.output, &start, &end, FALSE);
    GdkClipboard *clip = gtk_widget_get_clipboard(g.win);
    gdk_clipboard_set_text(clip, text ? text : "");
    g_free(text);
}

static void apply_css(void) {
    panel_theme_ensure();
    Palette p = panel_palette_current();
    char *css = g_strdup_printf(
        ".ttime-convert-window { background-color: %s; }"
        ".ttime-convert-window label, .ttime-convert-window textview {"
        "  color: %s; }"
        ".ttime-convert-title { font-weight: 700; font-size: 18pt; }"
        ".ttime-convert-blurb { opacity: 0.85; }"
        ".ttime-convert-tibetan { font-size: 16pt; }"
        ".ttime-convert-frame {"
        "  border: 1px solid alpha(%s, 0.35); border-radius: 6px; }",
        p.paper, p.ink, p.ink);
    if (!g.css) {
        g.css = gtk_css_provider_new();
        gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                                   GTK_STYLE_PROVIDER(g.css),
                                                   GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    gtk_css_provider_load_from_string(g.css, css);
    g_free(css);
}

static gboolean on_close_request(GtkWindow *win, gpointer data) {
    (void)data;
    gtk_widget_set_visible(GTK_WIDGET(win), FALSE);
    return TRUE; /* keep the singleton */
}

static unsigned gdk_to_ttime_mods(GdkModifierType state, gboolean release) {
    unsigned m = 0;
    if (state & GDK_SHIFT_MASK) m |= TTIME_MOD_SHIFT;
    if (state & GDK_LOCK_MASK) m |= TTIME_MOD_LOCK;
    if (state & GDK_CONTROL_MASK) m |= TTIME_MOD_CONTROL;
    if (state & GDK_ALT_MASK) m |= TTIME_MOD_MOD1;
    if (state & GDK_SUPER_MASK) m |= TTIME_MOD_SUPER;
    if (release) m |= TTIME_MOD_RELEASE;
    return m;
}

static void apply_compose(const char *insert, const char *marked) {
    if (!g.committed) g.committed = g_string_new(NULL);
    if (insert && insert[0]) g_string_append(g.committed, insert);
    sync_input_view(marked && marked[0] ? marked : "");
}

static void on_clipboard_text(GObject *source, GAsyncResult *res, gpointer data) {
    (void)data;
    char *text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), res, NULL);
    if (!text) return;
    if (!g.committed) g.committed = g_string_new(NULL);
    g_string_append(g.committed, text);
    g_free(text);
    sync_input_view("");
}

static void paste_clipboard(void) {
    GdkClipboard *clip = gtk_widget_get_clipboard(g.win);
    gdk_clipboard_read_text_async(clip, NULL, on_clipboard_text, NULL);
}

/* Compose through the host (Dictionary pattern). IM stays simple so IBus cannot
 * recurse; press *and* release are required for Left Shift tap. Input is not
 * editable — GTK must not also insert Latin beside our composer. */
static gboolean compose_key(guint keyval, guint keycode, GdkModifierType state, gboolean release) {
    if (keyval == GDK_KEY_Escape && !release) {
        gtk_widget_set_visible(g.win, FALSE);
        return TRUE;
    }
    if (!g.host) return FALSE;
    if (!g.committed) g.committed = g_string_new(NULL);

    /* Clipboard paste (view is not editable). */
    if (!release && (state & GDK_CONTROL_MASK) && (keyval == GDK_KEY_v || keyval == GDK_KEY_V)) {
        paste_clipboard();
        return TRUE;
    }
    /* Select-all / copy still useful; cut clears committed. */
    if (!release && (state & GDK_CONTROL_MASK) && (keyval == GDK_KEY_a || keyval == GDK_KEY_A)) {
        GtkTextIter start, end;
        gtk_text_buffer_get_bounds(g.input, &start, &end);
        gtk_text_buffer_select_range(g.input, &start, &end);
        return TRUE;
    }
    if (!release && (state & GDK_CONTROL_MASK) && (keyval == GDK_KEY_c || keyval == GDK_KEY_C)) {
        return FALSE; /* let GTK copy the selection */
    }
    if (!release && (state & GDK_CONTROL_MASK) && (keyval == GDK_KEY_x || keyval == GDK_KEY_X)) {
        g_string_assign(g.committed, "");
        sync_input_view("");
        return TRUE;
    }

    char *insert = NULL;
    char *marked = NULL;
    const bool composed =
        ttime_host_compose_dictionary_key(g.host, (unsigned)keyval, (unsigned)keycode,
                                          gdk_to_ttime_mods(state, release), &insert, &marked);
    if (composed) {
        apply_compose(insert, marked);
        g_free(insert);
        g_free(marked);
        return TRUE;
    }
    g_free(insert);
    g_free(marked);
    if (release) return FALSE;

    /* Fallback (rare): edit committed as Latin when the host did not take the key. */
    if (keyval == GDK_KEY_BackSpace) {
        if (g.committed->len > 0) {
            const char *s = g.committed->str;
            const char *end = s + g.committed->len;
            const char *prev = g_utf8_prev_char(end);
            g_string_truncate(g.committed, (gsize)(prev - s));
            sync_input_view("");
        }
        return TRUE;
    }
    if (!(state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))) {
        const guint32 ch = gdk_keyval_to_unicode(keyval);
        if (ch && ch >= 0x20 && ch != 0x7f) {
            char utf8[8];
            const int n = g_unichar_to_utf8(ch, utf8);
            utf8[n] = '\0';
            g_string_append(g.committed, utf8);
            sync_input_view("");
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean on_win_key_pressed(GtkEventControllerKey *ctl, guint keyval, guint keycode,
                                   GdkModifierType state, gpointer data) {
    (void)ctl;
    (void)keycode;
    (void)state;
    (void)data;
    if (keyval != GDK_KEY_Escape) return FALSE;
    gtk_widget_set_visible(g.win, FALSE);
    return TRUE;
}

static gboolean on_input_key_pressed(GtkEventControllerKey *ctl, guint keyval, guint keycode,
                                     GdkModifierType state, gpointer data) {
    (void)ctl;
    (void)data;
    if (keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter) keyval = GDK_KEY_Return;
    return compose_key(keyval, keycode, state, FALSE);
}

static gboolean on_input_key_released(GtkEventControllerKey *ctl, guint keyval, guint keycode,
                                      GdkModifierType state, gpointer data) {
    (void)ctl;
    (void)data;
    if (keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter) keyval = GDK_KEY_Return;
    return compose_key(keyval, keycode, state, TRUE);
}

static GtkWidget *make_scrolled_view(GtkTextBuffer **buf_out, GtkWidget **view_out,
                                     gboolean editable) {
    GtkTextBuffer *buf = gtk_text_buffer_new(NULL);
    GtkWidget *view = gtk_text_view_new_with_buffer(buf);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    /* Not editable: gtk-im-context-simple would still insert Latin next to our
     * composer. Input typing is owned by compose_key; output is display-only. */
    (void)editable;
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(view), TRUE);
    g_object_set(view, "im-module", "gtk-im-context-simple", NULL);
    gtk_widget_set_hexpand(view, TRUE);
    gtk_widget_set_vexpand(view, TRUE);
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), view);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(scroll, -1, 120);
    gtk_widget_add_css_class(scroll, "ttime-convert-frame");
    *buf_out = buf;
    if (view_out) *view_out = view;
    return scroll;
}

static void ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    g.committed = g_string_new(NULL);

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), ttime_tr("converter.window_title"));
    gtk_window_set_default_size(GTK_WINDOW(g.win), 560, 420);
    gtk_widget_add_css_class(g.win, "ttime-convert-window");
    g_signal_connect(g.win, "close-request", G_CALLBACK(on_close_request), NULL);
    GtkEventController *win_keys = gtk_event_controller_key_new();
    g_signal_connect(win_keys, "key-pressed", G_CALLBACK(on_win_key_pressed), NULL);
    gtk_widget_add_controller(g.win, win_keys);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(root, 16);
    gtk_widget_set_margin_bottom(root, 16);
    gtk_widget_set_margin_start(root, 16);
    gtk_widget_set_margin_end(root, 16);
    gtk_window_set_child(GTK_WINDOW(g.win), root);

    GtkWidget *title = gtk_label_new(ttime_tr("converter.heading"));
    gtk_widget_add_css_class(title, "ttime-convert-title");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(root), title);

    GtkWidget *blurb = gtk_label_new(ttime_tr("converter.blurb"));
    gtk_label_set_wrap(GTK_LABEL(blurb), TRUE);
    gtk_widget_add_css_class(blurb, "ttime-convert-blurb");
    gtk_widget_set_halign(blurb, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(root), blurb);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *dirs[] = {ttime_tr("converter.direction.auto"),
                          ttime_tr("converter.direction.to_tibetan"),
                          ttime_tr("converter.direction.to_wylie"), NULL};
    g.direction = gtk_drop_down_new_from_strings(dirs);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(g.direction), DIR_AUTO);
    g_signal_connect(g.direction, "notify::selected", G_CALLBACK(on_direction_changed), NULL);
    gtk_box_append(GTK_BOX(row), g.direction);

    GtkWidget *convert_btn = gtk_button_new_with_label(ttime_tr("converter.convert"));
    g_signal_connect_swapped(convert_btn, "clicked", G_CALLBACK(run_convert), NULL);
    gtk_box_append(GTK_BOX(row), convert_btn);

    GtkWidget *copy_btn = gtk_button_new_with_label(ttime_tr("converter.copy"));
    g_signal_connect(copy_btn, "clicked", G_CALLBACK(on_copy), NULL);
    gtk_box_append(GTK_BOX(row), copy_btn);

    g.used_label = gtk_label_new("");
    gtk_widget_set_halign(g.used_label, GTK_ALIGN_START);
    gtk_widget_set_hexpand(g.used_label, TRUE);
    gtk_box_append(GTK_BOX(row), g.used_label);
    gtk_box_append(GTK_BOX(root), row);

    GtkWidget *in_label = gtk_label_new(ttime_tr("converter.input"));
    gtk_widget_set_halign(in_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(root), in_label);
    GtkWidget *in_scroll = make_scrolled_view(&g.input, &g.input_view, TRUE);
    g_signal_connect(g.input, "changed", G_CALLBACK(on_input_changed), NULL);
    GtkEventController *in_keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(in_keys, GTK_PHASE_CAPTURE);
    g_signal_connect(in_keys, "key-pressed", G_CALLBACK(on_input_key_pressed), NULL);
    g_signal_connect(in_keys, "key-released", G_CALLBACK(on_input_key_released), NULL);
    gtk_widget_add_controller(g.input_view, in_keys);
    gtk_box_append(GTK_BOX(root), in_scroll);

    GtkWidget *out_label = gtk_label_new(ttime_tr("converter.result"));
    gtk_widget_set_halign(out_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(root), out_label);
    GtkWidget *out_scroll = make_scrolled_view(&g.output, &g.output_view, FALSE);
    gtk_box_append(GTK_BOX(root), out_scroll);

    apply_css();
    g_object_ref_sink(g.win);
}

void convert_window_restyle(void) {
    if (!g.inited) return;
    apply_css();
}

void convert_window_show(TTimeHost *host, const char *seed) {
    ensure();
    g.host = host;
    if (!g.committed) g.committed = g_string_new(NULL);
    g_string_assign(g.committed, seed ? seed : "");
    /* A seed replaces the input. Without one, start empty so a stale previous input
     * does not look like the current selection. */
    sync_input_view("");
    gtk_window_present(GTK_WINDOW(g.win));
    if (g.input_view) gtk_widget_grab_focus(g.input_view);
}
