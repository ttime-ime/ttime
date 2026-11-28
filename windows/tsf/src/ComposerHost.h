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

private:
    ttime_composer *composer_ = nullptr;
    ttime_shift_tap *shiftTap_ = nullptr;
    ttime_mode_lock *modeLock_ = nullptr;
    // Keyboard layout used to turn physical keys into EWTS letters. When T-Time
    // (Tibetan) is selected, Windows may not keep the user's Latin layout (Dvorak,
    // Colemak, …); we resolve one from their language list and pass it to ToUnicodeEx.
    HKL latinHkl_ = nullptr;
    bool symbolsToggle_ = false;

    bool HandleShift(bool left, bool isKeyDown, double timeSec, ttime_outcome *out);
    // The lock and the last mode are shared by every application (each loads its own
    // copy of the DLL), through HKCU\Software\T-Time; loaded on focus, saved on change.
    void LoadMode();
    void SaveMode();
    void ResolveLatinHkl();
    void ApplyTypingPrefs();
};
