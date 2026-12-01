/* The Symbols tab of the navigator window (GTK4, hosted in the engine). */
#ifndef TTIME_SYMBOLS_PANEL_H
#define TTIME_SYMBOLS_PANEL_H

#include "host.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void symbols_panel_ensure(void);

bool symbols_panel_is_visible(void);

void symbols_panel_toggle(TTimeHost *host, int caret_x, int caret_y);

void symbols_panel_hide(void);

/* Picture, colours and cell size for the current look. */
void symbols_panel_restyle(void);

/*
 * Text chosen in the panel, waiting for the document to regain focus.
 * Returns it only when `host` is the field the panel was opened from; text
 * queued for another field is dropped. Caller owns the string (g_free).
 * Call from the engine's focus_in *before* resetting the composer.
 */
char *symbols_panel_take_queued_insert(TTimeHost *host);

/*
 * Out-of-process helper variant (multiple hosts live in one process): take any
 * queued insert along with a strong reference to its owning host (release with
 * `ttime_host_unref`). Returns NULL when nothing is queued.
 */
char *symbols_panel_take_queued_any(TTimeHost **out_host);

/* Drop a queued insert only when it belongs to `host` (e.g. host teardown). */
void symbols_panel_drop_queued_for(TTimeHost *host);

#ifdef __cplusplus
}
#endif

#endif
