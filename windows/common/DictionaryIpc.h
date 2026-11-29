#pragma once

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Shared messages between TTimeTSF.dll (client) and the navigator window, TTime.exe
// --dictionary (host): the one window whose tabs are Symbols, Stacker and Dictionary.
// Show / Lookup / Key go to the host and Insert comes back as WM_COPYDATA; Hide,
// Closed and OpenTab are registered window messages.
namespace ttime_dictionary {

// Bump the suffix if the host protocol changes so a TIP never talks to an old blank host.
constexpr wchar_t kHostClassName[] = L"TTimeNavigatorHost.4";
constexpr wchar_t kCallbackClassName[] = L"TTimeNavigatorCallback.4";
constexpr wchar_t kHostMutexName[] = L"Local\\TTimeNavigatorHostSingleton.4";

constexpr wchar_t kMsgHideName[] = L"TTime.Dictionary.Hide";
constexpr wchar_t kMsgClosedName[] = L"TTime.Dictionary.Closed";
constexpr wchar_t kMsgHeartbeatName[] = L"TTime.Dictionary.Heartbeat";
// Host → TIP: the user chose another tab (its header, or Tab). wParam = PanelTab index.
// The TIP answers with a Show for that tab, with the document's context.
constexpr wchar_t kMsgOpenTabName[] = L"TTime.Dictionary.OpenTab";
// Settings → host: re-read Style from HKCU and redraw the open tab.
constexpr wchar_t kMsgRestyleName[] = L"TTime.Dictionary.Restyle";

constexpr uint32_t kPayloadVersion = 3;
constexpr uint32_t kFlagBrutal = 1u;

// COPYDATASTRUCT::dwData
constexpr ULONG_PTR kCopyShow = 1;    // TIP → host: show a tab (PayloadHeader + Request)
constexpr ULONG_PTR kCopyLookup = 2;  // TIP → host: same, without opening a closed window
constexpr ULONG_PTR kCopyKey = 3;     // TIP → host: a key for the tab on show (KeyPayload);
                                      // the reply (TRUE) says it was used
constexpr ULONG_PTR kCopyInsert = 4;  // host → TIP: text to insert (InsertHeader + text)

constexpr uint32_t kKeyShift = 1u;

// Where inserted text came from: the TIP commits each its own way.
constexpr uint32_t kInsertSymbol = 0;
constexpr uint32_t kInsertStack = 1;

#pragma pack(push, 1)
struct PayloadHeader {
    uint32_t version = kPayloadVersion;
    uint32_t flags = 0;
    int32_t anchorX = 0;
    int32_t anchorY = 0;
    int32_t tab = 0;  // PanelTab
};

struct KeyPayload {
    uint32_t version = kPayloadVersion;
    uint32_t vk = 0;
    uint32_t flags = 0;  // kKeyShift
    // What the key types on the Latin layout, UTF-8 ("" for none): worked out in the
    // application, which has the keyboard state.
    char typed[16] = {};
};

struct InsertHeader {
    uint32_t version = kPayloadVersion;
    uint32_t kind = kInsertSymbol;
    // Followed by the text, UTF-16, NUL-terminated.
};
#pragma pack(pop)

inline UINT MsgHide() {
    static const UINT m = RegisterWindowMessageW(kMsgHideName);
    return m;
}
inline UINT MsgClosed() {
    static const UINT m = RegisterWindowMessageW(kMsgClosedName);
    return m;
}
inline UINT MsgHeartbeat() {
    static const UINT m = RegisterWindowMessageW(kMsgHeartbeatName);
    return m;
}
inline UINT MsgOpenTab() {
    static const UINT m = RegisterWindowMessageW(kMsgOpenTabName);
    return m;
}
inline UINT MsgRestyle() {
    static const UINT m = RegisterWindowMessageW(kMsgRestyleName);
    return m;
}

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

inline void AllowCustomMessages(HWND hwnd) {
    if (!hwnd) return;
    ChangeWindowMessageFilterEx(hwnd, MsgHide(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgClosed(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgHeartbeat(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgOpenTab(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, MsgRestyle(), MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
}

inline void AppendWideZ(std::vector<uint8_t> *buf, const std::wstring &s) {
    const size_t n = (s.size() + 1) * sizeof(wchar_t);
    const size_t at = buf->size();
    buf->resize(at + n);
    std::memcpy(buf->data() + at, s.c_str(), n);
}

// What the TIP sends: the website URL and term (for the website view), and the text
// around the caret (for the native view, which finds the word there itself).
struct Request {
    std::wstring url;
    std::wstring term;
    std::wstring selection;
    std::wstring before;
    std::wstring after;
};

inline std::vector<uint8_t> PackPayload(uint32_t flags, int anchorX, int anchorY, int tab,
                                        const Request &r) {
    PayloadHeader h{};
    h.version = kPayloadVersion;
    h.flags = flags;
    h.anchorX = anchorX;
    h.anchorY = anchorY;
    h.tab = tab;
    std::vector<uint8_t> buf(sizeof(h));
    std::memcpy(buf.data(), &h, sizeof(h));
    for (const std::wstring *s : {&r.url, &r.term, &r.selection, &r.before, &r.after}) {
        AppendWideZ(&buf, *s);
    }
    return buf;
}

inline bool UnpackPayload(const void *data, DWORD cb, PayloadHeader *outHeader, Request *out) {
    if (!data || !outHeader || !out) return false;
    if (cb < sizeof(PayloadHeader)) return false;
    std::memcpy(outHeader, data, sizeof(PayloadHeader));
    if (outHeader->version != kPayloadVersion) return false;

    const uint8_t *p = static_cast<const uint8_t *>(data) + sizeof(PayloadHeader);
    const uint8_t *end = static_cast<const uint8_t *>(data) + cb;

    auto readWideZ = [&](std::wstring *s) -> bool {
        if (p >= end) return false;
        const wchar_t *w = reinterpret_cast<const wchar_t *>(p);
        const size_t maxChars = static_cast<size_t>(end - p) / sizeof(wchar_t);
        size_t len = 0;
        while (len < maxChars && w[len] != L'\0') ++len;
        if (len >= maxChars) return false;
        s->assign(w, len);
        p += (len + 1) * sizeof(wchar_t);
        return true;
    };

    return readWideZ(&out->url) && readWideZ(&out->term) && readWideZ(&out->selection) &&
           readWideZ(&out->before) && readWideZ(&out->after);
}

inline std::vector<uint8_t> PackInsert(uint32_t kind, const std::wstring &text) {
    InsertHeader h{};
    h.kind = kind;
    std::vector<uint8_t> buf(sizeof(h));
    std::memcpy(buf.data(), &h, sizeof(h));
    AppendWideZ(&buf, text);
    return buf;
}

inline bool UnpackInsert(const void *data, DWORD cb, uint32_t *kind, std::wstring *text) {
    if (!data || cb < sizeof(InsertHeader) + sizeof(wchar_t)) return false;
    InsertHeader h{};
    std::memcpy(&h, data, sizeof(h));
    if (h.version != kPayloadVersion) return false;
    const wchar_t *w = reinterpret_cast<const wchar_t *>(static_cast<const uint8_t *>(data) +
                                                         sizeof(InsertHeader));
    const size_t maxChars = (cb - sizeof(InsertHeader)) / sizeof(wchar_t);
    size_t len = 0;
    while (len < maxChars && w[len] != L'\0') ++len;
    if (len >= maxChars) return false;
    *kind = h.kind;
    text->assign(w, len);
    return true;
}

}  // namespace ttime_dictionary
