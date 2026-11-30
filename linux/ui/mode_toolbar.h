/* Floating toolbar while T-Time is active (GTK4).
 *
 * Looks like the macOS bar (pink, logo with the paw hanging below it, Tibetan/Latin
 * pill, lock, Symbols, Stacker, Dictionary). The height follows marinaMoji's
 * Linux toolbar (36 px) so it is a similar size on screen. Focus does too:
 * the strip never takes the keyboard; on X11 it is override-redirect with
 * InputHint false, because GTK4 has no accept_focus. */
#ifndef TTIME_MODE_TOOLBAR_H
#define TTIME_MODE_TOOLBAR_H

#include "host.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void mode_toolbar_ensure(void);

/*
 * Show or refresh the strip for `host` (the focused input context).
 * `latin` highlights Latin vs Tibetan; `locked` draws the lock shut.
 * No-op when the show-toolbar pref is off (hides the strip). Cancels a pending
 * hide from focus-out.
 */
void mode_toolbar_sync(TTimeHost *host, bool latin, bool locked);

void mode_toolbar_hide(void);

/* True when the toolbar's current field host is `host`. */
bool mode_toolbar_owns_host(TTimeHost *host);

/* Debounced hide when the document loses focus (keeps strip during palette use). */
void mode_toolbar_on_focus_out(void);

/* Refresh the Tibetan/Latin highlight and the lock without changing the host. */
void mode_toolbar_set_state(bool latin, bool locked);

/* Rebuild the bar in the style saved in preferences (bubblegum or brutalist). */
void mode_toolbar_restyle(void);

#ifdef __cplusplus
}
#endif

#endif
