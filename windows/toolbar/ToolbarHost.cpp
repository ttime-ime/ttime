#include "ToolbarHost.h"

#include "PanelChrome.h"
#include "Settings.h"
#include "ToolbarIpc.h"

#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")

namespace ttime_toolbar {
namespace {

constexpr UINT_PTR kIdleTimerId = 1;
constexpr UINT kIdleMs = 3 * 60 * 1000;
constexpr int kMarginLogical = 16;

// Brand colours (macOS Toolbar / Theme) — fully opaque on the bar.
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
    kHitConvert = 6,
    kHitCount = 7,
};

struct PngBits {
    std::vector<uint8_t> bgra;  // straight (non-premultiplied) BGRA
    int w = 0;
    int h = 0;
};

struct Host {
    HWND hwnd = nullptr;
    HWND ownerCallback = nullptr;
    bool latin = false;
    bool locked = false;
    bool brutal = false;
    bool greentea = false;  // read from settings; flat like brutal: GreenTea or Vessel
    bool vessel = false;    // Vessel (cream and red); greentea is also set
    bool killme = false;    // killme: brutal is also set; only the logo differs
    bool placed = false;
    int originX = 0;
    int originY = 0;
    int dpi = USER_DEFAULT_SCREEN_DPI;
    int pressed = kHitNone;
    RECT hits[kHitCount] = {};
    int winW = 0;
    int winH = 0;
    PngBits logoBubble;
    PngBits logoBrutal;
    PngBits logoBrutalDark;
    PngBits logoGreenTea;
    PngBits logoGreenTeaDark;
    PngBits logoVessel;
    PngBits logoVesselDark;
    PngBits logoKillme;
    PngBits logoKillmeDark;
    bool logosTried = false;
    ULONGLONG showGraceUntil = 0;  // ignore Hide until this tick (GetTickCount64)
};

void HostLog(const char *line) {
    wchar_t dir[MAX_PATH] = {};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH)) return;
    std::wstring path = std::wstring(dir) + L"\\T-Time";
    CreateDirectoryW(path.c_str(), nullptr);
    path += L"\\toolbar-host.log";
    FILE *f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"a") != 0 || !f) return;
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u %s\n", st.wYear, st.wMonth, st.wDay, st.wHour,
            st.wMinute, st.wSecond, line);
    fclose(f);
}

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

bool SystemDark() {
    DWORD appsLight = 1;
    DWORD sz = sizeof(appsLight);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &appsLight, &sz);
    return appsLight == 0;
}

std::wstring ExeDirectory() {
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleFileNameW(nullptr, path, MAX_PATH)) return {};
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) *slash = 0;
    return path;
}

bool LoadPngFile(const std::wstring &path, PngBits *out) {
    if (!out) return false;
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
    if (FAILED(hr)) {
        factory->Release();
        return false;
    }

    IWICBitmapFrameDecode *frame = nullptr;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr)) {
        decoder->Release();
        factory->Release();
        return false;
    }

    IWICFormatConverter *conv = nullptr;
    hr = factory->CreateFormatConverter(&conv);
    if (FAILED(hr)) {
        frame->Release();
        decoder->Release();
        factory->Release();
        return false;
    }

    hr = conv->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr,
                          0.0, WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) {
        conv->Release();
        frame->Release();
        decoder->Release();
        factory->Release();
        return false;
    }

    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    if (w == 0 || h == 0) {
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

void EnsureLogos() {
    if (g.logosTried) return;
    g.logosTried = true;
    const std::wstring dir = ExeDirectory();
    const std::wstring assets = dir + L"\\assets\\";
    // Also try next to the exe without assets\ (staged flat) and the source tree path.
    const std::wstring candidates[] = {
        assets,
        dir + L"\\",
        dir + L"\\..\\..\\..\\..\\windows\\toolbar\\assets\\",
    };
    for (const auto &base : candidates) {
        if (g.logoBubble.bgra.empty()) LoadPngFile(base + L"toolbar-logo.png", &g.logoBubble);
        if (g.logoBrutal.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-brutal.png", &g.logoBrutal);
        if (g.logoBrutalDark.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-brutal-dark.png", &g.logoBrutalDark);
        if (g.logoGreenTea.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-greentea.png", &g.logoGreenTea);
        if (g.logoGreenTeaDark.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-greentea-dark.png", &g.logoGreenTeaDark);
        if (g.logoVessel.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-vessel.png", &g.logoVessel);
        if (g.logoVesselDark.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-vessel-dark.png", &g.logoVesselDark);
        if (g.logoKillme.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-killme.png", &g.logoKillme);
        if (g.logoKillmeDark.bgra.empty())
            LoadPngFile(base + L"toolbar-logo-killme-dark.png", &g.logoKillmeDark);
        if (!g.logoBubble.bgra.empty() && !g.logoBrutal.bgra.empty() &&
            !g.logoGreenTea.bgra.empty() && !g.logoVessel.bgra.empty() &&
            !g.logoKillme.bgra.empty())
            break;
    }
}

const PngBits *CurrentLogo() {
    EnsureLogos();
    if (g.killme) {
        if (SystemDark() && !g.logoKillmeDark.bgra.empty()) return &g.logoKillmeDark;
        if (!g.logoKillme.bgra.empty()) return &g.logoKillme;
    }
    if (g.vessel) {
        if (SystemDark() && !g.logoVesselDark.bgra.empty()) return &g.logoVesselDark;
        if (!g.logoVessel.bgra.empty()) return &g.logoVessel;
    }
    if (g.greentea) {
        if (SystemDark() && !g.logoGreenTeaDark.bgra.empty()) return &g.logoGreenTeaDark;
        if (!g.logoGreenTea.bgra.empty()) return &g.logoGreenTea;
    }
    if (g.brutal) {
        if (SystemDark() && !g.logoBrutalDark.bgra.empty()) return &g.logoBrutalDark;
        if (!g.logoBrutal.bgra.empty()) return &g.logoBrutal;
    }
    if (!g.logoBubble.bgra.empty()) return &g.logoBubble;
    return nullptr;
}

void PremulPixel(uint8_t *p, uint8_t b, uint8_t gch, uint8_t r, double coverage) {
    coverage = std::clamp(coverage, 0.0, 1.0);
    p[0] = static_cast<uint8_t>(std::lround(b * coverage));
    p[1] = static_cast<uint8_t>(std::lround(gch * coverage));
    p[2] = static_cast<uint8_t>(std::lround(r * coverage));
    p[3] = static_cast<uint8_t>(std::lround(255.0 * coverage));
}

double RoundedRectCoverage(double px, double py, double w, double h, double rad) {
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
    // No outward bias: expanding coverage (+0.35) left bright fringe on layered chrome.
    return std::clamp(signedDist, 0.0, 1.0);
}

// Soft-edged rounded fill that *replaces* destination (for the outer bar on clear).
void FillRoundedOpaque(uint8_t *bits, int strideW, int dstX, int dstY, int bw, int bh,
                       double radius, uint8_t b, uint8_t gch, uint8_t r) {
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const double cov = RoundedRectCoverage(x + 0.5, y + 0.5, bw, bh, radius);
            if (cov <= 0) continue;
            const int dx = dstX + x;
            const int dy = dstY + y;
            if (dx < 0 || dy < 0 || dx >= strideW) continue;
            PremulPixel(bits + (dy * strideW + dx) * 4, b, gch, r, cov);
        }
    }
}

// Soft-edged rounded fill composited over existing premultiplied pixels (pills).
void BlendRoundedOver(uint8_t *bits, int strideW, int dstX, int dstY, int bw, int bh, double radius,
                      uint8_t b, uint8_t gch, uint8_t r) {
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const double cov = RoundedRectCoverage(x + 0.5, y + 0.5, bw, bh, radius);
            if (cov <= 0) continue;
            const int dx = dstX + x;
            const int dy = dstY + y;
            if (dx < 0 || dy < 0 || dx >= strideW) continue;
            uint8_t *d = bits + (dy * strideW + dx) * 4;
            const double sa = cov;
            const double inv = 1.0 - sa;
            d[0] = static_cast<uint8_t>(std::clamp(b * sa + d[0] * inv, 0.0, 255.0));
            d[1] = static_cast<uint8_t>(std::clamp(gch * sa + d[1] * inv, 0.0, 255.0));
            d[2] = static_cast<uint8_t>(std::clamp(r * sa + d[2] * inv, 0.0, 255.0));
            d[3] = static_cast<uint8_t>(std::clamp(255.0 * sa + d[3] * inv, 0.0, 255.0));
        }
    }
}

void BlendPng(uint8_t *dst, int dstW, int dstH, const PngBits &png, int dstX, int dstY, int drawW,
              int drawH) {
    if (png.bgra.empty() || drawW <= 0 || drawH <= 0 || png.w <= 0 || png.h <= 0) return;
    // Bilinear sample — nearest-neighbour made the logo look crunchy when downscaled.
    auto sample = [&](double u, double v, uint8_t out[4]) {
        u = std::clamp(u, 0.0, png.w - 1.001);
        v = std::clamp(v, 0.0, png.h - 1.001);
        const int x0 = static_cast<int>(u);
        const int y0 = static_cast<int>(v);
        const int x1 = (std::min)(x0 + 1, png.w - 1);
        const int y1 = (std::min)(y0 + 1, png.h - 1);
        const double fx = u - x0;
        const double fy = v - y0;
        const uint8_t *p00 = png.bgra.data() + (y0 * png.w + x0) * 4;
        const uint8_t *p10 = png.bgra.data() + (y0 * png.w + x1) * 4;
        const uint8_t *p01 = png.bgra.data() + (y1 * png.w + x0) * 4;
        const uint8_t *p11 = png.bgra.data() + (y1 * png.w + x1) * 4;
        for (int c = 0; c < 4; ++c) {
            const double top = p00[c] * (1.0 - fx) + p10[c] * fx;
            const double bot = p01[c] * (1.0 - fx) + p11[c] * fx;
            out[c] = static_cast<uint8_t>(std::lround(top * (1.0 - fy) + bot * fy));
        }
    };
    for (int y = 0; y < drawH; ++y) {
        const double sy = (y + 0.5) * png.h / drawH - 0.5;
        for (int x = 0; x < drawW; ++x) {
            const double sx = (x + 0.5) * png.w / drawW - 0.5;
            uint8_t s[4];
            sample(sx, sy, s);
            const int dx = dstX + x;
            const int dy = dstY + y;
            if (dx < 0 || dy < 0 || dx >= dstW || dy >= dstH) continue;
            uint8_t *d = dst + (dy * dstW + dx) * 4;
            const double sa = s[3] / 255.0;
            if (sa <= 0) continue;
            // s is straight BGRA; d is premultiplied.
            const double inv = 1.0 - sa;
            d[0] = static_cast<uint8_t>(std::clamp(s[0] * sa + d[0] * inv, 0.0, 255.0));
            d[1] = static_cast<uint8_t>(std::clamp(s[1] * sa + d[1] * inv, 0.0, 255.0));
            d[2] = static_cast<uint8_t>(std::clamp(s[2] * sa + d[2] * inv, 0.0, 255.0));
            d[3] = static_cast<uint8_t>(std::clamp(s[3] + d[3] * inv, 0.0, 255.0));
        }
    }
}

// Same faces as the panels (Nunito / Noto Serif Tibetan, bundled in assets\fonts), so the
// toolbar matches them. Grayscale AA is requested there: ClearType fringes become rainbow
// junk on layered windows.
HFONT MakeUiFont(int px, bool bold) { return ttime_panel::MakeUiFont(px, bold); }
HFONT MakeTibetanFont(int px) { return ttime_panel::MakeTibetanFont(px); }

HFONT MakeIconFont(int px) {
    return CreateFontW(px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, L"Segoe MDL2 Assets");
}

// Draw text without touching the layered DIB with GDI: rasterize black-on-white in a
// temp bitmap (grayscale AA), then blend ink onto the premultiplied destination.
void DrawTextBlend(uint8_t *dst, int dstW, int dstH, const RECT &rc, const wchar_t *text,
                   HFONT font, uint8_t inkB, uint8_t inkG, uint8_t inkR) {
    const int tw = rc.right - rc.left;
    const int th = rc.bottom - rc.top;
    if (tw <= 0 || th <= 0 || !text) return;

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = tw;
    bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *tb = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &tb, nullptr, 0);
    if (!dib || !tb) return;

    // White background; black glyphs → coverage from darkness.
    auto *src = static_cast<uint8_t *>(tb);
    for (int i = 0; i < tw * th; ++i) {
        src[i * 4 + 0] = 255;
        src[i * 4 + 1] = 255;
        src[i * 4 + 2] = 255;
        src[i * 4 + 3] = 255;
    }

    HDC mem = CreateCompatibleDC(nullptr);
    HGDIOBJ oldBmp = SelectObject(mem, dib);
    HGDIOBJ oldFont = SelectObject(mem, font);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(0, 0, 0));
    TEXTMETRICW tm{};
    GetTextMetricsW(mem, &tm);
    SIZE sz{};
    GetTextExtentPoint32W(mem, text, lstrlenW(text), &sz);
    // Rasterize the whole line box, then center the ink in the pill. Centering the
    // line box crops Noto (its box is 2.82× the em) and leaves a thin slice of a huge letter.
    const int srcW = (std::max)(tw, static_cast<int>(sz.cx) + 32);
    const int srcH = (std::max)(th, static_cast<int>(tm.tmHeight) + 32);
    // The DIB was created at tw×th. Rebuild it if the line box is taller than the pill.
    SelectObject(mem, oldFont);
    SelectObject(mem, oldBmp);
    DeleteObject(dib);
    DeleteDC(mem);
    bi.bmiHeader.biWidth = srcW;
    bi.bmiHeader.biHeight = -srcH;
    dib = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &tb, nullptr, 0);
    if (!dib || !tb) return;
    src = static_cast<uint8_t *>(tb);
    for (int i = 0; i < srcW * srcH; ++i) {
        src[i * 4 + 0] = 255;
        src[i * 4 + 1] = 255;
        src[i * 4 + 2] = 255;
        src[i * 4 + 3] = 255;
    }
    mem = CreateCompatibleDC(nullptr);
    oldBmp = SelectObject(mem, dib);
    oldFont = SelectObject(mem, font);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(0, 0, 0));
    RECT local = {0, 0, srcW, srcH};
    DrawTextW(mem, text, -1, &local, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(mem, oldFont);
    SelectObject(mem, oldBmp);
    DeleteDC(mem);

    int minX = srcW, minY = srcH, maxX = -1, maxY = -1;
    for (int y = 0; y < srcH; ++y) {
        for (int x = 0; x < srcW; ++x) {
            const uint8_t *s = src + (y * srcW + x) * 4;
            if (s[0] < 248 || s[1] < 248 || s[2] < 248) {
                if (x < minX) minX = x;
                if (y < minY) minY = y;
                if (x > maxX) maxX = x;
                if (y > maxY) maxY = y;
            }
        }
    }
    if (maxX < minX) {
        DeleteObject(dib);
        return;
    }
    const int inkW = maxX - minX + 1;
    const int inkH = maxY - minY + 1;
    const int originX = rc.left + (tw - inkW) / 2;
    const int originY = rc.top + (th - inkH) / 2;

    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const uint8_t *s = src + (y * srcW + x) * 4;
            // Coverage from darkness (grayscale AA). Ignore near-white pixels.
            const double cov = 1.0 - (s[0] + s[1] + s[2]) / (3.0 * 255.0);
            if (cov < 0.02) continue;
            const int dx = originX + (x - minX);
            const int dy = originY + (y - minY);
            if (dx < 0 || dy < 0 || dx >= dstW || dy >= dstH) continue;
            uint8_t *d = dst + (dy * dstW + dx) * 4;
            if (d[3] == 0) continue;  // don't paint glyphs into transparent chrome
            const double inv = 1.0 - cov;
            // Blend ink over existing premultiplied RGB; keep destination alpha
            // (glyphs must not punch holes or fringes into the layered buffer).
            d[0] = static_cast<uint8_t>(std::clamp(inkB * cov + d[0] * inv, 0.0, 255.0));
            d[1] = static_cast<uint8_t>(std::clamp(inkG * cov + d[1] * inv, 0.0, 255.0));
            d[2] = static_cast<uint8_t>(std::clamp(inkR * cov + d[2] * inv, 0.0, 255.0));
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
    EnsureLogos();

    const bool greentea = g.greentea;
    // Flat, outlined bar (Brutalist and GreenTea); Bubblegum's paw hangs below it.
    const bool brutal = g.brutal || greentea;
    const bool dark = SystemDark();
    const PngBits *logo = CurrentLogo();
    // GreenTea palette (macOS Theme.greenTeaTheme), as r, g, b.
    struct Rgb {
        uint8_t r, g, b;
    };
    auto pick = [&](uint32_t light, uint32_t darkHex) {
        const uint32_t v = dark ? darkHex : light;
        return Rgb{static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8),
                   static_cast<uint8_t>(v)};
    };
    // Vessel (macOS Theme.vesselTheme) shares the layout in cream, near-black and red.
    const bool vsl = g.vessel;
    const Rgb gtPaper = vsl ? pick(0xF7F2E8, 0x251F1D) : pick(0xFFFFFF, 0x202E27),
              gtBorder = vsl ? pick(0xCDC1AB, 0x4A403A) : pick(0xD5E1D9, 0x394E42),
              gtInk = vsl ? pick(0x151515, 0xEFE8DA) : pick(0x25352E, 0xEEF5F0),
              gtTile = vsl ? pick(0xE6DDCB, 0x342B29) : pick(0xF1F6F3, 0x2B3D33);
    const Rgb gtSel = vsl ? Rgb{0xA6, 0x2E, 0x2F} : Rgb{0x00, 0x63, 0x41};

    // Logical sizes mirror macOS Toolbar.swift (controls at the 0.7 scale:
    // mode ≥31×21, tool ≥27×21, from 44×30 and 38×30).
    const int pad = S(brutal ? 10 : 6);
    const int gap = S(brutal ? 10 : 7);
    const int barH = S(brutal ? 34 : 34);
    const int btnH = S(21);
    const int modeW = S(31);
    const int toolW = S(27);
    const int lockW = S(26);

    int logoDrawW = S(brutal ? 92 : 120);
    int logoDrawH = S(brutal ? 25 : 39);
    if (logo && logo->w > 0 && logo->h > 0) {
        // Keep aspect; fit height to bar (+ paw for bubblegum).
        const double aspect = static_cast<double>(logo->w) / logo->h;
        if (brutal) {
            logoDrawH = S(25);
            logoDrawW = static_cast<int>(std::lround(logoDrawH * aspect));
        } else {
            logoDrawH = S(39);  // includes hanging paw
            logoDrawW = static_cast<int>(std::lround(logoDrawH * aspect));
        }
    }

    const int controlsW = modeW * 2 + S(4) + lockW + toolW * 4 + gap * 5;
    const int winW = pad + logoDrawW + gap + controlsW + pad;
    const int winH = brutal ? barH : std::max(barH, logoDrawH);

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

    const double radius = greentea ? S(12) : (brutal ? S(3) : S(12));
    if (brutal) {
        const uint8_t paper = dark ? 28 : 255;
        if (greentea)
            FillRoundedOpaque(bits, winW, 0, 0, winW, barH, radius, gtPaper.b, gtPaper.g,
                              gtPaper.r);
        else
            FillRoundedOpaque(bits, winW, 0, 0, winW, barH, radius, paper, paper, paper);
        // 1px border in ink (GreenTea: the soft green hairline).
        const uint8_t ink = dark ? 230 : 20;
        for (int y = 0; y < barH; ++y) {
            for (int x = 0; x < winW; ++x) {
                const double cov = RoundedRectCoverage(x + 0.5, y + 0.5, winW, barH, radius);
                if (cov <= 0) continue;
                const bool onEdge = (x < 1 || y < 1 || x >= winW - 1 || y >= barH - 1);
                if (!onEdge) continue;
                if (greentea)
                    PremulPixel(bits + (y * winW + x) * 4, gtBorder.b, gtBorder.g, gtBorder.r, cov);
                else
                    PremulPixel(bits + (y * winW + x) * 4, ink, ink, ink, cov);
            }
        }
    } else {
        // Fully opaque bubblegum pink — no see-through chrome.
        FillRoundedOpaque(bits, winW, 0, 0, winW, barH, radius, kBarB, kBarG, kBarR);
    }

    // Logo (PNG with its own alpha; paw may hang below the bar).
    const int logoX = pad;
    const int logoY = brutal ? (barH - logoDrawH) / 2 : 0;
    if (logo) {
        BlendPng(bits, winW, winH, *logo, logoX, logoY, logoDrawW, logoDrawH);
    }

    auto setHit = [&](int id, int bx, int by, int bw, int bh) {
        g.hits[id] = {bx, by, bx + bw, by + bh};
    };

    int x = pad + logoDrawW + gap;
    const int btnY = (barH - btnH) / 2;
    const uint8_t inkB = greentea ? gtInk.b : (brutal ? (dark ? 235 : 20) : kPlumB);
    const uint8_t inkG = greentea ? gtInk.g : (brutal ? (dark ? 235 : 20) : kPlumG);
    const uint8_t inkR = greentea ? gtInk.r : (brutal ? (dark ? 235 : 20) : kPlumR);

    // Mode pill tray + selected fill, composited over the bar (no GDI on the DIB).
    const int pillW = modeW * 2 + S(4);
    if (greentea) {
        BlendRoundedOver(bits, winW, x, btnY, pillW, btnH, S(8), gtTile.b, gtTile.g, gtTile.r);
    } else if (!brutal) {
        BlendRoundedOver(bits, winW, x, btnY, pillW, btnH, S(10), kCreamB, kCreamG, kCreamR);
    }
    setHit(kHitTibetan, x, btnY, modeW, btnH);
    setHit(kHitLatin, x + modeW + S(2), btnY, modeW, btnH);

    auto paintMode = [&](int id, const wchar_t *label, bool selected, bool tibetan) {
        const RECT &rc = g.hits[id];
        if (selected) {
            if (greentea) {
                BlendRoundedOver(bits, winW, rc.left, rc.top, modeW, btnH, S(7), gtSel.b, gtSel.g,
                                 gtSel.r);
            } else if (brutal) {
                BlendRoundedOver(bits, winW, rc.left, rc.top, modeW, btnH, S(3), dark ? 230 : 20,
                                 dark ? 230 : 20, dark ? 230 : 20);
            } else {
                BlendRoundedOver(bits, winW, rc.left, rc.top, modeW, btnH, S(8), kPlumB, kPlumG,
                                 kPlumR);
            }
        }
        const bool darkOnLight = brutal && !greentea;  // GreenTea's selected text is white
        const uint8_t tb = selected ? (darkOnLight ? (dark ? 20 : 255) : 255) : inkB;
        const uint8_t tg = selected ? (darkOnLight ? (dark ? 20 : 255) : 255) : inkG;
        const uint8_t tr = selected ? (darkOnLight ? (dark ? 20 : 255) : 255) : inkR;
        HFONT f = tibetan ? MakeTibetanFont(S(11)) : MakeUiFont(S(11), false);
        DrawTextBlend(bits, winW, winH, rc, label, f, tb, tg, tr);
        DeleteObject(f);
    };
    paintMode(kHitTibetan, L"\x0F56\x0F7C\x0F51", !g.latin, true);
    paintMode(kHitLatin, L"A", g.latin, false);
    x += pillW + gap;

    setHit(kHitLock, x, btnY, lockW, btnH);
    {
        HFONT f = MakeIconFont(S(15));
        const wchar_t *glyph = g.locked ? L"\xE72E" : L"\xE785";
        DrawTextBlend(bits, winW, winH, g.hits[kHitLock], glyph, f, inkB, inkG, inkR);
        DeleteObject(f);
    }
    x += lockW + gap;

    auto paintTool = [&](int id, const wchar_t *tibetanLabel) {
        setHit(id, x, btnY, toolW, btnH);
        if (greentea) {
            BlendRoundedOver(bits, winW, x, btnY, toolW, btnH, S(8), gtTile.b, gtTile.g, gtTile.r);
        } else if (!brutal) {
            BlendRoundedOver(bits, winW, x, btnY, toolW, btnH, S(8), kCreamB, kCreamG, kCreamR);
        } else {
            BlendRoundedOver(bits, winW, x, btnY, toolW, btnH, S(3), dark ? 40 : 245,
                             dark ? 40 : 245, dark ? 40 : 245);
        }
        HFONT f = MakeTibetanFont(S(13));
        DrawTextBlend(bits, winW, winH, g.hits[id], tibetanLabel, f, inkB, inkG, inkR);
        DeleteObject(f);
        x += toolW + gap;
    };
    paintTool(kHitSymbols, L"\x0F04");
    paintTool(kHitStacker, L"\x0F40\x0FB5");
    paintTool(kHitDictionary, L"\x0F5A\x0F72\x0F42");
    paintTool(kHitConvert, L"A\x0F0B");

    if (!logo) {
        HFONT f = MakeUiFont(S(brutal ? 14 : 18), true);
        RECT logoRc = {logoX, logoY, logoX + logoDrawW, logoY + (brutal ? logoDrawH : barH)};
        DrawTextBlend(bits, winW, winH, logoRc, L"T-Time", f, inkB, inkG, inkR);
        DeleteObject(f);
    }

    if (!g.placed) LoadOriginOrDefault(winW, winH);

    HDC mem = CreateCompatibleDC(nullptr);
    HGDIOBJ oldBmp = SelectObject(mem, dib);
    POINT topLeft = {g.originX, g.originY};
    SIZE size = {winW, winH};
    POINT src = {0, 0};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(g.hwnd, nullptr, &topLeft, &size, mem, &src, 0, &blend, ULW_ALPHA)) {
        char line[96];
        sprintf_s(line, "UpdateLayeredWindow failed err=%lu", GetLastError());
        HostLog(line);
    }
    SelectObject(mem, oldBmp);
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
    LayoutAndPaint();
    // Always re-assert visibility + Z-order; a prior non-owner hide or a failed
    // first paint must not leave the bar stuck invisible.
    SetWindowPos(g.hwnd, HWND_TOPMOST, g.originX, g.originY, g.winW, g.winH,
                 SWP_SHOWWINDOW | SWP_NOACTIVATE);
    ShowWindow(g.hwnd, SW_SHOWNOACTIVATE);
    g.showGraceUntil = GetTickCount64() + 200;  // brief race guard only
    HostLog(IsWindowVisible(g.hwnd) ? "ShowBar visible=1" : "ShowBar visible=0");
}

void HideBar() {
    TouchIdle();
    ShowWindow(g.hwnd, SW_HIDE);
    HostLog("HideBar");
}

void ApplyState(WPARAM w, HWND callback) {
    TouchIdle();
    if (callback && IsWindow(callback)) g.ownerCallback = callback;
    bool latin = false, locked = false, brutal = false;
    UnpackState(w, &latin, &locked, &brutal);
    g.latin = latin;
    g.locked = locked;
    g.vessel = ttime_settings::Style() == ttime_settings::kStyleVessel;
    g.killme = ttime_settings::Style() == ttime_settings::kStyleKillme;
    g.greentea = g.vessel || ttime_settings::Style() == ttime_settings::kStyleGreenTea;
    g.brutal = brutal && !g.greentea;
    if (IsWindowVisible(g.hwnd)) LayoutAndPaint();
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == MsgShow()) {
        HostLog("MsgShow");
        if (lParam && IsWindow(reinterpret_cast<HWND>(lParam)))
            g.ownerCallback = reinterpret_cast<HWND>(lParam);
        ApplyState(wParam, g.ownerCallback);
        ShowBar();
        return 0;
    }
    if (msg == MsgHide()) {
        // wParam=1 force (Deactivate). Otherwise: ignore non-owner and short grace.
        const bool force = (wParam == 1);
        const HWND who = reinterpret_cast<HWND>(lParam);
        if (!force) {
            if (who && g.ownerCallback && who != g.ownerCallback && IsWindow(g.ownerCallback)) {
                HostLog("MsgHide ignored (non-owner)");
                return 0;
            }
            if (GetTickCount64() < g.showGraceUntil) {
                HostLog("MsgHide ignored (show grace)");
                return 0;
            }
        }
        if (who && who == g.ownerCallback) g.ownerCallback = nullptr;
        HostLog(force ? "MsgHide force" : "MsgHide");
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
    if (msg == MsgRestyle()) {
        // Settings wrote a new Style; keep latin/lock, refresh look from HKCU.
        g.vessel = (ttime_settings::Style() == ttime_settings::kStyleVessel);
        g.killme = (ttime_settings::Style() == ttime_settings::kStyleKillme);
        g.greentea = g.vessel || (ttime_settings::Style() == ttime_settings::kStyleGreenTea);
        g.brutal = ttime_settings::IsBrutalFamily() && !g.greentea;
        if (IsWindowVisible(g.hwnd)) LayoutAndPaint();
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
                PostQuitMessage(0);
            } else {
                TouchIdle();
            }
        }
        return 0;
    case WM_NCHITTEST: {
        POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd, &pt);
        if (HitTest(pt.x, pt.y) >= 0) return HTCLIENT;
        return HTCAPTION;
    }
    case WM_LBUTTONDOWN:
        g.pressed = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        return 0;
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
            SendAction(kActionDictionary);
            break;
        case kHitConvert:
            SendAction(kActionConvert);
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
        CloseHandle(mutex);
        return 0;
    }

    // Sharp pixels on 125%/150% displays (avoid bitmap upscaling blur).
    using SetDpiAwarenessFn = BOOL(WINAPI *)(HANDLE);
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        auto fn = reinterpret_cast<SetDpiAwarenessFn>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn) fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)));  // PER_MONITOR_AWARE_V2
    }

    // WIC needs COM.
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kHostClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);

    g = {};
    g.dpi = USER_DEFAULT_SCREEN_DPI;
    g.brutal = ttime_settings::IsBrutalFamily();
    g.killme = (ttime_settings::Style() == ttime_settings::kStyleKillme);
    g.vessel = (ttime_settings::Style() == ttime_settings::kStyleVessel);
    g.greentea = g.vessel || (ttime_settings::Style() == ttime_settings::kStyleGreenTea);

    g.hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                             kHostClassName, L"T-Time Toolbar", WS_POPUP, 0, 0, 10, 10, nullptr,
                             nullptr, instance, nullptr);
    if (!g.hwnd) {
        CoUninitialize();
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
    CoUninitialize();
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}

}  // namespace ttime_toolbar
