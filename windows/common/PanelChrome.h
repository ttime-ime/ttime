#pragma once

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

// Shared navigator chrome for Symbols / Stacker / Dictionary — one floating
// "popup" made of three exclusive windows (same idea as macOS PanelTabs).
namespace ttime_panel {

enum class PanelTab : int { Symbols = 0, Stacker = 1, Dictionary = 2 };

constexpr int kTabCount = 3;

constexpr int kHitNone = -1;
constexpr int kHitClose = -2;
constexpr int kHitDrag = -3;  // header chrome / selected tab (drag handle)

const wchar_t *TabTitle(PanelTab tab);
PanelTab NextTab(PanelTab tab);
PanelTab TabFromIndex(int index);

// Brutalist or killme (killme looks the same; only its logo and pictures differ).
bool IsBrutalStyle();
bool IsKillmeStyle();
// GreenTea or Vessel: the two looks that share one flat layout.
bool IsGreenTeaStyle();
bool IsVesselStyle();
bool SystemDark();

int ScalePx(int logical, int dpi);
int HeaderHeight(int dpi);
int NavigatorWidth(int dpi);  // the default width
// The navigator's width as the user last left it (its edges resize it), else the default;
// never under MinNavigatorWidth. The tabs lay out to it.
int LoadNavigatorWidth(int dpi);
void SaveNavigatorWidth(int widthPx);
int MinNavigatorWidth(int dpi);
int MaxNavigatorWidth(int dpi);
int DefaultHeight(PanelTab tab, int dpi);
int MinHeight(PanelTab tab, int dpi);
int LoadHeight(PanelTab tab, int dpi);
void SaveHeight(PanelTab tab, int heightPx);

bool LoadOrigin(int *x, int *y);
void SaveOrigin(int x, int y);

void PlaceWindow(HWND hwnd, int w, int h);
void SaveWindowOrigin(HWND hwnd);
// Clips the window to the style's panel radius; call again after every resize.
void ApplyRoundedCorners(HWND hwnd);
// Rounded outline in the style's panelBorder colour; call last in WM_PAINT.
void PaintPanelBorder(HDC hdc, const RECT &client, int dpi);

// --- Theme (macOS Theme.swift tokens) ----------------------------------------

struct Color {
    uint8_t r = 0, g = 0, b = 0;
    COLORREF Ref() const { return RGB(r, g, b); }
};

struct Theme {
    bool brutal = false;
    bool greentea = false;  // flat like brutal: GreenTea (white and green) or Vessel
    bool vessel = false;    // Vessel: cream, near-black and red (also sets greentea)
    bool dark = false;
    Color paper, ink, secondaryText, mutedText, controlBorder, separator;
    Color tile, surface, accent, selection, selectedInk, selectedCaption;
    Color panelBorder, dimmedFill, unavailableFill, glyphCaption;
    int panelRadius = 24;  // logical
    int cellRadius = 9;
};

Theme CurrentTheme();

HFONT MakeUiFont(int px, bool bold);
HFONT MakeSerifFont(int px, bool bold);  // Didot → Georgia
HFONT MakeTibetanFont(int px);
void EnsurePanelFonts();  // private AddFontResourceEx for Nunito / Noto Serif Tibetan

void FillRectColor(HDC hdc, const RECT &rc, Color c);
void FillRoundRectColor(HDC hdc, const RECT &rc, int radiusPx, Color fill, Color *border);
// Soft-edged round fill over `paper` (avoids GDI RoundRect jaggies on panel chrome).
void FillRoundRectSoft(HDC hdc, const RECT &rc, int radiusPx, Color fill, Color paper,
                       Color *border);

// Banner height for navigator art: natural aspect, hard-capped so the glyph grid remains visible.
int BannerHeight(int imageW, int imageH, int drawW, int dpi, bool brutal);

struct HeaderMetrics {
    RECT tabRc[kTabCount]{};
    RECT closeRc{};
    RECT wordmarkRc{};  // brutal (the name) and GreenTea (the logo)
    int headerH = 0;
};

void LayoutHeader(int clientW, int dpi, HeaderMetrics *out);
void PaintHeader(HDC hdc, int clientW, int dpi, PanelTab selected);
// Returns kHitNone / kHitClose / kHitDrag / 0..2. Selected tab → kHitDrag (window move).
int HitHeader(int x, int y, int clientW, int dpi, PanelTab selected);

// Screen-coordinate window drag (works with WS_EX_NOACTIVATE).
struct DragState {
    bool active = false;
    POINT startScreen{};
    POINT originScreen{};
};
// moveHwnd is repositioned; captureHwnd receives mouse (defaults to moveHwnd).
void DragBegin(DragState *d, HWND moveHwnd, HWND captureHwnd = nullptr);
void DragUpdate(DragState *d, HWND moveHwnd);
void DragEnd(DragState *d, HWND moveHwnd);

UINT GetWindowDpiSafe(HWND hwnd);

// WIC image (PNG/WebP) — straight BGRA.
struct ImageBits {
    std::vector<uint8_t> bgra;
    int w = 0;
    int h = 0;
};
bool LoadImageFile(const std::wstring &path, ImageBits *out);
// Stretch to exact dstW×dstH (prefer DrawImageContain for art).
// `over`, if given, is the colour the picture sits on: its transparent parts show it.
void DrawImage(HDC hdc, const ImageBits &img, int dstX, int dstY, int dstW, int dstH,
               const Color *over = nullptr);
// Aspect-fit inside the box; letterbox with `paper`. Never stretches.
void DrawImageContain(HDC hdc, const ImageBits &img, int boxX, int boxY, int boxW, int boxH,
                      Color paper);
std::wstring FindAssetsDir();

// Content inset matching macOS PanelTabs.insets.left/right (22 logical).
int ContentInset(int dpi);

// Ink above and below the baseline, shared by every cell in one inventory
// (macOS GlyphCaptionLayout). A shared envelope keeps short letters on the same
// line as tall ones.
struct GlyphEnvelope {
    int above = 0;
    int below = 0;
};

// `above` / `below` are pixels from the baseline. `advance` is the typographic width.
bool MeasureGlyphBaseline(HFONT font, const wchar_t *text, int *above, int *below, int *advance);

// Draw glyph + caption the way macOS GlyphCaptionLayout does: caption band at the
// bottom, baseline biased toward that band (28% of the spare space sits under the ink).
void DrawBaselineCell(HDC hdc, const RECT &cell, int dpi, bool brutal, HFONT glyphFont,
                      const wchar_t *glyph, HFONT capFont, const wchar_t *caption,
                      COLORREF glyphColor, COLORREF capColor, GlyphEnvelope env);

}  // namespace ttime_panel
