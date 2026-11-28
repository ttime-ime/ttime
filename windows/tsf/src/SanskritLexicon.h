#pragma once

#include "ttime.h"

// Process-wide Sanskrit word list (iast-lexicon.tsv). Parsed once off the UI
// thread; composers may share the pointer. Do not free until the DLL unloads.
namespace SanskritLexicon {

// Starts a background load if needed. Safe to call often.
void EnsureLoading();

// The parsed list when ready, else null. Does not check the Settings toggle.
const ttime_lexicon *Get();

// Path used (empty if not found yet). For diagnostics.
const wchar_t *PathUsed();

}  // namespace SanskritLexicon
