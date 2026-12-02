#pragma once

// Interface text for the Windows programs, read from the shared catalogue in ttime-core
// (crates/ttime-core/data/i18n/en.po) through the C ABI. No sentence belongs in a C++
// file: ask for it by key. See docs/reference/localisation.md.
//
// Only programs that link ttime-ffi can use this (TTime.exe and the text service do).

#include <initializer_list>
#include <string>
#include <utility>

namespace ttime_i18n {

// The text for a key as UTF-16, in the current language (English until a translation is
// added). The reference stays valid for the life of the process, so .c_str() can go
// straight into a window call. An unknown key returns the key itself. The language is
// the user's Windows display locale, chosen the first time any function here is called.
const std::wstring &Tr(const char *key);

// Like Tr, with each {name} in the text replaced by its value.
std::wstring Trf(const char *key,
                 std::initializer_list<std::pair<const char *, std::wstring>> args);

}  // namespace ttime_i18n

// Shorthand for the usual case: a key straight into a wide-string parameter.
#define TT(key) (::ttime_i18n::Tr(key).c_str())
