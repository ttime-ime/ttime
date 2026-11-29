#include "SymbolsPanel.h"

#include "Globals.h"
#include "Json.h"
#include "PanelChrome.h"

#include <windowsx.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {

constexpr wchar_t kClass[] = L"TTimeSymbolsPanel";
constexpr int kCols = 7;
constexpr UINT kMsgHide = WM_USER + 60;

ttime_panel::ImageBits g_banner;
int g_bannerStyle = -1;  // 0 bubblegum, 1 brutal; reloaded when the style changes

void EnsureBanner() {
    const int style = ttime_panel::IsBrutalStyle() ? 1 : 0;
    if (g_bannerStyle == style) return;
    g_bannerStyle = style;
    g_banner = ttime_panel::ImageBits{};
    const std::wstring dir = ttime_panel::FindAssetsDir();
    if (dir.empty()) return;
    // PNG first: WIC has no WebP decoder on a stock Windows 10.
    const wchar_t *stem = style ? L"\\symbols-brutal" : L"\\symbols-art";
    if (!ttime_panel::LoadImageFile(dir + stem + L".png", &g_banner))
        ttime_panel::LoadImageFile(dir + stem + L".webp", &g_banner);
}

std::wstring CategoryUpper(const std::wstring &s) {
    std::wstring out = s;
    for (wchar_t &c : out) {
        if (c >= L'a' && c <= L'z') c = static_cast<wchar_t>(c - L'a' + L'A');
    }
    return out;
}

struct Layout {
    int dpi = 96;
    int inset = 22;
    int headerH = 34;
    int bannerH = 0;
    int railH = 18;
    int footerH = 40;
    int cellW = 58;
    int cellH = 54;
    int gapX = 12;
    int gapY = 4;
    int cols = kCols;
    int gridTop = 0;
    int contentH = 0;
};

Layout ComputeLayout(int dpi, int entryCount) {
    Layout L;
    L.dpi = dpi;
    const ttime_panel::Theme th = ttime_panel::CurrentTheme();
    L.inset = ttime_panel::ContentInset(dpi);
    L.headerH = ttime_panel::HeaderHeight(dpi);
    L.footerH = ttime_panel::ScalePx(40, dpi);
    L.railH = ttime_panel::ScalePx(th.brutal ? 16 : 18, dpi);
    // macOS symbolsCell: bubblegum 58×54, brutal 56×52. Gap so seven columns span the inset.
    L.cellW = ttime_panel::ScalePx(th.brutal ? 56 : 58, dpi);
    L.cellH = ttime_panel::ScalePx(th.brutal ? 52 : 54, dpi);
    L.gapX = ttime_panel::ScalePx(th.brutal ? 14 : 16, dpi);
    L.gapY = ttime_panel::ScalePx(th.brutal ? 2 : 4, dpi);
    L.cols = kCols;

    EnsureBanner();
    const int innerW = ttime_panel::NavigatorWidth(dpi) - L.inset * 2;
    if (g_banner.w > 0 && g_banner.h > 0) {
        L.bannerH = ttime_panel::BannerHeight(g_banner.w, g_banner.h, innerW, dpi, th.brutal);
    }

    const int rows = entryCount <= 0 ? 1 : (entryCount + L.cols - 1) / L.cols;
    const int gridH = rows * L.cellH + (rows - 1) * L.gapY;
    L.gridTop = L.headerH + ttime_panel::ScalePx(8, dpi) + L.bannerH +
                ttime_panel::ScalePx(8, dpi) + L.railH + ttime_panel::ScalePx(6, dpi);
    L.contentH = L.gridTop + gridH + L.footerH;
    return L;
}

}  // namespace

SymbolsPanel *SymbolsPanel::hookOwner_ = nullptr;

SymbolsPanel::SymbolsPanel() : model_(ttime_symbols_model_new()) {}

SymbolsPanel::~SymbolsPanel() {
    RemoveKeyHook();
    if (hwnd_) DestroyWindow(hwnd_);
    ttime_symbols_model_free(model_);
    model_ = nullptr;
}

void SymbolsPanel::SetOnInsert(InsertFn fn, void *user) {
    onInsert_ = fn;
    onInsertUser_ = user;
}

void SymbolsPanel::SetOnClose(CloseFn fn, void *user) {
    onClose_ = fn;
    onCloseUser_ = user;
}

void SymbolsPanel::SetOnSelectTab(SelectTabFn fn, void *user) {
    onSelectTab_ = fn;
    onSelectTabUser_ = user;
}

bool SymbolsPanel::IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }

void SymbolsPanel::InstallKeyHook() {
    if (keyHook_) return;
    hookOwner_ = this;
    keyHook_ = SetWindowsHookExW(WH_KEYBOARD, KeyHookProc, nullptr, GetCurrentThreadId());
}

void SymbolsPanel::RemoveKeyHook() {
    if (keyHook_) {
        UnhookWindowsHookEx(keyHook_);
        keyHook_ = nullptr;
    }
    if (hookOwner_ == this) hookOwner_ = nullptr;
}

LRESULT CALLBACK SymbolsPanel::KeyHookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && hookOwner_ && hookOwner_->IsVisible()) {
        const bool keyUp = (lParam & (1 << 31)) != 0;
        if (!keyUp && hookOwner_->HandleNavKey(wParam)) return 1;
    }
    return CallNextHookEx(hookOwner_ ? hookOwner_->keyHook_ : nullptr, code, wParam, lParam);
}

void SymbolsPanel::Hide() {
    RemoveKeyHook();
    if (hwnd_) {
        ttime_panel::SaveWindowOrigin(hwnd_);
        ShowWindow(hwnd_, SW_HIDE);
    }
    if (onClose_) onClose_(onCloseUser_);
}

void SymbolsPanel::Toggle() {
    if (IsVisible())
        Hide();
    else
        Show();
}

void SymbolsPanel::EnsureWindow() {
    if (hwnd_) return;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    RegisterClassW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClass, L"Symbols",
                            WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, g_hInst, this);
    ttime_panel::ApplyRoundedCorners(hwnd_);
}

void SymbolsPanel::ReloadState() {
    entries_.clear();
    hint_.clear();
    categoryLabel_.clear();
    if (!model_) return;
    char *json = ttime_symbols_model_state_json(model_);
    if (!json) return;

    ttime_json::Value state;
    const bool parsed = ttime_json::Parse(json, &state);
    ttime_string_free(json);
    if (!parsed) return;

    selected_ = state.Int("selected", 0);
    const std::string cat = state.String("category");
    categoryLabel_ = cat.empty() ? std::wstring(L"all") : Utf8ToWide(cat.c_str());
    const std::string hint = state.String("hint");
    if (!hint.empty()) hint_ = Utf8ToWide(hint.c_str());

    for (const ttime_json::Value &r : state.Array("results")) {
        const std::string text = r.String("text");
        if (text.empty()) continue;
        const std::string display = r.String("display", text);
        Entry e;
        e.text = Utf8ToWide(text.c_str());
        e.display = Utf8ToWide(display.empty() ? text.c_str() : display.c_str());
        e.ewts = Utf8ToWide(r.String("ewts").c_str());
        e.name = Utf8ToWide(r.String("name").c_str());
        entries_.push_back(std::move(e));
    }
    if (selected_ < 0) selected_ = 0;
    if (!entries_.empty() && selected_ >= static_cast<int>(entries_.size())) {
        selected_ = static_cast<int>(entries_.size()) - 1;
    }
    if (hint_.empty() && !entries_.empty() && selected_ >= 0 &&
        selected_ < static_cast<int>(entries_.size())) {
        const Entry &e = entries_[static_cast<size_t>(selected_)];
        hint_ = e.name;
        if (!e.ewts.empty()) {
            hint_ += L"  ·  ";
            hint_ += e.ewts;
        }
    }
}

void SymbolsPanel::Place() {
    if (!hwnd_) return;
    dpi_ = static_cast<int>(ttime_panel::GetWindowDpiSafe(hwnd_));
    EnsureBanner();
    const Layout L = ComputeLayout(dpi_, static_cast<int>(entries_.size()));
    const int w = ttime_panel::NavigatorWidth(dpi_);
    // Prefer content-tight height; honour a taller remembered size.
    const int floor = ttime_panel::MinHeight(ttime_panel::PanelTab::Symbols, dpi_);
    int workH = L.contentH;
    HMONITOR mon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    if (GetMonitorInfoW(mon, &mi)) {
        const int margin = ttime_panel::ScalePx(8, dpi_);
        workH = (mi.rcWork.bottom - mi.rcWork.top) - margin * 2;
    }
    int h = L.contentH;
    if (h > workH) h = workH;
    if (h < floor && floor <= workH) h = floor;
    ttime_panel::SaveHeight(ttime_panel::PanelTab::Symbols, h);
    ttime_panel::PlaceWindow(hwnd_, w, h);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void SymbolsPanel::Show() {
    EnsureWindow();
    g_bannerStyle = -1;
    g_banner = {};
    EnsureBanner();
    ttime_panel::EnsurePanelFonts();
    if (model_) {
        ttime_symbols_model_clear_query(model_);
        ttime_symbols_model_set_category(model_, nullptr);
        ttime_symbols_model_select(model_, 0);
        ttime_symbols_model_set_hint(
            model_, "Click or Enter inserts · Arrows move · Tab cycles panels · Esc closes");
    }
    ReloadState();
    Place();
    InstallKeyHook();
}

void SymbolsPanel::InsertSelected() {
    if (selected_ < 0 || selected_ >= static_cast<int>(entries_.size())) return;
    if (model_) ttime_symbols_model_select(model_, selected_);
    if (onInsert_) onInsert_(entries_[static_cast<size_t>(selected_)].text.c_str(), onInsertUser_);
}

int SymbolsPanel::HitTest(int x, int y) const {
    const Layout L = ComputeLayout(dpi_, static_cast<int>(entries_.size()));
    if (y < L.gridTop) return -1;
    const int col = (x - L.inset) / (L.cellW + L.gapX);
    const int row = (y - L.gridTop) / (L.cellH + L.gapY);
    if (col < 0 || col >= L.cols || row < 0) return -1;
    const int index = row * L.cols + col;
    if (index < 0 || index >= static_cast<int>(entries_.size())) return -1;
    const int cellX = L.inset + col * (L.cellW + L.gapX);
    const int cellY = L.gridTop + row * (L.cellH + L.gapY);
    if (x >= cellX + L.cellW || y >= cellY + L.cellH) return -1;
    return index;
}

bool SymbolsPanel::HandleNavKey(WPARAM vk) {
    if (!IsVisible() || !model_) return false;
    switch (vk) {
    case VK_ESCAPE:
        if (hwnd_) PostMessageW(hwnd_, kMsgHide, 0, 0);
        return true;
    case VK_LEFT:
        ttime_symbols_model_move(model_, -1);
        ReloadState();
        InvalidateRect(hwnd_, nullptr, TRUE);
        return true;
    case VK_RIGHT:
        ttime_symbols_model_move(model_, 1);
        ReloadState();
        InvalidateRect(hwnd_, nullptr, TRUE);
        return true;
    case VK_UP:
        ttime_symbols_model_move(model_, -kCols);
        ReloadState();
        InvalidateRect(hwnd_, nullptr, TRUE);
        return true;
    case VK_DOWN:
        ttime_symbols_model_move(model_, kCols);
        ReloadState();
        InvalidateRect(hwnd_, nullptr, TRUE);
        return true;
    case VK_TAB:
        if (GetKeyState(VK_SHIFT) & 0x8000) {
            ttime_symbols_model_next_category(model_);
            ReloadState();
            Place();
            return true;
        }
        if (onSelectTab_)
            onSelectTab_(ttime_panel::NextTab(ttime_panel::PanelTab::Symbols), onSelectTabUser_);
        return true;
    case VK_RETURN:
        InsertSelected();
        return true;
    default:
        return false;
    }
}

LRESULT CALLBACK SymbolsPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SymbolsPanel *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<SymbolsPanel *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SymbolsPanel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_DPICHANGED:
        self->dpi_ = HIWORD(wParam);
        self->Place();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        self->dpi_ = static_cast<int>(ttime_panel::GetWindowDpiSafe(hwnd));
        EnsureBanner();
        const ttime_panel::Theme th = ttime_panel::CurrentTheme();
        const Layout L = ComputeLayout(self->dpi_, static_cast<int>(self->entries_.size()));
        ttime_panel::FillRectColor(hdc, rc, th.paper);
        ttime_panel::PaintHeader(hdc, rc.right, self->dpi_, ttime_panel::PanelTab::Symbols);

        int y = L.headerH + ttime_panel::ScalePx(8, self->dpi_);
        const int innerW = rc.right - L.inset * 2;

        if (L.bannerH > 0 && g_banner.w > 0) {
            ttime_panel::DrawImageContain(hdc, g_banner, L.inset, y, innerW, L.bannerH, th.paper);
            y += L.bannerH + ttime_panel::ScalePx(12, self->dpi_);
        }

        HFONT rail = th.brutal
                         ? ttime_panel::MakeUiFont(ttime_panel::ScalePx(12, self->dpi_), true)
                         : ttime_panel::MakeUiFont(ttime_panel::ScalePx(13, self->dpi_), true);
        HGDIOBJ oldF = SelectObject(hdc, rail);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, th.secondaryText.Ref());
        RECT railRc = {L.inset, y, rc.right - L.inset, y + L.railH};
        std::wstring railText =
            th.brutal ? CategoryUpper(self->categoryLabel_) : self->categoryLabel_;
        DrawTextW(hdc, railText.c_str(), -1, &railRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(hdc, oldF);
        DeleteObject(rail);

        const int radius = ttime_panel::ScalePx(th.cellRadius, self->dpi_);
        const int glyphPx = ttime_panel::ScalePx(18, self->dpi_);
        HFONT glyphFont = ttime_panel::MakeTibetanFont(glyphPx);
        HFONT capFont =
            th.brutal ? ttime_panel::MakeSerifFont(ttime_panel::ScalePx(10, self->dpi_), false)
                      : ttime_panel::MakeUiFont(ttime_panel::ScalePx(10, self->dpi_), true);
        ttime_panel::GlyphEnvelope env{};
        for (const auto &e : self->entries_) {
            int above = 0, below = 0, advance = 0;
            if (!ttime_panel::MeasureGlyphBaseline(glyphFont, e.display.c_str(), &above, &below,
                                                   &advance))
                continue;
            if (above > env.above) env.above = above;
            if (below > env.below) env.below = below;
        }
        if (env.above <= 0) env.above = glyphPx * 115 / 100;
        if (env.below <= 0) env.below = glyphPx * 55 / 100;

        for (size_t i = 0; i < self->entries_.size(); i++) {
            const int col = static_cast<int>(i) % L.cols;
            const int row = static_cast<int>(i) / L.cols;
            RECT cell = {L.inset + col * (L.cellW + L.gapX), L.gridTop + row * (L.cellH + L.gapY),
                         0, 0};
            cell.right = cell.left + L.cellW;
            cell.bottom = cell.top + L.cellH;
            if (cell.bottom > rc.bottom - L.footerH + ttime_panel::ScalePx(4, self->dpi_)) break;

            const bool on = static_cast<int>(i) == self->selected_;
            if (on) {
                ttime_panel::FillRoundRectSoft(hdc, cell, radius, th.selection, th.paper, nullptr);
            } else {
                ttime_panel::Color border = th.controlBorder;
                ttime_panel::FillRoundRectSoft(hdc, cell, radius, th.tile, th.paper, &border);
            }
            const COLORREF capColor = on ? th.selectedCaption.Ref() : th.glyphCaption.Ref();
            ttime_panel::DrawBaselineCell(hdc, cell, self->dpi_, th.brutal, glyphFont,
                                          self->entries_[i].display.c_str(), capFont,
                                          self->entries_[i].ewts.c_str(),
                                          on ? th.selectedInk.Ref() : th.ink.Ref(), capColor, env);
        }

        RECT footer = {L.inset, rc.bottom - L.footerH + ttime_panel::ScalePx(10, self->dpi_),
                       rc.right - L.inset, rc.bottom - ttime_panel::ScalePx(14, self->dpi_)};
        HFONT hintF = ttime_panel::MakeUiFont(ttime_panel::ScalePx(13, self->dpi_), false);
        SelectObject(hdc, hintF);
        SetTextColor(hdc, th.mutedText.Ref());
        DrawTextW(hdc, self->hint_.c_str(), -1, &footer,
                  DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
        DeleteObject(hintF);
        DeleteObject(glyphFont);
        DeleteObject(capFont);

        ttime_panel::PaintPanelBorder(hdc, rc, self->dpi_);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        const int hit =
            ttime_panel::HitHeader(x, y, rc.right, self->dpi_, ttime_panel::PanelTab::Symbols);
        if (hit == ttime_panel::kHitClose) {
            self->Hide();
            return 0;
        }
        if (hit >= 0 && hit < ttime_panel::kTabCount) {
            if (self->onSelectTab_)
                self->onSelectTab_(ttime_panel::TabFromIndex(hit), self->onSelectTabUser_);
            return 0;
        }
        if (hit == ttime_panel::kHitDrag) {
            ttime_panel::DragBegin(&self->drag_, hwnd);
            return 0;
        }
        const int index = self->HitTest(x, y);
        if (index >= 0) {
            if (self->model_) ttime_symbols_model_select(self->model_, index);
            self->ReloadState();
            InvalidateRect(hwnd, nullptr, TRUE);
            UpdateWindow(hwnd);
            self->InsertSelected();
            return 0;
        }
        ttime_panel::DragBegin(&self->drag_, hwnd);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (self->drag_.active) {
            ttime_panel::DragUpdate(&self->drag_, hwnd);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (self->drag_.active) {
            ttime_panel::DragEnd(&self->drag_, hwnd);
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        if (self->drag_.active && reinterpret_cast<HWND>(lParam) != hwnd)
            self->drag_.active = false;
        return 0;
    case kMsgHide:
        self->Hide();
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_DESTROY:
        self->RemoveKeyHook();
        self->hwnd_ = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
