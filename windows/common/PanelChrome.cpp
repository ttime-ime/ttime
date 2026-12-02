#include "PanelChrome.h"

#include "I18n.h"
#include "Settings.h"

#include <dwmapi.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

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

Color Pick(bool dark, uint32_t light, uint32_t darkHex) { return Hex(dark ? darkHex : light); }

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

int CALLBACK FoundFace(const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM param) {
    *reinterpret_cast<bool *>(param) = true;
    return 0;  // one match is enough
}

// CreateFontW never fails for a missing face (GDI substitutes another font), so a
// fallback chain has to ask whether the face exists first. Private fonts loaded by
// EnsurePanelFonts are enumerated too.
bool FaceInstalled(const wchar_t *face) {
    HDC dc = GetDC(nullptr);
    if (!dc) return false;
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(lf.lfFaceName, face, _TRUNCATE);
    bool found = false;
    EnumFontFamiliesExW(dc, &lf, FoundFace, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

// Cached per face. Callers run EnsurePanelFonts first, so bundled faces are already added.
bool FaceAvailable(const wchar_t *face) {
    static std::map<std::wstring, bool> cache;
    auto it = cache.find(face);
    if (it != cache.end()) return it->second;
    const bool ok = FaceInstalled(face);
    cache[face] = ok;
    return ok;
}

HFONT MakeFace(int px, int weight, const wchar_t *face, int family) {
    // Positive height (cell height), as before: the panel layouts are tuned to it.
    // ClearType keeps body text sharp on LCD panels (ANTIALIASED looks soft by comparison).
    return CreateFontW(px, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | family, face);
}

}  // namespace

const wchar_t *TabTitle(PanelTab tab) {
    switch (tab) {
    case PanelTab::Symbols:
        return TT("tab.symbols");
    case PanelTab::Stacker:
        return TT("tab.stacker");
    case PanelTab::Dictionary:
        return TT("tab.dictionary");
    }
    return TT("tab.symbols");
}

PanelTab NextTab(PanelTab tab) {
    return static_cast<PanelTab>((static_cast<int>(tab) + 1) % kTabCount);
}

PanelTab TabFromIndex(int index) {
    if (index < 0 || index >= kTabCount) return PanelTab::Symbols;
    return static_cast<PanelTab>(index);
}

bool IsBrutalStyle() { return ttime_settings::IsBrutalFamily(); }
bool IsKillmeStyle() { return ttime_settings::Style() == ttime_settings::kStyleKillme; }
bool IsVesselStyle() { return ttime_settings::Style() == ttime_settings::kStyleVessel; }
bool IsGreenTeaStyle() {
    const std::wstring s = ttime_settings::Style();
    return s == ttime_settings::kStyleGreenTea || s == ttime_settings::kStyleVessel;
}

bool SystemDark() {
    DWORD appsLight = 1;
    DWORD sz = sizeof(appsLight);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &appsLight, &sz);
    return appsLight == 0;
}

int ScalePx(int logical, int dpi) { return static_cast<int>(std::lround(logical * (dpi / 96.0))); }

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
    t.greentea = IsGreenTeaStyle();
    t.vessel = IsVesselStyle();
    if (t.vessel) {
        // macOS Theme.vesselTheme: cream paper, near-black ink, one red (#A62E2F).
        t.paper = Pick(t.dark, 0xEFE8DA, 0x1A1615);
        t.ink = Pick(t.dark, 0x151515, 0xEFE8DA);
        t.secondaryText = Pick(t.dark, 0x5A5148, 0xBDB3A3);
        t.mutedText = Pick(t.dark, 0x786D61, 0x978D7F);
        t.controlBorder = Pick(t.dark, 0xCDC1AB, 0x4A403A);
        t.separator = Pick(t.dark, 0xCDC1AB, 0x4A403A);
        t.tile = Pick(t.dark, 0xE6DDCB, 0x251F1D);
        t.surface = Pick(t.dark, 0xF7F2E8, 0x251F1D);
        t.accent = Pick(t.dark, 0xA62E2F, 0xE58A89);
        t.selection = Hex(0xA62E2F);
        t.selectedInk = Hex(0xFFFFFF);
        t.selectedCaption = Pick(t.dark, 0xF3D6D5, 0xF3D6D5);
        t.panelBorder = Pick(t.dark, 0xCDC1AB, 0x4A403A);
        t.dimmedFill = Pick(t.dark, 0xE9E1D1, 0x1F1A19);
        t.unavailableFill = Pick(t.dark, 0xE6DDCB, 0x211B1A);
        t.glyphCaption = Pick(t.dark, 0x5A5148, 0xBDB3A3);
        t.panelRadius = 10;
        t.cellRadius = 6;
    } else if (t.greentea) {
        // macOS Theme.greenTeaTheme: white surfaces, soft-mint tiles, one green (#006341).
        t.paper = Pick(t.dark, 0xFFFFFF, 0x17221D);
        t.ink = Pick(t.dark, 0x25352E, 0xEEF5F0);
        t.secondaryText = Pick(t.dark, 0x52665C, 0xB6C9BE);
        t.mutedText = Pick(t.dark, 0x718078, 0x92A79B);
        t.controlBorder = Pick(t.dark, 0xCBDAD1, 0x41594C);
        t.separator = Pick(t.dark, 0xD5E1D9, 0x394E42);
        t.tile = Pick(t.dark, 0xF1F6F3, 0x202E27);
        t.surface = Pick(t.dark, 0xFFFFFF, 0x202E27);
        t.accent = Pick(t.dark, 0x57947E, 0x83C6A9);
        t.selection = Hex(0x006341);
        t.selectedInk = Hex(0xFFFFFF);
        t.selectedCaption = Pick(t.dark, 0xDCEDE4, 0xD3EBDF);
        t.panelBorder = Pick(t.dark, 0xD5E1D9, 0x394E42);
        t.dimmedFill = Pick(t.dark, 0xE4ECE7, 0x1C2721);
        t.unavailableFill = Pick(t.dark, 0xE9EEEB, 0x28352E);
        t.glyphCaption = Pick(t.dark, 0x52665C, 0xB6C9BE);
        t.panelRadius = 14;
        t.cellRadius = 8;
    } else if (t.brutal) {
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
    const int weight = bold ? FW_BOLD : FW_SEMIBOLD;
    if (!IsBrutalStyle() && !IsGreenTeaStyle() && FaceAvailable(L"Nunito"))
        return MakeFace(px, weight, L"Nunito", FF_SWISS);
    return MakeFace(px, weight, L"Segoe UI", FF_SWISS);
}

HFONT MakeSerifFont(int px, bool bold) {
    const int weight = bold ? FW_BOLD : FW_NORMAL;
    // Didot ships with macOS only; Windows gets Georgia (or whatever serif GDI maps to).
    static const wchar_t *kFaces[] = {L"Didot", L"Georgia", L"Times New Roman"};
    for (const wchar_t *face : kFaces) {
        if (FaceAvailable(face)) return MakeFace(px, weight, face, FF_ROMAN);
    }
    return MakeFace(px, weight, L"Georgia", FF_ROMAN);
}

HFONT MakeTibetanFont(int px) {
    EnsurePanelFonts();
    // Negative lfHeight is the em size. Noto Serif Tibetan's Win line box is 2.82× the
    // em, so a positive height made the ink about a third of the requested px.
    const int em = px > 0 ? -px : px;
    // Same order the toolbar uses: the bundled face first, then what Windows ships.
    static const wchar_t *kFaces[] = {L"Noto Serif Tibetan", L"Microsoft Himalaya",
                                      L"Noto Sans Tibetan", L"Tibetan Machine Uni"};
    for (const wchar_t *face : kFaces) {
        if (FaceAvailable(face)) return MakeFace(em, FW_NORMAL, face, FF_DONTCARE);
    }
    return MakeFace(em, FW_NORMAL, L"Microsoft Himalaya", FF_DONTCARE);
}

void FillRectColor(HDC hdc, const RECT &rc, Color c) {
    HBRUSH br = CreateSolidBrush(c.Ref());
    FillRect(hdc, &rc, br);
    DeleteObject(br);
}

void FillRoundRectColor(HDC hdc, const RECT &rc, int radiusPx, Color fill, Color *border) {
    // Prefer soft AA path (same look as macOS BubbleButton). CurrentTheme() reads the
    // registry, so hot paths call FillRoundRectSoft with a theme they already hold.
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

namespace {

// Coverage of a rounded rectangle (and its 1px border ring), as 0..255. It depends only on
// the size, radius and whether there is a border, and a panel draws dozens of identically
// sized cells, so it is computed once per shape rather than per cell per paint.
struct RoundMask {
    std::vector<uint8_t> body;  // fill coverage
    std::vector<uint8_t> ring;  // border coverage (empty without a border)
};

const RoundMask &MaskFor(int bw, int bh, int radiusPx, bool border) {
    struct Key {
        int w, h, r;
        bool border;
        bool operator<(const Key &o) const {
            if (w != o.w) return w < o.w;
            if (h != o.h) return h < o.h;
            if (r != o.r) return r < o.r;
            return border < o.border;
        }
    };
    // Per thread: the text service runs panels on whichever thread the host application uses.
    thread_local std::map<Key, RoundMask> cache;
    const Key key{bw, bh, radiusPx, border};
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    if (cache.size() > 48) cache.clear();  // sizes change while resizing; keep it bounded

    const double rad = (std::max)(1, radiusPx);
    const double innerRad = (std::max)(0.5, rad - 1.0);
    RoundMask m;
    m.body.resize(static_cast<size_t>(bw) * bh);
    if (border) m.ring.resize(m.body.size());
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const double cov = RoundedCoverage(x + 0.5, y + 0.5, bw, bh, rad);
            double body = cov, ring = 0.0;
            if (border) {
                // The ring is the outer shape minus the same shape inset 1px on every side.
                body = (bw > 2 && bh > 2)
                           ? RoundedCoverage(x - 0.5, y - 0.5, bw - 2, bh - 2, innerRad)
                           : 0.0;
                body = (std::min)(body, cov);
                ring = cov - body;
            }
            const size_t i = static_cast<size_t>(y) * bw + x;
            m.body[i] = static_cast<uint8_t>(std::lround(body * 255.0));
            if (border) m.ring[i] = static_cast<uint8_t>(std::lround(ring * 255.0));
        }
    }
    return cache.emplace(key, std::move(m)).first->second;
}

inline uint8_t Mix(int fill, int bodyA, int border, int ringA, int paper) {
    // body + ring can reach 256 after rounding each to a byte; keep the weights within 255.
    const int paperA = (std::max)(0, 255 - bodyA - ringA);
    const int v = (fill * bodyA + border * ringA + paper * paperA + 127) / 255;
    return static_cast<uint8_t>((std::min)(v, 255));
}

}  // namespace

void FillRoundRectSoft(HDC hdc, const RECT &rc, int radiusPx, Color fill, Color paper,
                       Color *border) {
    const int bw = rc.right - rc.left;
    const int bh = rc.bottom - rc.top;
    if (bw <= 0 || bh <= 0) return;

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

    const RoundMask &m = MaskFor(bw, bh, radiusPx, border != nullptr);
    const size_t n = static_cast<size_t>(bw) * bh;
    for (size_t i = 0; i < n; ++i) {
        const int b = m.body[i];
        const int r = border ? m.ring[i] : 0;
        uint8_t *d = p + i * 4;
        d[0] = Mix(fill.b, b, border ? border->b : 0, r, paper.b);
        d[1] = Mix(fill.g, b, border ? border->g : 0, r, paper.g);
        d[2] = Mix(fill.r, b, border ? border->r : 0, r, paper.r);
        d[3] = 255;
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
    const int natural = (std::max)(1, drawW * imageH / imageW);
    const int cap = ScalePx(160, dpi);
    return (std::min)(natural, cap);
}

int ContentInset(int dpi) { return ScalePx(22, dpi); }

int HeaderHeight(int dpi) {
    return ScalePx(IsBrutalStyle() ? 44 : (IsGreenTeaStyle() ? 40 : 42), dpi);
}

int NavigatorWidth(int dpi) {
    if (IsBrutalStyle()) return ScalePx(520, dpi);
    if (IsGreenTeaStyle()) return ScalePx(524, dpi);
    return ScalePx(550, dpi);
}

// Three columns of symbols and the Stacker's tiles still fit; its presets wrap.
int MinNavigatorWidth(int dpi) { return ScalePx(400, dpi); }
int MaxNavigatorWidth(int dpi) { return ScalePx(1200, dpi); }

int LoadNavigatorWidth(int dpi) {
    const DWORD remembered = ttime_settings::GetDword(L"NavigatorWidth", 0);
    int w = remembered > 0 ? static_cast<int>(remembered) : NavigatorWidth(dpi);
    if (w < MinNavigatorWidth(dpi)) w = MinNavigatorWidth(dpi);
    if (w > MaxNavigatorWidth(dpi)) w = MaxNavigatorWidth(dpi);
    return w;
}

void SaveNavigatorWidth(int widthPx) {
    if (widthPx > 0) ttime_settings::SetDword(L"NavigatorWidth", static_cast<DWORD>(widthPx));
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
    // The style's own radius (24 / 18, as on macOS) as a window region. DWM's built-in
    // rounding is fixed at about 8px and absent on Windows 10, so it is switched off.
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_DONOTROUND
#define DWMWCP_DONOTROUND 1
#endif
    DWORD pref = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof(pref));

    RECT wr = {};
    if (!GetWindowRect(hwnd, &wr)) return;
    const int w = wr.right - wr.left;
    const int h = wr.bottom - wr.top;
    if (w <= 0 || h <= 0) return;
    const int diameter = 2 * ScalePx(CurrentTheme().panelRadius, GetWindowDpiSafe(hwnd));
    // The region is owned by the window once set.
    HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, diameter, diameter);
    if (rgn && !SetWindowRgn(hwnd, rgn, TRUE)) DeleteObject(rgn);
}

void PaintPanelBorder(HDC hdc, const RECT &client, int dpi) {
    const Theme th = CurrentTheme();
    // macOS: 1.5pt bubblegum, 1pt brutal.
    const int width = (std::max)(1, ScalePx(th.brutal || th.greentea ? 1 : 2, dpi));
    HPEN pen = CreatePen(PS_INSIDEFRAME, width, th.panelBorder.Ref());
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    const int diameter = 2 * ScalePx(th.panelRadius, dpi);
    RoundRect(hdc, client.left, client.top, client.right, client.bottom, diameter, diameter);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

void LayoutHeader(int clientW, int dpi, HeaderMetrics *out) {
    if (!out) return;
    *out = {};
    out->headerH = HeaderHeight(dpi);
    const bool brutal = IsBrutalStyle();
    const bool greentea = IsGreenTeaStyle();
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
    } else if (greentea) {
        // The logo (tile and wordmark, 3.18 : 1) at 22 logical pixels high, as on macOS.
        out->wordmarkRc = {x, 0, x + ScalePx(70, dpi), out->headerH};
        x = out->wordmarkRc.right + ScalePx(14, dpi);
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

    if (th.brutal || th.greentea) {
        if (th.brutal) {
            HFONT word = MakeSerifFont(ScalePx(22, dpi), false);
            HGDIOBJ old = SelectObject(hdc, word);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, th.ink.Ref());
            DrawTextW(hdc, TT("panel.logo.alt"), -1, &m.wordmarkRc,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, old);
            DeleteObject(word);
        } else {
            // Loaded once per light/dark variant; the PNGs ship in assets\.
            static ImageBits logo[2];
            static bool tried[2] = {false, false};
            const int v = th.dark ? 1 : 0;
            if (!tried[v]) {
                tried[v] = true;
                const std::wstring dir = FindAssetsDir();
                if (!dir.empty())
                    LoadImageFile(dir + (th.vessel ? (v ? L"\\toolbar-logo-vessel-dark.png"
                                                        : L"\\toolbar-logo-vessel.png")
                                                   : (v ? L"\\toolbar-logo-greentea-dark.png"
                                                        : L"\\toolbar-logo-greentea.png")),
                                  &logo[v]);
            }
            if (logo[v].w > 0 && logo[v].h > 0) {
                const int h = ScalePx(22, dpi);
                const int w = (std::min)(static_cast<int>(m.wordmarkRc.right - m.wordmarkRc.left),
                                         h * logo[v].w / logo[v].h);
                DrawImage(hdc, logo[v], m.wordmarkRc.left, (m.headerH - h) / 2, w, h, &th.paper);
            }
        }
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
            FillRoundRectSoft(hdc, m.tabRc[i], ScalePx(th.greentea ? 8 : 13, dpi), fill, th.paper,
                              on ? nullptr : &border);
            SetTextColor(hdc, on ? th.selectedInk.Ref() : th.ink.Ref());
            DrawTextW(hdc, TabTitle(TabFromIndex(i)), -1, &m.tabRc[i],
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    // Quiet close.
    SetTextColor(hdc, th.mutedText.Ref());
    if (!th.brutal) {
        Color border = th.controlBorder;
        FillRoundRectSoft(hdc, m.closeRc, ScalePx(th.greentea ? 6 : 8, dpi), th.surface, th.paper,
                          &border);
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
    GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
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
    hr = conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr,
                          0.0, WICBitmapPaletteTypeCustom);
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

void DrawImage(HDC hdc, const ImageBits &img, int dstX, int dstY, int dstW, int dstH,
               const Color *over) {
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

    // Scaling straight-alpha pixels bleeds the (black) colour of transparent pixels into the
    // edges as dark halos. With a backdrop to sit on, scale premultiplied instead.
    std::vector<uint8_t> premul;
    const BYTE *srcBits = img.bgra.data();
    if (over) {
        premul = img.bgra;
        for (size_t i = 0; i + 3 < premul.size(); i += 4) {
            const int a = premul[i + 3];
            premul[i] = static_cast<uint8_t>((premul[i] * a + 127) / 255);
            premul[i + 1] = static_cast<uint8_t>((premul[i + 1] * a + 127) / 255);
            premul[i + 2] = static_cast<uint8_t>((premul[i + 2] * a + 127) / 255);
        }
        srcBits = premul.data();
    }
    IWICBitmap *src = nullptr;
    HRESULT hr = factory->CreateBitmapFromMemory(
        img.w, img.h, over ? GUID_WICPixelFormat32bppPBGRA : GUID_WICPixelFormat32bppBGRA,
        img.w * 4, static_cast<UINT>(img.bgra.size()), const_cast<BYTE *>(srcBits), &src);
    IWICBitmapScaler *scaler = nullptr;
    if (SUCCEEDED(hr) && src) hr = factory->CreateBitmapScaler(&scaler);
    if (SUCCEEDED(hr) && scaler && src) {
        // Fant averages every source pixel, so a big reduction (a 1600 px banner into a
        // 500 px panel, or any picture on a 150% display) stays smooth; Cubic skips pixels
        // and aliases there. Cubic is kept for near-1:1 draws, where it is sharper.
        const bool bigReduction = img.w > dstW * 3 / 2 || img.h > dstH * 3 / 2;
        hr = scaler->Initialize(
            src, dstW, dstH,
            bigReduction ? WICBitmapInterpolationModeFant : WICBitmapInterpolationModeCubic);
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
        if (over) {
            // Premultiplied pixels over a flat colour, so a transparent logo shows the paper.
            auto *px = static_cast<uint8_t *>(bits);
            for (int i = 0; i < dstW * dstH; ++i, px += 4) {
                const int inv = 255 - px[3];
                px[0] = static_cast<uint8_t>((std::min)(255, px[0] + (over->b * inv + 127) / 255));
                px[1] = static_cast<uint8_t>((std::min)(255, px[1] + (over->g * inv + 127) / 255));
                px[2] = static_cast<uint8_t>((std::min)(255, px[2] + (over->r * inv + 127) / 255));
                px[3] = 255;
            }
        }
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

bool MeasureGlyphBaseline(HFONT font, const wchar_t *text, int *above, int *below, int *advance) {
    if (!font || !text || !text[0] || !above || !below || !advance) return false;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    HGDIOBJ oldFont = SelectObject(dc, font);
    SIZE sz{};
    const int len = lstrlenW(text);
    GetTextExtentPoint32W(dc, text, len, &sz);
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    const int drawX = 12;
    const int drawY = 12;
    const int bw = (std::max)(static_cast<int>(sz.cx), static_cast<int>(tm.tmMaxCharWidth)) + 48;
    const int bh = tm.tmHeight + 48;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = bw;
    bi.bmiHeader.biHeight = -bh;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        SelectObject(dc, oldFont);
        DeleteDC(dc);
        return false;
    }
    HGDIOBJ oldBmp = SelectObject(dc, dib);
    RECT fill{0, 0, bw, bh};
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(dc, &fill, white);
    DeleteObject(white);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));
    ExtTextOutW(dc, drawX, drawY, 0, nullptr, text, len, nullptr);
    GdiFlush();
    int minX = bw, minY = bh, maxX = -1, maxY = -1;
    auto *px = static_cast<const uint8_t *>(bits);
    for (int y = 0; y < bh; y++) {
        for (int x = 0; x < bw; x++) {
            const uint8_t *p = px + (static_cast<size_t>(y) * bw + x) * 4;
            if (p[0] < 248 || p[1] < 248 || p[2] < 248) {
                if (x < minX) minX = x;
                if (y < minY) minY = y;
                if (x > maxX) maxX = x;
                if (y > maxY) maxY = y;
            }
        }
    }
    SelectObject(dc, oldBmp);
    SelectObject(dc, oldFont);
    DeleteObject(dib);
    DeleteDC(dc);
    if (maxX < minX) return false;
    const int baseline = drawY + tm.tmAscent;
    *above = (std::max)(0, baseline - minY);
    *below = (std::max)(0, maxY - baseline);
    *advance = (std::max)(1, static_cast<int>(sz.cx));
    return true;
}

void DrawBaselineCell(HDC hdc, const RECT &cell, int dpi, bool brutal, HFONT glyphFont,
                      const wchar_t *glyph, HFONT capFont, const wchar_t *caption,
                      COLORREF glyphColor, COLORREF capColor, GlyphEnvelope env) {
    if (!hdc || cell.right <= cell.left || cell.bottom <= cell.top) return;
    const int pad = ScalePx(brutal ? 2 : 4, dpi);
    const int cellW = cell.right - cell.left;
    const int cellH = cell.bottom - cell.top;
    HGDIOBJ old = SelectObject(hdc, capFont);
    TEXTMETRICW ctm{};
    GetTextMetricsW(hdc, &ctm);
    const int capBody = ctm.tmAscent + ctm.tmDescent;
    const int captionBand = capBody + pad + 1;
    const int glyphBand = (std::max)(0, cellH - captionBand);
    if (env.above <= 0 && env.below <= 0) {
        env.above = ScalePx(16, dpi);
        env.below = ScalePx(8, dpi);
    }
    const int need = env.above + env.below + 2 * pad;
    const int slack = glyphBand - need;
    int fromBottom = captionBand + pad + env.below;
    if (slack > 0) fromBottom += static_cast<int>(std::lround(slack * 0.28));
    if (fromBottom > cellH - 1) fromBottom = cellH - 1;
    if (fromBottom < captionBand) fromBottom = captionBand;
    const int baselineY = cell.bottom - fromBottom;

    SaveDC(hdc);
    IntersectClipRect(hdc, cell.left, cell.top, cell.right, cell.bottom);
    SetBkMode(hdc, TRANSPARENT);
    if (glyph && glyph[0] && glyphFont) {
        SelectObject(hdc, glyphFont);
        TEXTMETRICW gtm{};
        GetTextMetricsW(hdc, &gtm);
        SIZE sz{};
        GetTextExtentPoint32W(hdc, glyph, lstrlenW(glyph), &sz);
        const int advance = (std::max)(1, static_cast<int>(sz.cx));
        const int x = cell.left + (cellW - advance) / 2;
        const int y = baselineY - gtm.tmAscent;
        SetTextColor(hdc, glyphColor);
        ExtTextOutW(hdc, x, y, 0, nullptr, glyph, lstrlenW(glyph), nullptr);
    }
    if (caption && caption[0] && capFont) {
        SelectObject(hdc, capFont);
        SetTextColor(hdc, capColor);
        RECT cap{cell.left + 2, cell.bottom - captionBand, cell.right - 2, cell.bottom - pad / 2};
        if (cap.bottom <= cap.top) cap.bottom = cap.top + capBody;
        DrawTextW(hdc, caption, -1, &cap,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    RestoreDC(hdc, -1);
    SelectObject(hdc, old);
}

}  // namespace ttime_panel
