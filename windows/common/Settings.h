#pragma once

#include <windows.h>

#include <string>
#include <vector>

// HKCU\Software\T-Time — shared by TTimeTSF.dll and TTime.exe.
// ModeLock / LastMode are runtime state (not Settings controls); StartMode uses the
// same 0/1/2 encoding: 0 absent/none, 1 Tibetan, 2 Latin.
namespace ttime_settings {

constexpr wchar_t kRoot[] = L"Software\\T-Time";

// Tests may redirect registry reads/writes away from the real HKCU\Software\T-Time.
// Pass null or empty to restore the production root. The test key is not deleted here.
void SetRootForTesting(const wchar_t *relativeToHkcu);
const wchar_t *Root();

constexpr wchar_t kModeLock[] = L"ModeLock";
constexpr wchar_t kLastMode[] = L"LastMode";
constexpr wchar_t kStartMode[] = L"StartMode";
constexpr wchar_t kOutputPrecomposed[] = L"OutputPrecomposed";
constexpr wchar_t kSanskritSuggestions[] = L"SanskritSuggestions";
constexpr wchar_t kAccentPalette[] = L"AccentPalette";
constexpr wchar_t kStyle[] = L"Style";
constexpr wchar_t kShowToolbar[] = L"ShowToolbar";
constexpr wchar_t kDebugKeys[] = L"DebugKeys";
constexpr wchar_t kUpdateInBackground[] = L"UpdateInBackground";
constexpr wchar_t kUpdateAutoCheck[] = L"UpdateAutoCheck";
constexpr wchar_t kUpdatePrereleases[] = L"UpdatePrereleases";
constexpr wchar_t kLatinLayout[] = L"LatinLayout";
constexpr wchar_t kScheme[] = L"Scheme";
constexpr wchar_t kLanguage[] = L"Language";
constexpr wchar_t kDictionaryWebsite[] = L"DictionaryWebsite";

constexpr wchar_t kStyleBubblegum[] = L"bubblegum";
constexpr wchar_t kStyleBrutal[] = L"brutal";
constexpr wchar_t kStyleGreenTea[] = L"greentea";
constexpr wchar_t kStyleVessel[] = L"vessel";
constexpr wchar_t kStyleKillme[] = L"killme";
constexpr wchar_t kLatinLayoutAuto[] = L"auto";

// DWORD helpers. Missing values return `defaultValue`.
DWORD GetDword(const wchar_t *name, DWORD defaultValue);
void SetDword(const wchar_t *name, DWORD value);

// String helpers. Missing values return `defaultValue`.
std::wstring GetString(const wchar_t *name, const wchar_t *defaultValue);
void SetString(const wchar_t *name, const wchar_t *value);

// Tri-state as used by ModeLock / LastMode / StartMode: -1 none, 0 Tibetan, 1 Latin.
// Stored as DWORD 0 / 1 / 2 (0 and absent both read as none).
int GetTri(const wchar_t *name);
void SetTri(const wchar_t *name, int value);

bool GetBool(const wchar_t *name, bool defaultValue);
void SetBool(const wchar_t *name, bool value);

// Convenience getters with macOS-matching defaults.
bool StartLatin();           // StartMode == Latin
bool OutputPrecomposed();    // default false
bool SanskritSuggestions();  // default true
bool AccentPalette();        // default true
bool ShowToolbar();          // default true
bool DebugKeys();            // default false
bool UpdateInBackground();   // default true
bool UpdateAutoCheck();      // default true
bool UpdatePrereleases();    // default false
// The Dictionary tab shows the website instead of drawing entries from its API.
bool DictionaryWebsite();  // default false
std::wstring Style();      // "bubblegum", "brutal", "greentea", "vessel" or "killme"
// Brutalist, or killme, which looks the same and differs only in its logo and pictures.
bool IsBrutalFamily();
// 0 EWTS … 5 PRC with ASCII digits. Unknown or missing text is EWTS.
int SchemeId();
// "system" (follow the Windows display language) or the tag of a shipped translation ("fr").
// Applies the next time a T-Time program starts.
std::wstring Language();
// Position in the shared schema's list: 0 is "system", then one per language.
int LanguageId();
// Empty or "auto" means pick from the language list; otherwise an 8-digit KLID.
std::wstring LatinLayout();

void SetStartLatin(bool latin);
void SetOutputPrecomposed(bool on);
void SetSanskritSuggestions(bool on);
void SetAccentPalette(bool on);
void SetShowToolbar(bool on);
void SetDebugKeys(bool on);
void SetUpdateInBackground(bool on);
void SetUpdateAutoCheck(bool on);
void SetUpdatePrereleases(bool on);
void SetDictionaryWebsite(bool on);
void SetStyle(const wchar_t *style);
void SetLatinLayout(const wchar_t *klidOrAuto);

// CLI: known setting names (registry value names).
struct NamedSetting {
    const wchar_t *name;
    enum class Kind { Bool, Tri, String } kind;
};
const NamedSetting *FindSetting(const wchar_t *name);
std::vector<const NamedSetting *> AllSettings();

// --get / --set helpers. Returns false on unknown name or bad value.
bool GetSettingText(const wchar_t *name, std::wstring *out);
bool SetSettingText(const wchar_t *name, const wchar_t *value);

}  // namespace ttime_settings
