#include "ToolbarHost.h"

#include "Settings.h"
#include "ToolbarIpc.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace ttime_toolbar {
namespace {

constexpr UINT_PTR kIdleTimerId = 1;
constexpr UINT kIdleMs = 3 * 60 * 1000;  // exit only after quiet idle; never on hide
constexpr int kMarginLogical = 16;

// Brand colours (macOS Toolbar / Theme).
constexpr uint8_t kBarR = 0xE4, kBarG = 0xBB, kBarB = 0xC5;
constexpr uint8_t kPlumR = 0xA8, kPlumG = 0x44, kPlumB = 0x5F;
constexpr uint8_t kCreamR = 0xFE, kCreamG = 0xE8, kCreamB = 0xD4;

enum HitId {
    kHitNone = -1,
    kHitTibetan = 0,
    kHitLatin = 1,
    kHitLock = 2,
    kHitSymbols = 3,
    kHitStacker = 4,
    kHitDictionary = 5,
    kHitCount = 6,
};

struct Host {
    HWND hwnd = nullptr;
    HWND ownerCallback = nullptr;
    bool latin = false;
    bool locked = false;
    bool brutal = false;
    bool placed = false;
    int originX = 0;
    int originY = 0;
    int dpi = USER_DEFAULT_SCREEN_DPI;
    int pressed = kHitNone;
    RECT hits[kHitCount] = {};
    int winW = 0;
    int winH = 0;
};

Host g;

UINT GetWindowDpi(HWND hwnd) {
    using Fn = UINT(WINAPI *)(HWND);
    static Fn fn = nullptr;
    static bool looked = false;
    if (!looked) {
        looked = true;
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll"))
            fn = reinterpret_cast<Fn>(GetProcAddress(user32, "GetDpiForWindow"));
    }
    if (fn && hwnd) return fn(hwnd);
    return USER_DEFAULT_SCREEN_DPI;
}

double Scale() { return g.dpi / 96.0; }
int S(double logical) { return static_cast<int>(std::lround(logical * Scale())); }

void Premul(uint8_t *p, uint8_t b, uint8_t gch, uint8_t r, double coverage) {
    const uint8_t a = static_cast<uint8_t>(std::lround(255.0 * coverage));
    p[0] = static_cast<uint8_t>(std::lround(b * coverage));
    p[1] = static_cast<uint8_t>(std::lround(gch * coverage));
    p[2] = static_cast<uint8_t>(std::lround(r * coverage));
    p[3] = a;
}

double RoundedRectCoverage(double px, double py, double w, double h, double r) {
    if (r < 0.5) {
        return (px >= 0 && py >= 0 && px < w && py < h) ? 1.0 : 0.0;
    }
    const double cx = std::clamp(px, r, w - r);
    const double cy = std::clamp(py, r, h - r);
    const bool corner = (px < r || px > w - r) && (py < r || py > h - r);
    double signedDist;
    if (corner) {
        const double dx = px - cx;
        const double dy = py - cy;
        signedDist = r - std::sqrt(dx * dx + dy * dy);
    } else {
        signedDist = std::min({px, py, w - px, h - py});
    }
    return std::clamp(signedDist + 0.5, 0.0, 1.0);
}

void FillRounded(uint8_t *bits, int strideW, int dstX, int dstY, int bw, int bh, double radius,
                 uint8_t b, uint8_t gch, uint8_t r, double opacity = 1.0) {
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const double cov = RoundedRectCoverage(x + 0.5, y + 0.5, bw, bh, radius) * opacity;
            if (cov <= 0) continue;
            const int dx = dstX + x;
            const int dy = dstY + y;
            if (dx < 0 || dy < 0 || dx >= strideW) continue;
            uint8_t *p = bits + (dy * strideW + dx) * 4;
            // Over opaque or empty: replace with premultiplied fill.
            Premul(p, b, gch, r, cov);
        }
    }
}

void BlendRect(uint8_t *bits, int strideW, int dstX, int dstY, int bw, int bh, uint8_t b,
               uint8_t gch, uint8_t r, double opacity) {
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const int dx = dstX + x;
            const int dy = dstY + y;
            if (dx < 0 || dy < 0 || dx >= strideW) continue;
            uint8_t *p = bits + (dy * strideW + dx) * 4;
            const double sa = 255.0 * opacity;
            const double inv = (255.0 - sa) / 255.0;
            p[0] = static_cast<uint8_t>(std::clamp(b * opacity + p[0] * inv, 0.0, 255.0));
            p[1] = static_cast<uint8_t>(std::clamp(gch * opacity + p[1] * inv, 0.0, 255.0));
            p[2] = static_cast<uint8_t>(std::clamp(r * opacity + p[2] * inv, 0.0, 255.0));
            p[3] = static_cast<uint8_t>(std::clamp(sa + p[3] * inv, 0.0, 255.0));
        }
    }
}

HFONT MakeFont(int px, bool bold) {
    return CreateFontW(px, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

HFONT MakeTibetanFont(int px) {
    return CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Noto Serif Tibetan");
}

HFONT MakeIconFont(int px) {
    return CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets");
}

void DrawTextOnto(uint8_t *bits, int winW, int winH, const RECT &rc, const wchar_t *text,
                  HFONT font, COLORREF color, double opacity = 1.0) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    const int tw = rc.right - rc.left;
    const int th = rc.bottom - rc.top;
    if (tw <= 0 || th <= 0) return;
    bi.bmiHeader.biWidth = tw;
    bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *tb = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &tb, nullptr, 0);
    if (!dib || !tb) return;
    HDC mem = CreateCompatibleDC(nullptr);
    HGDIOBJ oldBmp = SelectObject(mem, dib);
    HGDIOBJ oldFont = SelectObject(mem, font);
    // Clear to transparent black.
    std::memset(tb, 0, static_cast<size_t>(tw * th * 4));
    SetBkMode(mem, TRANSPARENT);
    // Always draw white on black so coverage is luminance; tint when blending.
    SetTextColor(mem, RGB(255, 255, 255));
    RECT local = {0, 0, tw, th};
    DrawTextW(mem, text, -1, &local, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(mem, oldFont);
    SelectObject(mem, oldBmp);
    DeleteDC(mem);

    auto *src = static_cast<uint8_t *>(tb);
    const uint8_t rb = GetBValue(color);
    const uint8_t rg = GetGValue(color);
    const uint8_t rr = GetRValue(color);
    for (int y = 0; y < th; ++y) {
        for (int x = 0; x < tw; ++x) {
            uint8_t *s = src + (y * tw + x) * 4;
            const int ink = std::max({s[0], s[1], s[2]});
            if (ink < 8) continue;
            const double cov = std::clamp(ink / 255.0, 0.0, 1.0) * opacity;
            const int dx = rc.left + x;
            const int dy = rc.top + y;
            if (dx < 0 || dy < 0 || dx >= winW || dy >= winH) continue;
            uint8_t *d = bits + (dy * winW + dx) * 4;
            const double sa = 255.0 * cov;
            const double inv = (255.0 - sa) / 255.0;
            d[0] = static_cast<uint8_t>(std::clamp(rb * cov + d[0] * inv, 0.0, 255.0));
            d[1] = static_cast<uint8_t>(std::clamp(rg * cov + d[1] * inv, 0.0, 255.0));
            d[2] = static_cast<uint8_t>(std::clamp(rr * cov + d[2] * inv, 0.0, 255.0));
            d[3] = static_cast<uint8_t>(std::clamp(sa + d[3] * inv, 0.0, 255.0));
        }
    }
    DeleteObject(dib);
}

void TouchIdle() {
    if (g.hwnd) SetTimer(g.hwnd, kIdleTimerId, kIdleMs, nullptr);
}

void SaveOrigin() {
    ttime_settings::SetDword(L"ToolbarX", static_cast<DWORD>(g.originX));
    ttime_settings::SetDword(L"ToolbarY", static_cast<DWORD>(g.originY));
}

void LoadOriginOrDefault(int w, int h) {
    bool haveX = false, haveY = false;
    // Missing keys → default bottom-right.
    DWORD x = 0, y = 0, size = sizeof(DWORD);
    if (RegGetValueW(HKEY_CURRENT_USER, ttime_settings::kRoot, L"ToolbarX", RRF_RT_REG_DWORD,
                     nullptr, &x, &size) == ERROR_SUCCESS) {
        haveX = true;
        g.originX = static_cast<int>(x);
    }
    size = sizeof(DWORD);
    if (RegGetValueW(HKEY_CURRENT_USER, ttime_settings::kRoot, L"ToolbarY", RRF_RT_REG_DWORD,
                     nullptr, &y, &size) == ERROR_SUCCESS) {
        haveY = true;
        g.originY = static_cast<int>(y);
    }
    if (!haveX || !haveY) {
        POINT pt = {};
        GetCursorPos(&pt);
        MONITORINFO mi = {sizeof(mi)};
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
        if (GetMonitorInfoW(mon, &mi)) {
            g.originX = mi.rcWork.right - w - S(kMarginLogical);
            g.originY = mi.rcWork.bottom - h - S(kMarginLogical);
        } else {
            g.originX = 40;
            g.originY = 40;
        }
    }
    // Clamp onto a visible work area if the saved screen is gone.
    RECT frame = {g.originX, g.originY, g.originX + w, g.originY + h};
    HMONITOR mon = MonitorFromRect(&frame, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    if (GetMonitorInfoW(mon, &mi)) {
        if (frame.right > mi.rcWork.right) g.originX = mi.rcWork.right - w - S(kMarginLogical);
        if (frame.bottom > mi.rcWork.bottom) g.originY = mi.rcWork.bottom - h - S(kMarginLogical);
        if (g.originX < mi.rcWork.left) g.originX = mi.rcWork.left + S(kMarginLogical);
        if (g.originY < mi.rcWork.top) g.originY = mi.rcWork.top + S(kMarginLogical);
    }
    g.placed = true;
}

void SendAction(Action action) {
    if (!g.ownerCallback || !IsWindow(g.ownerCallback)) return;
    PostMessageW(g.ownerCallback, MsgAction(), static_cast<WPARAM>(action), 0);
}

void LayoutAndPaint() {
    if (!g.hwnd) return;

    const bool brutal = g.brutal;
    const int pad = S(brutal ? 10 : 8);
    const int gap = S(brutal ? 10 : 7);
    const int barH = S(brutal ? 34 : 36);
    const int logoW = S(brutal ? 92 : 110);
    // Bubblegum: paw hangs below the bar a little.
    const int pawExtra = brutal ? 0 : S(8);
    const int btnH = S(28);
    const int modeW = S(40);
    const int toolW = S(38);
    const int lockW = S(28);
    const int controlsW = modeW * 2 + 4 + lockW + toolW * 3 + gap * 4;
    const int winW = pad + logoW + gap + controlsW + pad;
    const int winH = barH + pawExtra;

    g.winW = winW;
    g.winH = winH;

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = winW;
    bi.bmiHeader.biHeight = -winH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bitsPtr = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bitsPtr, nullptr, 0);
    if (!dib || !bitsPtr) return;
    auto *bits = static_cast<uint8_t *>(bitsPtr);
    std::memset(bits, 0, static_cast<size_t>(winW * winH * 4));

    const double radius = brutal ? S(2) : S(11);
    if (brutal) {
        // White/black follows system light/dark for brutalist paper.
        bool dark = false;
        DWORD appsLight = 1;
        DWORD sz = sizeof(appsLight);
        RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &appsLight, &sz);
        dark = (appsLight == 0);
        const uint8_t paper = dark ? 20 : 255;
        const uint8_t ink = dark ? 240 : 16;
        FillRounded(bits, winW, 0, 0, winW, barH, radius, paper, paper, paper);
        // Hairline border.
        for (int y = 0; y < barH; ++y) {
            for (int x = 0; x < winW; ++x) {
                const double cov = RoundedRectCoverage(x + 0.5, y + 0.5, winW, barH, radius);
                if (cov <= 0) continue;
                const double edge = RoundedRectCoverage(x + 0.5, y + 0.5, winW, barH, radius);
                const bool onEdge = (x < 1 || y < 1 || x >= winW - 1 || y >= barH - 1);
                if (!onEdge) continue;
                uint8_t *p = bits + (y * winW + x) * 4;
                Premul(p, ink, ink, ink, edge);
            }
        }
        (void)ink;
    } else {
        FillRounded(bits, winW, 0, 0, winW, barH, radius, kBarB, kBarG, kBarR);
    }

    // Hit targets and control drawing.
    const int cy = barH / 2;
    int x = pad + logoW + gap;

    auto setHit = [&](int id, int bx, int by, int bw, int bh) {
        g.hits[id] = {bx, by, bx + bw, by + bh};
    };

    // Logo text (PNG optional later).
    {
        RECT logoRc = {pad, 0, pad + logoW, barH};
        HFONT logoFont = MakeFont(S(brutal ? 14 : 18), true);
        COLORREF col =
            brutal ? RGB(16, 16, 16) : RGB(kPlumR, kPlumG, kPlumB);
        // Prefer system dark ink for brutal when AppsUseLightTheme=0 — approximate.
        DrawTextOnto(bits, winW, winH, logoRc, L"T-Time", logoFont, col);
        DeleteObject(logoFont);
        if (!brutal) {
            // Tiny paw blob under the logo end.
            const int pawX = pad + logoW - S(18);
            const int pawY = barH - S(2);
            FillRounded(bits, winW, pawX, pawY, S(14), S(10), S(5), kBarB, kBarG, kBarR, 1.0);
        }
    }

    const int btnY = cy - btnH / 2;

    // Mode pill background.
    const int pillX = x;
    const int pillW = modeW * 2 + 4;
    const int pillH = btnH;
    if (brutal) {
        // outlined pill
    } else {
        BlendRect(bits, winW, pillX, btnY, pillW, pillH, kCreamB, kCreamG, kCreamR, 0.55);
        FillRounded(bits, winW, pillX, btnY, pillW, pillH, S(10), kCreamB, kCreamG, kCreamR, 0.55);
    }
    setHit(kHitTibetan, x, btnY, modeW, btnH);
    setHit(kHitLatin, x + modeW + 2, btnY, modeW, btnH);

    auto paintMode = [&](int id, const wchar_t *label, bool selected, bool tibetan) {
        const RECT &rc = g.hits[id];
        if (selected) {
            if (brutal) {
                FillRounded(bits, winW, rc.left, rc.top, modeW, btnH, S(2), 16, 16, 16);
            } else {
                FillRounded(bits, winW, rc.left, rc.top, modeW, btnH, S(8), kPlumB, kPlumG, kPlumR);
            }
        }
        COLORREF fg =
            selected ? (brutal ? RGB(255, 255, 255) : RGB(255, 255, 255))
                     : (brutal ? RGB(16, 16, 16) : RGB(kPlumR, kPlumG, kPlumB));
        HFONT f = tibetan ? MakeTibetanFont(S(15)) : MakeFont(S(14), true);
        // Fallback if Noto missing.
        DrawTextOnto(bits, winW, winH, rc, label, f, fg);
        DeleteObject(f);
    };
    paintMode(kHitTibetan, L"\x0F56\x0F7C\x0F51", !g.latin, true);
    paintMode(kHitLatin, L"A", g.latin, false);
    x += pillW + gap;

    // Lock
    setHit(kHitLock, x, btnY, lockW, btnH);
    {
        HFONT f = MakeIconFont(S(14));
        // E72E lock, E785 unlock (Segoe MDL2)
        const wchar_t *glyph = g.locked ? L"\xE72E" : L"\xE785";
        COLORREF col = brutal ? RGB(16, 16, 16) : RGB(kPlumR, kPlumG, kPlumB);
        DrawTextOnto(bits, winW, winH, g.hits[kHitLock], glyph, f, col, g.locked ? 1.0 : 0.65);
        DeleteObject(f);
    }
    x += lockW + gap;

    auto paintTool = [&](int id, const wchar_t *label, bool tibetan, bool enabled) {
        setHit(id, x, btnY, toolW, btnH);
        if (!brutal) {
            FillRounded(bits, winW, x, btnY, toolW, btnH, S(8), kCreamB, kCreamG, kCreamR, 0.75);
        } else {
            // border only — already have bar; subtle fill skip
        }
        COLORREF col = brutal ? RGB(16, 16, 16) : RGB(kPlumR, kPlumG, kPlumB);
        HFONT f = tibetan ? MakeTibetanFont(S(16)) : MakeFont(S(14), false);
        DrawTextOnto(bits, winW, winH, g.hits[id], label, f, col, enabled ? 1.0 : 0.4);
        DeleteObject(f);
        x += toolW + gap;
    };
    paintTool(kHitSymbols, L"\x0F04", true, true);
    paintTool(kHitStacker, L"\x0F40\x0FB5", true, true);
    paintTool(kHitDictionary, L"\x0F5A\x0F72\x0F42", true, false);  // dead link

    if (!g.placed) LoadOriginOrDefault(winW, winH);

    POINT topLeft = {g.originX, g.originY};
    SIZE size = {winW, winH};
    POINT src = {0, 0};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    HDC mem = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(mem, dib);
    UpdateLayeredWindow(g.hwnd, nullptr, &topLeft, &size, mem, &src, 0, &blend, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(dib);
}

int HitTest(int clientX, int clientY) {
    POINT p = {clientX, clientY};
    for (int i = 0; i < kHitCount; ++i) {
        if (PtInRect(&g.hits[i], p)) return i;
    }
    return kHitNone;
}

void ShowBar() {
    TouchIdle();
    if (!IsWindowVisible(g.hwnd)) {
        LayoutAndPaint();
        SetWindowPos(g.hwnd, HWND_TOPMOST, g.originX, g.originY, g.winW, g.winH,
                     SWP_SHOWWINDOW | SWP_NOACTIVATE);
    } else {
        LayoutAndPaint();
    }
}

void HideBar() {
    TouchIdle();
    ShowWindow(g.hwnd, SW_HIDE);
}

void ApplyState(WPARAM w, HWND callback) {
    TouchIdle();
    if (callback && IsWindow(callback)) g.ownerCallback = callback;
    bool latin = false, locked = false, brutal = false;
    UnpackState(w, &latin, &locked, &brutal);
    const bool styleChanged = (brutal != g.brutal);
    g.latin = latin;
    g.locked = locked;
    g.brutal = brutal;
    if (styleChanged) g.placed = g.placed;  // keep position
    if (IsWindowVisible(g.hwnd)) LayoutAndPaint();
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == MsgShow()) {
        if (lParam && IsWindow(reinterpret_cast<HWND>(lParam)))
            g.ownerCallback = reinterpret_cast<HWND>(lParam);
        ApplyState(wParam, g.ownerCallback);
        ShowBar();
        return 0;
    }
    if (msg == MsgHide()) {
        HideBar();
        return 0;
    }
    if (msg == MsgState()) {
        ApplyState(wParam, reinterpret_cast<HWND>(lParam));
        return 0;
    }
    if (msg == MsgHeartbeat()) {
        TouchIdle();
        if (lParam && IsWindow(reinterpret_cast<HWND>(lParam)))
            g.ownerCallback = reinterpret_cast<HWND>(lParam);
        return 0;
    }

    switch (msg) {
    case WM_CREATE:
        AllowCustomMessages(hwnd);
        TouchIdle();
        return 0;
    case WM_TIMER:
        if (wParam == kIdleTimerId) {
            if (!IsWindowVisible(hwnd)) {
                // Quiet and hidden: exit so we do not linger forever.
                PostQuitMessage(0);
            } else {
                TouchIdle();  // still visible — keep alive
            }
        }
        return 0;
    case WM_NCHITTEST: {
        POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd, &pt);
        if (HitTest(pt.x, pt.y) >= 0) return HTCLIENT;
        return HTCAPTION;
    }
    case WM_LBUTTONDOWN: {
        g.pressed = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
    }
    case WM_LBUTTONUP: {
        const int hit = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        const int pressed = g.pressed;
        g.pressed = kHitNone;
        if (hit < 0 || hit != pressed) return 0;
        switch (hit) {
        case kHitTibetan:
            SendAction(kActionTibetan);
            break;
        case kHitLatin:
            SendAction(kActionLatin);
            break;
        case kHitLock:
            SendAction(kActionToggleLock);
            break;
        case kHitSymbols:
            SendAction(kActionSymbols);
            break;
        case kHitStacker:
            SendAction(kActionStacker);
            break;
        case kHitDictionary:
            SendAction(kActionDictionary);  // TIP treats as stub
            break;
        default:
            break;
        }
        return 0;
    }
    case WM_EXITSIZEMOVE: {
        RECT rc = {};
        GetWindowRect(hwnd, &rc);
        g.originX = rc.left;
        g.originY = rc.top;
        SaveOrigin();
        LayoutAndPaint();
        return 0;
    }
    case WM_DISPLAYCHANGE:
        g.dpi = static_cast<int>(GetWindowDpi(hwnd));
        if (IsWindowVisible(hwnd)) LayoutAndPaint();
        return 0;
    case WM_DPICHANGED: {
        g.dpi = HIWORD(wParam);
        const RECT *suggested = reinterpret_cast<const RECT *>(lParam);
        if (suggested) {
            g.originX = suggested->left;
            g.originY = suggested->top;
        }
        if (IsWindowVisible(hwnd)) LayoutAndPaint();
        return 0;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_DESTROY:
        KillTimer(hwnd, kIdleTimerId);
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

int RunToolbarHost(HINSTANCE instance) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kHostMutexName);
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // Another host is already warm; exit quietly.
        CloseHandle(mutex);
        return 0;
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kHostClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);

    g = {};
    g.dpi = USER_DEFAULT_SCREEN_DPI;
    g.brutal = (ttime_settings::Style() == ttime_settings::kStyleBrutal);

    g.hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kHostClassName,
        L"T-Time Toolbar", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, instance, nullptr);
    if (!g.hwnd) {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
        return 1;
    }

    g.dpi = static_cast<int>(GetWindowDpi(g.hwnd));

    ShowWindow(g.hwnd, SW_HIDE);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g.hwnd) DestroyWindow(g.hwnd);
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}

}  // namespace ttime_toolbar
