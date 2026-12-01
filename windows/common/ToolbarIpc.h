#pragma once

#include <windows.h>

#include <cwchar>

// Shared messages between TTimeTSF.dll (client) and TTime.exe --toolbar (host).
// Show/hide/state use PostMessage to a warm host HWND so IME switches stay instant.
namespace ttime_toolbar {

constexpr wchar_t kHostClassName[] = L"TTimeToolbarHost";
constexpr wchar_t kCallbackClassName[] = L"TTimeToolbarCallback";
constexpr wchar_t kHostMutexName[] = L"Local\\TTimeToolbarHostSingleton";

// Registered message atom names (RegisterWindowMessage).
constexpr wchar_t kMsgShowName[] = L"TTime.Toolbar.Show";
constexpr wchar_t kMsgHideName[] = L"TTime.Toolbar.Hide";
constexpr wchar_t kMsgStateName[] = L"TTime.Toolbar.State";
constexpr wchar_t kMsgActionName[] = L"TTime.Toolbar.Action";
constexpr wchar_t kMsgHeartbeatName[] = L"TTime.Toolbar.Heartbeat";
// Settings → host: re-read Style from HKCU and redraw (latin/lock bits stay as they are).
constexpr wchar_t kMsgRestyleName[] = L"TTime.Toolbar.Restyle";

// WPARAM bits for MsgState / MsgShow.
constexpr WPARAM kStateLatin = 1u;
constexpr WPARAM kStateLocked = 2u;
constexpr WPARAM kStateBrutal = 4u;

enum Action : WPARAM {
    kActionTibetan = 1,
    kActionLatin = 2,
    kActionToggleLock = 3,
    kActionSymbols = 4,
    kActionStacker = 5,
    kActionDictionary = 6,
    kActionConvert = 7,
};

inline UINT MsgShow() {
    static const UINT m = RegisterWindowMessageW(kMsgShowName);
    return m;
}
inline UINT MsgHide() {
    static const UINT m = RegisterWindowMessageW(kMsgHideName);
    return m;
}
inline UINT MsgState() {
    static const UINT m = RegisterWindowMessageW(kMsgStateName);
    return m;
}
inline UINT MsgAction() {
    static const UINT m = RegisterWindowMessageW(kMsgActionName);
    return m;
}
inline UINT MsgHeartbeat() {
    static const UINT m = RegisterWindowMessageW(kMsgHeartbeatName);
    return m;
}
inline UINT MsgRestyle() {
    static const UINT m = RegisterWindowMessageW(kMsgRestyleName);
    return m;
}

inline WPARAM PackState(bool latin, bool locked, bool brutal) {
    WPARAM w = 0;
    if (latin) w |= kStateLatin;
    if (locked) w |= kStateLocked;
    if (brutal) w |= kStateBrutal;
    return w;
}

inline void UnpackState(WPARAM w, bool *latin, bool *locked, bool *brutal) {
    if (latin) *latin = (w & kStateLatin) != 0;
    if (locked) *locked = (w & kStateLocked) != 0;
    if (brutal) *brutal = (w & kStateBrutal) != 0;
}

// FindWindowW skips WS_EX_TOOLWINDOW; EnumWindows does not.
inline BOOL CALLBACK FindHostEnumProc(HWND hwnd, LPARAM lp) {
    wchar_t cls[64] = {};
    if (GetClassNameW(hwnd, cls, 64) && wcscmp(cls, kHostClassName) == 0) {
        *reinterpret_cast<HWND *>(lp) = hwnd;
        return FALSE;
    }
    return TRUE;
}

inline HWND FindHostWindow() {
    HWND found = nullptr;
    EnumWindows(FindHostEnumProc, reinterpret_cast<LPARAM>(&found));
    return found;
}

// Let a lower-integrity TIP post custom messages to this HWND (UIPI).
inline void AllowCustomMessages(HWND hwnd) {
    if (!hwnd) return;
    ChangeWindowMessageFilterEx(hwnd, MsgShow(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgHide(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgState(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgAction(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgHeartbeat(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgRestyle(), MSGFLT_ALLOW, nullptr);
}

}  // namespace ttime_toolbar
