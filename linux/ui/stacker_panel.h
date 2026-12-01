/* The Stacker tab of the navigator window (build a Tibetan stack; GTK4, in the engine). */
#ifndef TTIME_STACKER_PANEL_H
#define TTIME_STACKER_PANEL_H

#include "host.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void stacker_panel_ensure(void);

bool stacker_panel_is_visible(void);

void stacker_panel_toggle(TTimeHost *host, int caret_x, int caret_y);

void stacker_panel_hide(void);

void stacker_panel_restyle(void);

/* Queued insert for Wayland focus-return, for `host` only (see the Symbols
 * panel). Caller owns the string (g_free). */
char *stacker_panel_take_queued_insert(TTimeHost *host);

/* Out-of-process helper variant: take any queued insert and its owning host
 * (strong ref; release with `ttime_host_unref`). */
char *stacker_panel_take_queued_any(TTimeHost **out_host);

/* Drop a queued insert only when it belongs to `host` (e.g. host teardown). */
void stacker_panel_drop_queued_for(TTimeHost *host);

#ifdef __cplusplus
}
#endif

#endif
