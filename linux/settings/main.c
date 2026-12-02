/* T-Time Preferences (GTK4). Edits ~/.config/t-time/ibus.ini shared with the
 * IBus engine. Also supports --get / --set / --list like the Windows companion.
 *
 * The window follows macOS SettingsWindow.swift and AboutColumn.swift: the settings
 * on the left, and on the right an About column in the current look (wordmark,
 * illustration, words, then version, links, licences and acknowledgements). Narrower
 * than 760 px the About column moves to a window of its own. */
#include "convert_cli.h"
#include "i18n.h"
#include "panel_palette.h"
#include "prefs.h"
#include "ttime.h"

#ifndef TTIME_VERSION
#define TTIME_VERSION "unknown"
#endif

#include <stdio.h>
#include <string.h>
#include <sys/utsname.h>

#include <gtk/gtk.h>

#define COLLAPSE_BELOW 760
#define ABOUT_MIN 330
#define ABOUT_MAX 400

typedef struct {
    GtkWidget *win;
    GtkWidget *about_scroll;
    GtkWidget *about_button;
    GtkWidget *art;
    int art_width;
    GtkWidget *about_win;
    GtkCssProvider *css;
    gboolean collapsed;
    int last_width;
} App;

static App app_state;

/* ---- Assets ---------------------------------------------------------------- */

static char *find_asset(const char *filename) {
    char *exe = g_file_read_link("/proc/self/exe", NULL);
    if (exe) {
        char *dir = g_path_get_dirname(exe);
        char *path = g_build_filename(dir, filename, NULL);
        g_free(dir);
        g_free(exe);
        if (g_file_test(path, G_FILE_TEST_EXISTS)) return path;
        g_free(path);
    }
    char *user = g_build_filename(g_get_user_data_dir(), "ttime", filename, NULL);
    if (g_file_test(user, G_FILE_TEST_EXISTS)) return user;
    g_free(user);
    const char *const *dirs = g_get_system_data_dirs();
    for (int i = 0; dirs && dirs[i]; i++) {
        char *path = g_build_filename(dirs[i], "ttime", filename, NULL);
        if (g_file_test(path, G_FILE_TEST_EXISTS)) return path;
        g_free(path);
    }
    /* Source tree, so a build that has not copied the pictures yet still finds them. */
    const char *places[] = {"linux/settings/assets", "macos/Resources", "windows/toolbar/assets",
                            NULL};
    for (int i = 0; places[i]; i++) {
        char *cwd = g_get_current_dir();
        char *path = g_build_filename(cwd, places[i], filename, NULL);
        g_free(cwd);
        if (g_file_test(path, G_FILE_TEST_EXISTS)) return path;
        g_free(path);
    }
    return NULL;
}

/* A picture drawn at exactly the size it is asked for, whole and never cropped. (A
 * GtkPicture asks for its own pixel size and fills any width it is given, so it
 * cannot sit left-aligned at a chosen size inside a scrolled column.) */
typedef struct {
    GtkWidget parent;
    GdkTexture *texture;
    int width;
    int height;
} TTimePicture;

typedef struct {
    GtkWidgetClass parent_class;
} TTimePictureClass;

G_DEFINE_TYPE(TTimePicture, ttime_picture, GTK_TYPE_WIDGET)

static void ttime_picture_measure(GtkWidget *widget, GtkOrientation orientation, int for_size,
                                  int *minimum, int *natural, int *minimum_baseline,
                                  int *natural_baseline) {
    (void)for_size;
    TTimePicture *self = (TTimePicture *)widget;
    *minimum = *natural = orientation == GTK_ORIENTATION_HORIZONTAL ? self->width : self->height;
    *minimum_baseline = *natural_baseline = -1;
}

static void ttime_picture_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    TTimePicture *self = (TTimePicture *)widget;
    const int w = gtk_widget_get_width(widget);
    const int h = gtk_widget_get_height(widget);
    if (!self->texture || w < 1 || h < 1) return;
    graphene_rect_t bounds;
    graphene_rect_init(&bounds, 0, 0, w, h);
    gtk_snapshot_append_scaled_texture(snapshot, self->texture, GSK_SCALING_FILTER_TRILINEAR,
                                       &bounds);
}

static void ttime_picture_dispose(GObject *object) {
    g_clear_object(&((TTimePicture *)object)->texture);
    G_OBJECT_CLASS(ttime_picture_parent_class)->dispose(object);
}

static void ttime_picture_class_init(TTimePictureClass *klass) {
    GTK_WIDGET_CLASS(klass)->measure = ttime_picture_measure;
    GTK_WIDGET_CLASS(klass)->snapshot = ttime_picture_snapshot;
    G_OBJECT_CLASS(klass)->dispose = ttime_picture_dispose;
}

static void ttime_picture_init(TTimePicture *self) { (void)self; }

static void picture_set_width(GtkWidget *pic, int width) {
    TTimePicture *self = (TTimePicture *)pic;
    const int w = gdk_texture_get_width(self->texture);
    const int h = gdk_texture_get_height(self->texture);
    self->width = width;
    self->height = (int)((double)h * width / (double)w + 0.5);
    gtk_widget_queue_resize(pic);
}

/* The file is larger than the box so a high-density display stays sharp. */
static GtkWidget *picture_new(const char *filename, int width, const char *alt) {
    char *path = find_asset(filename);
    if (!path) return NULL;
    GError *err = NULL;
    GdkTexture *tex = gdk_texture_new_from_filename(path, &err);
    g_free(path);
    if (!tex) {
        g_clear_error(&err);
        return NULL;
    }
    TTimePicture *self = g_object_new(ttime_picture_get_type(), NULL);
    self->texture = tex;
    GtkWidget *pic = GTK_WIDGET(self);
    picture_set_width(pic, width);
    gtk_widget_set_halign(pic, GTK_ALIGN_START);
    gtk_widget_set_valign(pic, GTK_ALIGN_START);
    gtk_widget_set_overflow(pic, GTK_OVERFLOW_HIDDEN);
    if (alt) {
        gtk_accessible_update_property(GTK_ACCESSIBLE(pic), GTK_ACCESSIBLE_PROPERTY_LABEL, alt, -1);
    }
    return pic;
}

/* ---- Look ------------------------------------------------------------------ */

typedef struct {
    const char *wordmark;
    const char *wordmark_dark;
    int wordmark_width;
    const char *art;
    const char *art_label;
    const char *headline;
    const char *subheadline;
    const char *body;
} AboutLook;

static AboutLook about_look(int style) {
    switch (style) {
    case 2:
        return (AboutLook){"greentea-wordmark.png",
                           "greentea-wordmark-dark.png",
                           280,
                           "about-greentea.jpg",
                           ttime_tr("about.art.greentea.alt"),
                           ttime_tr("about.greentea.headline"),
                           ttime_tr("about.greentea.subheadline"),
                           ttime_tr("about.greentea.body")};
    case 3:
        return (AboutLook){"vessel-wordmark.png",
                           "vessel-wordmark-dark.png",
                           280,
                           "about-vessel.jpg",
                           ttime_tr("about.art.vessel.alt"),
                           ttime_tr("about.vessel.headline"),
                           NULL,
                           NULL};
    case 4:
        return (AboutLook){"toolbar-logo-killme.png",
                           "toolbar-logo-killme-dark.png",
                           180,
                           "about-killme.jpg",
                           ttime_tr("about.art.killme.alt"),
                           NULL,
                           NULL,
                           NULL};
    case 1:
        return (AboutLook){"toolbar-logo-brutal.png",
                           "toolbar-logo-brutal-dark.png",
                           180,
                           "about-brutal.jpg",
                           ttime_tr("about.art.brutal.alt"),
                           NULL,
                           NULL,
                           NULL};
    default:
        return (AboutLook){"toolbar-logo.png",
                           "toolbar-logo.png",
                           180,
                           "about-bubblegum.jpg",
                           ttime_tr("about.art.bubblegum.alt"),
                           NULL,
                           NULL,
                           NULL};
    }
}

/* macOS AboutPresentation.background, and Theme.brandInk for the headings. */
static const char *about_background(int style, gboolean dark, const Palette *p) {
    if (style == 2) return dark ? "#1D2A23" : "#EAF2ED";
    if (style == 3) return dark ? "#221C1B" : "#E6DDCB";
    if (style == 1 || style == 4) return p->tile;
    return p->paper;
}

static const char *heading_ink(int style, gboolean dark, const Palette *p) {
    if (style == 2) return dark ? "#83C6A9" : "#006341";
    if (style == 3) return dark ? "#E58A89" : "#A62E2F";
    return p->ink;
}

static void apply_css(App *a) {
    const int style = ttime_prefs_style();
    const gboolean dark = panel_palette_prefer_dark();
    const gboolean consumer = style == 2 || style == 3;
    const Palette p = panel_palette_current();
    const char *brand = style == 3 ? "#A62E2F" : "#006341";
    const char *ink = heading_ink(style, dark, &p);

    GString *css = g_string_new(NULL);
    if (consumer) {
        g_string_append_printf(css,
                               "window.ttime-prefs, .ttime-settings { background-color: %s; "
                               "color: %s; }"
                               ".ttime-settings label.ttime-h { color: %s; font-size: 17px; "
                               "font-weight: 600; }"
                               ".ttime-settings checkbutton check:checked, "
                               ".ttime-settings checkbutton check:indeterminate "
                               "{ background-color: %s; border-color: %s; color: #FFFFFF; "
                               "background-image: none; }",
                               p.paper, p.ink, ink, brand, brand);
    } else {
        g_string_append(css, ".ttime-settings label.ttime-h { font-weight: bold; }");
    }
    g_string_append_printf(css,
                           ".ttime-about { background-color: %s; color: %s; }"
                           ".ttime-about label { color: %s; }"
                           ".ttime-about label.ttime-heading { color: %s; }"
                           ".ttime-about label.ttime-muted { color: %s; }"
                           ".ttime-about button.link, .ttime-about button.link:hover "
                           "{ color: %s; padding: 0; min-height: 0; min-width: 0; }"
                           ".ttime-about button.link label { color: %s; font-weight: 500; "
                           "font-size: 11px; }"
                           ".ttime-about .ttime-art { border-radius: %dpx; }"
                           ".ttime-about separator { background-color: %s; min-height: 1px; }"
                           ".ttime-settings separator { min-height: 1px; }"
                           "label.ttime-note { color: %s; font-size: 11px; }",
                           about_background(style, dark, &p), p.ink, p.ink, ink, p.secondary, ink,
                           ink, consumer ? p.banner_radius : 0, p.border,
                           consumer ? p.secondary : "alpha(currentColor, 0.7)");
    gtk_css_provider_load_from_string(a->css, css->str);
    g_string_free(css, TRUE);
}

/* ---- Facts ----------------------------------------------------------------- */

static char *platform_text(void) {
    char *pretty = g_get_os_info(G_OS_INFO_KEY_PRETTY_NAME);
    struct utsname u;
    const char *arch = "";
    if (uname(&u) == 0) {
        arch = strcmp(u.machine, "aarch64") == 0 || strcmp(u.machine, "arm64") == 0 ? "ARM64"
               : strcmp(u.machine, "x86_64") == 0                                   ? "x86-64"
                                                                                    : u.machine;
    }
    char *out = ttime_trf("about.platform", "os", pretty ? pretty : "Linux", "arch", arch, NULL);
    g_free(pretty);
    return out;
}

typedef struct {
    const char *text_key;
    const char *title_key; /* NULL: show title as written (a web address) */
    const char *title;
    const char *url;
} Credit;

#define REPO_BLOB "https://github.com/ttime-ime/ttime/blob/main/"

static const Credit credits[] = {
    {"about.credits.steinert", NULL, "dictionary.christian-steinert.de",
     "https://dictionary.christian-steinert.de"},
    {"about.credits.sanskrit", "about.credits.sanskrit_link", NULL,
     REPO_BLOB "data/sanskrit/README.md"},
    {"about.credits.noto", "about.credits.font_link", NULL,
     REPO_BLOB "macos/Resources/OFL-NotoSerifTibetan.txt"},
    {"about.credits.nunito", "about.credits.font_link", NULL,
     REPO_BLOB "macos/Resources/Fonts/OFL-Nunito.txt"},
};

/* ---- Widgets --------------------------------------------------------------- */

static GtkWidget *text_label(const char *text, const char *css_class, double size_scale) {
    GtkWidget *l = gtk_label_new(text);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_set_halign(l, GTK_ALIGN_FILL);
    if (css_class) gtk_widget_add_css_class(l, css_class);
    if (size_scale != 1.0) {
        PangoAttrList *attrs = pango_attr_list_new();
        pango_attr_list_insert(attrs, pango_attr_scale_new(size_scale));
        gtk_label_set_attributes(GTK_LABEL(l), attrs);
        pango_attr_list_unref(attrs);
    }
    return l;
}

static GtkWidget *link_new(const char *title, const char *url) {
    GtkWidget *b = gtk_link_button_new_with_label(url, title);
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    gtk_widget_set_tooltip_text(b, url);
    return b;
}

static GtkWidget *rule_new(void) { return gtk_separator_new(GTK_ORIENTATION_HORIZONTAL); }

static void add_spaced(GtkWidget *box, GtkWidget *child, int after) {
    gtk_widget_set_margin_bottom(child, after);
    gtk_box_append(GTK_BOX(box), child);
}

/* The illustrated About column: the look's mark, picture and words, then the facts. */
static GtkWidget *build_about_content(int art_width, GtkWidget **art_out) {
    const int style = ttime_prefs_style();
    const gboolean dark = panel_palette_prefer_dark();
    const AboutLook look = about_look(style);
    const gboolean consumer = style == 2 || style == 3;

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(box, "ttime-about");
    gtk_widget_set_margin_top(box, 22);
    gtk_widget_set_margin_bottom(box, 24);
    gtk_widget_set_margin_start(box, 24);
    gtk_widget_set_margin_end(box, 24);
    gtk_widget_set_vexpand(box, TRUE);

    GtkWidget *mark = picture_new(dark ? look.wordmark_dark : look.wordmark, look.wordmark_width,
                                  ttime_tr("about.wordmark.alt"));
    if (mark) {
        add_spaced(box, mark, 20);
    } else {
        add_spaced(box, text_label(ttime_tr("panel.logo.alt"), "ttime-heading", 1.6), 20);
    }

    GtkWidget *art = picture_new(look.art, art_width, look.art_label);
    if (art_out) *art_out = art;
    if (art) {
        gtk_widget_add_css_class(art, "ttime-art");
        add_spaced(box, art, 18);
    }

    if (look.headline) {
        GtkWidget *h = text_label(look.headline, "ttime-heading", 1.7);
        PangoAttrList *attrs = pango_attr_list_new();
        pango_attr_list_insert(attrs, pango_attr_scale_new(1.7));
        pango_attr_list_insert(
            attrs, pango_attr_weight_new(consumer ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_SEMIBOLD));
        gtk_label_set_attributes(GTK_LABEL(h), attrs);
        pango_attr_list_unref(attrs);
        add_spaced(box, h, 12);
    }
    if (look.subheadline) add_spaced(box, text_label(look.subheadline, NULL, 1.15), 6);
    if (look.body) add_spaced(box, text_label(look.body, "ttime-muted", 1.0), 0);
    if (look.headline || look.body) {
        GtkWidget *r = rule_new();
        gtk_widget_set_margin_top(r, 20);
        add_spaced(box, r, 18);
    }

    GtkWidget *about = text_label(ttime_tr("about.heading"), "ttime-heading", 1.15);
    PangoAttrList *bold = pango_attr_list_new();
    pango_attr_list_insert(bold, pango_attr_scale_new(1.15));
    pango_attr_list_insert(bold, pango_attr_weight_new(PANGO_WEIGHT_SEMIBOLD));
    gtk_label_set_attributes(GTK_LABEL(about), bold);
    pango_attr_list_unref(bold);
    add_spaced(box, about, 8);

    char *version = ttime_trf("about.version", "version", TTIME_VERSION, NULL);
    add_spaced(box, text_label(version, NULL, 0.92), 3);
    g_free(version);
    char *platform = platform_text();
    add_spaced(box, text_label(platform, NULL, 0.92), 3);
    g_free(platform);
    add_spaced(box, text_label(ttime_tr("about.summary"), NULL, 0.92), 6);
    char *source_text = ttime_trf("about.source", "address", "github.com/ttime-ime/ttime", NULL);
    add_spaced(box, link_new(source_text, "https://github.com/ttime-ime/ttime"), 2);
    g_free(source_text);
    char *website_text = ttime_trf("about.website", "address", "ttime-ime.github.io/site", NULL);
    add_spaced(box, link_new(website_text, "https://ttime-ime.github.io/site/"), 8);
    g_free(website_text);
    add_spaced(box, text_label(ttime_tr("about.licence"), "ttime-muted", 0.85), 8);
    add_spaced(box, text_label(ttime_tr("about.uninstall.help.linux"), "ttime-muted", 0.85), 16);

    GtkWidget *ack = text_label(ttime_tr("about.acknowledgements"), NULL, 0.92);
    PangoAttrList *ab = pango_attr_list_new();
    pango_attr_list_insert(ab, pango_attr_scale_new(0.92));
    pango_attr_list_insert(ab, pango_attr_weight_new(PANGO_WEIGHT_SEMIBOLD));
    gtk_label_set_attributes(GTK_LABEL(ack), ab);
    pango_attr_list_unref(ab);
    add_spaced(box, ack, 6);
    for (size_t i = 0; i < G_N_ELEMENTS(credits); i++) {
        add_spaced(box, text_label(ttime_tr(credits[i].text_key), "ttime-muted", 0.85), 2);
        add_spaced(
            box,
            link_new(credits[i].title_key ? ttime_tr(credits[i].title_key) : credits[i].title,
                     credits[i].url),
            9);
    }
    return box;
}

static GtkWidget *about_scroller_new(App *a) {
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),
                                  build_about_content(a->art_width, &a->art));
    gtk_widget_add_css_class(scroll, "ttime-about");
    gtk_accessible_update_property(GTK_ACCESSIBLE(scroll), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   ttime_tr("about.window_label"), -1);
    return scroll;
}

/* ---- Settings column ------------------------------------------------------- */

static void on_scheme_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    ttime_prefs_set_scheme((int)gtk_drop_down_get_selected(drop));
}

static void on_start_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    ttime_prefs_set_start_latin(gtk_drop_down_get_selected(drop) == 1);
}

static void on_language_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    ttime_prefs_set_language_index((int)gtk_drop_down_get_selected(drop));
}

static void on_output_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    (void)user_data;
    ttime_prefs_set_precomposed(gtk_drop_down_get_selected(drop) == 1);
}

static gboolean restyle_idle(gpointer user_data) {
    App *a = user_data;
    apply_css(a);
    if (a->about_scroll) {
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(a->about_scroll),
                                      build_about_content(a->art_width, &a->art));
    }
    if (a->about_win) gtk_window_destroy(GTK_WINDOW(a->about_win));
    return G_SOURCE_REMOVE;
}

static void on_style_changed(GtkDropDown *drop, GParamSpec *pspec, gpointer user_data) {
    (void)pspec;
    /* 0 = Bubblegum, 1 = Brutalist, 2 = GreenTea, 3 = Vessel */
    ttime_prefs_set_style((int)gtk_drop_down_get_selected(drop));
    /* Let the dropdown's own handler return before its look changes underneath it. */
    g_idle_add(restyle_idle, user_data);
}

static void on_toolbar_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_show_toolbar(gtk_check_button_get_active(btn));
}

static void on_accents_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_accents(gtk_check_button_get_active(btn));
}

static void on_sanskrit_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_sanskrit(gtk_check_button_get_active(btn));
}

static void on_debug_toggled(GtkCheckButton *btn, gpointer user_data) {
    (void)user_data;
    ttime_prefs_set_debug_keys(gtk_check_button_get_active(btn));
}

static void on_about_window_destroyed(GtkWidget *w, gpointer user_data) {
    (void)w;
    ((App *)user_data)->about_win = NULL;
}

/* The About column on its own, for a window too narrow to show it beside the settings. */
static void on_about_clicked(GtkButton *btn, gpointer user_data) {
    (void)btn;
    App *a = user_data;
    if (!a->about_win) {
        GtkWidget *w = gtk_window_new();
        gtk_window_set_title(GTK_WINDOW(w), ttime_tr("about.title"));
        gtk_window_set_default_size(GTK_WINDOW(w), 380, 720);
        gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(a->win));
        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                       GTK_POLICY_AUTOMATIC);
        gtk_widget_add_css_class(scroll, "ttime-about");
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), build_about_content(332, NULL));
        gtk_window_set_child(GTK_WINDOW(w), scroll);
        g_signal_connect(w, "destroy", G_CALLBACK(on_about_window_destroyed), a);
        a->about_win = w;
    }
    gtk_window_present(GTK_WINDOW(a->about_win));
}

static GtkWidget *heading(const char *title) {
    GtkWidget *l = gtk_label_new(title);
    gtk_widget_add_css_class(l, "ttime-h");
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    gtk_widget_set_margin_bottom(l, 3);
    return l;
}

static GtkWidget *note(const char *text) {
    GtkWidget *l = text_label(text, "ttime-note", 1.0);
    return l;
}

static GtkWidget *labelled(const char *text, GtkWidget *control) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
    GtkWidget *l = gtk_label_new(text);
    gtk_widget_set_halign(l, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(row), l);
    gtk_widget_set_halign(control, GTK_ALIGN_START);
    gtk_widget_set_size_request(control, 300, -1);
    gtk_box_append(GTK_BOX(row), control);
    return row;
}

static GtkWidget *check(const char *label, gboolean active, GCallback cb) {
    GtkWidget *c = gtk_check_button_new();
    GtkWidget *l = gtk_label_new(label);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_check_button_set_child(GTK_CHECK_BUTTON(c), l);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(c), active);
    g_signal_connect(c, "toggled", cb, NULL);
    return c;
}

static GtkWidget *settings_column_new(App *a) {
    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scroll, TRUE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(scroll), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   ttime_tr("settings.accessibility.label"), -1);

    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 9);
    gtk_widget_add_css_class(outer, "ttime-settings");
    gtk_widget_set_margin_top(outer, 22);
    gtk_widget_set_margin_bottom(outer, 24);
    gtk_widget_set_margin_start(outer, 28);
    gtk_widget_set_margin_end(outer, 28);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), outer);

    /* --- Typing --- */
    gtk_box_append(GTK_BOX(outer), heading(ttime_tr("settings.heading.typing")));

    const char *output_items[] = {ttime_tr("settings.output.normalised"),
                                  ttime_tr("settings.output.precomposed"), NULL};
    GtkWidget *output = gtk_drop_down_new_from_strings(output_items);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(output), ttime_prefs_precomposed() ? 1 : 0);
    g_signal_connect(output, "notify::selected", G_CALLBACK(on_output_changed), NULL);
    gtk_box_append(GTK_BOX(outer), labelled(ttime_tr("settings.label.output_form"), output));

    const char *scheme_items[] = {ttime_tr("settings.scheme.ewts"),
                                  ttime_tr("settings.scheme.qwerty"),
                                  ttime_tr("settings.scheme.otani"),
                                  ttime_tr("settings.scheme.dzongkha"),
                                  ttime_tr("settings.scheme.prc"),
                                  ttime_tr("settings.scheme.prc_ascii"),
                                  NULL};
    GtkWidget *scheme = gtk_drop_down_new_from_strings(scheme_items);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(scheme), (guint)ttime_prefs_scheme());
    g_signal_connect(scheme, "notify::selected", G_CALLBACK(on_scheme_changed), NULL);
    gtk_box_append(GTK_BOX(outer), labelled(ttime_tr("settings.label.keyboard"), scheme));

    const char *start_items[] = {ttime_tr("settings.start.tibetan"),
                                 ttime_tr("settings.start.latin"), NULL};
    GtkWidget *start = gtk_drop_down_new_from_strings(start_items);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(start), ttime_prefs_start_latin() ? 1 : 0);
    g_signal_connect(start, "notify::selected", G_CALLBACK(on_start_changed), NULL);
    gtk_box_append(GTK_BOX(outer), labelled(ttime_tr("settings.label.start_in"), start));

    /* Language: system default, then each shipped language under its own name. */
    GPtrArray *language_items = g_ptr_array_new();
    g_ptr_array_add(language_items, (gpointer)ttime_tr("settings.language.system"));
    for (int i = 1; ttime_settings_value("language", i); i++) {
        const char *name = ttime_i18n_language_name(ttime_settings_value("language", i));
        g_ptr_array_add(language_items,
                        (gpointer)(name ? name : ttime_settings_value("language", i)));
    }
    g_ptr_array_add(language_items, NULL);
    GtkWidget *language =
        gtk_drop_down_new_from_strings((const char *const *)language_items->pdata);
    g_ptr_array_free(language_items, TRUE);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(language), (guint)ttime_prefs_language_index());
    g_signal_connect(language, "notify::selected", G_CALLBACK(on_language_changed), NULL);
    gtk_box_append(GTK_BOX(outer), labelled(ttime_tr("settings.label.language"), language));
    gtk_box_append(GTK_BOX(outer), note(ttime_tr("settings.language.restart")));

    /* The Look picker is unplugged: killme is the only look for now. To bring it back,
     * set this to TRUE and add the names back to ENABLED_STYLES in the core. */
    const gboolean look_picker_plugged = FALSE;
    if (look_picker_plugged) {
        const char *style_items[] = {ttime_tr("style.bubblegum"), ttime_tr("style.brutal"),
                                     ttime_tr("style.greentea"),  ttime_tr("style.vessel"),
                                     ttime_tr("style.killme"),    NULL};
        GtkWidget *style = gtk_drop_down_new_from_strings(style_items);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(style), (guint)ttime_prefs_style());
        g_signal_connect(style, "notify::selected", G_CALLBACK(on_style_changed), a);
        gtk_box_append(GTK_BOX(outer), labelled(ttime_tr("settings.label.look"), style));
    }

    gtk_box_append(GTK_BOX(outer), check(ttime_tr("settings.typing.sanskrit"),
                                         ttime_prefs_sanskrit(), G_CALLBACK(on_sanskrit_toggled)));
    gtk_box_append(GTK_BOX(outer), check(ttime_tr("settings.typing.accents"), ttime_prefs_accents(),
                                         G_CALLBACK(on_accents_toggled)));

    /* --- Dictionary --- */
    gtk_box_append(GTK_BOX(outer), rule_new());
    gtk_box_append(GTK_BOX(outer), heading(ttime_tr("settings.heading.dictionary")));
    gtk_box_append(GTK_BOX(outer), note(ttime_tr("settings.dictionary.note.linux")));

    /* --- Other --- */
    gtk_box_append(GTK_BOX(outer), rule_new());
    gtk_box_append(GTK_BOX(outer), heading(ttime_tr("settings.heading.other")));
    gtk_box_append(GTK_BOX(outer),
                   check(ttime_tr("settings.other.toolbar"), ttime_prefs_show_toolbar(),
                         G_CALLBACK(on_toolbar_toggled)));
    gtk_box_append(GTK_BOX(outer), check(ttime_tr("settings.other.debug.linux"),
                                         ttime_prefs_debug_keys(), G_CALLBACK(on_debug_toggled)));

    char *path = ttime_prefs_path();
    char *path_note =
        ttime_trf("settings.file_path", "path", path ? path : "~/.config/t-time/ibus.ini", NULL);
    g_free(path);
    gtk_box_append(GTK_BOX(outer), note(path_note));
    g_free(path_note);

    a->about_button = gtk_button_new_with_label(ttime_tr("settings.about.button"));
    gtk_widget_set_halign(a->about_button, GTK_ALIGN_START);
    gtk_widget_set_visible(a->about_button, FALSE);
    g_signal_connect(a->about_button, "clicked", G_CALLBACK(on_about_clicked), a);
    gtk_box_append(GTK_BOX(outer), a->about_button);
    return scroll;
}

/* Keeps the About column at 40% of the window, between 330 and 400 px, and moves it
 * to its own window when the window is too narrow for both. */
static gboolean on_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data) {
    (void)clock;
    App *a = user_data;
    const int w = gtk_widget_get_width(widget);
    if (w <= 1 || w == a->last_width) return G_SOURCE_CONTINUE;
    a->last_width = w;
    const gboolean collapse = w < COLLAPSE_BELOW;
    int about_w = (int)(w * 0.4 + 0.5);
    if (about_w < ABOUT_MIN) about_w = ABOUT_MIN;
    if (about_w > ABOUT_MAX) about_w = ABOUT_MAX;
    gtk_widget_set_size_request(a->about_scroll, about_w, -1);
    /* The illustration is as wide as the column's text. */
    a->art_width = about_w - 48;
    if (a->art) picture_set_width(a->art, a->art_width);
    if (collapse != a->collapsed) {
        a->collapsed = collapse;
        gtk_widget_set_visible(a->about_scroll, !collapse);
        gtk_widget_set_visible(a->about_button, collapse);
        if (!collapse && a->about_win) gtk_window_destroy(GTK_WINDOW(a->about_win));
    }
    return G_SOURCE_CONTINUE;
}

static void activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;
    App *a = &app_state;

    GtkWidget *win = gtk_application_window_new(app);
    a->win = win;
    gtk_window_set_title(GTK_WINDOW(win), ttime_tr("settings.window.title"));
    gtk_window_set_default_size(GTK_WINDOW(win), 940, 760);
    gtk_widget_set_size_request(win, 560, 420);
    gtk_widget_add_css_class(win, "ttime-prefs");

    a->css = gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(a->css), GTK_STYLE_PROVIDER_PRIORITY_USER);
    apply_css(a);

    GtkWidget *columns = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_append(GTK_BOX(columns), settings_column_new(a));
    a->art_width = ABOUT_MIN + 40 - 48;
    a->about_scroll = about_scroller_new(a);
    gtk_widget_set_hexpand(a->about_scroll, FALSE);
    gtk_widget_set_size_request(a->about_scroll, ABOUT_MIN + 40, -1);
    gtk_box_append(GTK_BOX(columns), a->about_scroll);
    gtk_window_set_child(GTK_WINDOW(win), columns);

    gtk_widget_add_tick_callback(win, on_tick, a, NULL);
    gtk_window_present(GTK_WINDOW(win));
}

static void print_usage(void) {
    fprintf(stderr,
            "T-Time — preferences (~/.config/t-time/ibus.ini)\n"
            "\n"
            "  ttime-settings                 open the settings window\n"
            "  ttime-settings --get NAME      print a setting\n"
            "  ttime-settings --set NAME=VALUE\n"
            "  ttime-settings --list          list setting names\n"
            "  ttime-settings --convert [--to-tibetan|--to-wylie]\n"
            "                                 UTF-8 stdin → stdout (Wylie ↔ Tibetan)\n"
            "\n"
            "Names: start, precomposed, show_toolbar, style, accents, sanskrit, debug_keys, "
            "scheme, language\n"
            "start: tibetan|latin|0|1\n"
            "style: killme (the other looks are unplugged)\n"
            "Bools: 0/1, true/false, on/off\n");
}

static int run_cli(int argc, char **argv) {
    if (argc < 2) return -1; /* open GUI */

    if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        print_usage();
        return 0;
    }
    if (strcmp(argv[1], "--list") == 0) {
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
        const char *name = argv[2];
        const char *value = eq + 1;
        if (!ttime_prefs_set_text(name, value)) {
            fprintf(stderr, "could not set %s (unknown name or bad value)\n", name);
            return 1;
        }
        return 0;
    }
    print_usage();
    return 1;
}

int main(int argc, char **argv) {
    {
        const int convert = convert_run_cli(argc, argv);
        if (convert >= 0) return convert;
    }
    const int cli = run_cli(argc, argv);
    if (cli >= 0) return cli;

    GtkApplication *app =
        gtk_application_new("org.freedesktop.IBus.TTime.Settings", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    const int status = g_application_run(G_APPLICATION(app), 1, argv);
    g_object_unref(app);
    return status;
}
