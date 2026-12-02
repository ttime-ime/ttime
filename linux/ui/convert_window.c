#include "convert_window.h"

#include "panel_palette.h"
#include "panel_theme.h"
#include "prefs.h"

#include <string.h>

#include <ttime.h>

enum { DIR_AUTO = 0, DIR_TO_TIBETAN = 1, DIR_TO_WYLIE = 2 };

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkTextBuffer *input;
    GtkTextBuffer *output;
    GtkWidget *output_view;
    GtkWidget *direction;
    GtkWidget *used_label;
    GtkCssProvider *css;
} g;

static int direction_from_combo(void) {
    if (!g.direction) return DIR_AUTO;
    return gtk_drop_down_get_selected(GTK_DROP_DOWN(g.direction));
}

static void set_used_label(int used) {
    if (!g.used_label) return;
    const char *text = (used == DIR_TO_WYLIE) ? "Used: Tibetan → Wylie" : "Used: Wylie → Tibetan";
    gtk_label_set_text(GTK_LABEL(g.used_label), text);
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

static void on_input_changed(GtkTextBuffer *buf, gpointer data) {
    (void)buf;
    (void)data;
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

static gboolean on_key_pressed(GtkEventControllerKey *ctl, guint keyval, guint keycode,
                               GdkModifierType state, gpointer data) {
    (void)ctl;
    (void)keycode;
    (void)state;
    (void)data;
    if (keyval != GDK_KEY_Escape) return FALSE;
    gtk_widget_set_visible(g.win, FALSE);
    return TRUE;
}

static GtkWidget *make_scrolled_view(GtkTextBuffer **buf_out, GtkWidget **view_out,
                                     gboolean editable) {
    GtkTextBuffer *buf = gtk_text_buffer_new(NULL);
    GtkWidget *view = gtk_text_view_new_with_buffer(buf);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view), editable);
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

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time Converter");
    gtk_window_set_default_size(GTK_WINDOW(g.win), 560, 420);
    gtk_widget_add_css_class(g.win, "ttime-convert-window");
    g_signal_connect(g.win, "close-request", G_CALLBACK(on_close_request), NULL);
    GtkEventController *keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key_pressed), NULL);
    gtk_widget_add_controller(g.win, keys);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(root, 16);
    gtk_widget_set_margin_bottom(root, 16);
    gtk_widget_set_margin_start(root, 16);
    gtk_widget_set_margin_end(root, 16);
    gtk_window_set_child(GTK_WINDOW(g.win), root);

    GtkWidget *title = gtk_label_new("Converter");
    gtk_widget_add_css_class(title, "ttime-convert-title");
    gtk_widget_set_halign(title, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(root), title);

    GtkWidget *blurb = gtk_label_new(
        "Paste Tibetan or Wylie (EWTS). Auto picks a direction from the script. "
        "When a host app cannot replace a selection, copy from here.");
    gtk_label_set_wrap(GTK_LABEL(blurb), TRUE);
    gtk_widget_add_css_class(blurb, "ttime-convert-blurb");
    gtk_widget_set_halign(blurb, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(root), blurb);

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *dirs[] = {"Auto", "Wylie → Tibetan", "Tibetan → Wylie", NULL};
    g.direction = gtk_drop_down_new_from_strings(dirs);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(g.direction), DIR_AUTO);
    g_signal_connect(g.direction, "notify::selected", G_CALLBACK(on_direction_changed), NULL);
    gtk_box_append(GTK_BOX(row), g.direction);

    GtkWidget *convert_btn = gtk_button_new_with_label("Convert");
    g_signal_connect_swapped(convert_btn, "clicked", G_CALLBACK(run_convert), NULL);
    gtk_box_append(GTK_BOX(row), convert_btn);

    GtkWidget *copy_btn = gtk_button_new_with_label("Copy result");
    g_signal_connect(copy_btn, "clicked", G_CALLBACK(on_copy), NULL);
    gtk_box_append(GTK_BOX(row), copy_btn);

    g.used_label = gtk_label_new("");
    gtk_widget_set_halign(g.used_label, GTK_ALIGN_START);
    gtk_widget_set_hexpand(g.used_label, TRUE);
    gtk_box_append(GTK_BOX(row), g.used_label);
    gtk_box_append(GTK_BOX(root), row);

    GtkWidget *in_label = gtk_label_new("Input");
    gtk_widget_set_halign(in_label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(root), in_label);
    GtkWidget *in_scroll = make_scrolled_view(&g.input, NULL, TRUE);
    g_signal_connect(g.input, "changed", G_CALLBACK(on_input_changed), NULL);
    gtk_box_append(GTK_BOX(root), in_scroll);

    GtkWidget *out_label = gtk_label_new("Result");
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

void convert_window_show(const char *seed) {
    ensure();
    /* A seed replaces the input. Without one, start empty so a stale previous input
     * does not look like the current selection. set_text fires "changed", which
     * converts once. */
    gtk_text_buffer_set_text(g.input, seed ? seed : "", -1);
    gtk_window_present(GTK_WINDOW(g.win));
}
