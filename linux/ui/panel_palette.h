#ifndef TTIME_PANEL_PALETTE_H
#define TTIME_PANEL_PALETTE_H

#include <gtk/gtk.h>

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

/* The colours of the look chosen in Preferences, light or dark as the desktop is.
 * Shared by the panels (panel_theme.c) and the Preferences window. */
Palette panel_palette_current(void);
gboolean panel_palette_prefer_dark(void);

#endif
