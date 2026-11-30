#include "Settings.h"

#include <cwctype>

namespace ttime_settings {
namespace {

wchar_t g_rootOverride[128] = {};

const wchar_t *ActiveRoot() {
    return g_rootOverride[0] ? g_rootOverride : kRoot;
}

DWORD ReadDwordRaw(const wchar_t *name, bool *found) {
    DWORD v = 0, size = sizeof(v);
    LONG err =
        RegGetValueW(HKEY_CURRENT_USER, ActiveRoot(), name, RRF_RT_REG_DWORD, nullptr, &v, &size);
    if (found) *found = (err == ERROR_SUCCESS);
    return err == ERROR_SUCCESS ? v : 0;
}

}  // namespace

void SetRootForTesting(const wchar_t *relativeToHkcu) {
    if (!relativeToHkcu || !*relativeToHkcu) {
        g_rootOverride[0] = 0;
        return;
    }
    wcsncpy_s(g_rootOverride, relativeToHkcu, _TRUNCATE);
}

const wchar_t *Root() { return ActiveRoot(); }

DWORD GetDword(const wchar_t *name, DWORD defaultValue) {
    bool found = false;
    DWORD v = ReadDwordRaw(name, &found);
    return found ? v : defaultValue;
}

void SetDword(const wchar_t *name, DWORD value) {
    RegSetKeyValueW(HKEY_CURRENT_USER, ActiveRoot(), name, REG_DWORD, &value, sizeof(value));
}

std::wstring GetString(const wchar_t *name, const wchar_t *defaultValue) {
    wchar_t buf[256] = {};
    DWORD size = sizeof(buf);
    LONG err =
        RegGetValueW(HKEY_CURRENT_USER, ActiveRoot(), name, RRF_RT_REG_SZ, nullptr, buf, &size);
    if (err != ERROR_SUCCESS || buf[0] == 0) return defaultValue ? defaultValue : L"";
    return buf;
}

void SetString(const wchar_t *name, const wchar_t *value) {
    const wchar_t *v = value ? value : L"";
    RegSetKeyValueW(HKEY_CURRENT_USER, ActiveRoot(), name, REG_SZ, v,
                    static_cast<DWORD>((wcslen(v) + 1) * sizeof(wchar_t)));
}

int GetTri(const wchar_t *name) {
    bool found = false;
    DWORD v = ReadDwordRaw(name, &found);
    if (!found) return -1;
    return v == 1 ? 0 : v == 2 ? 1 : -1;
}

void SetTri(const wchar_t *name, int value) {
    DWORD v = value < 0 ? 0 : static_cast<DWORD>(value + 1);
    SetDword(name, v);
}

bool GetBool(const wchar_t *name, bool defaultValue) {
    bool found = false;
    DWORD v = ReadDwordRaw(name, &found);
    if (!found) return defaultValue;
    return v != 0;
}

void SetBool(const wchar_t *name, bool value) { SetDword(name, value ? 1u : 0u); }

bool StartLatin() { return GetTri(kStartMode) == 1; }
bool OutputPrecomposed() { return GetBool(kOutputPrecomposed, false); }
bool SanskritSuggestions() { return GetBool(kSanskritSuggestions, true); }
bool AccentPalette() { return GetBool(kAccentPalette, true); }
bool ShowToolbar() { return GetBool(kShowToolbar, true); }
bool DictionaryWebsite() { return GetBool(kDictionaryWebsite, false); }
bool DebugKeys() { return GetBool(kDebugKeys, false); }
bool UpdateInBackground() { return GetBool(kUpdateInBackground, true); }
bool UpdateAutoCheck() { return GetBool(kUpdateAutoCheck, true); }
bool UpdatePrereleases() { return GetBool(kUpdatePrereleases, false); }

std::wstring Style() {
    std::wstring s = GetString(kStyle, kStyleBubblegum);
    if (s != kStyleBrutal && s != kStyleGreenTea && s != kStyleVessel) s = kStyleBubblegum;
    return s;
}

std::wstring LatinLayout() {
    std::wstring s = GetString(kLatinLayout, kLatinLayoutAuto);
    if (s.empty()) s = kLatinLayoutAuto;
    return s;
}

void SetStartLatin(bool latin) { SetTri(kStartMode, latin ? 1 : 0); }
void SetOutputPrecomposed(bool on) { SetBool(kOutputPrecomposed, on); }
void SetSanskritSuggestions(bool on) { SetBool(kSanskritSuggestions, on); }
void SetAccentPalette(bool on) { SetBool(kAccentPalette, on); }
void SetShowToolbar(bool on) { SetBool(kShowToolbar, on); }
void SetDictionaryWebsite(bool on) { SetBool(kDictionaryWebsite, on); }
void SetDebugKeys(bool on) { SetBool(kDebugKeys, on); }
void SetUpdateInBackground(bool on) { SetBool(kUpdateInBackground, on); }
void SetUpdateAutoCheck(bool on) { SetBool(kUpdateAutoCheck, on); }
void SetUpdatePrereleases(bool on) { SetBool(kUpdatePrereleases, on); }
void SetStyle(const wchar_t *style) {
    SetString(kStyle,
              style && _wcsicmp(style, kStyleBrutal) == 0
                  ? kStyleBrutal
                  : (style && _wcsicmp(style, kStyleGreenTea) == 0
                         ? kStyleGreenTea
                         : (style && _wcsicmp(style, kStyleVessel) == 0 ? kStyleVessel
                                                                        : kStyleBubblegum)));
}
void SetLatinLayout(const wchar_t *klidOrAuto) {
    if (!klidOrAuto || !*klidOrAuto || _wcsicmp(klidOrAuto, kLatinLayoutAuto) == 0) {
        SetString(kLatinLayout, kLatinLayoutAuto);
        return;
    }
    SetString(kLatinLayout, klidOrAuto);
}

namespace {

const NamedSetting kSettings[] = {
    {kStartMode, NamedSetting::Kind::Tri},
    {kOutputPrecomposed, NamedSetting::Kind::Bool},
    {kSanskritSuggestions, NamedSetting::Kind::Bool},
    {kAccentPalette, NamedSetting::Kind::Bool},
    {kStyle, NamedSetting::Kind::String},
    {kShowToolbar, NamedSetting::Kind::Bool},
    {kDebugKeys, NamedSetting::Kind::Bool},
    {kUpdateInBackground, NamedSetting::Kind::Bool},
    {kUpdateAutoCheck, NamedSetting::Kind::Bool},
    {kUpdatePrereleases, NamedSetting::Kind::Bool},
    {kLatinLayout, NamedSetting::Kind::String},
    {kScheme, NamedSetting::Kind::String},
    {kDictionaryWebsite, NamedSetting::Kind::Bool},
};

bool ParseBool(const wchar_t *value, bool *out) {
    if (!value) return false;
    if (_wcsicmp(value, L"1") == 0 || _wcsicmp(value, L"true") == 0 ||
        _wcsicmp(value, L"yes") == 0 || _wcsicmp(value, L"on") == 0) {
        *out = true;
        return true;
    }
    if (_wcsicmp(value, L"0") == 0 || _wcsicmp(value, L"false") == 0 ||
        _wcsicmp(value, L"no") == 0 || _wcsicmp(value, L"off") == 0) {
        *out = false;
        return true;
    }
    return false;
}

bool IsHex8(const wchar_t *s) {
    if (!s || wcslen(s) != 8) return false;
    for (int i = 0; i < 8; i++) {
        if (!iswxdigit(s[i])) return false;
    }
    return true;
}

}  // namespace

const NamedSetting *FindSetting(const wchar_t *name) {
    if (!name) return nullptr;
    for (const auto &s : kSettings) {
        if (_wcsicmp(s.name, name) == 0) return &s;
    }
    return nullptr;
}

std::vector<const NamedSetting *> AllSettings() {
    std::vector<const NamedSetting *> out;
    out.reserve(sizeof(kSettings) / sizeof(kSettings[0]));
    for (const auto &s : kSettings) out.push_back(&s);
    return out;
}

bool GetSettingText(const wchar_t *name, std::wstring *out) {
    const NamedSetting *s = FindSetting(name);
    if (!s || !out) return false;
    switch (s->kind) {
    case NamedSetting::Kind::Bool: {
        bool def = true;
        if (_wcsicmp(name, kOutputPrecomposed) == 0 || _wcsicmp(name, kDebugKeys) == 0 ||
            _wcsicmp(name, kUpdatePrereleases) == 0) {
            def = false;
        }
        *out = GetBool(name, def) ? L"1" : L"0";
        return true;
    }
    case NamedSetting::Kind::Tri: {
        int t = GetTri(name);
        if (t < 0)
            *out = L"0";
        else
            *out = t == 1 ? L"2" : L"1";
        return true;
    }
    case NamedSetting::Kind::String:
        if (_wcsicmp(name, kStyle) == 0)
            *out = Style();
        else if (_wcsicmp(name, kLatinLayout) == 0)
            *out = LatinLayout();
        else
            *out = GetString(name, L"");
        return true;
    }
    return false;
}

bool SetSettingText(const wchar_t *name, const wchar_t *value) {
    const NamedSetting *s = FindSetting(name);
    if (!s || !value) return false;
    switch (s->kind) {
    case NamedSetting::Kind::Bool: {
        bool on = false;
        if (!ParseBool(value, &on)) return false;
        SetBool(name, on);
        return true;
    }
    case NamedSetting::Kind::Tri: {
        // Accept 0/none, 1/tibetan, 2/latin, or the words.
        if (_wcsicmp(value, L"0") == 0 || _wcsicmp(value, L"none") == 0) {
            SetTri(name, -1);
            return true;
        }
        if (_wcsicmp(value, L"1") == 0 || _wcsicmp(value, L"tibetan") == 0) {
            SetTri(name, 0);
            return true;
        }
        if (_wcsicmp(value, L"2") == 0 || _wcsicmp(value, L"latin") == 0) {
            SetTri(name, 1);
            return true;
        }
        return false;
    }
    case NamedSetting::Kind::String:
        if (_wcsicmp(name, kStyle) == 0) {
            if (_wcsicmp(value, kStyleBubblegum) != 0 && _wcsicmp(value, kStyleBrutal) != 0 &&
                _wcsicmp(value, kStyleGreenTea) != 0 && _wcsicmp(value, kStyleVessel) != 0)
                return false;
            SetStyle(value);
            return true;
        }
        if (_wcsicmp(name, kLatinLayout) == 0) {
            if (_wcsicmp(value, kLatinLayoutAuto) != 0 && !IsHex8(value)) return false;
            SetLatinLayout(value);
            return true;
        }
        if (_wcsicmp(name, kScheme) == 0) {
            if (_wcsicmp(value, L"ewts") != 0 && _wcsicmp(value, L"qwerty") != 0 &&
                _wcsicmp(value, L"tibetan-qwerty") != 0 && _wcsicmp(value, L"otani") != 0 &&
                _wcsicmp(value, L"tibetan-otani") != 0 && _wcsicmp(value, L"dzongkha") != 0 &&
                _wcsicmp(value, L"prc") != 0 && _wcsicmp(value, L"tibetan-prc") != 0 &&
                _wcsicmp(value, L"prc-ascii") != 0 && _wcsicmp(value, L"tibetan-prc-ascii") != 0)
                return false;
            SetString(kScheme, value);
            return true;
        }
        SetString(name, value);
        return true;
    }
    return false;
}

}  // namespace ttime_settings
