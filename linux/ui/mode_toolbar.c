#include "mode_toolbar.h"

#include "navigator.h"
#include "prefs.h"

#include <stdlib.h>
#include <string.h>

#include <gtk/gtk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#ifdef GDK_WINDOWING_X11
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

/*
 * Sizes match macOS Toolbar.swift / Windows ToolbarHost: a 34 px pink bar with
 * 22 px controls centred on it. The bubblegum logo is taller (39 px) so the cat
 * paw hangs below the bar — the window grows for the paw, but controls stay
 * inside the pink band (never centred on the full window height).
 *
 * Colours are the macOS bubblegum palette: bar #E4BBC5 (dark mode #49303B),
 * plum #A8445F, cream #FEE8D4.
 */
enum {
    kBarHeight = 34,
    kLogoHeight = 39,
    kLogoWidth = 120, /* bubblegum artwork scaled to kLogoHeight */
    /* Brutalist wordmark, centred on the bar. */
    kBrutalLogoW = 92,
    kBrutalLogoH = 25,
    /* GreenTea: teacup tile and wordmark, 3.18 : 1, on the same flat bar. */
    kGreenLogoW = 80,
    kGreenLogoH = 25,
    kButtonHeight = 22,
    kPillPad = 2, /* cream tray around the mode pair → 26 px tall */
    kModeWidth = 32,
    kToolWidth = 28,
    kLockWidth = 26,
    kBarRadius = 12,
    kGap = 7,
    kHideDelayMs = 300
};

/* Brand plum, used by the lock drawing. */
enum { kPlumR = 0xA8, kPlumG = 0x44, kPlumB = 0x5F };

static struct {
    gboolean inited;
    GtkWidget *win;
    GtkWidget *chrome;
    GtkWidget *logo;
    GtkWidget *controls;
    GtkWidget *pill;
    GtkWidget *tibetan;
    GtkWidget *latin;
    GtkWidget *symbols;
    GtkWidget *stacker;
    GtkWidget *dictionary;
    GtkWidget *lock;
    GtkWidget *lock_icon;
    TTimeHost *host; /* strong ref while shown */
    guint hide_timeout_id;
    gboolean positioned;
    gboolean locked;
    gboolean latin_mode;
    gboolean dark;
    gboolean brutal;   /* the flat, outlined bar: Brutalist and GreenTea both */
    gboolean greentea; /* GreenTea or Vessel: the flat consumer layout */
    gboolean vessel;
    /* Which logo is on the bar: "bubble", "brutal", "brutal-dark", "green" or "green-dark". */
    char *logo_key;
    /* X11 drag: pointer and window origin (root coordinates) when it began. */
    gboolean dragging;
    int drag_pointer_x, drag_pointer_y;
    int drag_window_x, drag_window_y;
    int origin_x, origin_y;
    GSettings *scheme;
} g;

/* --- Chrome: paints the bar; lays out logo + controls like macOS ------------
 * Logo and controls are children of a plain GtkWidget (not a Box). Controls are
 * always centred on the pink/white bar band (kBarHeight), so the hanging paw
 * never pulls them down. */

typedef struct _TTimeChrome {
    GtkWidget parent_instance;
} TTimeChrome;
typedef struct _TTimeChromeClass {
    GtkWidgetClass parent_class;
} TTimeChromeClass;

static void never_focus(GtkWidget *widget) {
    gtk_widget_set_can_focus(widget, FALSE);
    gtk_widget_set_focusable(widget, FALSE);
    gtk_widget_set_focus_on_click(widget, FALSE);
}

static void round_rect(cairo_t *cr, double x, double y, double w, double h, double r);

static void chrome_measure(GtkWidget *widget, GtkOrientation orientation, int for_size,
                           int *minimum, int *natural, int *minimum_baseline,
                           int *natural_baseline) {
    (void)for_size;
    (void)minimum_baseline;
    (void)natural_baseline;
    int logo_min = 0, logo_nat = 0, ctrl_min = 0, ctrl_nat = 0;
    if (g.logo) {
        if (orientation == GTK_ORIENTATION_HORIZONTAL)
            gtk_widget_measure(g.logo, orientation, -1, &logo_min, &logo_nat, NULL, NULL);
        else
            gtk_widget_measure(g.logo, orientation, -1, &logo_min, &logo_nat, NULL, NULL);
    }
    if (g.controls) {
        gtk_widget_measure(g.controls, orientation, -1, &ctrl_min, &ctrl_nat, NULL, NULL);
    }
    const int gap = g.brutal ? 12 : 8;
    const int end = g.brutal ? 12 : 10;
    const int start = g.brutal ? 8 : 6;
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
        *minimum = start + logo_min + gap + ctrl_min + end;
        *natural = start + logo_nat + gap + ctrl_nat + end;
    } else {
        /* Window tall enough for the paw; bar itself stays kBarHeight. */
        const int content = logo_nat > ctrl_nat ? logo_nat : ctrl_nat;
        const int h = g.brutal ? kBarHeight : (content > kBarHeight ? content : kBarHeight);
        *minimum = h;
        *natural = h;
    }
    (void)widget;
}

static void chrome_size_allocate(GtkWidget *widget, int width, int height, int baseline) {
    (void)baseline;
    const int gap = g.brutal ? 12 : 8;
    const int end = g.brutal ? 12 : 10;
    const int start = g.brutal ? 8 : 6;

    int logo_w = 0, logo_h = 0, ctrl_w = 0, ctrl_h = 0;
    if (g.logo) {
        gtk_widget_measure(g.logo, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &logo_w, NULL, NULL);
        gtk_widget_measure(g.logo, GTK_ORIENTATION_VERTICAL, -1, NULL, &logo_h, NULL, NULL);
    }
    if (g.controls) {
        gtk_widget_measure(g.controls, GTK_ORIENTATION_HORIZONTAL, -1, NULL, &ctrl_w, NULL, NULL);
        gtk_widget_measure(g.controls, GTK_ORIENTATION_VERTICAL, -1, NULL, &ctrl_h, NULL, NULL);
    }
    /* Cap controls to the bar so a font never pushes them out of the pink. */
    if (ctrl_h > kBarHeight - 2) ctrl_h = kBarHeight - 2;
    if (ctrl_w > width - start - logo_w - gap - end && width > start + logo_w + gap + end)
        ctrl_w = width - start - logo_w - gap - end;

    if (g.logo) {
        const int logo_y = g.brutal ? (kBarHeight - logo_h) / 2 : 0;
        gtk_widget_size_allocate(
            g.logo, &(GtkAllocation){.x = start, .y = logo_y, .width = logo_w, .height = logo_h},
            -1);
    }
    if (g.controls) {
        /* Centre on the bar band — never on the full window (which includes the paw). */
        const int ctrl_y = (kBarHeight - ctrl_h) / 2;
        const int ctrl_x = start + logo_w + gap;
        gtk_widget_size_allocate(
            g.controls,
            &(GtkAllocation){.x = ctrl_x, .y = ctrl_y, .width = ctrl_w, .height = ctrl_h}, -1);
    }
    (void)height;
    (void)widget;
}

/* Bubblegum: a short pink bar so the paw can hang below it.
 * Brutalist: the bar is the whole strip (white or near-black, with a hairline). */
static void chrome_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    const int width = gtk_widget_get_width(widget);
    const int height = kBarHeight; /* always the bar band, not the hanging paw */
    if (width > 0 && height > 0) {
        graphene_rect_t rect = GRAPHENE_RECT_INIT(0, 0, width, height);
        GskRoundedRect round;
        gsk_rounded_rect_init_from_rect(&round, &rect, g.brutal ? 12 : kBarRadius);
        gtk_snapshot_push_rounded_clip(snapshot, &round);
        GdkRGBA color;
        if (g.vessel)
            gdk_rgba_parse(&color, g.dark ? "#251F1D" : "#F7F2E8");
        else if (g.greentea)
            gdk_rgba_parse(&color, g.dark ? "#202E27" : "#FFFFFF");
        else if (g.brutal)
            gdk_rgba_parse(&color, g.dark ? "#0E0E0E" : "#FFFFFF");
        else
            gdk_rgba_parse(&color, g.dark ? "#49303B" : "#E4BBC5");
        gtk_snapshot_append_color(snapshot, &color, &rect);
        gtk_snapshot_pop(snapshot);
        if (g.brutal) {
            graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, width, height);
            cairo_t *cr = gtk_snapshot_append_cairo(snapshot, &bounds);
            if (g.vessel && g.dark)
                cairo_set_source_rgba(cr, 0x4A / 255.0, 0x40 / 255.0, 0x3A / 255.0, 1);
            else if (g.vessel)
                cairo_set_source_rgba(cr, 0xCD / 255.0, 0xC1 / 255.0, 0xAB / 255.0, 1);
            else if (g.greentea && g.dark)
                cairo_set_source_rgba(cr, 0x39 / 255.0, 0x4E / 255.0, 0x42 / 255.0, 1);
            else if (g.greentea)
                cairo_set_source_rgba(cr, 0xD5 / 255.0, 0xE1 / 255.0, 0xD9 / 255.0, 1);
            else if (g.dark)
                cairo_set_source_rgba(cr, 0x3D / 255.0, 0x3D / 255.0, 0x3D / 255.0, 1);
            else
                cairo_set_source_rgba(cr, 0xCC / 255.0, 0xCC / 255.0, 0xCC / 255.0, 1);
            cairo_set_line_width(cr, 1);
            round_rect(cr, 0.5, 0.5, width - 1, height - 1, 12);
            cairo_stroke(cr);
            cairo_destroy(cr);
        }
    }
    for (GtkWidget *child = gtk_widget_get_first_child(widget); child;
         child = gtk_widget_get_next_sibling(child))
        gtk_widget_snapshot_child(widget, child, snapshot);
}

G_DEFINE_TYPE(TTimeChrome, ttime_chrome, GTK_TYPE_WIDGET)

static void ttime_chrome_dispose(GObject *object) {
    GtkWidget *widget = GTK_WIDGET(object);
    GtkWidget *child = gtk_widget_get_first_child(widget);
    while (child) {
        GtkWidget *next = gtk_widget_get_next_sibling(child);
        gtk_widget_unparent(child);
        child = next;
    }
    G_OBJECT_CLASS(ttime_chrome_parent_class)->dispose(object);
}

static void ttime_chrome_class_init(TTimeChromeClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);
    object_class->dispose = ttime_chrome_dispose;
    widget_class->snapshot = chrome_snapshot;
    widget_class->measure = chrome_measure;
    widget_class->size_allocate = chrome_size_allocate;
}

static void ttime_chrome_init(TTimeChrome *self) {
    gtk_widget_add_css_class(GTK_WIDGET(self), "ttime-toolbar");
    never_focus(GTK_WIDGET(self));
}

/* Fixed-size glyph face: Pango draws into a clipped box so Tibetan metrics
 * cannot enlarge the button past the pink bar. */
typedef struct _TTimeGlyphFace {
    GtkWidget parent_instance;
    char *text;
    int face_w;
    int face_h;
    double font_px;
    gboolean tibetan;
} TTimeGlyphFace;
typedef struct _TTimeGlyphFaceClass {
    GtkWidgetClass parent_class;
} TTimeGlyphFaceClass;

G_DEFINE_TYPE(TTimeGlyphFace, ttime_glyph_face, GTK_TYPE_WIDGET)

static void glyph_face_dispose(GObject *object) {
    TTimeGlyphFace *self = (TTimeGlyphFace *)object;
    g_clear_pointer(&self->text, g_free);
    G_OBJECT_CLASS(ttime_glyph_face_parent_class)->dispose(object);
}

static void glyph_face_measure(GtkWidget *widget, GtkOrientation orientation, int for_size,
                               int *minimum, int *natural, int *minimum_baseline,
                               int *natural_baseline) {
    (void)for_size;
    (void)minimum_baseline;
    (void)natural_baseline;
    TTimeGlyphFace *self = (TTimeGlyphFace *)widget;
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
        *minimum = self->face_w;
        *natural = self->face_w;
    } else {
        *minimum = self->face_h;
        *natural = self->face_h;
    }
}

static void glyph_face_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    TTimeGlyphFace *self = (TTimeGlyphFace *)widget;
    const int width = gtk_widget_get_width(widget);
    const int height = gtk_widget_get_height(widget);
    if (width < 1 || height < 1 || !self->text) return;

    graphene_rect_t clip = GRAPHENE_RECT_INIT(0, 0, width, height);
    gtk_snapshot_push_clip(snapshot, &clip);

    PangoLayout *layout = pango_layout_new(gtk_widget_get_pango_context(widget));
    pango_layout_set_text(layout, self->text, -1);
    PangoFontDescription *desc = pango_font_description_new();
    if (self->tibetan)
        pango_font_description_set_family(desc, "Noto Serif Tibetan,Noto Sans Tibetan,sans-serif");
    else
        pango_font_description_set_family(desc, "sans-serif");
    pango_font_description_set_weight(desc, PANGO_WEIGHT_SEMIBOLD);
    pango_font_description_set_absolute_size(desc, self->font_px * PANGO_SCALE);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);
    pango_layout_set_width(layout, width * PANGO_SCALE);
    pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);

    PangoRectangle ink, logical;
    pango_layout_get_pixel_extents(layout, &ink, &logical);
    /* Centre the ink box so Tibetan ascenders/descenders stay inside. */
    const double x = (width - ink.width) / 2.0 - ink.x;
    const double y = (height - ink.height) / 2.0 - ink.y;

    GdkRGBA color;
    if (g.vessel)
        gdk_rgba_parse(&color, g.dark ? "#EFE8DA" : "#151515");
    else if (g.greentea)
        gdk_rgba_parse(&color, g.dark ? "#EEF5F0" : "#25352E");
    else if (g.brutal)
        gdk_rgba_parse(&color, g.dark ? "#F2F2F2" : "#0E0E0E");
    else
        gdk_rgba_parse(&color, "#A8445F");
    /* Selected mode buttons are white on plum — CSS sets the button bg; ink follows. */
    if (gtk_widget_has_css_class(gtk_widget_get_parent(widget), "picked") ||
        gtk_widget_has_css_class(gtk_widget_get_parent(widget), "filled") ||
        gtk_widget_has_css_class(gtk_widget_get_parent(widget), "filled-green"))
        gdk_rgba_parse(&color, g.brutal && !g.greentea && g.dark ? "#0E0E0E" : "#FFFFFF");

    graphene_point_t origin = GRAPHENE_POINT_INIT((float)x, (float)y);
    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot, &origin);
    gtk_snapshot_append_layout(snapshot, layout, &color);
    gtk_snapshot_restore(snapshot);
    g_object_unref(layout);
    gtk_snapshot_pop(snapshot);
}

static void ttime_glyph_face_class_init(TTimeGlyphFaceClass *klass) {
    GObjectClass *object_class = G_OBJECT_CLASS(klass);
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);
    object_class->dispose = glyph_face_dispose;
    widget_class->measure = glyph_face_measure;
    widget_class->snapshot = glyph_face_snapshot;
}

static void ttime_glyph_face_init(TTimeGlyphFace *self) {
    never_focus(GTK_WIDGET(self));
    self->font_px = 13;
}

static GtkWidget *glyph_face_new(const char *text, int width, int height, double font_px,
                                 gboolean tibetan) {
    TTimeGlyphFace *self = g_object_new(ttime_glyph_face_get_type(), NULL);
    self->text = g_strdup(text);
    self->face_w = width;
    self->face_h = height;
    self->font_px = font_px;
    self->tibetan = tibetan;
    gtk_widget_set_size_request(GTK_WIDGET(self), width, height);
    return GTK_WIDGET(self);
}

typedef struct _TTimeLockIcon {
    GtkWidget parent_instance;
} TTimeLockIcon;
typedef struct _TTimeLockIconClass {
    GtkWidgetClass parent_class;
} TTimeLockIconClass;

static void round_rect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}

/* A small plum padlock. Open when the mode is not locked (macOS lock.open).
 * Drawn centred in the icon so the toolbar's vertical margins stay even. */
static void lock_icon_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    const int width = gtk_widget_get_width(widget);
    const int height = gtk_widget_get_height(widget);
    if (width < 2 || height < 2) return;
    graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, width, height);
    cairo_t *cr = gtk_snapshot_append_cairo(snapshot, &bounds);
    if (g.vessel && g.dark)
        cairo_set_source_rgba(cr, 0xEF / 255.0, 0xE8 / 255.0, 0xDA / 255.0, 1);
    else if (g.vessel)
        cairo_set_source_rgba(cr, 0x15 / 255.0, 0x15 / 255.0, 0x15 / 255.0, 1);
    else if (g.greentea && g.dark)
        cairo_set_source_rgba(cr, 0xEE / 255.0, 0xF5 / 255.0, 0xF0 / 255.0, 1);
    else if (g.greentea)
        cairo_set_source_rgba(cr, 0x25 / 255.0, 0x35 / 255.0, 0x2E / 255.0, 1);
    else if (g.brutal && g.dark)
        cairo_set_source_rgba(cr, 0xF2 / 255.0, 0xF2 / 255.0, 0xF2 / 255.0, 1);
    else if (g.brutal)
        cairo_set_source_rgba(cr, 0x0E / 255.0, 0x0E / 255.0, 0x0E / 255.0, 1);
    else
        cairo_set_source_rgba(cr, kPlumR / 255.0, kPlumG / 255.0, kPlumB / 255.0, 1);

    const double s = width < height ? width : height;
    const double body_w = s * 0.62;
    const double body_h = s * 0.46;
    const double rad = body_w * 0.38;
    /* Shackle sits above the body; centre the whole glyph in the icon box. */
    const double shackle = rad * 0.95;
    const double total_h = body_h + shackle;
    const double x = (width - body_w) / 2.0;
    const double y = (height - total_h) / 2.0 + shackle;
    round_rect(cr, x, y, body_w, body_h, s * 0.12);
    cairo_fill(cr);

    cairo_set_line_width(cr, s * 0.11);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    const double cx = width / 2.0;
    const double cy = y + s * 0.02;
    if (g.locked) {
        cairo_arc(cr, cx, cy, rad, G_PI, 0);
    } else {
        /* Same arch, shifted up and to the right so it no longer meets the body. */
        cairo_arc(cr, cx + rad * 0.65, cy - rad * 0.45, rad, G_PI, 0);
    }
    cairo_stroke(cr);
    cairo_destroy(cr);
}

static void lock_icon_measure(GtkWidget *widget, GtkOrientation orientation, int for_size,
                              int *minimum, int *natural, int *minimum_baseline,
                              int *natural_baseline) {
    (void)widget;
    (void)for_size;
    (void)minimum_baseline;
    (void)natural_baseline;
    const int size = 16;
    if (orientation == GTK_ORIENTATION_HORIZONTAL) {
        *minimum = size;
        *natural = size;
    } else {
        *minimum = size;
        *natural = size;
    }
}

G_DEFINE_TYPE(TTimeLockIcon, ttime_lock_icon, GTK_TYPE_WIDGET)

static void ttime_lock_icon_class_init(TTimeLockIconClass *klass) {
    GTK_WIDGET_CLASS(klass)->snapshot = lock_icon_snapshot;
    GTK_WIDGET_CLASS(klass)->measure = lock_icon_measure;
}

static void ttime_lock_icon_init(TTimeLockIcon *self) {
    gtk_widget_set_size_request(GTK_WIDGET(self), 16, 16);
    gtk_widget_set_halign(GTK_WIDGET(self), GTK_ALIGN_CENTER);
    gtk_widget_set_valign(GTK_WIDGET(self), GTK_ALIGN_CENTER);
    never_focus(GTK_WIDGET(self));
}

static void clear_host_ref(void) {
    if (g.host) {
        ttime_host_unref(g.host);
        g.host = NULL;
    }
}

static void cancel_pending_hide(void) {
    if (g.hide_timeout_id) {
        g_source_remove(g.hide_timeout_id);
        g.hide_timeout_id = 0;
    }
}

static gboolean is_x11_display(void) {
#ifdef GDK_WINDOWING_X11
    GdkDisplay *d = gdk_display_get_default();
    return d && GDK_IS_X11_DISPLAY(d);
#else
    return FALSE;
#endif
}

static void use_class(GtkWidget *widget, const char *name, gboolean on) {
    if (!widget) return;
    if (on)
        gtk_widget_add_css_class(widget, name);
    else
        gtk_widget_remove_css_class(widget, name);
}

/* Pink and black-and-white use different class names. A second rule for the
 * same name does not replace the pink fill, so the pink names are taken off
 * while brutalist is selected. */
static void style_controls(void) {
    const gboolean vsl = g.vessel;
    const gboolean green = g.greentea && !vsl;
    const gboolean brutal = g.brutal && !green; /* the black-and-white class names */
    const gboolean flat = g.brutal;
    const gboolean dark = brutal && g.dark;
    const gboolean gdark = green && g.dark;
    const gboolean glight = green && !g.dark;
    const gboolean vdark = vsl && g.dark;
    const gboolean vlight = vsl && !g.dark;
    const gboolean latin = g.latin_mode;

    use_class(g.pill, "ttime-pill-green", glight);
    use_class(g.pill, "ttime-pill-greendark", gdark);

    use_class(g.pill, "ttime-pill-vessel", vlight);
    use_class(g.pill, "ttime-pill-vesseldark", vdark);

    use_class(g.pill, "ttime-pill", !flat);
    use_class(g.pill, "ttime-pill-ink", brutal && !dark);
    use_class(g.pill, "ttime-pill-dark", dark);

    GtkWidget *modes[2] = {g.tibetan, g.latin};
    for (int i = 0; i < 2; i++) {
        const gboolean selected = (i == 0) ? !latin : latin;
        use_class(modes[i], "ttime-mode", !flat);
        use_class(modes[i], "picked", !flat && selected);
        use_class(modes[i], "ttime-mode-green", green);
        use_class(modes[i], "filled-green", (green || vsl) && selected);
        use_class(modes[i], "ttime-mode-vessel", vsl);
        use_class(modes[i], "ttime-mode-ink", brutal && !dark);
        use_class(modes[i], "ttime-mode-dark", dark);
        use_class(modes[i], "filled", brutal && selected);
    }

    GtkWidget *tools[3] = {g.symbols, g.stacker, g.dictionary};
    for (int i = 0; i < 3; i++) {
        use_class(tools[i], "ttime-tool", !flat);
        use_class(tools[i], "ttime-tool-green", glight);
        use_class(tools[i], "ttime-tool-greendark", gdark);
        use_class(tools[i], "ttime-tool-vessel", vlight);
        use_class(tools[i], "ttime-tool-vesseldark", vdark);
        use_class(tools[i], "ttime-tool-ink", brutal && !dark);
        use_class(tools[i], "ttime-tool-dark", dark);
    }

    /* TTimeGlyphFace reads picked/filled from its parent GtkButton during snapshot;
     * toggling classes on the button alone does not invalidate the child's cached
     * render node in GTK4. */
    GtkWidget *faces[] = {g.tibetan, g.latin, g.symbols, g.stacker, g.dictionary};
    for (guint i = 0; i < G_N_ELEMENTS(faces); i++) {
        if (!faces[i]) continue;
        GtkWidget *face = gtk_button_get_child(GTK_BUTTON(faces[i]));
        if (face) gtk_widget_queue_draw(face);
    }
}

static void refresh_chrome(bool latin, bool locked) {
    g.locked = locked;
    g.latin_mode = latin;
    style_controls();
    if (g.lock_icon) {
        /* macOS draws the open lock lighter than the shut one. */
        gtk_widget_set_opacity(g.lock_icon, locked ? 1.0 : 0.6);
        gtk_widget_queue_draw(g.lock_icon);
    }
    if (g.lock) {
        gtk_widget_set_tooltip_text(
            g.lock,
            locked
                ? "Locked: Shift taps do not switch. The mode buttons still work. Click to unlock."
                : "Lock this mode across fields and apps (or double-tap left Shift)");
    }
}

#ifdef GDK_WINDOWING_X11
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static void move_x11(GtkWindow *win, int x, int y) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    Window xid = gdk_x11_surface_get_xid(surface);
    XMoveWindow(dpy, xid, x, y);
    XFlush(dpy);
}

/*
 * mozc/marinaMoji on X11: override-redirect so the WM never focuses the strip
 * (GTK4 has no accept_focus). Also UTILITY + ABOVE + InputHint=False.
 * Must run on realize, before the first map.
 */
static void apply_x11_dock_hints(GtkWidget *win) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;

    gdk_x11_surface_set_skip_taskbar_hint(surface, TRUE);
    gdk_x11_surface_set_skip_pager_hint(surface, TRUE);

    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    Window xid = gdk_x11_surface_get_xid(surface);

    XSetWindowAttributes swa;
    swa.override_redirect = True;
    XChangeWindowAttributes(dpy, xid, CWOverrideRedirect, &swa);

    Atom wm_type = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
    Atom utility = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_UTILITY", False);
    XChangeProperty(dpy, xid, wm_type, XA_ATOM, 32, PropModeReplace, (unsigned char *)&utility, 1);

    Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom states[3] = {
        XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False),
        XInternAtom(dpy, "_NET_WM_STATE_SKIP_TASKBAR", False),
        XInternAtom(dpy, "_NET_WM_STATE_SKIP_PAGER", False),
    };
    XChangeProperty(dpy, xid, state, XA_ATOM, 32, PropModeReplace, (unsigned char *)states, 3);

    XWMHints *hints = XAllocWMHints();
    if (hints) {
        hints->flags = InputHint;
        hints->input = False;
        XSetWMHints(dpy, xid, hints);
        XFree(hints);
    }

    XFlush(dpy);
}

/* The pointer in root coordinates. */
static gboolean pointer_x11(Display *dpy, int *x, int *y) {
    Window root, child;
    int wx, wy;
    unsigned int mask;
    return XQueryPointer(dpy, DefaultRootWindow(dpy), &root, &child, x, y, &wx, &wy, &mask);
}

/*
 * The window manager ignores an override-redirect window, so GtkWindowHandle's
 * move request does nothing on X11: the strip follows the pointer itself. The
 * gesture claims the press only once the pointer has moved, so a click still
 * reaches the button under it.
 */
static void on_drag_begin(GtkGestureDrag *gesture, double x, double y, gpointer user_data) {
    (void)gesture;
    (void)x;
    (void)y;
    (void)user_data;
    g.dragging = FALSE;
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    Window child;
    if (!pointer_x11(dpy, &g.drag_pointer_x, &g.drag_pointer_y)) return;
    XTranslateCoordinates(dpy, gdk_x11_surface_get_xid(surface), DefaultRootWindow(dpy), 0, 0,
                          &g.drag_window_x, &g.drag_window_y, &child);
}

static void on_drag_update(GtkGestureDrag *gesture, double dx, double dy, gpointer user_data) {
    (void)dx;
    (void)dy;
    (void)user_data;
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    int px, py;
    if (!pointer_x11(dpy, &px, &py)) return;
    const int mx = px - g.drag_pointer_x, my = py - g.drag_pointer_y;
    if (!g.dragging) {
        if (mx * mx + my * my < 16) return; /* under 4 px: still a click */
        g.dragging = TRUE;
        gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
    }
    g.origin_x = g.drag_window_x + mx;
    g.origin_y = g.drag_window_y + my;
    XMoveWindow(dpy, gdk_x11_surface_get_xid(surface), g.origin_x, g.origin_y);
    XFlush(dpy);
}

static void on_drag_end(GtkGestureDrag *gesture, double dx, double dy, gpointer user_data) {
    (void)gesture;
    (void)dx;
    (void)dy;
    (void)user_data;
    if (g.dragging) ttime_prefs_set_toolbar_origin(g.origin_x, g.origin_y);
    g.dragging = FALSE;
}

static void raise_x11(GtkWindow *win) {
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(win));
    if (!surface || !GDK_IS_X11_SURFACE(surface)) return;
    Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
    XRaiseWindow(dpy, gdk_x11_surface_get_xid(surface));
    XFlush(dpy);
}
G_GNUC_END_IGNORE_DEPRECATIONS
#endif

/* Bottom-right, inset by about half the bar — marinaMoji's screen margin. */
static void default_origin(const GdkRectangle *geo, int ww, int wh, int *x, int *y) {
    const int margin = wh / 2 > 20 ? wh / 2 : 20;
    *x = geo->x + geo->width - ww - margin;
    *y = geo->y + geo->height - wh - margin;
}

static void place_toolbar(void) {
    if (!g.win) return;

    GdkDisplay *display = gdk_display_get_default();
    if (!display) return;
    GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
    GdkMonitor *monitor = surface ? gdk_display_get_monitor_at_surface(display, surface) : NULL;
    gboolean owned = FALSE;
    if (!monitor) {
        GListModel *monitors = gdk_display_get_monitors(display);
        if (g_list_model_get_n_items(monitors) > 0) {
            monitor = g_list_model_get_item(monitors, 0); /* floating ref */
            owned = TRUE;
        }
    }
    if (!monitor) return;

    GdkRectangle geo;
    gdk_monitor_get_geometry(monitor, &geo);
    if (owned) g_object_unref(monitor);

    int ww = gtk_widget_get_width(g.win);
    int wh = gtk_widget_get_height(g.win);
    if (ww <= 1) ww = 420;
    if (wh <= 1) wh = kLogoHeight;

    int x = 0, y = 0;
    if (!ttime_prefs_get_toolbar_origin(&x, &y) || x + ww < geo.x + 8 || y + wh < geo.y + 8 ||
        x > geo.x + geo.width - 8 || y > geo.y + geo.height - 8) {
        default_origin(&geo, ww, wh, &x, &y);
    }

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        move_x11(GTK_WINDOW(g.win), x, y);
        g.positioned = TRUE;
        return;
    }
#endif
    (void)x;
    (void)y;
    /* Pure Wayland: the compositor places TOPLEVEL windows; the user can drag. */
    g.positioned = TRUE;
}

static void on_realize(GtkWidget *widget, gpointer user_data) {
    (void)user_data;
#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) apply_x11_dock_hints(widget);
#else
    (void)widget;
#endif
}

static gboolean on_map_idle(gpointer user_data) {
    (void)user_data;
    place_toolbar();
    return G_SOURCE_REMOVE;
}

static void on_map(GtkWidget *widget, gpointer user_data) {
    (void)widget;
    (void)user_data;
    if (!g.positioned) g_idle_add(on_map_idle, NULL);
}

static void on_tibetan(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.host) return;
    ttime_host_set_latin(g.host, false);
}

static void on_latin(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.host) return;
    ttime_host_set_latin(g.host, true);
}

static void on_lock(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.host) return;
    ttime_host_toggle_lock(g.host);
}

static void on_symbols(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.host) return;
    cancel_pending_hide();
    ttime_host_open_symbols(g.host);
}

static void on_stacker(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.host) return;
    cancel_pending_hide();
    ttime_host_open_stacker(g.host);
}

static void on_dictionary(GtkButton *btn, gpointer user_data) {
    (void)btn;
    (void)user_data;
    if (!g.host) return;
    cancel_pending_hide();
    ttime_host_open_dictionary(g.host);
}

static GtkWidget *make_button(const char *label, const char *css, int width, GCallback cb,
                              const char *tip, gboolean tibetan, double font_px) {
    GtkWidget *face = glyph_face_new(label, width, kButtonHeight, font_px, tibetan);
    GtkWidget *btn = gtk_button_new();
    gtk_button_set_has_frame(GTK_BUTTON(btn), FALSE);
    gtk_button_set_child(GTK_BUTTON(btn), face);
    never_focus(btn);
    gtk_widget_add_css_class(btn, css);
    gtk_widget_set_size_request(btn, width, kButtonHeight);
    gtk_widget_set_hexpand(btn, FALSE);
    gtk_widget_set_vexpand(btn, FALSE);
    gtk_widget_set_valign(btn, GTK_ALIGN_CENTER);
    gtk_widget_set_overflow(btn, GTK_OVERFLOW_HIDDEN);
    gtk_widget_set_tooltip_text(btn, tip);
    g_signal_connect(btn, "clicked", cb, NULL);
    return btn;
}

static gboolean prefer_dark(void) {
    if (g.scheme) {
        char *scheme = g_settings_get_string(g.scheme, "color-scheme");
        const gboolean dark = scheme && strstr(scheme, "dark") != NULL;
        const gboolean light = scheme && strstr(scheme, "prefer-light") != NULL;
        g_free(scheme);
        if (dark) return TRUE;
        if (light) return FALSE;
    }
    GtkSettings *settings = gtk_settings_get_default();
    if (!settings) return FALSE;
    gboolean prefer = FALSE;
    g_object_get(settings, "gtk-application-prefer-dark-theme", &prefer, NULL);
    if (prefer) return TRUE;
    char *theme = NULL;
    g_object_get(settings, "gtk-theme-name", &theme, NULL);
    const gboolean dark = theme && g_strrstr(theme, "dark") != NULL;
    g_free(theme);
    return dark;
}

static void refresh_appearance(void);
static void style_controls(void);

static void on_scheme_changed(GSettings *settings, const char *key, gpointer user_data) {
    (void)settings;
    (void)key;
    (void)user_data;
    refresh_appearance();
}

static void on_gtk_theme(GObject *object, GParamSpec *pspec, gpointer user_data) {
    (void)object;
    (void)pspec;
    (void)user_data;
    refresh_appearance();
}

/* A toolbar PNG next to the engine or under share/ttime. Caller frees. */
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
    return NULL;
}

/* Scale before GTK sees the file. A picture's natural size is the PNG's pixel
 * size, which would make the whole window that big. */
static GtkWidget *load_logo(const char *filename, int width, int height) {
    char *path = find_asset(filename);
    GdkPixbuf *src = path ? gdk_pixbuf_new_from_file(path, NULL) : NULL;
    g_free(path);
    if (!src) return NULL;
    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(src, width, height, GDK_INTERP_BILINEAR);
    g_object_unref(src);
    if (!scaled) return NULL;
    gchar *png = NULL;
    gsize png_len = 0;
    GtkWidget *logo = NULL;
    if (gdk_pixbuf_save_to_buffer(scaled, &png, &png_len, "png", NULL, NULL)) {
        GBytes *bytes = g_bytes_new_take(png, png_len);
        GdkTexture *texture = gdk_texture_new_from_bytes(bytes, NULL);
        g_bytes_unref(bytes);
        if (texture) {
            logo = gtk_picture_new_for_paintable(GDK_PAINTABLE(texture));
            g_object_unref(texture);
            gtk_picture_set_content_fit(GTK_PICTURE(logo), GTK_CONTENT_FIT_CONTAIN);
            gtk_widget_set_size_request(logo, width, height);
        }
    }
    g_object_unref(scaled);
    return logo;
}

static void install_logo(const char *key) {
    if (g.logo) {
        gtk_widget_unparent(g.logo);
        g.logo = NULL;
    }
    g_free(g.logo_key);
    g.logo_key = g_strdup(key);

    const gboolean vessel = g_str_has_prefix(key, "vessel");
    const gboolean green = vessel || g_str_has_prefix(key, "green");
    const gboolean brutal = g_strcmp0(key, "bubble") != 0;
    const char *file = g_strcmp0(key, "vessel-dark") == 0   ? "toolbar-logo-vessel-dark.png"
                       : vessel                             ? "toolbar-logo-vessel.png"
                       : g_strcmp0(key, "green-dark") == 0  ? "toolbar-logo-greentea-dark.png"
                       : green                              ? "toolbar-logo-greentea.png"
                       : g_strcmp0(key, "brutal-dark") == 0 ? "toolbar-logo-brutal-dark.png"
                       : brutal                             ? "toolbar-logo-brutal.png"
                                                            : "toolbar-logo.png";
    const int width = green ? kGreenLogoW : (brutal ? kBrutalLogoW : kLogoWidth);
    const int height = green ? kGreenLogoH : (brutal ? kBrutalLogoH : kLogoHeight);
    GtkWidget *logo = load_logo(file, width, height);
    if (!logo) {
        logo = gtk_label_new("T-Time");
        gtk_widget_add_css_class(logo, "ttime-wordmark");
        gtk_widget_set_size_request(logo, width, height);
    }
    never_focus(logo);
    gtk_widget_set_tooltip_text(logo, "T-Time");
    gtk_accessible_update_property(GTK_ACCESSIBLE(logo), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   "T-Time, Tibetan input method", -1);
    /* Chrome's size_allocate places the logo; bubblegum paw hangs below the bar. */
    gtk_widget_set_parent(logo, g.chrome);
    g.logo = logo;
}

/* Style and light/dark, from preferences and the desktop. Safe before the
 * window exists: the first ensure calls it once the widgets are built. */
static void refresh_appearance(void) {
    if (!g.chrome) return;
    const gboolean vessel = ttime_prefs_vessel();
    const gboolean greentea = ttime_prefs_consumer();
    const gboolean brutal = ttime_prefs_brutal() || greentea;
    const gboolean dark = prefer_dark();
    const char *key = vessel     ? (dark ? "vessel-dark" : "vessel")
                      : greentea ? (dark ? "green-dark" : "green")
                      : brutal   ? (dark ? "brutal-dark" : "brutal")
                                 : "bubble";
    g.brutal = brutal;
    g.greentea = greentea;
    g.vessel = vessel;
    g.dark = dark;
    if (g_strcmp0(g.logo_key, key) != 0) install_logo(key);
    style_controls();

    /* Layout is done in chrome_size_allocate: controls centred on kBarHeight. */
    if (g.controls) {
        gtk_widget_set_size_request(g.controls, -1, kButtonHeight + 2 * kPillPad);
        gtk_box_set_spacing(GTK_BOX(g.controls), brutal ? 10 : kGap);
    }
    if (g.lock_icon) gtk_widget_queue_draw(g.lock_icon);
    /* Glyph faces re-read selected/filled from the parent button. */
    GtkWidget *faces[] = {g.tibetan, g.latin, g.symbols, g.stacker, g.dictionary};
    for (guint i = 0; i < G_N_ELEMENTS(faces); i++) {
        if (!faces[i]) continue;
        GtkWidget *face = gtk_button_get_child(GTK_BUTTON(faces[i]));
        if (face) gtk_widget_queue_draw(face);
    }
    gtk_widget_queue_resize(g.chrome);
    gtk_widget_queue_draw(g.chrome);
}

static void ensure_css(void) {
    static gboolean loaded = FALSE;
    if (loaded) return;
    loaded = TRUE;
    GtkCssProvider *provider = gtk_css_provider_new();
    /* Buttons are drawn ourselves so the desktop theme (Yaru, Adwaita, Breeze)
     * cannot turn the selected mode blue, make the bar a tall titlebar, or paint
     * a window box-shadow behind the transparent rounded bar and hanging paw. */
    gtk_css_provider_load_from_string(
        provider,
        "window.ttime-toolbar-window, window.ttime-toolbar-window:backdrop {"
        "  background-color: transparent; background-image: none;"
        "  box-shadow: none; border: none; border-radius: 0; outline: none;"
        "  margin: 0; padding: 0;"
        "}"
        ".ttime-toolbar { background: transparent; }"
                                      ".ttime-toolbar button {"
                                      "  border: none; box-shadow: none; outline: none;"
                                      "  padding: 0; margin: 0;"
                                      "  min-height: 22px; max-height: 22px;"
                                      "  min-width: 0;"
                                      "}"
                                      ".ttime-toolbar button:focus { outline: none; }"
                                      ".ttime-pill {"
                                      "  background: rgba(254, 232, 212, 0.55);"
                                      "  border: 1px solid rgba(168, 68, 95, 0.40);"
                                      "  border-radius: 10px;"
                                      "  padding: 2px;"
                                      "  min-height: 26px; max-height: 26px;"
                                      "}"
                                      ".ttime-mode {"
                                      "  background: transparent;"
                                      "  border-radius: 8px;"
                                      "}"
                                      ".ttime-mode.picked, .ttime-mode.picked:hover {"
                                      "  background: #A8445F;"
                                      "}"
                                      ".ttime-tool {"
                                      "  background: rgba(254, 232, 212, 0.75);"
                                      "  border-radius: 8px;"
                                      "}"
                                      ".ttime-tool:hover { background: rgba(254, 232, 212, 0.95); }"
                                      ".ttime-lock { background: transparent; }"
                                      ".ttime-wordmark {"
                                      "  color: #A8445F;"
                                      "  font-weight: 700;"
                                      "  font-size: 18px;"
                                      "}"
                                      /* Own names, not overrides of the pink rules above. */
                                      ".ttime-pill-ink, .ttime-pill-dark {"
                                      "  background: transparent;"
                                      "  border-radius: 12px;"
                                      "  padding: 2px;"
                                      "  min-height: 26px; max-height: 26px;"
                                      "}"
                                      ".ttime-pill-ink { border: 1px solid #CCCCCC; }"
                                      ".ttime-pill-dark { border: 1px solid #3D3D3D; }"
                                      ".ttime-mode-ink, .ttime-mode-dark {"
                                      "  background: transparent;"
                                      "  border-radius: 5px;"
                                      "}"
                                      ".ttime-mode-ink.filled, .ttime-mode-ink.filled:hover {"
                                      "  background: #0E0E0E;"
                                      "}"
                                      ".ttime-mode-dark.filled, .ttime-mode-dark.filled:hover {"
                                      "  background: #F2F2F2;"
                                      "}"
                                      ".ttime-tool-ink, .ttime-tool-dark {"
                                      "  background: transparent;"
                                      "  border-radius: 5px;"
                                      "}"
                                      ".ttime-tool-ink { border: 1px solid #CCCCCC; }"
                                      ".ttime-tool-dark { border: 1px solid #3D3D3D; }"
                                      /* GreenTea: mint tiles, one green for the picked mode. */
                                      ".ttime-pill-green, .ttime-pill-greendark {"
                                      "  background: #F1F6F3;"
                                      "  border-radius: 10px;"
                                      "  padding: 2px;"
                                      "  min-height: 26px; max-height: 26px;"
                                      "}"
                                      ".ttime-pill-greendark { background: #2B3D33; }"
                                      ".ttime-mode-green {"
                                      "  background: transparent;"
                                      "  border-radius: 8px;"
                                      "}"
                                      ".ttime-mode-green.filled-green,"
                                      " .ttime-mode-green.filled-green:hover {"
                                      "  background: #006341;"
                                      "}"
                                      ".ttime-tool-green, .ttime-tool-greendark {"
                                      "  background: #F1F6F3;"
                                      "  border-radius: 8px;"
                                      "}"
                                      ".ttime-tool-greendark { background: #2B3D33; }"
                                      /* Vessel: cream tiles, one red for the picked mode. */
                                      ".ttime-pill-vessel, .ttime-pill-vesseldark {"
                                      "  background: #E6DDCB;"
                                      "  border-radius: 10px;"
                                      "  padding: 2px;"
                                      "  min-height: 26px; max-height: 26px;"
                                      "}"
                                      ".ttime-pill-vesseldark { background: #342B29; }"
                                      ".ttime-mode-vessel {"
                                      "  background: transparent;"
                                      "  border-radius: 6px;"
                                      "}"
                                      ".ttime-mode-vessel.filled-green,"
                                      " .ttime-mode-vessel.filled-green:hover {"
                                      "  background: #A62E2F;"
                                      "}"
                                      ".ttime-tool-vessel, .ttime-tool-vesseldark {"
                                      "  background: #E6DDCB;"
                                      "  border-radius: 6px;"
                                      "}"
                                      ".ttime-tool-vesseldark { background: #342B29; }");
    gtk_style_context_add_provider_for_display(
        gdk_display_get_default(), GTK_STYLE_PROVIDER(provider), GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(provider);
}

static void watch_color_scheme(void) {
    GSettingsSchemaSource *src = g_settings_schema_source_get_default();
    if (src) {
        GSettingsSchema *schema =
            g_settings_schema_source_lookup(src, "org.gnome.desktop.interface", TRUE);
        if (schema && g_settings_schema_has_key(schema, "color-scheme")) {
            g.scheme = g_settings_new("org.gnome.desktop.interface");
            g_signal_connect(g.scheme, "changed::color-scheme", G_CALLBACK(on_scheme_changed),
                             NULL);
        }
        if (schema) g_settings_schema_unref(schema);
    }
    GtkSettings *settings = gtk_settings_get_default();
    if (settings) {
        g_signal_connect(settings, "notify::gtk-theme-name", G_CALLBACK(on_gtk_theme), NULL);
        g_signal_connect(settings, "notify::gtk-application-prefer-dark-theme",
                         G_CALLBACK(on_gtk_theme), NULL);
    }
}

void mode_toolbar_ensure(void) {
    if (g.inited) return;
    g.inited = TRUE;
    ensure_css();
    watch_color_scheme();
    g.dark = prefer_dark();

    g.win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(g.win), "T-Time");
    gtk_window_set_decorated(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(g.win), FALSE);
    gtk_window_set_hide_on_close(GTK_WINDOW(g.win), TRUE);
    gtk_widget_add_css_class(g.win, "ttime-toolbar-window");
    /* marinaMoji: the strip must not accept keyboard focus. */
    never_focus(g.win);

    g_signal_connect(g.win, "realize", G_CALLBACK(on_realize), NULL);
    g_signal_connect(g.win, "map", G_CALLBACK(on_map), NULL);

    /* GtkWindowHandle = draggable titlebar region (GTK4 stand-in for begin_move_drag). */
    GtkWidget *handle = gtk_window_handle_new();
    never_focus(handle);
    gtk_window_set_child(GTK_WINDOW(g.win), handle);
#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        GtkGesture *drag = gtk_gesture_drag_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(drag), GTK_PHASE_CAPTURE);
        g_signal_connect(drag, "drag-begin", G_CALLBACK(on_drag_begin), NULL);
        g_signal_connect(drag, "drag-update", G_CALLBACK(on_drag_update), NULL);
        g_signal_connect(drag, "drag-end", G_CALLBACK(on_drag_end), NULL);
        gtk_widget_add_controller(handle, GTK_EVENT_CONTROLLER(drag));
    }
#endif

    g.chrome = g_object_new(ttime_chrome_get_type(), NULL);
    gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle), g.chrome);

    g.tibetan = make_button("བོད", "ttime-mode", kModeWidth, G_CALLBACK(on_tibetan),
                            "Tibetan (EWTS)", TRUE, 12);
    g.latin = make_button("A", "ttime-mode", kModeWidth, G_CALLBACK(on_latin),
                          "Latin: typed text passes through unchanged", FALSE, 13);

    g.pill = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_add_css_class(g.pill, "ttime-pill");
    gtk_widget_set_size_request(g.pill, -1, kButtonHeight + 2 * kPillPad);
    gtk_widget_set_valign(g.pill, GTK_ALIGN_CENTER);
    never_focus(g.pill);
    gtk_box_append(GTK_BOX(g.pill), g.tibetan);
    gtk_box_append(GTK_BOX(g.pill), g.latin);
    gtk_accessible_update_property(GTK_ACCESSIBLE(g.pill), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   "Input mode", -1);

    g.lock_icon = g_object_new(ttime_lock_icon_get_type(), NULL);
    g.lock = gtk_button_new();
    gtk_button_set_has_frame(GTK_BUTTON(g.lock), FALSE);
    gtk_button_set_child(GTK_BUTTON(g.lock), g.lock_icon);
    gtk_widget_add_css_class(g.lock, "ttime-lock");
    gtk_widget_set_size_request(g.lock, kLockWidth, kButtonHeight);
    gtk_widget_set_valign(g.lock, GTK_ALIGN_CENTER);
    gtk_widget_set_overflow(g.lock, GTK_OVERFLOW_HIDDEN);
    never_focus(g.lock);
    g_signal_connect(g.lock, "clicked", G_CALLBACK(on_lock), NULL);

    g.symbols =
        make_button("༄", "ttime-tool", kToolWidth, G_CALLBACK(on_symbols), "Symbols", TRUE, 13);
    g.stacker =
        make_button("ཀྵ", "ttime-tool", kToolWidth, G_CALLBACK(on_stacker), "Stacker", TRUE, 12);
    g.dictionary = make_button("ཚིག", "ttime-tool", kToolWidth, G_CALLBACK(on_dictionary),
                               "Dictionary (Ctrl+Shift+F)", TRUE, 11);

    g.controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, kGap);
    gtk_widget_set_valign(g.controls, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(g.controls, -1, kButtonHeight + 2 * kPillPad);
    never_focus(g.controls);
    gtk_box_append(GTK_BOX(g.controls), g.pill);
    gtk_box_append(GTK_BOX(g.controls), g.lock);
    gtk_box_append(GTK_BOX(g.controls), g.symbols);
    gtk_box_append(GTK_BOX(g.controls), g.stacker);
    gtk_box_append(GTK_BOX(g.controls), g.dictionary);
    gtk_widget_set_parent(g.controls, g.chrome);
    refresh_appearance();

    g_object_ref_sink(g.win);
}

void mode_toolbar_restyle(void) { refresh_appearance(); }

void mode_toolbar_set_state(bool latin, bool locked) { refresh_chrome(latin, locked); }

void mode_toolbar_hide(void) {
    cancel_pending_hide();
    if (g.win) {
        gtk_widget_set_visible(g.win, FALSE);
#ifdef GDK_WINDOWING_X11
        /* Override-redirect: also unmap explicitly so XWayland drops it at once. */
        if (is_x11_display()) {
            GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(g.win));
            if (surface && GDK_IS_X11_SURFACE(surface)) {
                G_GNUC_BEGIN_IGNORE_DEPRECATIONS
                Display *dpy = gdk_x11_display_get_xdisplay(gdk_surface_get_display(surface));
                XUnmapWindow(dpy, gdk_x11_surface_get_xid(surface));
                XFlush(dpy);
                G_GNUC_END_IGNORE_DEPRECATIONS
            }
        }
#endif
    }
    clear_host_ref();
    g.positioned = FALSE;
}

bool mode_toolbar_owns_host(TTimeHost *host) { return host && g.host && g.host == host; }

static gboolean pending_hide_cb(gpointer user_data) {
    (void)user_data;
    g.hide_timeout_id = 0;
    /* Keep the bar while Symbols, Stacker or Dictionary is open. */
    if (navigator_is_visible()) return G_SOURCE_REMOVE;
    mode_toolbar_hide();
    return G_SOURCE_REMOVE;
}

void mode_toolbar_on_focus_out(void) {
    if (!g.win || !gtk_widget_get_visible(g.win)) return;
    if (g.hide_timeout_id) return;
    /* Short delay so a brief focus blip can be cancelled by the next focus_in.
     * Leaving T-Time (or the field) with no focus_in → the bar hides. */
    g.hide_timeout_id = g_timeout_add(kHideDelayMs, pending_hide_cb, NULL);
}

void mode_toolbar_sync(TTimeHost *host, bool latin, bool locked) {
    mode_toolbar_ensure();
    cancel_pending_hide();
    if (!ttime_prefs_show_toolbar()) {
        mode_toolbar_hide();
        return;
    }
    clear_host_ref();
    if (host) {
        ttime_host_ref(host);
        g.host = host;
    }
    refresh_chrome(latin, locked);

    const gboolean was_visible = gtk_widget_get_visible(g.win);

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        /* Realize first so override-redirect / InputHint apply before MapWindow. */
        gtk_widget_realize(g.win);
        apply_x11_dock_hints(g.win);
    }
#endif

    gtk_widget_set_visible(g.win, TRUE);
    if (!was_visible) {
        g.positioned = FALSE;
        place_toolbar();
    }

#ifdef GDK_WINDOWING_X11
    if (is_x11_display()) {
        /* Never gtk_window_present on X11 — it activates the strip and IBus
         * focus_out hides it. Raise + place ourselves (override-redirect). */
        raise_x11(GTK_WINDOW(g.win));
        g_idle_add(on_map_idle, NULL);
        return;
    }
#endif
    /* Pure Wayland: present is required for the compositor to map the surface. */
    if (!was_visible) gtk_window_present(GTK_WINDOW(g.win));
}
