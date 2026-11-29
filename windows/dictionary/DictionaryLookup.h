#pragma once

// The native dictionary view's lookups, in the dictionary host (TTime.exe). Which word
// to look up, the requests and reading the entry are ttime-core's
// (ttime_dictionary_* / ttime_dictionary_compose_json); this file sends the two HTTPS
// requests on a worker thread and hands the page (dictionary.html) a message to draw.
// Steinert API bodies are cached in memory while the host runs; personal entries come
// from the SQLite lexicon opened by the host.

#include <windows.h>

#include <string>

namespace ttime_dictionary {

// The text to look up from, as UTF-8 (any part may be empty).
struct LookupContext {
    std::string selection;
    std::string before;
    std::string after;
};

// From the page's search field: Wylie, or Tibetan pasted or typed with T-Time.
LookupContext ContextForSearch(const std::wstring &text);
// From a Tibetan link in an entry (its Wylie).
LookupContext ContextForWylie(const std::string &wylie);

// Looks up on a worker thread, then posts `doneMsg` to `notify` with wParam =
// `generation` and lParam = a new std::string (UTF-8 JSON, the page's message;
// the receiver deletes it). A lookup with nothing to look up posts {"type":"empty"}.
void StartLookup(HWND notify, UINT doneMsg, WPARAM generation, const LookupContext &context);

// The website search page for a Tibetan term, or the site itself for "".
std::wstring SiteUrl(const std::string &termUtf8);

std::string WideToUtf8(const std::wstring &w);
std::wstring Utf8ToWide(const std::string &s);

// Rebuild the page message for the current headword after a personal-lexicon edit
// (uses the cached Steinert body when present).
std::string Recompose(const std::string &key, const std::string &term);

}  // namespace ttime_dictionary
