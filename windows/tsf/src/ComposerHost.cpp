#include "ComposerHost.h"

#include "DebugLog.h"
#include "KeyMap.h"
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

int MapKeyLive(WPARAM vkMsg, LPARAM lParam, HKL latinHkl, char *utf8, int utf8Cap) {
    BYTE state[256];
    if (!GetKeyboardState(state)) return TTIME_KEY_OTHER;
    ttime_keymap::Mods mods;
    mods.ctrl = Down(VK_CONTROL);
    mods.alt = Down(VK_MENU);
    mods.win = Down(VK_LWIN) || Down(VK_RWIN);
    return ttime_keymap::MapKey(vkMsg, lParam, latinHkl, state, mods, utf8, utf8Cap);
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
    if (!utf8 || !utf8[0] || !ttime_composer_accents(composer_) || AccentOpen()) {
        return false;
    }
    if (!ttime_composer_is_latin(composer_) && !capsLatinHold_) {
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

bool IsLeftShiftKey(WPARAM wParam, LPARAM lParam) {
    return ttime_keymap::IsLeftShiftKey(wParam, lParam, Down(VK_LSHIFT), Down(VK_RSHIFT));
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
    if (_wcsicmp(scheme.c_str(), L"qwerty") == 0 ||
        _wcsicmp(scheme.c_str(), L"tibetan-qwerty") == 0)
        schemeId = 1;
    else if (_wcsicmp(scheme.c_str(), L"otani") == 0 ||
             _wcsicmp(scheme.c_str(), L"tibetan-otani") == 0)
        schemeId = 2;
    else if (_wcsicmp(scheme.c_str(), L"dzongkha") == 0)
        schemeId = 3;
    else if (_wcsicmp(scheme.c_str(), L"prc") == 0 || _wcsicmp(scheme.c_str(), L"tibetan-prc") == 0)
        schemeId = 4;
    else if (_wcsicmp(scheme.c_str(), L"prc-ascii") == 0 ||
             _wcsicmp(scheme.c_str(), L"tibetan-prc-ascii") == 0)
        schemeId = 5;
    const bool capsLock = (GetKeyState(VK_CAPITAL) & 1) != 0;
    ttime_keymap::ModKeys held;
    held.lctrl = Down(VK_LCONTROL);
    held.rctrl = Down(VK_RCONTROL);
    held.lalt = Down(VK_LMENU);
    held.ralt = Down(VK_RMENU);
    held.lwin = Down(VK_LWIN);
    held.rwin = Down(VK_RWIN);
    const ttime_keymap::Chord chord = ttime_keymap::ClassifyChord(held);
    const bool option = chord.option;
    const bool capsLatin = (schemeId == 1 || schemeId == 2) && capsLock && !option;
    const bool latin = ttime_composer_is_latin(composer_);
    // Always follow the setting; a Ctrl or Win shortcut must not flip the scheme
    // (that would reset the composer), it just is not a typing key.
    ttime_composer_set_scheme(composer_, schemeId);
    if (schemeId != 0 && !chord.shortcut) {
        // Left-Shift Latin uses the user's own keyboard (the text path below).
        // Caps Lock on QWERTY and Otani stays in the table.
        if (!latin || capsLatin) {
            const int hw = ttime_hardware_key_from_at_scan(static_cast<int>((lParam >> 16) & 0xFF));
            if (hw >= 0 && wParam != VK_BACK && wParam != VK_ESCAPE && wParam != VK_RETURN &&
                wParam != VK_TAB && wParam != VK_UP && wParam != VK_DOWN && wParam != VK_LEFT &&
                wParam != VK_RIGHT) {
                const bool shift = Down(VK_SHIFT);
                int layer = TTIME_LAYER_BASE;
                if (option && shift)
                    layer = TTIME_LAYER_OPTION_SHIFT;
                else if (option)
                    layer = TTIME_LAYER_OPTION;
                else if (capsLock && shift)
                    layer = TTIME_LAYER_CAPS_SHIFT;
                else if (capsLock)
                    layer = TTIME_LAYER_CAPS;
                else if (shift)
                    layer = TTIME_LAYER_SHIFT;
                *out = ttime_composer_handle_physical(composer_, hw, layer, repeat);
                const bool capsLayer = layer == TTIME_LAYER_CAPS || layer == TTIME_LAYER_CAPS_SHIFT;
                const char *ins = out->insert;
                const bool letter =
                    ins && ins[0] && !ins[1] &&
                    ((ins[0] >= 'a' && ins[0] <= 'z') || (ins[0] >= 'A' && ins[0] <= 'Z'));
                if (capsLayer && letter) {
                    if (!repeat) {
                        textDownVk_ = wParam;
                        strncpy_s(textDownUtf8_, ins, _TRUNCATE);
                    }
                    capsLatinHold_ = true;
                } else {
                    capsLatinHold_ = false;
                    textDownVk_ = 0;
                    textDownUtf8_[0] = 0;
                }
                return out->handled;
            }
        }
    } else if (chord.shortcut) {
        capsLatinHold_ = false;
    }
    char utf8[16] = {};
    const int kind = MapKeyLive(wParam, lParam, latinHkl_, utf8, sizeof(utf8));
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
