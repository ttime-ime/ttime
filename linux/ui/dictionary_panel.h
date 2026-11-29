/* The Dictionary tab of the navigator window (GTK4 + WebKitGTK, hosted in the engine):
 * Christian Steinert's Tibetan-English dictionary for the word at the caret, composed
 * with the scholar's personal SQLite lexicon (ttime_user_*). Which word and the
 * Steinert requests are ttime-core's; this file sends HTTPS with libsoup and draws
 * the shared dictionary.html page. Personal data lives under ~/.local/share/ttime/. */
#ifndef TTIME_DICTIONARY_PANEL_H
#define TTIME_DICTIONARY_PANEL_H

#include <ibus.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool dictionary_panel_is_visible(void);

/* Opens the Dictionary tab on the word in this text (UTF-8, any may be NULL), for the
 * field `engine`; closes it if it is on show. */
void dictionary_panel_toggle(IBusEngine *engine, const char *selection, const char *before,
                             const char *after);

void dictionary_panel_hide(void);

/* Reload the page with bubblegum or brutalist, and light or dark. */
void dictionary_panel_restyle(void);

#ifdef __cplusplus
}
#endif

#endif
