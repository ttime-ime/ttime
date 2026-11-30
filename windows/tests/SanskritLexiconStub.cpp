// Stub for the shell test executable: ComposerHost calls EnsureLoading on
// activate, but the tests never need the 30 MB word list or a background
// loader thread (which would FreeLibrary the test process module).

#include "SanskritLexicon.h"

namespace SanskritLexicon {

void EnsureLoading() {}

const ttime_lexicon *Get() { return nullptr; }

const wchar_t *PathUsed() { return L""; }

}  // namespace SanskritLexicon
