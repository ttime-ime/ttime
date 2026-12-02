/* Paste / type / convert / copy window (Windows ConvertHost / macOS ConvertWindow).
 * Empty toolbar selection opens this; in-place convert stays in the IME engine.
 *
 * IM stays on gtk-im-context-simple so IBus/Fcitx cannot recurse into the engine.
 * Tibetan / Latin schemes (incl. Left Shift tap) are composed via TTimeHost, the
 * same way Dictionary types into its search field. */
#ifndef TTIME_CONVERT_WINDOW_H
#define TTIME_CONVERT_WINDOW_H

#include "host.h"

#include <gtk/gtk.h>

/* Show the window. Non-empty seed fills the input and converts immediately.
 * `host` owns composition for the Input field (may be NULL → plain Latin only). */
void convert_window_show(TTimeHost *host, const char *seed);

void convert_window_restyle(void);

#endif
