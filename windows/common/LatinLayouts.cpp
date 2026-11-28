#include "LatinLayouts.h"

#include "DebugLog.h"
#include "Settings.h"

#include <cwctype>
#include <map>
#include <mutex>

namespace ttime_settings {
namespace {

bool ParseLayoutTip(const wchar_t *name, LANGID *langOut, wchar_t klidOut[KL_NAMELENGTH]) {
    if (!name) return false;
    size_t n = wcslen(name);
    if (n != 4 + 1 + 8) return false;
    if (name[4] != L':') return false;
    for (int i = 0; i < 4; i++) {
        if (!iswxdigit(name[i])) return false;
    }
    for (int i = 0; i < 8; i++) {
        if (!iswxdigit(name[5 + i])) return false;
    }
    unsigned lang = 0;
    for (int i = 0; i < 4; i++) {
        lang <<= 4;
        wchar_t c = name[i];
        lang += (c >= L'A' ? (c & 0xF) + 9 : c - L'0');
    }
    *langOut = static_cast<LANGID>(lang);
    for (int i = 0; i < 8; i++) klidOut[i] = name[5 + i];
    klidOut[8] = 0;
    return true;
}

std::wstring LayoutDisplayName(const wchar_t *klid) {
    // Layout Text under HKLM\SYSTEM\CurrentControlSet\Control\Keyboard Layouts\<klid>
    std::wstring path = L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\";
    path += klid;
    wchar_t name[256] = {};
    DWORD size = sizeof(name);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), L"Layout Text", RRF_RT_REG_SZ, nullptr, name,
                     &size) == ERROR_SUCCESS &&
        name[0]) {
        return name;
    }
    return klid;
}

// LoadKeyboardLayoutW at most once per layout per process. Focus changes ask for the
// layout often, and each load can add the layout to the session's input list.
HKL LoadLayoutOnce(const std::wstring &klid) {
    static std::mutex mu;
    static std::map<std::wstring, HKL> loaded;
    std::lock_guard<std::mutex> lock(mu);
    auto it = loaded.find(klid);
    if (it != loaded.end()) return it->second;
    HKL hkl = LoadKeyboardLayoutW(klid.c_str(), KLF_NOTELLSHELL);
    loaded[klid] = hkl;  // a failure is remembered too
    return hkl;
}

}  // namespace

std::vector<LatinLayoutInfo> EnumerateLatinLayouts() {
    std::vector<LatinLayoutInfo> out;
    HKEY profile = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", 0, KEY_READ,
                      &profile) != ERROR_SUCCESS) {
        return out;
    }

    wchar_t langs[512] = {};
    DWORD langsBytes = sizeof(langs);
    if (RegGetValueW(profile, nullptr, L"Languages", RRF_RT_REG_MULTI_SZ, nullptr, langs,
                     &langsBytes) != ERROR_SUCCESS) {
        RegCloseKey(profile);
        return out;
    }

    for (const wchar_t *lang = langs; *lang; lang += wcslen(lang) + 1) {
        HKEY langKey = nullptr;
        if (RegOpenKeyExW(profile, lang, 0, KEY_READ, &langKey) != ERROR_SUCCESS) continue;

        DWORD index = 0;
        wchar_t valueName[256];
        DWORD valueNameLen;
        while (true) {
            valueNameLen = 256;
            if (RegEnumValueW(langKey, index++, valueName, &valueNameLen, nullptr, nullptr, nullptr,
                              nullptr) != ERROR_SUCCESS) {
                break;
            }
            LANGID tipLang = 0;
            wchar_t klid[KL_NAMELENGTH] = {};
            if (!ParseLayoutTip(valueName, &tipLang, klid)) continue;
            if (PRIMARYLANGID(tipLang) == LANG_TIBETAN) continue;
            if (_wcsicmp(klid, L"00000451") == 0 || _wcsicmp(klid, L"00010451") == 0) continue;

            bool seen = false;
            for (const auto &e : out) {
                if (_wcsicmp(e.klid.c_str(), klid) == 0) {
                    seen = true;
                    break;
                }
            }
            if (seen) continue;

            LatinLayoutInfo info;
            info.klid = klid;
            info.tip = valueName;
            info.label = LayoutDisplayName(klid);
            out.push_back(std::move(info));
        }
        RegCloseKey(langKey);
    }
    RegCloseKey(profile);
    return out;
}

HKL ResolveLatinHkl() {
    std::wstring chosen = LatinLayout();
    if (!chosen.empty() && _wcsicmp(chosen.c_str(), kLatinLayoutAuto) != 0) {
        HKL hkl = LoadLayoutOnce(chosen);
        if (hkl) {
            DebugLog((L"ResolveLatinHkl explicit " + chosen).c_str());
            return hkl;
        }
        DebugLog((L"ResolveLatinHkl LoadKeyboardLayout failed for " + chosen).c_str());
    }
    // Language-list tips (User Profile), in Languages order — not Preload, which often
    // still lists a leftover QWERTY KLID after the user switched to Dvorak/Colemak.
    auto list = EnumerateLatinLayouts();
    for (const auto &e : list) {
        HKL hkl = LoadLayoutOnce(e.klid);
        if (hkl) {
            DebugLog((L"ResolveLatinHkl auto " + e.klid + L" (" + e.label + L")").c_str());
            return hkl;
        }
    }
    DebugLog(L"ResolveLatinHkl fallback thread layout");
    return GetKeyboardLayout(0);
}

}  // namespace ttime_settings
