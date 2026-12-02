// Windows TSF shell tests (issue #5): key mapping, Shift side, settings, mode
// lock via ComposerHost, and JSON. Built by windows/CMakeLists.txt and run by
// scripts/build-windows-tsf.ps1. Does not touch HKCU\Software\T-Time.

#include "ComposerHost.h"
#include "ConvertLogic.h"
#include "Json.h"
#include "KeyMap.h"
#include "Settings.h"
#include "ttime.h"

#include <cstdio>
#include <cstring>
#include <string>

using ttime_json::Parse;
using ttime_json::Value;

// windows.h defines no VK_ names for the letter keys; their codes are the capitals.
constexpr WPARAM VK_E = 'E';
constexpr WPARAM VK_F = 'F';
constexpr WPARAM VK_Q = 'Q';
constexpr WPARAM VK_S = 'S';

static int failures = 0;

static void Check(bool ok, const char *label) {
    if (!ok) {
        failures++;
        std::fprintf(stderr, "FAIL %s\n", label);
    }
}

static LPARAM Sc(UINT sc) { return static_cast<LPARAM>(sc) << 16; }

static void ClearState(BYTE state[256]) { std::memset(state, 0, 256); }

static void Press(BYTE state[256], int vk) { state[vk] = 0x80; }

static int MapPlain(WPARAM vk, LPARAM lp, HKL hkl, char *utf8, int cap) {
    BYTE state[256];
    ClearState(state);
    return ttime_keymap::MapKey(vk, lp, hkl, state, {}, utf8, cap);
}

static void DeleteTestRoot() {
    // Best-effort cleanup of Software\T-Time-Test (and values).
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\T-Time-Test");
}

static void TestKeyMapping() {
    char utf8[16] = {};
    HKL qwerty = LoadKeyboardLayoutW(L"00000409", 0);
    Check(qwerty != nullptr, "load US QWERTY");

    Check(MapPlain(VK_BACK, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_BACKSPACE, "Backspace");
    Check(MapPlain(VK_ESCAPE, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_ESCAPE, "Escape");
    Check(MapPlain(VK_RETURN, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_ENTER, "Return");
    Check(MapPlain(VK_TAB, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_TAB, "Tab");
    Check(MapPlain(VK_LEFT, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_LEFT, "Left");
    Check(MapPlain(VK_RIGHT, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_RIGHT, "Right");
    Check(MapPlain(VK_UP, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_UP, "Up");
    Check(MapPlain(VK_DOWN, 0, qwerty, utf8, sizeof(utf8)) == TTIME_KEY_DOWN, "Down");

    // Ctrl+S / Alt+F / Win → OTHER (shortcuts), without needing ToUnicode.
    BYTE state[256];
    ClearState(state);
    Press(state, VK_CONTROL);
    Press(state, 'S');
    Check(ttime_keymap::MapKey(VK_S, Sc(0x1F), qwerty, state, {true, false, false}, utf8,
                               sizeof(utf8)) == TTIME_KEY_OTHER,
          "Ctrl+S is OTHER");
    Check(ttime_keymap::MapKey(VK_F, Sc(0x21), qwerty, state, {false, true, false}, utf8,
                               sizeof(utf8)) == TTIME_KEY_OTHER,
          "Alt+F is OTHER");
    Check(ttime_keymap::MapKey(VK_E, Sc(0x12), qwerty, state, {false, false, true}, utf8,
                               sizeof(utf8)) == TTIME_KEY_OTHER,
          "Win+key is OTHER");

    // Plain letter on QWERTY: physical Q (sc 0x10) → "q".
    utf8[0] = 0;
    int kind = MapPlain(VK_Q, Sc(0x10), qwerty, utf8, sizeof(utf8));
    Check(kind == TTIME_KEY_TEXT && std::strcmp(utf8, "q") == 0, "QWERTY Q → q");

    // Control character must never be text (Ctrl alone already OTHER; force
    // ToUnicode path with empty mods and a state that yields C0 — use VK with
    // control bit in state via ToUnicode of Ctrl+letter is OTHER because mods.ctrl).
    // Covered by Ctrl+S above. Also reject DEL if somehow produced: n/a.

    // Dvorak: physical Q (sc 0x10) → "'" not "q".
    HKL dvorak = LoadKeyboardLayoutW(L"00010409", 0);
    if (dvorak) {
        utf8[0] = 0;
        kind = MapPlain(VK_Q, Sc(0x10), dvorak, utf8, sizeof(utf8));
        Check(kind == TTIME_KEY_TEXT && std::strcmp(utf8, "'") == 0, "Dvorak Q → '");
    } else {
        std::fprintf(stderr, "SKIP Dvorak layout not available on this machine\n");
    }

    // AltGr (Ctrl+Alt): on German, AltGr+Q → '@'.
    HKL german = LoadKeyboardLayoutW(L"00000407", 0);
    if (german) {
        ClearState(state);
        Press(state, VK_CONTROL);
        Press(state, VK_MENU);
        Press(state, 'Q');
        utf8[0] = 0;
        kind = ttime_keymap::MapKey(VK_Q, Sc(0x10), german, state, {true, true, false}, utf8,
                                    sizeof(utf8));
        Check(kind == TTIME_KEY_TEXT && std::strcmp(utf8, "@") == 0, "German AltGr+Q → @");
    } else {
        std::fprintf(stderr, "SKIP German layout not available for AltGr test\n");
    }
}

static void TestShiftSide() {
    Check(ttime_keymap::IsLeftShiftKey(VK_LSHIFT, 0, false, false), "VK_LSHIFT");
    Check(!ttime_keymap::IsLeftShiftKey(VK_RSHIFT, 0, false, false), "VK_RSHIFT");
    Check(ttime_keymap::IsLeftShiftKey(VK_SHIFT, Sc(0x2A), false, false), "sc 0x2A left");
    Check(!ttime_keymap::IsLeftShiftKey(VK_SHIFT, Sc(0x36), false, false), "sc 0x36 right");
    Check(!ttime_keymap::IsLeftShiftKey(VK_SHIFT, 0, false, true), "fallback R down");
    Check(ttime_keymap::IsLeftShiftKey(VK_SHIFT, 0, true, false), "fallback L down");
}

static LPARAM ExtSc(UINT sc) {
    // Bit 24: extended key (right Alt is E0 38).
    return (static_cast<LPARAM>(sc) << 16) | (1 << 24);
}

static void TestRightAltSide() {
    Check(ttime_keymap::IsRightAltKey(VK_RMENU, 0), "VK_RMENU");
    Check(!ttime_keymap::IsRightAltKey(VK_LMENU, 0), "VK_LMENU");
    Check(!ttime_keymap::IsRightAltKey(VK_MENU, Sc(0x38)), "VK_MENU left Alt");
    Check(ttime_keymap::IsRightAltKey(VK_MENU, ExtSc(0x38)), "VK_MENU right Alt extended");
    Check(!ttime_keymap::IsRightAltKey(VK_CONTROL, ExtSc(0x1D)), "Ctrl is not right Alt");
    Check(ttime_keymap::IsAltKey(VK_MENU), "IsAltKey VK_MENU");
    Check(ttime_keymap::IsAltKey(VK_LMENU), "IsAltKey VK_LMENU");
    Check(ttime_keymap::IsAltKey(VK_RMENU), "IsAltKey VK_RMENU");
    Check(!ttime_keymap::IsAltKey(VK_CONTROL), "IsAltKey not Ctrl");
}

static void TestChordClassification() {
    using ttime_keymap::ClassifyChord;
    using ttime_keymap::ModKeys;
    ModKeys k;
    Check(!ClassifyChord(k).shortcut && !ClassifyChord(k).option, "no modifiers");

    k = {};
    k.lctrl = true;
    Check(ClassifyChord(k).shortcut && !ClassifyChord(k).option, "left Ctrl is a shortcut");
    k = {};
    k.rctrl = true;
    Check(ClassifyChord(k).shortcut, "right Ctrl is a shortcut");

    k = {};
    k.lalt = true;
    Check(!ClassifyChord(k).shortcut && ClassifyChord(k).option, "left Alt is Option");

    // AltGr arrives as right Alt plus a synthesised left Ctrl.
    k = {};
    k.ralt = true;
    k.lctrl = true;
    Check(!ClassifyChord(k).shortcut && ClassifyChord(k).option, "AltGr is Option, not a shortcut");

    // Real Ctrl held with AltGr is still a shortcut.
    k.rctrl = true;
    Check(ClassifyChord(k).shortcut, "Ctrl+AltGr is a shortcut");

    k = {};
    k.lctrl = true;
    k.lalt = true;
    Check(ClassifyChord(k).shortcut, "Ctrl+left Alt is a shortcut");

    k = {};
    k.rwin = true;
    Check(ClassifyChord(k).shortcut, "Win is a shortcut");
}

static void TestSettings() {
    DeleteTestRoot();
    ttime_settings::SetRootForTesting(L"Software\\T-Time-Test");

    Check(std::strcmp(ttime_settings_default("precomposed"), "false") == 0, "core precomposed");
    Check(!ttime_settings::OutputPrecomposed(), "missing precomposed is the core default");
    Check(ttime_settings::SanskritSuggestions(), "missing sanskrit is on");

    // Bool round-trip and spellings.
    Check(ttime_settings::SetSettingText(L"OutputPrecomposed", L"on"), "set bool on");
    std::wstring got;
    Check(ttime_settings::GetSettingText(L"OutputPrecomposed", &got) && got == L"1", "get bool 1");
    Check(ttime_settings::SetSettingText(L"OutputPrecomposed", L"off"), "set bool off");
    Check(ttime_settings::GetSettingText(L"OutputPrecomposed", &got) && got == L"0", "get bool 0");
    Check(!ttime_settings::SetSettingText(L"OutputPrecomposed", L"maybe"), "reject bool");

    // Tri: tibetan / latin / none.
    Check(ttime_settings::SetSettingText(L"StartMode", L"tibetan"), "set tri tibetan");
    Check(ttime_settings::GetTri(ttime_settings::kStartMode) == 0, "tri tibetan value");
    Check(ttime_settings::SetSettingText(L"StartMode", L"latin"), "set tri latin");
    Check(ttime_settings::GetTri(ttime_settings::kStartMode) == 1, "tri latin value");
    Check(ttime_settings::SetSettingText(L"StartMode", L"none"), "set tri none");
    Check(ttime_settings::GetTri(ttime_settings::kStartMode) < 0, "tri none value");
    Check(!ttime_settings::SetSettingText(L"StartMode", L"esperanto"), "reject tri");

    // LatinLayout: auto or 8-digit KLID.
    Check(ttime_settings::SetSettingText(L"LatinLayout", L"auto"), "latin auto");
    Check(ttime_settings::LatinLayout() == L"auto", "latin auto read");
    Check(ttime_settings::SetSettingText(L"LatinLayout", L"00000409"), "latin KLID");
    Check(ttime_settings::LatinLayout() == L"00000409", "latin KLID read");
    Check(!ttime_settings::SetSettingText(L"LatinLayout", L"409"), "reject short KLID");
    Check(!ttime_settings::SetSettingText(L"LatinLayout", L"notahex8"), "reject non-hex KLID");

    Check(!ttime_settings::SetSettingText(L"NotASetting", L"1"), "reject unknown name");

    // Only killme is plugged in (ENABLED_STYLES in the core): the other looks are refused.
    Check(!ttime_settings::SetSettingText(L"Style", L"brutalist"), "unplugged style refused");
    Check(ttime_settings::SetSettingText(L"Style", L"KillMe"), "killme style");
    Check(ttime_settings::Style() == L"killme", "style stored as killme");
    Check(ttime_settings::IsBrutalFamily(), "killme is brutal in colours and layout");
    Check(ttime_settings::SetSettingText(L"Scheme", L"tibetan-otani"), "scheme alias");
    Check(ttime_settings::SchemeId() == 2, "scheme id from the core");
    Check(!ttime_settings::SetSettingText(L"Scheme", L"sambhota"), "reject unknown scheme");

    DeleteTestRoot();
    ttime_settings::SetRootForTesting(nullptr);
}

static void TestShiftTapModeLock() {
    DeleteTestRoot();
    ttime_settings::SetRootForTesting(L"Software\\T-Time-Test");
    // Clear mode so OnActivate starts from a known place.
    ttime_settings::SetTri(ttime_settings::kModeLock, -1);
    ttime_settings::SetTri(ttime_settings::kLastMode, -1);
    ttime_settings::SetTri(ttime_settings::kStartMode, -1);

    {
        ComposerHost host;
        host.OnActivate();
        // Left-Shift double-tap: first tap flips, second undoes and locks the
        // starting mode (Tibetan when StartMode/LastMode/ModeLock are unset).
        ttime_outcome o = {};
        Check(!host.HandleKey(VK_LSHIFT, Sc(0x2A), true, &o), "shift1 down");
        ttime_outcome_free(&o);
        Check(!host.HandleKey(VK_LSHIFT, Sc(0x2A), false, &o), "shift1 up");
        ttime_outcome_free(&o);
        Check(!host.HandleKey(VK_LSHIFT, Sc(0x2A), true, &o), "shift2 down");
        ttime_outcome_free(&o);
        Check(!host.HandleKey(VK_LSHIFT, Sc(0x2A), false, &o), "shift2 up");
        ttime_outcome_free(&o);
        Check(host.IsLocked() && !host.IsLatin(), "locked Tibetan after double-tap");
        Check(ttime_settings::GetTri(ttime_settings::kModeLock) == 0,
              "ModeLock Tibetan in registry");
        Check(ttime_settings::GetTri(ttime_settings::kLastMode) == 0,
              "LastMode Tibetan in registry");
    }

    {
        ComposerHost host2;
        host2.OnActivate();
        Check(host2.IsLocked() && !host2.IsLatin(), "fresh host loads ModeLock");
    }

    DeleteTestRoot();
    ttime_settings::SetRootForTesting(nullptr);
}

static void TestJson() {
    Value v;
    Check(Parse(R"({"selected":null,"words":["a\"b\\c"],"n":1,"u":"\u0f40"})", &v), "parse");
    Check(v.IsNull("selected"), "selected null");
    Check(v.Strings("words").size() == 1 && v.Strings("words")[0] == "a\"b\\c", "escapes");
    Check(v.String("u") == "\xE0\xBD\x80", "unicode escape");
    Check(v.Int("n") == 1, "number any order");

    // Live composer suggestion / accent JSON (same ground as json_test.cpp).
    const char tsv[] = "prajñā\t100\tb\nprajña\t10\t-\n";
    ttime_lexicon *lex = ttime_lexicon_new(reinterpret_cast<const uint8_t *>(tsv), sizeof(tsv) - 1);
    ttime_composer *c = ttime_composer_new(false);
    ttime_composer_set_lexicon(c, lex);
    ttime_composer_set_accents(c, true);
    ttime_outcome o = ttime_composer_set_latin(c, true);
    ttime_outcome_free(&o);
    for (const char *k : {"P", "r", "a"}) {
        o = ttime_composer_handle(c, TTIME_KEY_TEXT, k, false);
        ttime_outcome_free(&o);
    }
    char *sj = ttime_composer_suggestion_json(c);
    Check(sj != nullptr && Parse(sj, &v), "suggestion json");
    ttime_string_free(sj);
    Check(v.Strings("words").size() == 2, "suggestion words");

    o = ttime_composer_handle(c, TTIME_KEY_TEXT, "a", true);
    ttime_outcome_free(&o);
    char *aj = ttime_composer_accent_json(c);
    Check(aj != nullptr && Parse(aj, &v), "accent json");
    ttime_string_free(aj);
    Check(v.IsNull("selected"), "accent selected null");

    ttime_stacker *st = ttime_stacker_new(false);
    char *ss = ttime_stacker_state_json(st);
    Check(ss != nullptr && Parse(ss, &v), "stacker json");
    ttime_string_free(ss);
    ttime_stacker_free(st);

    ttime_symbols_model *sym = ttime_symbols_model_new();
    char *sy = ttime_symbols_model_state_json(sym);
    Check(sy != nullptr && Parse(sy, &v), "symbols json");
    ttime_string_free(sy);
    ttime_symbols_model_free(sym);

    ttime_composer_free(c);
    ttime_lexicon_free(lex);
}

static void TestConvertLogic() {
    Check(!ttime_convert_logic::ContainsTibetan(L"bkra shis"), "ewts is not tibetan script");
    Check(ttime_convert_logic::ContainsTibetan(L"\x0F56"), "ba is tibetan script");
    auto a = ttime_convert_logic::Convert(L"bkra", ttime_convert_logic::Direction::Auto, false);
    Check(a.used == ttime_convert_logic::Direction::ToTibetan, "auto ewts -> tibetan");
    Check(!a.text.empty(), "auto ewts yields text");
    auto b = ttime_convert_logic::Convert(L"\x0F56", ttime_convert_logic::Direction::Auto, false);
    Check(b.used == ttime_convert_logic::Direction::ToWylie, "auto tibetan -> wylie");
}

int main() {
    TestKeyMapping();
    TestShiftSide();
    TestRightAltSide();
    TestChordClassification();
    TestSettings();
    TestShiftTapModeLock();
    TestJson();
    TestConvertLogic();

    // Always restore production registry root.
    ttime_settings::SetRootForTesting(nullptr);
    DeleteTestRoot();

    if (failures == 0) {
        std::printf("windows/tests: all passed\n");
        return 0;
    }
    std::printf("windows/tests: %d failed\n", failures);
    return 1;
}
