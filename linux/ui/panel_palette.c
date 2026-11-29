#include "panel_palette.h"

#include "prefs.h"

#include <string.h>

gboolean panel_palette_prefer_dark(void) {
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

Palette panel_palette_current(void) {
    const gboolean dark = panel_palette_prefer_dark();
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

