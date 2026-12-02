#include "KeyMap.h"

namespace ttime_keymap {

int MapKey(WPARAM vkMsg, LPARAM lParam, HKL latinHkl, const BYTE state[256], Mods mods, char *utf8,
           int utf8Cap) {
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
    if ((mods.ctrl || mods.alt) && !(mods.ctrl && mods.alt)) return TTIME_KEY_OTHER;
    if (mods.win) return TTIME_KEY_OTHER;

    if (!state || !utf8 || utf8Cap < 2) return TTIME_KEY_OTHER;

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

bool IsLeftShiftKey(WPARAM wParam, LPARAM lParam, bool lShiftDown, bool rShiftDown) {
    if (wParam == VK_LSHIFT) return true;
    if (wParam == VK_RSHIFT) return false;
    const UINT sc = (static_cast<UINT>(lParam) >> 16) & 0xFFu;
    if (sc == 0x36) return false;
    if (sc == 0x2A) return true;
    if (rShiftDown) return false;
    if (lShiftDown) return true;
    return true;
}

bool IsRightAltKey(WPARAM wParam, LPARAM lParam) {
    if (wParam == VK_RMENU) return true;
    if (wParam == VK_LMENU) return false;
    if (wParam == VK_MENU) return (lParam & (1 << 24)) != 0;
    return false;
}

bool IsAltKey(WPARAM wParam) {
    return wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU;
}

Chord ClassifyChord(ModKeys k) {
    const bool altGr = k.ralt && k.lctrl && !k.rctrl;
    const bool ctrl = (k.lctrl || k.rctrl) && !altGr;
    Chord c;
    c.shortcut = ctrl || k.lwin || k.rwin;
    c.option = k.lalt || k.ralt;
    return c;
}

}  // namespace ttime_keymap
