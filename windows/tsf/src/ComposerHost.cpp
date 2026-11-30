#include "ComposerHost.h"

#include "DebugLog.h"
#include "LatinLayouts.h"
#include "SanskritLexicon.h"
#include "Settings.h"

namespace {

ttime_outcome EmptyOutcome() {
    ttime_outcome o = {};
    o.handled = false;
    return o;
}

bool Down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

// Modifier and lock keys on their own: they change no text and must not commit
// the composition (on macOS they arrive as flag changes, not keys).
bool IsModifierOnly(WPARAM vk) {
    switch (vk) {
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
    case VK_CAPITAL:
    case VK_NUMLOCK:
    case VK_SCROLL:
        return true;
    default:
        return false;
    }
}

// Maps a key to a ttime key kind; for TTIME_KEY_TEXT fills `utf8`.
//
// Important: with T-Time selected, TSF's wParam is often a QWERTY-style VK (VK_Q
// for the physical Q key). ToUnicodeEx(VK_Q, …, Dvorak) still yields "q", because
// letter VKs name the character, not the physical key. We must take the scan code
// from lParam (the physical key) and map it through the Latin HKL first.
int MapKey(WPARAM vkMsg, LPARAM lParam, HKL latinHkl, char *utf8, int utf8Cap) {
    switch (vkMsg) {
    case VK_BACK:
        return TTIME_KEY_BACKSPACE;
    case VK_ESCAPE:
        return TTIME_KEY_ESCAPE;
    case VK_RETURN:
        return TTIME_KEY_ENTER;
    case VK_TAB:
        return TTIME_KEY_TAB;
    case VK_UP:
        return TTIME_KEY_UP;
    case VK_DOWN:
        return TTIME_KEY_DOWN;
    case VK_LEFT:
        return TTIME_KEY_LEFT;
    case VK_RIGHT:
        return TTIME_KEY_RIGHT;
    default:
        break;
    }

    // Shortcuts (Ctrl+S, Alt+F) belong to the application. Ctrl+Alt together is
    // AltGr on layouts that have it, which can type characters, so it is let through
    // to ToUnicode and judged by what it produces.
    const bool ctrl = Down(VK_CONTROL), alt = Down(VK_MENU);
    if ((ctrl || alt) && !(ctrl && alt)) return TTIME_KEY_OTHER;
    if (Down(VK_LWIN) || Down(VK_RWIN)) return TTIME_KEY_OTHER;

    BYTE state[256];
    if (!GetKeyboardState(state)) return TTIME_KEY_OTHER;

    const HKL hkl = latinHkl ? latinHkl : GetKeyboardLayout(0);
    UINT sc = (static_cast<UINT>(lParam) >> 16) & 0xFFu;
    if (lParam & (1 << 24)) sc |= 0xE000;  // extended keys for MAPVK_VSC_TO_VK_EX

    UINT vk = MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK_EX, hkl);
    if (!vk) vk = static_cast<UINT>(vkMsg);

    WCHAR chars[8] = {};
    // Flag 0x4: do not change the keyboard's dead-key state (Windows 10 1607+).
    int n = ToUnicodeEx(vk, sc & 0xFFu, state, chars, 8, 0x4, hkl);
    if (n <= 0) return TTIME_KEY_OTHER;  // dead key or not a character
    for (int i = 0; i < n; i++) {
        if (chars[i] < 0x20 || chars[i] == 0x7F) return TTIME_KEY_OTHER;  // control character
    }
    int bytes = WideCharToMultiByte(CP_UTF8, 0, chars, n, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0 || bytes >= utf8Cap) return TTIME_KEY_OTHER;
    WideCharToMultiByte(CP_UTF8, 0, chars, n, utf8, utf8Cap, nullptr, nullptr);
    utf8[bytes] = 0;
    return TTIME_KEY_TEXT;
}

}  // namespace

ComposerHost::ComposerHost()
    : composer_(ttime_composer_new(false)),
      shiftTap_(ttime_shift_tap_new()),
      modeLock_(ttime_mode_lock_new()) {}

ComposerHost::~ComposerHost() {
    ttime_composer_free(composer_);
    ttime_shift_tap_free(shiftTap_);
    ttime_mode_lock_free(modeLock_);
}

void ComposerHost::Reset() {
    ttime_composer_reset(composer_);
    ttime_shift_tap_reset(shiftTap_);
    textDownVk_ = 0;
    textDownUtf8_[0] = 0;
}

void ComposerHost::LoadMode() {
    ttime_mode_lock_set(modeLock_, ttime_settings::GetTri(ttime_settings::kModeLock));
    ttime_mode_lock_set_last(modeLock_, ttime_settings::GetTri(ttime_settings::kLastMode));
    ttime_mode_lock_set_start_latin(modeLock_, ttime_settings::StartLatin());
}

void ComposerHost::SaveMode() {
    ttime_settings::SetTri(ttime_settings::kModeLock, ttime_mode_lock_get(modeLock_));
    ttime_settings::SetTri(ttime_settings::kLastMode, ttime_mode_lock_get_last(modeLock_));
}

void ComposerHost::ResolveLatinHkl() { latinHkl_ = ttime_settings::ResolveLatinHkl(); }

void ComposerHost::ReloadPrefs() {
    ttime_settings::RefreshDebugLog();
    ResolveLatinHkl();
    ApplyTypingPrefs();
}

// The word list costs about 30 MB in each application that loads this DLL, so it is
// read only once Latin mode is in use with suggestions on, and attached when ready.
void ComposerHost::AttachLexiconIfWanted() {
    if (!suggestions_ || !ttime_composer_is_latin(composer_)) return;
    if (ttime_composer_has_suggester(composer_)) return;
    SanskritLexicon::EnsureLoading();
    if (const ttime_lexicon *lex = SanskritLexicon::Get())
        ttime_composer_set_lexicon(composer_, lex);
}

void ComposerHost::SetLatin(bool latin, ttime_outcome *out) {
    if (!out) return;
    ttime_mode_lock_choose(modeLock_, latin);
    *out = ttime_composer_set_latin(composer_, latin);
    SaveMode();
    AttachLexiconIfWanted();
}

void ComposerHost::ApplyTypingPrefs() {
    ttime_composer_set_precomposed(composer_, ttime_settings::OutputPrecomposed());
    ttime_composer_set_accents(composer_, ttime_settings::AccentPalette());
    suggestions_ = ttime_settings::SanskritSuggestions();
    if (!suggestions_) ttime_composer_set_lexicon(composer_, nullptr);
    AttachLexiconIfWanted();
}

void ComposerHost::OnActivate() {
    Reset();
    ttime_settings::RefreshDebugLog();
    LoadMode();
    ResolveLatinHkl();
    // The locked mode, else the mode last chosen in any application, else the start mode.
    ttime_outcome o = ttime_composer_set_latin(composer_, ttime_mode_lock_mode_on_focus(modeLock_));
    ttime_outcome_free(&o);
    ApplyTypingPrefs();  // after the mode, so the word list loads only for Latin
    ttime_settings::DebugLog(L"activate");
}

char *ComposerHost::SuggestionJson() const { return ttime_composer_suggestion_json(composer_); }

bool ComposerHost::ChooseSuggestion(int index, ttime_outcome *out) {
    if (!out) return false;
    *out = ttime_composer_choose_suggestion(composer_, index);
    return out->handled;
}

char *ComposerHost::AccentJson() const { return ttime_composer_accent_json(composer_); }

bool ComposerHost::AccentOpen() const {
    char *json = ttime_composer_accent_json(composer_);
    if (!json) return false;
    ttime_string_free(json);
    return true;
}

bool ComposerHost::ChooseAccent(int index, ttime_outcome *out) {
    if (!out) return false;
    *out = ttime_composer_choose_accent(composer_, index);
    return out->handled;
}

bool ComposerHost::ChooseHighlightedAccent(ttime_outcome *out) {
    if (!out) return false;
    *out = ttime_composer_choose_highlighted_accent(composer_);
    return out->handled;
}

bool ComposerHost::HoldAccentRepeat(const char *utf8, ttime_outcome *out) {
    if (!out) return false;
    *out = EmptyOutcome();
    if (!utf8 || !utf8[0] || !ttime_composer_accents(composer_) ||
        !ttime_composer_is_latin(composer_) || AccentOpen()) {
        return false;
    }
    *out = ttime_composer_handle(composer_, TTIME_KEY_TEXT, utf8, true);
    if (out->handled && AccentOpen()) {
        ttime_settings::DebugLogA("accent-hold opened palette");
    }
    return out->handled;
}

char *ComposerHost::CommitAll() { return ttime_composer_commit_all(composer_); }

bool ComposerHost::IsLatin() const { return ttime_composer_is_latin(composer_); }

bool ComposerHost::IsLocked() const {
    // Tri-state: -1 none, 0 Tibetan, 1 Latin. Locked when not none.
    return ttime_mode_lock_get(modeLock_) >= 0;
}

void ComposerHost::ToggleLock() {
    ttime_mode_lock_toggle_lock(modeLock_, ttime_composer_is_latin(composer_));
    SaveMode();
}

// Prefer scan code: TSF often reports VK_SHIFT for both sides. 0x36 = right Shift.
bool IsLeftShiftKey(WPARAM wParam, LPARAM lParam) {
    if (wParam == VK_LSHIFT) return true;
    if (wParam == VK_RSHIFT) return false;
    const UINT sc = (static_cast<UINT>(lParam) >> 16) & 0xFFu;
    if (sc == 0x36) return false;
    if (sc == 0x2A) return true;
    // Last resort on key-down only (on key-up the key may already be clear).
    if (GetKeyState(VK_RSHIFT) & 0x8000) return false;
    if (GetKeyState(VK_LSHIFT) & 0x8000) return true;
    return true;
}

bool ComposerHost::HandleShift(bool left, bool isKeyDown, double timeSec, ttime_outcome *out) {
    const int side = left ? 0 : 1;
    const bool chord = Down(VK_CONTROL) || Down(VK_MENU) || Down(VK_LWIN) || Down(VK_RWIN);
    *out = EmptyOutcome();
    if (isKeyDown) {
        // An auto-repeat of a Shift already down is not a new press.
        if (!ttime_shift_tap_held(shiftTap_, side)) {
            ttime_shift_tap_press(shiftTap_, side, timeSec, chord,
                                  ttime_shift_tap_held(shiftTap_, 1 - side));
        }
        return false;  // never take Shift: the application must see it
    }
    const int kind = ttime_shift_tap_release(shiftTap_, side, timeSec, chord);
    {
        char line[80] = {};
        wsprintfA(line, "shift-up side=%s kind=%d", left ? "L" : "R", kind);
        ttime_settings::DebugLogA(line);
    }
    if (kind != 0 && left) {
        const int want =
            ttime_mode_lock_left_tap(modeLock_, kind, ttime_composer_is_latin(composer_));
        if (want >= 0) {
            *out = ttime_composer_set_latin(composer_, want == 1);
            ttime_settings::DebugLog(want == 1 ? L"shift-tap latin" : L"shift-tap tibetan");
        }
        SaveMode();  // the last mode, and a lock set or cleared by a double tap
        AttachLexiconIfWanted();
    } else if (kind != 0 && !left) {
        // Right Shift: a double tap opens or closes Symbols, as on macOS. A single tap
        // does nothing, so a stray press of right Shift cannot open the panel.
        if (kind == 2) {
            symbolsToggle_ = true;
            ttime_settings::DebugLog(L"shift-tap symbols (double)");
        }
    }
    return false;  // the release goes to the application too
}

bool ComposerHost::TakeSymbolsToggle() {
    const bool v = symbolsToggle_;
    symbolsToggle_ = false;
    return v;
}

bool ComposerHost::HandleKey(WPARAM wParam, LPARAM lParam, bool isKeyDown, ttime_outcome *out) {
    *out = EmptyOutcome();
    const double timeSec = static_cast<double>(GetTickCount64()) / 1000.0;

    // TSF usually reports VK_SHIFT; scan code / VK_LSHIFT / VK_RSHIFT tell the side.
    if (wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT) {
        return HandleShift(IsLeftShiftKey(wParam, lParam), isKeyDown, timeSec, out);
    }
    if (!isKeyDown) {
        if (wParam == textDownVk_) {
            textDownVk_ = 0;
            textDownUtf8_[0] = 0;
        }
        return false;
    }

    // Any other key, modifiers included, means a Shift held now is a chord.
    ttime_shift_tap_key_down(shiftTap_);
    if (IsModifierOnly(wParam)) return false;

    // Attach the word list once its background load has finished.
    AttachLexiconIfWanted();

    // Bit 30: previous key-state (auto-repeat). TSF often leaves it clear, so also
    // treat a second down of the same text VK with no key-up as a repeat.
    bool repeat = (lParam & (1 << 30)) != 0;
    const std::wstring scheme = ttime_settings::GetString(ttime_settings::kScheme, L"ewts");
    int schemeId = 0;
    if (_wcsicmp(scheme.c_str(), L"qwerty") == 0 || _wcsicmp(scheme.c_str(), L"tibetan-qwerty") == 0)
        schemeId = 1;
    else if (_wcsicmp(scheme.c_str(), L"otani") == 0 || _wcsicmp(scheme.c_str(), L"tibetan-otani") == 0)
        schemeId = 2;
    else if (_wcsicmp(scheme.c_str(), L"dzongkha") == 0)
        schemeId = 3;
    else if (_wcsicmp(scheme.c_str(), L"prc") == 0 || _wcsicmp(scheme.c_str(), L"tibetan-prc") == 0)
        schemeId = 4;
    else if (_wcsicmp(scheme.c_str(), L"prc-ascii") == 0 ||
             _wcsicmp(scheme.c_str(), L"tibetan-prc-ascii") == 0)
        schemeId = 5;
    if (schemeId != 0 && !Down(VK_CONTROL) && !Down(VK_LWIN) && !Down(VK_RWIN)) {
        ttime_composer_set_scheme(composer_, schemeId);
        const int hw = ttime_hardware_key_from_at_scan(static_cast<int>((lParam >> 16) & 0xFF));
        if (hw >= 0 && wParam != VK_BACK && wParam != VK_ESCAPE && wParam != VK_RETURN &&
            wParam != VK_TAB && wParam != VK_UP && wParam != VK_DOWN && wParam != VK_LEFT &&
            wParam != VK_RIGHT) {
            const bool shift = Down(VK_SHIFT);
            const bool option = Down(VK_MENU);
            const bool caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
            int layer = TTIME_LAYER_BASE;
            if (option && shift) layer = TTIME_LAYER_OPTION_SHIFT;
            else if (option) layer = TTIME_LAYER_OPTION;
            else if (caps && shift) layer = TTIME_LAYER_CAPS_SHIFT;
            else if (caps) layer = TTIME_LAYER_CAPS;
            else if (shift) layer = TTIME_LAYER_SHIFT;
            *out = ttime_composer_handle_physical(composer_, hw, layer, repeat);
            return out->handled;
        }
    } else {
        ttime_composer_set_scheme(composer_, 0);
    }
    char utf8[16] = {};
    const int kind = MapKey(wParam, lParam, latinHkl_, utf8, sizeof(utf8));
    if (kind == TTIME_KEY_TEXT && utf8[0]) {
        if (!repeat && textDownVk_ == wParam) repeat = true;
        if (!repeat) {
            textDownVk_ = wParam;
            strncpy_s(textDownUtf8_, utf8, _TRUNCATE);
        }
        // Never the character itself: the log must not record what people type
        // (passwords included), as on macOS.
        char line[80] = {};
        wsprintfA(line, "key text sc=%u repeat=%d", (unsigned)((lParam >> 16) & 0xFF),
                  repeat ? 1 : 0);
        ttime_settings::DebugLogA(line);
    } else {
        textDownVk_ = 0;
        textDownUtf8_[0] = 0;
    }
    *out = ttime_composer_handle(composer_, kind, kind == TTIME_KEY_TEXT ? utf8 : nullptr, repeat);
    if (repeat && AccentOpen()) ttime_settings::DebugLogA("accent palette open");
    return out->handled;
}
