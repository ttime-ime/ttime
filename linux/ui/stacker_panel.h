/* The Stacker tab of the navigator window (build a Tibetan stack; GTK4, in the engine). */
#ifndef TTIME_STACKER_PANEL_H
#define TTIME_STACKER_PANEL_H

#include <ibus.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void stacker_panel_ensure(void);

bool stacker_panel_is_visible(void);

void stacker_panel_toggle(IBusEngine *engine, int caret_x, int caret_y);

void stacker_panel_hide(void);

/* Picture, colours and section names for the current look. */
void stacker_panel_restyle(void);

/* Queued insert for Wayland focus-return, for `engine` only (see the Symbols
 * panel); caller g_free's. */
char *stacker_panel_take_queued_insert(IBusEngine *engine);

#ifdef __cplusplus
}
#endif

#endif
