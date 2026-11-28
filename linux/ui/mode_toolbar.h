/* Floating mode strip while T-Time is active (GTK4).
 * Focus behaviour follows marinaMoji: never take keyboard focus; on GNOME
 * Wayland the engine prefers the X11 backend so DOCK / skip-taskbar hints work. */
#ifndef TTIME_MODE_TOOLBAR_H
#define TTIME_MODE_TOOLBAR_H

#include <ibus.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void mode_toolbar_ensure(void);

/*
 * Show or refresh the strip for `engine` (the focused input context).
 * `latin` highlights Latin vs Tibetan. No-op when the show-toolbar pref is off
 * (hides the strip). Cancels a pending hide from focus-out.
 */
void mode_toolbar_sync(IBusEngine *engine, bool latin);

void mode_toolbar_hide(void);

/* Debounced hide when the document loses focus (keeps strip during palette use). */
void mode_toolbar_on_focus_out(void);

/* Refresh the Tibetan/Latin highlight without changing the bound engine. */
void mode_toolbar_set_latin(bool latin);

#ifdef __cplusplus
}
#endif

#endif
