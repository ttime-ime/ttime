#pragma once

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Shared messages between TTimeTSF.dll (client) and TTime.exe --dictionary (host).
// Show/Lookup use WM_COPYDATA (strings); Hide/Closed use registered window messages.
namespace ttime_dictionary {

// Bump the suffix if the host protocol changes so a TIP never talks to an old blank host.
constexpr wchar_t kHostClassName[] = L"TTimeDictionaryHost.2";
constexpr wchar_t kCallbackClassName[] = L"TTimeDictionaryCallback.2";
constexpr wchar_t kHostMutexName[] = L"Local\\TTimeDictionaryHostSingleton.2";

constexpr wchar_t kMsgHideName[] = L"TTime.Dictionary.Hide";
constexpr wchar_t kMsgClosedName[] = L"TTime.Dictionary.Closed";
constexpr wchar_t kMsgHeartbeatName[] = L"TTime.Dictionary.Heartbeat";
// Host → TIP: open another navigator tab. wParam = PanelTab index (0 Symbols, 1 Stacker).
constexpr wchar_t kMsgOpenTabName[] = L"TTime.Dictionary.OpenTab";

constexpr uint32_t kPayloadVersion = 1;
constexpr uint32_t kFlagBrutal = 1u;

// COPYDATASTRUCT::dwData
constexpr ULONG_PTR kCopyShow = 1;
constexpr ULONG_PTR kCopyLookup = 2;

#pragma pack(push, 1)
struct PayloadHeader {
    uint32_t version = kPayloadVersion;
    uint32_t flags = 0;
    int32_t anchorX = 0;
    int32_t anchorY = 0;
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
    ChangeWindowMessageFilterEx(hwnd, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
}

inline void AppendWideZ(std::vector<uint8_t> *buf, const std::wstring &s) {
    const size_t n = (s.size() + 1) * sizeof(wchar_t);
    const size_t at = buf->size();
    buf->resize(at + n);
    std::memcpy(buf->data() + at, s.c_str(), n);
}

inline std::vector<uint8_t> PackPayload(uint32_t flags, int anchorX, int anchorY,
                                        const std::wstring &url, const std::wstring &term) {
    PayloadHeader h{};
    h.version = kPayloadVersion;
    h.flags = flags;
    h.anchorX = anchorX;
    h.anchorY = anchorY;
    std::vector<uint8_t> buf(sizeof(h));
    std::memcpy(buf.data(), &h, sizeof(h));
    AppendWideZ(&buf, url);
    AppendWideZ(&buf, term);
    return buf;
}

inline bool UnpackPayload(const void *data, DWORD cb, PayloadHeader *outHeader,
                          std::wstring *outUrl, std::wstring *outTerm) {
    if (!data || !outHeader || !outUrl || !outTerm) return false;
    if (cb < sizeof(PayloadHeader)) return false;
    std::memcpy(outHeader, data, sizeof(PayloadHeader));
    if (outHeader->version != kPayloadVersion) return false;

    const uint8_t *p = static_cast<const uint8_t *>(data) + sizeof(PayloadHeader);
    const uint8_t *end = static_cast<const uint8_t *>(data) + cb;

    auto readWideZ = [&](std::wstring *out) -> bool {
        if (p >= end) return false;
        const wchar_t *w = reinterpret_cast<const wchar_t *>(p);
        const size_t maxChars = static_cast<size_t>(end - p) / sizeof(wchar_t);
        size_t len = 0;
        while (len < maxChars && w[len] != L'\0') ++len;
        if (len >= maxChars) return false;
        out->assign(w, len);
        p += (len + 1) * sizeof(wchar_t);
        return true;
    };

    return readWideZ(outUrl) && readWideZ(outTerm);
}

}  // namespace ttime_dictionary
