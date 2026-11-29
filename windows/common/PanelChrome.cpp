#include "PanelChrome.h"

#include "Settings.h"

#include <dwmapi.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace ttime_panel {
namespace {

constexpr wchar_t kNavX[] = L"NavigatorX";
constexpr wchar_t kNavY[] = L"NavigatorY";

Color Hex(uint32_t rgb) {
    return {static_cast<uint8_t>((rgb >> 16) & 0xFF), static_cast<uint8_t>((rgb >> 8) & 0xFF),
            static_cast<uint8_t>(rgb & 0xFF)};
}

Color Pick(bool dark, uint32_t light, uint32_t darkHex) {
    return Hex(dark ? darkHex : light);
}

const wchar_t *HeightKey(PanelTab tab) {
    switch (tab) {
    case PanelTab::Symbols:
        return L"NavigatorHeight.0";
    case PanelTab::Stacker:
        return L"NavigatorHeight.1";
    case PanelTab::Dictionary:
        return L"NavigatorHeight.2";
    }
    return L"NavigatorHeight.0";
}

bool g_fontsLoaded = false;

}  // namespace

const wchar_t *TabTitle(PanelTab tab) {
    switch (tab) {
    case PanelTab::Symbols:
        return L"Symbols";
    case PanelTab::Stacker:
        return L"Stacker";
    case PanelTab::Dictionary:
        return L"Dictionary";
    }
    return L"Symbols";
}

PanelTab NextTab(PanelTab tab) {
    return static_cast<PanelTab>((static_cast<int>(tab) + 1) % kTabCount);
}

PanelTab TabFromIndex(int index) {
    if (index < 0 || index >= kTabCount) return PanelTab::Symbols;
    return static_cast<PanelTab>(index);
}

bool IsBrutalStyle() { return ttime_settings::Style() == ttime_settings::kStyleBrutal; }

bool SystemDark() {
    DWORD appsLight = 1;
    DWORD sz = sizeof(appsLight);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &appsLight, &sz);
    return appsLight == 0;
}

int ScalePx(int logical, int dpi) {
    return static_cast<int>(std::lround(logical * (dpi / 96.0)));
}

UINT GetWindowDpiSafe(HWND hwnd) {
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

Theme CurrentTheme() {
    Theme t;
    t.brutal = IsBrutalStyle();
    t.dark = SystemDark();
    if (t.brutal) {
        t.paper = Pick(t.dark, 0xFFFFFF, 0x0E0E0E);
        t.ink = Pick(t.dark, 0x0E0E0E, 0xF2F2F2);
        t.secondaryText = Pick(t.dark, 0x595959, 0xA3A3A3);
        t.mutedText = Pick(t.dark, 0x767676, 0x8A8A8A);
        t.controlBorder = Pick(t.dark, 0xCCCCCC, 0x3D3D3D);
        t.separator = Pick(t.dark, 0xE0E0E0, 0x2A2A2A);
        t.tile = Pick(t.dark, 0xF7F7F7, 0x161616);
        t.surface = Pick(t.dark, 0xFFFFFF, 0x0E0E0E);
        t.accent = t.ink;
        t.selection = t.ink;
        t.selectedInk = Pick(t.dark, 0xFFFFFF, 0x0E0E0E);
        t.selectedCaption = t.selectedInk;
        t.panelBorder = Pick(t.dark, 0xD8D8D8, 0x333333);
        t.dimmedFill = Pick(t.dark, 0xF0F0F0, 0x1A1A1A);
        t.unavailableFill = Pick(t.dark, 0xF2F2F2, 0x141414);
        t.glyphCaption = Pick(t.dark, 0x666666, 0xA3A3A3);
        t.panelRadius = 18;
        t.cellRadius = 5;
    } else {
        t.paper = Pick(t.dark, 0xFBE8EC, 0x302029);
        t.ink = Pick(t.dark, 0x773047, 0xF8DCE4);
        t.secondaryText = Pick(t.dark, 0xA65A72, 0xD5A5B6);
        t.mutedText = Pick(t.dark, 0xC07A90, 0xB88A9A);
        t.controlBorder = Pick(t.dark, 0xEDB2BE, 0x79505F);
        t.separator = Pick(t.dark, 0xEFCBD4, 0x593B48);
        t.tile = Pick(t.dark, 0xFFF0E2, 0x49303B);
        t.surface = Pick(t.dark, 0xFFF8F6, 0x392630);
        t.accent = Pick(t.dark, 0xE98CA4, 0xDF8CA6);
        t.selection = Pick(t.dark, 0xA33D60, 0xAD4267);
        t.selectedInk = Hex(0xFFFFFF);
        t.selectedCaption = Pick(t.dark, 0xFFF0E2, 0xF8DCE4);
        t.panelBorder = Pick(t.dark, 0xE98CA4, 0x79505F);
        t.dimmedFill = Pick(t.dark, 0xF5D6DE, 0x3A2830);
        t.unavailableFill = Pick(t.dark, 0xF3DDE3, 0x35252D);
        t.glyphCaption = t.secondaryText;
        t.panelRadius = 24;
        t.cellRadius = 9;
    }
    return t;
}

void EnsurePanelFonts() {
    if (g_fontsLoaded) return;
    g_fontsLoaded = true;
    const std::wstring dir = FindAssetsDir();
    if (dir.empty()) return;
    const wchar_t *files[] = {L"fonts\\Nunito-Regular.ttf", L"fonts\\Nunito-Medium.ttf",
                              L"fonts\\Nunito-SemiBold.ttf", L"fonts\\Nunito-Bold.ttf",
                              L"fonts\\NotoSerifTibetan.ttf"};
    for (const wchar_t *rel : files) {
        std::wstring path = dir + L"\\" + rel;
        AddFontResourceExW(path.c_str(), FR_PRIVATE, nullptr);
    }
}

HFONT MakeUiFont(int px, bool bold) {
    EnsurePanelFonts();
    if (!IsBrutalStyle()) {
        HFONT nunito =
            CreateFontW(px, 0, 0, 0, bold ? FW_BOLD : FW_SEMIBOLD, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Nunito");
        if (nunito) return nunito;
    }
    return CreateFontW(px, 0, 0, 0, bold ? FW_BOLD : FW_SEMIBOLD, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
}

HFONT MakeSerifFont(int px, bool bold) {
    HFONT f = CreateFontW(px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, L"Didot");
    if (!f) {
        f = CreateFontW(px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_ROMAN, L"Georgia");
    }
    return f;
}

HFONT MakeTibetanFont(int px) {
    EnsurePanelFonts();
    static const wchar_t *kFaces[] = {L"Noto Serif Tibetan", L"Microsoft Himalaya",
                                      L"Noto Sans Tibetan", L"Tibetan Machine Uni"};
    for (const wchar_t *face : kFaces) {
        HFONT f = CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                              DEFAULT_PITCH | FF_DONTCARE, face);
        if (f) return f;
    }
    return MakeUiFont(px, false);
}

void FillRectColor(HDC hdc, const RECT &rc, Color c) {
    HBRUSH br = CreateSolidBrush(c.Ref());
    FillRect(hdc, &rc, br);
    DeleteObject(br);
}

void FillRoundRectColor(HDC hdc, const RECT &rc, int radiusPx, Color fill, Color *border) {
    // Prefer soft AA path (same look as macOS BubbleButton).
    FillRoundRectSoft(hdc, rc, radiusPx, fill, CurrentTheme().paper, border);
}

double RoundedCoverage(double px, double py, double w, double h, double rad) {
    if (rad < 0.5) return (px >= 0 && py >= 0 && px < w && py < h) ? 1.0 : 0.0;
    const double cx = std::clamp(px, rad, w - rad);
    const double cy = std::clamp(py, rad, h - rad);
    const bool corner = (px < rad || px > w - rad) && (py < rad || py > h - rad);
    double signedDist;
    if (corner) {
        const double dx = px - cx;
        const double dy = py - cy;
        signedDist = rad - std::sqrt(dx * dx + dy * dy);
    } else {
        signedDist = std::min({px, py, w - px, h - py});
    }
    return std::clamp(signedDist + 0.5, 0.0, 1.0);
}

void FillRoundRectSoft(HDC hdc, const RECT &rc, int radiusPx, Color fill, Color paper,
                       Color *border) {
    const int bw = rc.right - rc.left;
    const int bh = rc.bottom - rc.top;
    if (bw <= 0 || bh <= 0) return;
    const double rad = (std::max)(1, radiusPx);

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = bw;
    bi.bmiHeader.biHeight = -bh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) return;
    auto *p = static_cast<uint8_t *>(bits);

    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            double cov = RoundedCoverage(x + 0.5, y + 0.5, bw, bh, rad);
            if (border) {
                // 1px ring: outer coverage minus inset.
                const double inner =
                    RoundedCoverage(x + 0.5, y + 0.5, bw, bh, (std::max)(0.5, rad - 1.0));
                const double ring = std::clamp(cov - inner, 0.0, 1.0);
                const double body = inner;
                const double fr = fill.r * body + border->r * ring + paper.r * (1.0 - cov);
                const double fg = fill.g * body + border->g * ring + paper.g * (1.0 - cov);
                const double fb = fill.b * body + border->b * ring + paper.b * (1.0 - cov);
                uint8_t *d = p + (y * bw + x) * 4;
                d[0] = static_cast<uint8_t>(std::lround(fb));
                d[1] = static_cast<uint8_t>(std::lround(fg));
                d[2] = static_cast<uint8_t>(std::lround(fr));
                d[3] = 255;
            } else {
                const double fr = fill.r * cov + paper.r * (1.0 - cov);
                const double fg = fill.g * cov + paper.g * (1.0 - cov);
                const double fb = fill.b * cov + paper.b * (1.0 - cov);
                uint8_t *d = p + (y * bw + x) * 4;
                d[0] = static_cast<uint8_t>(std::lround(fb));
                d[1] = static_cast<uint8_t>(std::lround(fg));
                d[2] = static_cast<uint8_t>(std::lround(fr));
                d[3] = 255;
            }
        }
    }
    HDC mem = CreateCompatibleDC(hdc);
    HGDIOBJ old = SelectObject(mem, dib);
    BitBlt(hdc, rc.left, rc.top, bw, bh, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
    DeleteObject(dib);
}

int BannerHeight(int imageW, int imageH, int drawW, int dpi, bool brutal) {
    if (imageW <= 0 || imageH <= 0 || drawW <= 0) return 0;
    // Box height only — callers must DrawImageContain into (drawW × this), never stretch.
    if (brutal) return ScalePx(120, dpi);
    const int natural = (std::max)(1, drawW * imageH / imageW);
    const int cap = ScalePx(160, dpi);
    return (std::min)(natural, cap);
}

int ContentInset(int dpi) { return ScalePx(22, dpi); }

int HeaderHeight(int dpi) { return ScalePx(IsBrutalStyle() ? 44 : 42, dpi); }

int NavigatorWidth(int dpi) {
    if (IsBrutalStyle()) return ScalePx(520, dpi);
    return ScalePx(550, dpi);
}

int DefaultHeight(PanelTab tab, int dpi) {
    switch (tab) {
    case PanelTab::Symbols:
        return ScalePx(560, dpi);  // banner + several glyph rows
    case PanelTab::Stacker:
        return ScalePx(700, dpi);  // compose header + alphabet
    case PanelTab::Dictionary:
        return ScalePx(640, dpi);
    }
    return ScalePx(560, dpi);
}

int MinHeight(PanelTab tab, int dpi) {
    switch (tab) {
    case PanelTab::Symbols:
        return ScalePx(420, dpi);
    case PanelTab::Stacker:
        return ScalePx(520, dpi);
    case PanelTab::Dictionary:
        return ScalePx(400, dpi);
    }
    return ScalePx(400, dpi);
}

int LoadHeight(PanelTab tab, int dpi) {
    const DWORD remembered = ttime_settings::GetDword(HeightKey(tab), 0);
    const int floor = MinHeight(tab, dpi);
    const int natural = DefaultHeight(tab, dpi);
    int h = remembered > 0 ? static_cast<int>(remembered) : natural;
    if (h < floor) h = floor;
    return h;
}

void SaveHeight(PanelTab tab, int heightPx) {
    if (heightPx > 0) ttime_settings::SetDword(HeightKey(tab), static_cast<DWORD>(heightPx));
}

bool LoadOrigin(int *x, int *y) {
    if (!x || !y) return false;
    const DWORD vx = ttime_settings::GetDword(kNavX, 0xFFFFFFFFu);
    const DWORD vy = ttime_settings::GetDword(kNavY, 0xFFFFFFFFu);
    if (vx == 0xFFFFFFFFu || vy == 0xFFFFFFFFu) return false;
    *x = static_cast<int>(vx);
    *y = static_cast<int>(vy);
    return true;
}

void SaveOrigin(int x, int y) {
    ttime_settings::SetDword(kNavX, static_cast<DWORD>(x));
    ttime_settings::SetDword(kNavY, static_cast<DWORD>(y));
}

void PlaceWindow(HWND hwnd, int w, int h) {
    if (!hwnd || w <= 0 || h <= 0) return;
    int x = 0, y = 0;
    bool have = LoadOrigin(&x, &y);
    POINT probe = {x, y};
    if (!have) {
        POINT cursor = {};
        GetCursorPos(&cursor);
        probe = cursor;
    }
    HMONITOR mon = MonitorFromPoint(probe, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    if (!GetMonitorInfoW(mon, &mi)) {
        SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        ApplyRoundedCorners(hwnd);
        return;
    }
    const RECT &wa = mi.rcWork;
    if (!have) {
        x = wa.left + (wa.right - wa.left - w) / 2;
        y = wa.top + (wa.bottom - wa.top - h) / 2;
    }
    const int margin = ScalePx(8, GetWindowDpiSafe(hwnd));
    if (x + w > wa.right) x = wa.right - w - margin;
    if (y + h > wa.bottom) y = wa.bottom - h - margin;
    if (x < wa.left) x = wa.left + margin;
    if (y < wa.top) y = wa.top + margin;
    SaveOrigin(x, y);
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    ApplyRoundedCorners(hwnd);
}

void SaveWindowOrigin(HWND hwnd) {
    if (!hwnd || !IsWindowVisible(hwnd)) return;
    RECT rc = {};
    if (!GetWindowRect(hwnd, &rc)) return;
    SaveOrigin(rc.left, rc.top);
}

void ApplyRoundedCorners(HWND hwnd) {
    if (!hwnd) return;
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif
    DWORD pref = DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof(pref));
}

void LayoutHeader(int clientW, int dpi, HeaderMetrics *out) {
    if (!out) return;
    *out = {};
    out->headerH = HeaderHeight(dpi);
    const bool brutal = IsBrutalStyle();
    const int pad = ContentInset(dpi);
    const int gap = ScalePx(brutal ? 14 : 8, dpi);
    const int pillH = ScalePx(32, dpi);
    const int pillW = ScalePx(brutal ? 88 : 100, dpi);
    const int closeW = ScalePx(32, dpi);
    const int top = (out->headerH - pillH) / 2;

    int x = pad;
    if (brutal) {
        out->wordmarkRc = {x, 0, x + ScalePx(72, dpi), out->headerH};
        x = out->wordmarkRc.right + ScalePx(12, dpi);
    }
    for (int i = 0; i < kTabCount; ++i) {
        out->tabRc[i] = {x, top, x + pillW, top + pillH};
        x += pillW + gap;
    }
    out->closeRc = {clientW - pad - closeW, (out->headerH - closeW) / 2, clientW - pad,
                    (out->headerH - closeW) / 2 + closeW};
}

void PaintHeader(HDC hdc, int clientW, int dpi, PanelTab selected) {
    EnsurePanelFonts();
    const Theme th = CurrentTheme();
    HeaderMetrics m{};
    LayoutHeader(clientW, dpi, &m);

    RECT headerRc = {0, 0, clientW, m.headerH};
    FillRectColor(hdc, headerRc, th.paper);

    if (th.brutal) {
        HFONT word = MakeSerifFont(ScalePx(22, dpi), false);
        HGDIOBJ old = SelectObject(hdc, word);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, th.ink.Ref());
        DrawTextW(hdc, L"T-Time", -1, &m.wordmarkRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, old);
        DeleteObject(word);
        // Vertical rule after wordmark.
        HPEN pen = CreatePen(PS_SOLID, 1, th.separator.Ref());
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        const int rx = m.wordmarkRc.right + ScalePx(6, dpi);
        MoveToEx(hdc, rx, ScalePx(8, dpi), nullptr);
        LineTo(hdc, rx, m.headerH - ScalePx(8, dpi));
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
    }

    HFONT tabFont =
        th.brutal ? MakeSerifFont(ScalePx(17, dpi), false) : MakeUiFont(ScalePx(15, dpi), true);
    HGDIOBJ oldFont = SelectObject(hdc, tabFont);
    SetBkMode(hdc, TRANSPARENT);

    for (int i = 0; i < kTabCount; ++i) {
        const bool on = static_cast<int>(selected) == i;
        if (th.brutal) {
            SetTextColor(hdc, on ? th.ink.Ref() : th.secondaryText.Ref());
            DrawTextW(hdc, TabTitle(TabFromIndex(i)), -1, &m.tabRc[i],
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        } else {
            Color fill = on ? th.selection : th.surface;
            Color border = th.controlBorder;
            FillRoundRectColor(hdc, m.tabRc[i], ScalePx(13, dpi), fill, on ? nullptr : &border);
            SetTextColor(hdc, on ? th.selectedInk.Ref() : th.ink.Ref());
            DrawTextW(hdc, TabTitle(TabFromIndex(i)), -1, &m.tabRc[i],
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    // Quiet close.
    SetTextColor(hdc, th.mutedText.Ref());
    if (!th.brutal) {
        Color border = th.controlBorder;
        FillRoundRectColor(hdc, m.closeRc, ScalePx(8, dpi), th.surface, &border);
    }
    DrawTextW(hdc, L"\x2715", -1, &m.closeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    HPEN edge = CreatePen(PS_SOLID, 1, th.separator.Ref());
    HGDIOBJ oldPen = SelectObject(hdc, edge);
    MoveToEx(hdc, 0, m.headerH - 1, nullptr);
    LineTo(hdc, clientW, m.headerH - 1);
    SelectObject(hdc, oldPen);
    DeleteObject(edge);

    SelectObject(hdc, oldFont);
    DeleteObject(tabFont);
}

int HitHeader(int x, int y, int clientW, int dpi, PanelTab selected) {
    HeaderMetrics m{};
    LayoutHeader(clientW, dpi, &m);
    POINT p{x, y};
    if (y < 0 || y >= m.headerH) return kHitNone;
    if (PtInRect(&m.closeRc, p)) return kHitClose;
    for (int i = 0; i < kTabCount; ++i) {
        if (!PtInRect(&m.tabRc[i], p)) continue;
        // Selected tab is a drag handle (macOS window-chrome feel); others switch.
        if (static_cast<PanelTab>(i) == selected) return kHitDrag;
        return i;
    }
    return kHitDrag;  // empty header / wordmark / spacer
}

void DragBegin(DragState *d, HWND moveHwnd, HWND captureHwnd) {
    if (!d || !moveHwnd) return;
    d->active = true;
    SetCapture(captureHwnd ? captureHwnd : moveHwnd);
    GetCursorPos(&d->startScreen);
    RECT wr = {};
    GetWindowRect(moveHwnd, &wr);
    d->originScreen = {wr.left, wr.top};
}

void DragUpdate(DragState *d, HWND moveHwnd) {
    if (!d || !d->active || !moveHwnd) return;
    POINT cur = {};
    GetCursorPos(&cur);
    SetWindowPos(moveHwnd, nullptr, d->originScreen.x + (cur.x - d->startScreen.x),
                 d->originScreen.y + (cur.y - d->startScreen.y), 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void DragEnd(DragState *d, HWND moveHwnd) {
    if (!d || !d->active) return;
    d->active = false;
    ReleaseCapture();
    if (moveHwnd) SaveWindowOrigin(moveHwnd);
}

std::wstring FindAssetsDir() {
    wchar_t path[MAX_PATH] = {};
    HMODULE mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&FindAssetsDir), &mod);
    if (!mod) mod = GetModuleHandleW(nullptr);
    if (!GetModuleFileNameW(mod, path, MAX_PATH)) return {};
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) *slash = 0;
    const std::wstring base = path;
    const std::wstring candidates[] = {
        base + L"\\assets",
        base + L"\\..\\assets",
        base + L"\\panel\\assets",
    };
    for (const auto &c : candidates) {
        const std::wstring probe = c + L"\\symbols-art.webp";
        if (GetFileAttributesW(probe.c_str()) != INVALID_FILE_ATTRIBUTES) return c;
        const std::wstring probe2 = c + L"\\symbols-brutal.png";
        if (GetFileAttributesW(probe2.c_str()) != INVALID_FILE_ATTRIBUTES) return c;
    }
    // Registered tip folder often sits next to TTime.exe assets.
    std::wstring exeDir = base;
    // Walk up looking for stage/registered assets.
    for (int i = 0; i < 4; ++i) {
        std::wstring tryAssets = exeDir + L"\\assets";
        if (GetFileAttributesW((tryAssets + L"\\symbols-art.webp").c_str()) !=
                INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW((tryAssets + L"\\toolbar-logo.png").c_str()) !=
                INVALID_FILE_ATTRIBUTES) {
            return tryAssets;
        }
        slash = wcsrchr(&exeDir[0], L'\\');
        if (!slash) break;
        *slash = 0;
        exeDir.resize(slash - &exeDir[0]);
    }
    return base + L"\\assets";
}

bool LoadImageFile(const std::wstring &path, ImageBits *out) {
    if (!out || path.empty()) return false;
    out->bgra.clear();
    out->w = out->h = 0;

    IWICImagingFactory *factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory)))) {
        return false;
    }
    IWICBitmapDecoder *decoder = nullptr;
    HRESULT hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                    WICDecodeMetadataCacheOnLoad, &decoder);
    if (FAILED(hr) || !decoder) {
        factory->Release();
        return false;
    }
    IWICBitmapFrameDecode *frame = nullptr;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr) || !frame) {
        decoder->Release();
        factory->Release();
        return false;
    }
    IWICFormatConverter *conv = nullptr;
    hr = factory->CreateFormatConverter(&conv);
    if (FAILED(hr) || !conv) {
        frame->Release();
        decoder->Release();
        factory->Release();
        return false;
    }
    hr = conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                          WICBitmapPaletteTypeCustom);
    UINT w = 0, h = 0;
    if (SUCCEEDED(hr)) conv->GetSize(&w, &h);
    if (FAILED(hr) || w == 0 || h == 0) {
        conv->Release();
        frame->Release();
        decoder->Release();
        factory->Release();
        return false;
    }
    out->w = static_cast<int>(w);
    out->h = static_cast<int>(h);
    out->bgra.resize(static_cast<size_t>(w) * h * 4);
    hr = conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(out->bgra.size()), out->bgra.data());
    conv->Release();
    frame->Release();
    decoder->Release();
    factory->Release();
    return SUCCEEDED(hr);
}

void DrawImage(HDC hdc, const ImageBits &img, int dstX, int dstY, int dstW, int dstH) {
    if (img.bgra.empty() || dstW <= 0 || dstH <= 0) return;

    // Never upscale past ~2× native — keeps pixelation from looking worse than the source.
    const int maxW = img.w * 2;
    const int maxH = img.h * 2;
    if (dstW > maxW || dstH > maxH) {
        const double sx = static_cast<double>(maxW) / dstW;
        const double sy = static_cast<double>(maxH) / dstH;
        const double s = (std::min)(sx, sy);
        dstW = (std::max)(1, static_cast<int>(dstW * s));
        dstH = (std::max)(1, static_cast<int>(dstH * s));
    }

    IWICImagingFactory *factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        !factory) {
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = img.w;
        bi.bmiHeader.biHeight = -img.h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(hdc, HALFTONE);
        SetBrushOrgEx(hdc, 0, 0, nullptr);
        StretchDIBits(hdc, dstX, dstY, dstW, dstH, 0, 0, img.w, img.h, img.bgra.data(), &bi,
                      DIB_RGB_COLORS, SRCCOPY);
        return;
    }

    IWICBitmap *src = nullptr;
    HRESULT hr = factory->CreateBitmapFromMemory(
        img.w, img.h, GUID_WICPixelFormat32bppBGRA, img.w * 4,
        static_cast<UINT>(img.bgra.size()), const_cast<BYTE *>(img.bgra.data()), &src);
    IWICBitmapScaler *scaler = nullptr;
    if (SUCCEEDED(hr) && src) hr = factory->CreateBitmapScaler(&scaler);
    if (SUCCEEDED(hr) && scaler && src) {
        // Cubic looks sharper than Fant for illustration downscales.
        hr = scaler->Initialize(src, dstW, dstH, WICBitmapInterpolationModeCubic);
    }

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = dstW;
    bi.bmiHeader.biHeight = -dstH;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (SUCCEEDED(hr) && scaler && dib && bits) {
        scaler->CopyPixels(nullptr, dstW * 4, dstW * dstH * 4, static_cast<BYTE *>(bits));
        HDC mem = CreateCompatibleDC(hdc);
        HGDIOBJ old = SelectObject(mem, dib);
        BitBlt(hdc, dstX, dstY, dstW, dstH, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteDC(mem);
    }
    if (dib) DeleteObject(dib);
    if (scaler) scaler->Release();
    if (src) src->Release();
    factory->Release();
}

void DrawImageContain(HDC hdc, const ImageBits &img, int boxX, int boxY, int boxW, int boxH,
                      Color paper) {
    if (img.bgra.empty() || boxW <= 0 || boxH <= 0) return;
    RECT box = {boxX, boxY, boxX + boxW, boxY + boxH};
    FillRectColor(hdc, box, paper);

    const double sx = static_cast<double>(boxW) / img.w;
    const double sy = static_cast<double>(boxH) / img.h;
    const double s = (std::min)(sx, sy);
    int dw = (std::max)(1, static_cast<int>(std::lround(img.w * s)));
    int dh = (std::max)(1, static_cast<int>(std::lround(img.h * s)));
    // Prefer integer fit under the box (no clipping).
    if (dw > boxW) dw = boxW;
    if (dh > boxH) dh = boxH;
    const int dx = boxX + (boxW - dw) / 2;
    const int dy = boxY + (boxH - dh) / 2;
    DrawImage(hdc, img, dx, dy, dw, dh);
}

}  // namespace ttime_panel
