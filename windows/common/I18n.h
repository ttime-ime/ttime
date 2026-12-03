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
// the language chosen in Settings (the Language value), else the first of the user's Windows
// display languages that has a catalogue, picked the first time any function here is called.
const std::wstring &Tr(const char *key);

// Like Tr, with each {name} in the text replaced by its value.
std::wstring Trf(const char *key,
                 std::initializer_list<std::pair<const char *, std::wstring>> args);

// The name of a listed language written in that language ("Français" for "fr"), as UTF-16.
// Empty when the tag is not listed. For the Settings language list.
std::wstring LanguageName(const char *tag);

}  // namespace ttime_i18n

// Shorthand for the usual case: a key straight into a wide-string parameter.
#define TT(key) (::ttime_i18n::Tr(key).c_str())
