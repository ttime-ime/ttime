#include "panel_theme.h"

#include "dictionary_panel.h"
#include "mode_toolbar.h"
#include "navigator.h"
#include "prefs.h"
#include "stacker_panel.h"
#include "symbols_panel.h"

#include <string.h>

/* One sheet for the look that is selected now. Pink rules and black-and-white
 * rules are never in the sheet together: a second rule for the same button
 * does not replace the first one's fill. */
static GtkCssProvider *provider = NULL;
static gboolean watching = FALSE;

typedef struct {
    const char *paper;
    const char *ink;
    const char *secondary;
    const char *muted;
    const char *border;
    const char *tile;
    const char *selection;
    const char *selected_ink;
    const char *panel_border;
    const char *surface;
    const char *unavailable;
    int window_radius;
    int cell_radius;
    int banner_radius;
    int tab_size;
    int tab_weight;
} Palette;

static gboolean prefer_dark(void) {
    GSettingsSchemaSource *src = g_settings_schema_source_get_default();
    if (src) {
        GSettingsSchema *schema =
            g_settings_schema_source_lookup(src, "org.gnome.desktop.interface", TRUE);
        if (schema && g_settings_schema_has_key(schema, "color-scheme")) {
            GSettings *settings = g_settings_new("org.gnome.desktop.interface");
            char *scheme = g_settings_get_string(settings, "color-scheme");
            const gboolean dark = scheme && strstr(scheme, "dark") != NULL;
            const gboolean light = scheme && strstr(scheme, "prefer-light") != NULL;
            g_free(scheme);
            g_object_unref(settings);
            g_settings_schema_unref(schema);
            if (dark) return TRUE;
            if (light) return FALSE;
        } else if (schema) {
            g_settings_schema_unref(schema);
        }
    }
    GtkSettings *gtk = gtk_settings_get_default();
    if (!gtk) return FALSE;
    gboolean prefer = FALSE;
    g_object_get(gtk, "gtk-application-prefer-dark-theme", &prefer, NULL);
    if (prefer) return TRUE;
    char *theme = NULL;
    g_object_get(gtk, "gtk-theme-name", &theme, NULL);
    const gboolean dark = theme && g_strrstr(theme, "dark") != NULL;
    g_free(theme);
    return dark;
}

static Palette current_palette(void) {
    const gboolean dark = prefer_dark();
    if (ttime_prefs_vessel()) {
        /* macOS Theme.vesselTheme: cream, near-black ink, one red (#A62E2F). */
        if (dark) {
            return (Palette){"#1A1615", "#EFE8DA", "#BDB3A3", "#978D7F", "#4A403A", "#251F1D",
                             "#A62E2F", "#FFFFFF", "#4A403A", "#251F1D", "#211B1A", 10,
                             6,         6,         14,        700};
        }
        return (Palette){"#EFE8DA", "#151515", "#5A5148", "#786D61", "#CDC1AB", "#E6DDCB",
                         "#A62E2F", "#FFFFFF", "#CDC1AB", "#F7F2E8", "#E6DDCB", 10,
                         6,         6,         14,        700};
    }
    if (ttime_prefs_greentea()) {
        /* macOS Theme.greenTeaTheme: white, soft mint, one green (#006341). */
        if (dark) {
            return (Palette){"#17221D", "#EEF5F0", "#B6C9BE", "#92A79B", "#41594C", "#202E27",
                             "#006341", "#FFFFFF", "#394E42", "#202E27", "#28352E", 14,
                             8,         11,        14,        600};
        }
        return (Palette){"#FFFFFF", "#25352E", "#52665C", "#718078", "#CBDAD1", "#F1F6F3",
                         "#006341", "#FFFFFF", "#D5E1D9", "#FFFFFF", "#E9EEEB", 14,
                         8,         11,        14,        600};
    }
    if (ttime_prefs_brutal()) {
        if (dark) {
            return (Palette){"#0E0E0E", "#F2F2F2", "#A3A3A3", "#8A8A8A", "#3D3D3D", "#161616",
                             "#F2F2F2", "#0E0E0E", "#333333", "#0E0E0E", "#141414", 18,
                             5,         0,         15,        500};
        }
        return (Palette){"#FFFFFF", "#0E0E0E", "#595959", "#767676", "#CCCCCC", "#F7F7F7",
                         "#0E0E0E", "#FFFFFF", "#D8D8D8", "#FFFFFF", "#F2F2F2", 18,
                         5,         0,         15,        500};
    }
    if (dark) {
        return (Palette){"#302029", "#F8DCE4", "#D5A5B6", "#B88A9A", "#79505F", "#49303B",
                         "#AD4267", "#FFFFFF", "#79505F", "#392630", "#35252D", 24,
                         8,         14,        13,        700};
    }
    return (Palette){"#FBE8EC", "#773047", "#A65A72", "#C07A90", "#EDB2BE", "#FFF0E2",
                     "#A33D60", "#FFFFFF", "#E98CA4", "#FFF8F6", "#F3DDE3", 24,
                     8,         14,        13,        700};
}

gboolean panel_theme_brutal(void) { return ttime_prefs_brutal(); }

/* The flat family shared by GreenTea and Vessel: layout checks use this. */
gboolean panel_theme_greentea(void) { return ttime_prefs_consumer(); }

gboolean panel_theme_vessel(void) { return ttime_prefs_vessel(); }

/* "vessel" or "greentea": the artwork file stem for the flat family. */
const char *panel_theme_stem(void) { return ttime_prefs_vessel() ? "vessel" : "greentea"; }

gboolean panel_theme_dark(void) { return prefer_dark(); }

const char *panel_theme_paper(void) { return current_palette().paper; }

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
    const char *places[] = {"macos/Resources", "windows/panel/assets", "windows/toolbar/assets",
                            NULL};
    for (int i = 0; places[i]; i++) {
        char *path = g_build_filename(g_get_current_dir(), places[i], filename, NULL);
        if (g_file_test(path, G_FILE_TEST_EXISTS)) return path;
        g_free(path);
    }
    return NULL;
}

static GtkWidget *picture_from_pixbuf(GdkPixbuf *pixbuf) {
    gchar *png = NULL;
    gsize png_len = 0;
    GtkWidget *picture = NULL;
    if (gdk_pixbuf_save_to_buffer(pixbuf, &png, &png_len, "png", NULL, NULL)) {
        GBytes *bytes = g_bytes_new_take(png, png_len);
        GdkTexture *texture = gdk_texture_new_from_bytes(bytes, NULL);
        g_bytes_unref(bytes);
        if (texture) {
            picture = gtk_picture_new_for_paintable(GDK_PAINTABLE(texture));
            g_object_unref(texture);
            /* The pixbuf is already the exact size; contain avoids any re-crop. */
            gtk_picture_set_content_fit(GTK_PICTURE(picture), GTK_CONTENT_FIT_CONTAIN);
            gtk_picture_set_can_shrink(GTK_PICTURE(picture), TRUE);
        }
    }
    return picture;
}

static GtkWidget *make_banner(GdkPixbuf *src, int scaled_w, int scaled_h, gboolean round_corners) {
    if (scaled_w < 1) scaled_w = 1;
    if (scaled_h < 1) scaled_h = 1;
    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(src, scaled_w, scaled_h, GDK_INTERP_BILINEAR);
    if (!scaled) return NULL;
    GtkWidget *picture = picture_from_pixbuf(scaled);
    g_object_unref(scaled);
    if (!picture) return NULL;
    gtk_widget_set_size_request(picture, scaled_w, scaled_h);
    gtk_widget_set_hexpand(picture, FALSE);
    gtk_widget_set_vexpand(picture, FALSE);
    gtk_widget_set_halign(picture, GTK_ALIGN_START);
    gtk_widget_set_valign(picture, GTK_ALIGN_START);
    gtk_widget_add_css_class(picture, "ttime-banner");
    if (round_corners) gtk_widget_add_css_class(picture, "ttime-banner-round");
    return picture;
}

GtkWidget *panel_theme_banner(const char *filename, int max_width, int max_height,
                              gboolean round_corners) {
    if (max_width < 2 || max_height < 2) return NULL;
    char *path = find_asset(filename);
    GdkPixbuf *src = path ? gdk_pixbuf_new_from_file(path, NULL) : NULL;
    g_free(path);
    if (!src) return NULL;

    const int src_w = gdk_pixbuf_get_width(src);
    const int src_h = gdk_pixbuf_get_height(src);
    if (src_w < 1 || src_h < 1) {
        g_object_unref(src);
        return NULL;
    }
    /* Fit inside the box; never crop. */
    const double scale = ((double)max_width / (double)src_w) < ((double)max_height / (double)src_h)
                             ? ((double)max_width / (double)src_w)
                             : ((double)max_height / (double)src_h);
    const int scaled_w = (int)(src_w * scale + 0.5);
    const int scaled_h = (int)(src_h * scale + 0.5);
    GtkWidget *picture = make_banner(src, scaled_w, scaled_h, round_corners);
    g_object_unref(src);
    return picture;
}

/* Draws one picture at the width the layout gives it. Height is width × the
 * picture's own proportions, so a resize never squishes it. */
typedef struct {
    GtkWidget parent;
    GdkTexture *texture;
    double aspect; /* height / width */
    int known_width;
} TTimeBanner;

typedef struct {
    GtkWidgetClass parent_class;
} TTimeBannerClass;

G_DEFINE_TYPE(TTimeBanner, ttime_banner, GTK_TYPE_WIDGET)

static void ttime_banner_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    TTimeBanner *self = (TTimeBanner *)widget;
    if (!self->texture) return;
    const int width = gtk_widget_get_width(widget);
    const int height = gtk_widget_get_height(widget);
    if (width < 1 || height < 1) return;
    graphene_rect_t bounds;
    graphene_rect_init(&bounds, 0, 0, width, height);
    gtk_snapshot_append_texture(snapshot, self->texture, &bounds);
}

static void ttime_banner_measure(GtkWidget *widget, GtkOrientation orientation, int for_size,
                                 int *minimum, int *natural, int *minimum_baseline,
                                 int *natural_baseline) {
    TTimeBanner *self = (TTimeBanner *)widget;
    if (minimum_baseline) *minimum_baseline = -1;
    if (natural_baseline) *natural_baseline = -1;
    /* Width comes from the parent (the page, or half of it). Do not ask for
     * the PNG's pixel width, or the window could not shrink. */
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
        *minimum = 1;
        *natural = 1;
        return;
    }
    /* GTK's box asks for a height before it knows the width. Once we have been
     * given a width, use that so the picture keeps its shape. */
    int width = for_size > 0 ? for_size : self->known_width;
    int height = 120;
    if (width > 0 && self->aspect > 0) height = (int)(width * self->aspect + 0.5);
    if (height < 1) height = 1;
    *minimum = height;
    *natural = height;
}

static void ttime_banner_dispose(GObject *object) {
    TTimeBanner *self = (TTimeBanner *)object;
    g_clear_object(&self->texture);
    G_OBJECT_CLASS(ttime_banner_parent_class)->dispose(object);
}

static GtkSizeRequestMode ttime_banner_request_mode(GtkWidget *widget) {
    (void)widget;
    /* Height depends on the width the page actually gives us. */
    return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH;
}

static void ttime_banner_size_allocate(GtkWidget *widget, int width, int height, int baseline) {
    TTimeBanner *self = (TTimeBanner *)widget;
    GTK_WIDGET_CLASS(ttime_banner_parent_class)->size_allocate(widget, width, height, baseline);
    /* Some parents only measure us with for_size = -1. Remember the width we
     * were given and ask to be measured again so the height can follow it. */
    if (width > 1 && width != self->known_width) {
        self->known_width = width;
        gtk_widget_queue_resize(widget);
    }
}

static void ttime_banner_class_init(TTimeBannerClass *klass) {
    GtkWidgetClass *widget = GTK_WIDGET_CLASS(klass);
    widget->snapshot = ttime_banner_snapshot;
    widget->measure = ttime_banner_measure;
    widget->get_request_mode = ttime_banner_request_mode;
    widget->size_allocate = ttime_banner_size_allocate;
    G_OBJECT_CLASS(klass)->dispose = ttime_banner_dispose;
}

static void ttime_banner_init(TTimeBanner *self) {
    self->aspect = 0.5;
    gtk_widget_set_hexpand(GTK_WIDGET(self), TRUE);
    gtk_widget_set_halign(GTK_WIDGET(self), GTK_ALIGN_FILL);
    gtk_widget_set_valign(GTK_WIDGET(self), GTK_ALIGN_START);
    gtk_widget_set_overflow(GTK_WIDGET(self), GTK_OVERFLOW_HIDDEN);
}

GtkWidget *panel_theme_banner_flex(const char *filename, gboolean round_corners) {
    char *path = find_asset(filename);
    GdkPixbuf *src = path ? gdk_pixbuf_new_from_file(path, NULL) : NULL;
    g_free(path);
    if (!src) return NULL;
    const int src_w = gdk_pixbuf_get_width(src);
    const int src_h = gdk_pixbuf_get_height(src);
    if (src_w < 1 || src_h < 1) {
        g_object_unref(src);
        return NULL;
    }
    /* One sharp copy, at the widest the window is allowed to be. GTK scales
     * it down from there as the window shrinks. */
    const int max_w = 900;
    GdkPixbuf *used = src;
    if (src_w > max_w) {
        const int scaled_h = (int)((double)src_h * ((double)max_w / (double)src_w) + 0.5);
        used =
            gdk_pixbuf_scale_simple(src, max_w, scaled_h > 0 ? scaled_h : 1, GDK_INTERP_BILINEAR);
        g_object_unref(src);
        if (!used) return NULL;
    }
    GtkWidget *picture = picture_from_pixbuf(used);
    g_object_unref(used);
    if (!picture) return NULL;
    GdkPaintable *paintable = gtk_picture_get_paintable(GTK_PICTURE(picture));
    TTimeBanner *banner = g_object_new(ttime_banner_get_type(), NULL);
    if (GDK_IS_TEXTURE(paintable)) banner->texture = g_object_ref(GDK_TEXTURE(paintable));
    banner->aspect = (double)src_h / (double)src_w;
    gtk_widget_add_css_class(GTK_WIDGET(banner), "ttime-banner");
    if (round_corners) gtk_widget_add_css_class(GTK_WIDGET(banner), "ttime-banner-round");
    g_object_ref_sink(picture);
    g_object_unref(picture);
    if (!banner->texture) {
        g_object_ref_sink(banner);
        g_object_unref(banner);
        return NULL;
    }
    return GTK_WIDGET(banner);
}

int panel_theme_content_width(GtkWidget *page) {
    if (!page) return 0;
    GtkWidget *parent = gtk_widget_get_parent(page);
    if (parent && GTK_IS_VIEWPORT(parent)) {
        const int viewport = gtk_widget_get_width(parent);
        if (viewport > 2) return viewport;
    }
    return gtk_widget_get_width(page);
}

GtkWidget *panel_theme_banner_width(const char *filename, int width, gboolean round_corners) {
    if (width < 2) return NULL;
    char *path = find_asset(filename);
    GdkPixbuf *src = path ? gdk_pixbuf_new_from_file(path, NULL) : NULL;
    g_free(path);
    if (!src) return NULL;

    const int src_w = gdk_pixbuf_get_width(src);
    const int src_h = gdk_pixbuf_get_height(src);
    if (src_w < 1 || src_h < 1) {
        g_object_unref(src);
        return NULL;
    }
    const int scaled_w = width;
    const int scaled_h = (int)((double)src_h * ((double)width / (double)src_w) + 0.5);
    GtkWidget *picture = make_banner(src, scaled_w, scaled_h, round_corners);
    g_object_unref(src);
    return picture;
}

static void apply_css(void) {
    if (!provider) return;
    const Palette p = current_palette();
    char *css = g_strdup_printf(
        "window.ttime-nav {"
        "  background-color: %s;"
        "  color: %s;"
        "  border-radius: %dpx;"
        "}"
        ".ttime-sheet, .ttime-page, .ttime-page viewport { background-color: transparent; }"
        "button.ttime-tab, button.ttime-close, button.ttime-cell, button.ttime-action, "
        "button.ttime-go {"
        "  border: none; box-shadow: none; outline: none;"
        "  padding: 0 8px; margin: 0; min-height: 0; min-width: 0;"
        "  background-image: none;"
        "}"
        "button.ttime-tab {"
        "  background-color: transparent;"
        "  color: %s;"
        "  border-radius: %dpx;"
        "  font-size: %dpx;"
        "  font-weight: %d;"
        "  padding: 2px 10px;"
        "  min-height: 24px;"
        "  max-height: 28px;"
        "}"
        "button.ttime-tab:checked, button.ttime-tab.on {"
        "  background-color: %s;"
        "  color: %s;"
        "}"
        "button.ttime-close {"
        "  background-color: transparent;"
        "  color: %s;"
        "  border-radius: %dpx;"
        "  font-size: 14px;"
        "  padding: 0;"
        "  min-height: 24px;"
        "  max-height: 28px;"
        "}"
        "button.ttime-close:hover { background-color: %s; }"
        "label.ttime-brand {"
        "  color: %s;"
        "  font-family: Georgia, \"Noto Serif\", serif;"
        "  font-size: 22px;"
        "}"
        "separator.ttime-rule { background-color: %s; min-width: 1px; }"
        "label.ttime-section {"
        "  color: %s;"
        "  font-size: 12px;"
        "  font-weight: %d;"
        "  letter-spacing: %s;"
        "}"
        "label.ttime-hint { color: %s; font-size: 11px; }"
        "label.ttime-preview {"
        "  color: %s;"
        "  background-color: %s;"
        "  border-radius: %dpx;"
        "  font-family: \"Noto Serif Tibetan\", serif;"
        "  font-size: 28px;"
        "  padding: 6px 12px;"
        "}"
        "button.ttime-cell {"
        "  background-color: %s;"
        "  color: %s;"
        "  border: 1px solid %s;"
        "  border-radius: %dpx;"
        "  font-family: \"Noto Serif Tibetan\", serif;"
        "  font-size: 16px;"
        "  padding: 0;"
        "}"
        "button.ttime-cell.on {"
        "  background-color: %s;"
        "  color: %s;"
        "  border-color: %s;"
        "}"
        "button.ttime-cell:disabled {"
        "  background-color: %s;"
        "  color: %s;"
        "}"
        "button.ttime-action {"
        "  background-color: %s;"
        "  color: %s;"
        "  border: 1px solid %s;"
        "  border-radius: %dpx;"
        "  font-size: 13px;"
        "  font-weight: 600;"
        "  padding: 4px 12px;"
        "}"
        "button.ttime-go {"
        "  background-color: %s;"
        "  color: %s;"
        "  border-radius: %dpx;"
        "  font-size: 13px;"
        "  font-weight: 700;"
        "  padding: 4px 14px;"
        "}"
        ".ttime-banner-round {"
        "  border-radius: %dpx;"
        "  border: 1px solid %s;"
        "}",
        p.paper, p.ink, p.window_radius, p.ink, p.cell_radius, p.tab_size, p.tab_weight,
        p.selection, p.selected_ink, p.secondary, p.cell_radius, p.tile, p.ink, p.border,
        p.secondary, p.tab_weight, ttime_prefs_brutal() ? "1.5px" : "0px", p.muted, p.ink,
        p.surface, p.banner_radius, p.tile, p.ink, p.border, p.cell_radius, p.selection,
        p.selected_ink, p.selection, p.unavailable, p.muted, p.tile, p.ink, p.border, p.cell_radius,
        p.selection, p.selected_ink, p.cell_radius, p.banner_radius, p.border);
    gtk_css_provider_load_from_string(provider, css);
    g_free(css);
}

static void on_scheme_changed(GSettings *settings, const char *key, gpointer user_data) {
    (void)settings;
    (void)key;
    (void)user_data;
    panel_theme_restyle();
}

static void on_gtk_theme(GObject *object, GParamSpec *pspec, gpointer user_data) {
    (void)object;
    (void)pspec;
    (void)user_data;
    panel_theme_restyle();
}

static void watch_appearance(void) {
    if (watching) return;
    watching = TRUE;
    GSettingsSchemaSource *src = g_settings_schema_source_get_default();
    if (src) {
        GSettingsSchema *schema =
            g_settings_schema_source_lookup(src, "org.gnome.desktop.interface", TRUE);
        if (schema && g_settings_schema_has_key(schema, "color-scheme")) {
            GSettings *settings = g_settings_new("org.gnome.desktop.interface");
            g_signal_connect(settings, "changed::color-scheme", G_CALLBACK(on_scheme_changed),
                             NULL);
        }
        if (schema) g_settings_schema_unref(schema);
    }
    GtkSettings *gtk = gtk_settings_get_default();
    if (gtk) {
        g_signal_connect(gtk, "notify::gtk-theme-name", G_CALLBACK(on_gtk_theme), NULL);
        g_signal_connect(gtk, "notify::gtk-application-prefer-dark-theme", G_CALLBACK(on_gtk_theme),
                         NULL);
    }
}

void panel_theme_ensure(void) {
    if (provider) return;
    provider = gtk_css_provider_new();
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_USER);
    apply_css();
    watch_appearance();
}

void panel_theme_restyle(void) {
    panel_theme_ensure();
    apply_css();
    navigator_restyle();
    symbols_panel_restyle();
    stacker_panel_restyle();
    dictionary_panel_restyle();
    /* Toolbar lives outside the navigator; keep it in the same look. */
    mode_toolbar_restyle();
    if (!ttime_prefs_show_toolbar()) mode_toolbar_hide();
}

/* Preferences is a separate process; watch the ini and restyle when look/toolbar change. */
static int last_style = 0;
static gboolean last_toolbar = TRUE;
static gboolean prefs_snapshot_inited = FALSE;

static void on_prefs_file_changed(void) {
    const int style = ttime_prefs_style();
    const gboolean toolbar = ttime_prefs_show_toolbar();
    if (prefs_snapshot_inited && style == last_style && toolbar == last_toolbar) {
        /* Ignore writes that only move the toolbar or tweak typing prefs. */
        return;
    }
    prefs_snapshot_inited = TRUE;
    last_style = style;
    last_toolbar = toolbar;
    panel_theme_restyle();
}

void panel_theme_watch_prefs(void) {
    last_style = ttime_prefs_style();
    last_toolbar = ttime_prefs_show_toolbar();
    prefs_snapshot_inited = TRUE;
    ttime_prefs_watch(on_prefs_file_changed);
}
