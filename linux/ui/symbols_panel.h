/* Custom GTK4 Symbols palette (macOS/Windows-style grid), hosted in the engine. */
#ifndef TTIME_SYMBOLS_PANEL_H
#define TTIME_SYMBOLS_PANEL_H

#include <ibus.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void symbols_panel_ensure(void);

bool symbols_panel_is_visible(void);

void symbols_panel_toggle(IBusEngine *engine, int caret_x, int caret_y);

void symbols_panel_hide(void);

/*
 * Keys while the panel is open *and* the document still has IBus focus
 * (X11 / rare Wayland cases). On GNOME Wayland the panel usually takes focus;
 * navigation is then handled inside GTK instead.
 */
gboolean symbols_panel_handle_key(guint keyval, guint modifiers);

/*
 * Text chosen in the panel, waiting for the document to regain focus.
 * Returns it only when `engine` is the field the panel was opened from; text
 * queued for another field is dropped. Caller owns the string (g_free).
 * Call from the engine's focus_in *before* resetting the composer.
 */
char *symbols_panel_take_queued_insert(IBusEngine *engine);

#ifdef __cplusplus
}
#endif

#endif
