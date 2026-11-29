/* The Dictionary panel (GTK4, hosted in the engine): entries from Christian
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

/* Opens on the word in this text (UTF-8, any may be NULL), or closes if open. */
void dictionary_panel_toggle(const char *selection, const char *before, const char *after);

void dictionary_panel_hide(void);

/* Keys while the panel is open (the document keeps focus): letters go to the search
 * line, Return looks it up, Escape closes. TRUE when taken. */
gboolean dictionary_panel_handle_key(guint keyval, guint modifiers);

#ifdef __cplusplus
}
#endif

#endif
