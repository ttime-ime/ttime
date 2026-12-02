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
int MapKey(WPARAM vkMsg, LPARAM lParam, HKL latinHkl, const BYTE state[256], Mods mods, char *utf8,
           int utf8Cap);

// Prefer scan code: TSF often reports VK_SHIFT for both sides. 0x36 = right Shift.
// `lShiftDown` / `rShiftDown` replace GetKeyState for the last-resort branch.
bool IsLeftShiftKey(WPARAM wParam, LPARAM lParam, bool lShiftDown, bool rShiftDown);

// Right Alt (AltGr position). TSF may report VK_MENU for both sides; bit 24 of
// lParam is set for the extended right Alt.
bool IsRightAltKey(WPARAM wParam, LPARAM lParam);

// Any Alt key (VK_MENU / VK_LMENU / VK_RMENU). Direct schemes eat these so the
// host does not enter menu mode; both sides are the Option layer.
bool IsAltKey(WPARAM wParam);

// Which modifier keys are down, per side (GetKeyState on VK_LCONTROL etc.).
struct ModKeys {
    bool lctrl = false, rctrl = false;
    bool lalt = false, ralt = false;
    bool lwin = false, rwin = false;
};

struct Chord {
    // Ctrl (not AltGr) or Win is held: the key is an application shortcut.
    bool shortcut = false;
    // Alt or AltGr is held: the Option layer of a direct layout.
    bool option = false;
};

// Windows reports AltGr as right Alt plus a synthesised left Ctrl, so a plain
// Ctrl test would call every AltGr key a shortcut. That Ctrl is ignored when the
// right Ctrl is up. (A real Ctrl+right Alt on a layout without AltGr looks the
// same and is also read as AltGr.)
Chord ClassifyChord(ModKeys k);

}  // namespace ttime_keymap
