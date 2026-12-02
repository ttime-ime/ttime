#include "Settings.h"

#include "ttime.h"

#include <cstring>
#include <cwctype>

namespace ttime_settings {
namespace {

wchar_t g_rootOverride[128] = {};

const wchar_t *ActiveRoot() { return g_rootOverride[0] ? g_rootOverride : kRoot; }

DWORD ReadDwordRaw(const wchar_t *name, bool *found) {
    DWORD v = 0, size = sizeof(v);
    LONG err =
        RegGetValueW(HKEY_CURRENT_USER, ActiveRoot(), name, RRF_RT_REG_DWORD, nullptr, &v, &size);
    if (found) *found = (err == ERROR_SUCCESS);
    return err == ERROR_SUCCESS ? v : 0;
}

bool CoreDefaultTrue(const char *id, bool fallback) {
    const char *d = ttime_settings_default(id);
    if (!d) return fallback;
    return std::strcmp(d, "true") == 0;
}

std::wstring WidenAscii(const char *s) {
    std::wstring out;
    if (!s) return out;
    for (; *s; ++s) out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*s)));
    return out;
}

bool Canon(const char *id, const wchar_t *value, char *buf, int n) {
    if (!id || !value || !buf || n < 2) return false;
    char utf[64];
    int i = 0;
    for (; value[i] && i < 63; ++i) {
        if (value[i] > 127) return false;
        utf[i] = static_cast<char>(value[i]);
    }
    if (value[i]) return false;
    utf[i] = 0;
    return ttime_settings_canonical(id, utf, buf, n) == 1;
}

const char *SharedBoolId(const wchar_t *name) {
    if (!name) return nullptr;
    if (_wcsicmp(name, kOutputPrecomposed) == 0) return "precomposed";
    if (_wcsicmp(name, kSanskritSuggestions) == 0) return "sanskrit";
    if (_wcsicmp(name, kAccentPalette) == 0) return "accents";
    if (_wcsicmp(name, kShowToolbar) == 0) return "show_toolbar";
    if (_wcsicmp(name, kDebugKeys) == 0) return "debug_keys";
    return nullptr;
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
bool OutputPrecomposed() {
    return GetBool(kOutputPrecomposed, CoreDefaultTrue("precomposed", false));
}
bool SanskritSuggestions() {
    return GetBool(kSanskritSuggestions, CoreDefaultTrue("sanskrit", true));
}
bool AccentPalette() { return GetBool(kAccentPalette, CoreDefaultTrue("accents", true)); }
bool ShowToolbar() { return GetBool(kShowToolbar, CoreDefaultTrue("show_toolbar", true)); }
bool DictionaryWebsite() { return GetBool(kDictionaryWebsite, false); }
bool DebugKeys() { return GetBool(kDebugKeys, CoreDefaultTrue("debug_keys", false)); }
bool UpdateInBackground() { return GetBool(kUpdateInBackground, true); }
bool UpdateAutoCheck() { return GetBool(kUpdateAutoCheck, true); }
bool UpdatePrereleases() { return GetBool(kUpdatePrereleases, false); }

std::wstring Style() {
    const char *d = ttime_settings_default("style");
    std::wstring fallback = WidenAscii(d ? d : "bubblegum");
    std::wstring s = GetString(kStyle, fallback.c_str());
    char buf[32];
    if (Canon("style", s.c_str(), buf, sizeof buf)) return WidenAscii(buf);
    return fallback;
}

bool IsBrutalFamily() {
    const std::wstring s = Style();
    return s == kStyleBrutal || s == kStyleKillme;
}

int SchemeId() {
    std::wstring s = GetString(kScheme, L"");
    char buf[32];
    if (s.empty()) {
        const char *d = ttime_settings_default("scheme");
        const int i = d ? ttime_settings_index("scheme", d) : 0;
        return i < 0 ? 0 : i;
    }
    if (!Canon("scheme", s.c_str(), buf, sizeof buf)) return 0;
    const int i = ttime_settings_index("scheme", buf);
    return i < 0 ? 0 : i;
}

std::wstring Language() {
    const std::wstring s = GetString(kLanguage, L"");
    char buf[32];
    if (s.empty() || !Canon("language", s.c_str(), buf, sizeof buf)) return L"system";
    return WidenAscii(buf);
}

int LanguageId() {
    const std::wstring w = Language();
    const std::string name(w.begin(), w.end());  // ASCII tag
    const int i = ttime_settings_index("language", name.c_str());
    return i < 0 ? 0 : i;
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
    char buf[32];
    if (style && Canon("style", style, buf, sizeof buf)) {
        SetString(kStyle, WidenAscii(buf).c_str());
        return;
    }
    const char *d = ttime_settings_default("style");
    SetString(kStyle, WidenAscii(d ? d : "bubblegum").c_str());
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
    {kLanguage, NamedSetting::Kind::String},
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
        if (const char *id = SharedBoolId(name))
            def = CoreDefaultTrue(id, def);
        else if (_wcsicmp(name, kUpdatePrereleases) == 0 || _wcsicmp(name, kDictionaryWebsite) == 0)
            def = false;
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
        else if (_wcsicmp(name, kLanguage) == 0)
            *out = Language();
        else if (_wcsicmp(name, kScheme) == 0) {
            const char *d = ttime_settings_default("scheme");
            std::wstring s = GetString(name, L"");
            char buf[32];
            if (s.empty())
                *out = WidenAscii(d ? d : "ewts");
            else if (Canon("scheme", s.c_str(), buf, sizeof buf))
                *out = WidenAscii(buf);
            else
                *out = s;
        } else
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
        if (const char *id = SharedBoolId(name)) {
            char buf[16];
            if (!Canon(id, value, buf, sizeof buf)) return false;
            SetBool(name, std::strcmp(buf, "true") == 0);
            return true;
        }
        if (!ParseBool(value, &on)) return false;
        SetBool(name, on);
        return true;
    }
    case NamedSetting::Kind::Tri: {
        char buf[16];
        if (Canon("start", value, buf, sizeof buf)) {
            SetTri(name, std::strcmp(buf, "latin") == 0 ? 1 : 0);
            return true;
        }
        // Accept 0/none, 1/tibetan, 2/latin. The digits are Windows's own
        // encoding; the shared schema only names the words.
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
            char buf[32];
            if (!Canon("style", value, buf, sizeof buf)) return false;
            SetString(kStyle, WidenAscii(buf).c_str());
            return true;
        }
        if (_wcsicmp(name, kLatinLayout) == 0) {
            if (_wcsicmp(value, kLatinLayoutAuto) != 0 && !IsHex8(value)) return false;
            SetLatinLayout(value);
            return true;
        }
        if (_wcsicmp(name, kLanguage) == 0) {
            char buf[32];
            if (!Canon("language", value, buf, sizeof buf)) return false;
            SetString(kLanguage, WidenAscii(buf).c_str());
            return true;
        }
        if (_wcsicmp(name, kScheme) == 0) {
            char buf[32];
            if (!Canon("scheme", value, buf, sizeof buf)) return false;
            SetString(kScheme, WidenAscii(buf).c_str());
            return true;
        }
        SetString(name, value);
        return true;
    }
    return false;
}

}  // namespace ttime_settings
