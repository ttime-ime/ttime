/* The Symbols tab of the navigator window (GTK4, hosted in the engine). */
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

/* Picture, colours and cell size for the current look. */
void symbols_panel_restyle(void);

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
