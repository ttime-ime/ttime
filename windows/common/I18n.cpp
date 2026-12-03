#include "I18n.h"

#include "Settings.h"

#include "ttime.h"

#include <windows.h>

#include <cwchar>
#include <mutex>
#include <unordered_map>

namespace ttime_i18n {
namespace {

std::mutex g_lock;
std::unordered_map<std::string, std::wstring> g_cache;  // nodes never move: references stay valid
bool g_languageChosen = false;

std::wstring Widen(const char *utf8) {
    if (!utf8 || !*utf8) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out.data(), n);
    out.resize(static_cast<size_t>(n) - 1);  // drop the terminator
    return out;
}

std::string Narrow(const wchar_t *wide) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), n, nullptr, nullptr);
    out.resize(static_cast<size_t>(n) - 1);
    return out;
}

void ChooseLanguage() {
    if (g_languageChosen) return;
    g_languageChosen = true;
    // A language chosen in Settings wins over the Windows display language.
    const std::string preferred = Narrow(ttime_settings::Language().c_str());
    if (!preferred.empty() && preferred != "system" && ttime_i18n_set_language(preferred.c_str())) {
        return;
    }
    // The display languages in the user's order, not the locale used to format dates and
    // numbers. The first one T-Time has wins; with none, the interface stays English.
    ULONG count = 0, size = 0;
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) || size == 0) {
        return;
    }
    std::wstring list(size, L'\0');  // "fr-FR\0en-US\0\0"
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, list.data(), &size)) return;
    for (const wchar_t *name = list.c_str(); *name; name += wcslen(name) + 1) {
        if (ttime_i18n_set_language(Narrow(name).c_str())) return;
    }
}

}  // namespace

const std::wstring &Tr(const char *key) {
    std::lock_guard<std::mutex> guard(g_lock);
    ChooseLanguage();
    auto hit = g_cache.find(key);
    if (hit != g_cache.end()) return hit->second;
    char *text = ttime_i18n_get(key);
    std::wstring wide = Widen(text ? text : key);
    if (text) ttime_string_free(text);
    return g_cache.emplace(key, std::move(wide)).first->second;
}

std::wstring LanguageName(const char *tag) { return Widen(ttime_i18n_language_name(tag)); }

std::wstring Trf(const char *key,
                 std::initializer_list<std::pair<const char *, std::wstring>> args) {
    std::wstring out = Tr(key);
    for (const auto &arg : args) {
        const std::wstring needle = L"{" + Widen(arg.first) + L"}";
        size_t at = 0;
        while ((at = out.find(needle, at)) != std::wstring::npos) {
            out.replace(at, needle.size(), arg.second);
            at += arg.second.size();
        }
    }
    return out;
}

}  // namespace ttime_i18n
