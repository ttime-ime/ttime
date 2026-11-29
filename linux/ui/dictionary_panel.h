/* The Dictionary tab of the navigator window (GTK4, hosted in the engine): entries from Christian
 * Steinert's Tibetan-English dictionary for the word at the caret. Which word, the
 * requests and reading the answer are ttime-core's (ttime_dictionary_*); this file
 * sends the requests with libsoup and draws the entry. Entries are kept in memory
 * only while the engine runs. */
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

#ifdef __cplusplus
}
#endif

#endif
