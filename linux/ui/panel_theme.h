/* Bubblegum, brutalist and GreenTea colours for the Symbols, Stacker and Dictionary
 * window. The names and the colours are the ones in macOS Theme.swift.
 * The toolbar has its own painting; this file is only the panels. */
#ifndef TTIME_PANEL_THEME_H
#define TTIME_PANEL_THEME_H

#include <gtk/gtk.h>

/* Load the style sheet for the current preference. Safe to call more than once. */
void panel_theme_ensure(void);

/* Re-read the preference (and light/dark) and tell every panel to catch up. */
void panel_theme_restyle(void);

/* Watch ~/.config/t-time/ibus.ini so Preferences in another process restyles us. */
void panel_theme_watch_prefs(void);

gboolean panel_theme_brutal(void);
/* True for GreenTea and Vessel alike (they share one layout). */
gboolean panel_theme_greentea(void);
gboolean panel_theme_vessel(void);
/* killme: brutalist in every respect; only the pictures differ. */
gboolean panel_theme_killme(void);
/* "killme" or "brutal", for the brutalist family's artwork names. */
const char *panel_theme_brutal_stem(void);
/* "vessel" or "greentea", for artwork names such as symbols-<stem>.png. */
const char *panel_theme_stem(void);
gboolean panel_theme_dark(void);

/* Paper colour as #RRGGBB, for the dictionary page background. */
const char *panel_theme_paper(void);

/* Panel illustration: the whole picture is always shown (never cropped).
 * Scaled to fit inside max_width × max_height, keeping aspect ratio.
 * Left-aligned like macOS. `round_corners` is the bubblegum biscuit edge.
 * NULL if the file is missing. */
GtkWidget *panel_theme_banner(const char *filename, int max_width, int max_height,
                              gboolean round_corners);

/* Same art, scaled to an exact width (height follows the picture's aspect).
 * Use this when the banner should match the width of a table or column. */
GtkWidget *panel_theme_banner_width(const char *filename, int width, gboolean round_corners);

/* A banner that fills the width it is given and keeps the picture's shape.
 * Drag the window wider and it grows; narrower and it shrinks. Never stretches. */
GtkWidget *panel_theme_banner_flex(const char *filename, gboolean round_corners);

/* How wide the page can actually draw. The page sits inside a scrolling area,
 * so this is that area's width: a narrower window wraps the tiles instead of
 * growing a sideways scrollbar. Falls back to the page's own width. */
int panel_theme_content_width(GtkWidget *page);

#endif
