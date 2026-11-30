/* The one floating window that holds Symbols, the Stacker and the Dictionary as
 * tabs (GTK4, hosted in the engine). It has one header (tabs and ×) and one size;
 * switching tabs changes only what is inside, the way a browser's tabs do. Each
 * panel builds its page and registers it here; the window, the header, the size
 * and the keys that reach the panels belong to the navigator. */
#ifndef TTIME_NAVIGATOR_H
#define TTIME_NAVIGATOR_H

#include "host.h"

#include <gtk/gtk.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { NAV_SYMBOLS = 0, NAV_STACKER = 1, NAV_DICTIONARY = 2, NAV_TAB_COUNT = 3 } NavTab;

/* A page's keys (GDK keyvals; Tab and the tab shortcuts never reach it). TRUE when used. */
typedef gboolean (*NavKeyFn)(guint keyval, GdkModifierType state);
/* The page stopped being shown (another tab, or the window closed). */
typedef void (*NavHiddenFn)(void);

/* Registers a tab's page once; the navigator owns it from then on. */
void navigator_add_page(NavTab tab, GtkWidget *page, NavKeyFn key, NavHiddenFn hidden);

/* Shows `tab` for the field `host` (opening the window, or switching to it). */
void navigator_show(NavTab tab, TTimeHost *host);

void navigator_hide(void);

/* Tabs, close button and the wordmark, in the current bubblegum or brutalist look. */
void navigator_restyle(void);

bool navigator_is_visible(void);
bool navigator_is_showing(NavTab tab);

/* The tab on show, or the one last shown when hidden (Symbols before any). */
NavTab navigator_last_tab(void);

/* True when the navigator's current field host is `host`. */
bool navigator_owns_host(TTimeHost *host);

/* Optional: called when the window becomes shown or hidden (for out-of-process IMEs). */
typedef void (*NavVisibilityFn)(bool visible);
void navigator_set_visibility_notify(NavVisibilityFn fn);

/* Keys from the IME while the window is open and the document still has focus: Tab
 * moves to the next tab, the rest go to the page. TRUE when taken.
 * `keyval` / `modifiers` use linux/common/keynorm.h. */
gboolean navigator_handle_key(guint keyval, guint modifiers);

#ifdef __cplusplus
}
#endif

#endif
