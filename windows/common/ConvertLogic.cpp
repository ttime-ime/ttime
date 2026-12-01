#include "ConvertLogic.h"

#include "ttime.h"

#include <windows.h>

#include <string>
#include <vector>

namespace ttime_convert_logic {
namespace {

std::string WideToUtf8(const std::wstring &wide) {
    if (wide.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0,
                                nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), out.data(), n,
                        nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const char *utf8) {
    if (!utf8 || !utf8[0]) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring out(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out.data(), n);
    return out;
}

}  // namespace

bool ContainsTibetan(const std::wstring &text) {
    const std::string utf8 = WideToUtf8(text);
    return ttime_contains_tibetan_script(utf8.c_str());
}

Result Convert(const std::wstring &input, Direction direction, bool precomposed) {
    Result r;
    const std::string utf8 = WideToUtf8(input);
    int used = static_cast<int>(Direction::ToTibetan);
    char *out =
        ttime_convert_directed(utf8.c_str(), precomposed, static_cast<int>(direction), &used);
    r.text = Utf8ToWide(out);
    if (out) ttime_string_free(out);
    if (used == static_cast<int>(Direction::ToWylie)) {
        r.used = Direction::ToWylie;
    } else {
        r.used = Direction::ToTibetan;
    }
    return r;
}

}  // namespace ttime_convert_logic
