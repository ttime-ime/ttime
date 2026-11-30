#pragma once

#include <windows.h>

#include "ttime.h"

// Owns the Rust composer and Shift-tap / mode-lock state for one text service
// instance (TSF creates one per thread). Decodes Windows keys into the C ABI;
// the typing rules themselves live in ttime-core.
class ComposerHost {
public:
    ComposerHost();
    ~ComposerHost();

    ComposerHost(const ComposerHost &) = delete;
    ComposerHost &operator=(const ComposerHost &) = delete;

    // Forgets pending input (the application ended the composition).
    void Reset();
    // A document gained focus: forget pending input and pick the starting mode.
    void OnActivate();
    // Commits pending input; returns UTF-8 to insert (free with ttime_string_free).
    char *CommitAll();

    // One key event. Returns true when T-Time takes the key; `out` always gets an
    // outcome (free it with ttime_outcome_free), whose insert/marked the caller applies
    // even when the key is not taken (Return commits, then the application gets it).
    bool HandleKey(WPARAM wParam, LPARAM lParam, bool isKeyDown, ttime_outcome *out);

    bool IsLatin() const;
    // Shared mode lock (Shift double-tap / toolbar lock button).
    bool IsLocked() const;
    void ToggleLock();

    // Toolbar / UI: switch mode, update the shared last-mode prefs, fill `out`.
    void SetLatin(bool latin, ttime_outcome *out);
    // Re-read HKCU typing prefs (layout, Sanskrit, …) without resetting the composition.
    void ReloadPrefs();
    // Right-Shift double-tap asked to toggle Symbols; clears the latch.
    bool TakeSymbolsToggle();

    // Sanskrit suggestion list JSON from the composer, or null (free with ttime_string_free).
    char *SuggestionJson() const;
    // Accept suggestion `index` (a click). Caller applies the outcome.
    bool ChooseSuggestion(int index, ttime_outcome *out);

    // Accent palette JSON, or null when closed (free with ttime_string_free).
    char *AccentJson() const;
    bool AccentOpen() const;
    // Click / number-key pick. Caller applies the outcome.
    bool ChooseAccent(int index, ttime_outcome *out);
    // Held key released with a variant highlighted (arrows / Tab).
    bool ChooseHighlightedAccent(ttime_outcome *out);
    // Long-press fallback when TSF omits auto-repeat: pretend `utf8` was held.
    // No-op (handled false) if the palette is already open or accents are off.
    bool HoldAccentRepeat(const char *utf8, ttime_outcome *out);
    // VK / UTF-8 of the letter currently held for accent timing (0 / empty if none).
    WPARAM AccentHoldVk() const { return textDownVk_; }
    const char *AccentHoldUtf8() const { return textDownUtf8_; }
    // Caps Lock Latin on QWERTY / Otani: the accent timer may run though the
    // Shift-tap mode is still Tibetan.
    bool CapsLatinHold() const { return capsLatinHold_; }

private:
    ttime_composer *composer_ = nullptr;
    ttime_shift_tap *shiftTap_ = nullptr;
    ttime_mode_lock *modeLock_ = nullptr;
    // Keyboard layout used to turn physical keys into EWTS letters. When T-Time
    // (Tibetan) is selected, Windows may not keep the user's Latin layout (Dvorak,
    // Colemak, …); we resolve one from their language list and pass it to ToUnicodeEx.
    HKL latinHkl_ = nullptr;
    bool symbolsToggle_ = false;
    // Last text key still down (no matching key-up). TSF often clears lParam bit 30
    // on auto-repeat; seeing the same VK again means a real hold-repeat.
    WPARAM textDownVk_ = 0;
    char textDownUtf8_[16] = {};
    bool capsLatinHold_ = false;

    bool HandleShift(bool left, bool isKeyDown, double timeSec, ttime_outcome *out);
    // The lock and the last mode are shared by every application (each loads its own
    // copy of the DLL), through HKCU\Software\T-Time; loaded on focus, saved on change.
    void LoadMode();
    void SaveMode();
    void ResolveLatinHkl();
    void ApplyTypingPrefs();
    void AttachLexiconIfWanted();
    // SanskritSuggestions, read when prefs are (re)loaded rather than on every key.
    bool suggestions_ = true;
};
