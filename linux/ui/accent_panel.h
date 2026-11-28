/* Floating accent strip for Latin long-press (GTK4). Non-focusable: the document
 * keeps the keys; the strip only mirrors ttime_composer_accent_json. */
#ifndef TTIME_ACCENT_PANEL_H
#define TTIME_ACCENT_PANEL_H

#include <ibus.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void accent_panel_ensure(void);

bool accent_panel_is_visible(void);

void accent_panel_hide(void);

/*
 * Show or refresh the strip from accent JSON
 *   {"options":["ṛ","ṝ"],"selected":n|null}
 * or hide when `json` is NULL.
 * `caret_x/y` are from IBus set_cursor_location (screen coords when the client
 * provides them); `caret_h` is the caret height. On Wayland, clients often send
 * relative or zero coords — we then fall back to the pointer.
 */
void accent_panel_sync(IBusEngine *engine, const char *json, int caret_x, int caret_y,
                       int caret_h);

/* Move an already-visible strip when IBus reports a new caret (no JSON rebuild). */
void accent_panel_reposition(int caret_x, int caret_y, int caret_h);

#ifdef __cplusplus
}
#endif

#endif
