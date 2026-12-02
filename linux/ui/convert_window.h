/* Paste / type / convert / copy window (Windows ConvertHost / macOS ConvertWindow).
 * Empty toolbar selection opens this; in-place convert stays in the IME engine. */
#ifndef TTIME_CONVERT_WINDOW_H
#define TTIME_CONVERT_WINDOW_H

#include <gtk/gtk.h>

/* Show the window. Non-empty seed fills the input and converts immediately. */
void convert_window_show(const char *seed);

void convert_window_restyle(void);

#endif
