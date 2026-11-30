#pragma once

#include <windows.h>

#include "ttime.h"

// Pure key decoding used by ComposerHost. Takes keyboard state as input so unit
// tests do not call GetKeyboardState / GetKeyState.
namespace ttime_keymap {

struct Mods {
    bool ctrl = false;
    bool alt = false;
    bool win = false;
};

// Maps a key to a ttime key kind; for TTIME_KEY_TEXT fills `utf8` (NUL-terminated).
// `state` is a 256-byte GetKeyboardState snapshot. `latinHkl` may be null (thread layout).
int MapKey(WPARAM vkMsg, LPARAM lParam, HKL latinHkl, const BYTE state[256], Mods mods,
           char *utf8, int utf8Cap);

// Prefer scan code: TSF often reports VK_SHIFT for both sides. 0x36 = right Shift.
// `lShiftDown` / `rShiftDown` replace GetKeyState for the last-resort branch.
bool IsLeftShiftKey(WPARAM wParam, LPARAM lParam, bool lShiftDown, bool rShiftDown);

}  // namespace ttime_keymap
