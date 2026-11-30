/* Process-wide Sanskrit (IAST) lexicon for Linux. Parsed once in a background
 * thread; composers share the pointer. */
#ifndef TTIME_LEXICON_HOST_H
#define TTIME_LEXICON_HOST_H

#include "ttime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Start a background load if needed. Safe to call often. */
void lexicon_host_ensure_loading(void);

/* Parsed list when ready, else NULL. Does not check the Preferences toggle. */
const ttime_lexicon *lexicon_host_get(void);

#ifdef __cplusplus
}
#endif

#endif
