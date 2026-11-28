#include "SymbolsPanel.h"

#include "Globals.h"

#include <windowsx.h>

#include <cstdlib>
#include <cstring>

namespace {

constexpr wchar_t kClass[] = L"TTimeSymbolsPanel";
constexpr int kCols = 8;
constexpr int kCellW = 52;
constexpr int kCellH = 56;
constexpr int kPad = 8;
constexpr int kHeaderH = 28;
constexpr int kFooterH = 36;
constexpr int kGap = 4;
constexpr UINT kMsgHide = WM_USER + 60;

// Minimal JSON string-field reader: finds "key":"…" (handles \\ and \").
bool JsonStringField(const char *json, const char *key, std::string *out) {
    if (!json || !key || !out) return false;
    std::string needle = std::string("\"") + key + "\":";
    const char *p = strstr(json, needle.c_str());
    if (!p) return false;
    p += needle.size();
    while (*p == ' ') p++;
    if (*p == 'n' && strncmp(p, "null", 4) == 0) {
        out->clear();
        return true;
    }
    if (*p != '"') return false;
    p++;
    out->clear();
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            out->push_back(*p++);
        } else {
            out->push_back(*p++);
        }
    }
    return true;
}

bool JsonIntField(const char *json, const char *key, int *out) {
    if (!json || !key || !out) return false;
    std::string needle = std::string("\"") + key + "\":";
    const char *p = strstr(json, needle.c_str());
    if (!p) return false;
    p += needle.size();
    while (*p == ' ') p++;
    *out = atoi(p);
    return true;
}

// Walk each object inside "results":[ … ] (brace depth; good enough for our flat objects).
void ForEachResultObject(const char *json, void (*fn)(const char *obj, size_t len, void *user),
                         void *user) {
    const char *p = strstr(json, "\"results\":");
    if (!p) return;
    p = strchr(p, '[');
    if (!p) return;
    p++;
    while (*p) {
        while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\r') p++;
        if (*p == ']') break;
        if (*p != '{') break;
        const char *start = p;
        int depth = 0;
        do {
            if (*p == '{') depth++;
            else if (*p == '}') depth--;
            else if (*p == '"') {
                p++;
                while (*p && *p != '"') {
                    if (*p == '\\' && p[1]) p++;
                    p++;
                }
            }
            if (*p) p++;
        } while (*p && depth > 0);
        fn(start, static_cast<size_t>(p - start), user);
    }
}

struct EntryBuild {
    std::wstring text;
    std::wstring display;
    std::wstring ewts;
    std::wstring name;
};

struct BuildCtx {
    std::vector<EntryBuild> *out;
};

void OnResultObject(const char *obj, size_t len, void *user) {
    auto *ctx = static_cast<BuildCtx *>(user);
    std::string slice(obj, len);
    std::string text, display, ewts, name;
    JsonStringField(slice.c_str(), "text", &text);
    JsonStringField(slice.c_str(), "display", &display);
    JsonStringField(slice.c_str(), "ewts", &ewts);
    JsonStringField(slice.c_str(), "name", &name);
    if (text.empty()) return;
    if (display.empty()) display = text;
    EntryBuild e;
    e.text = Utf8ToWide(text.c_str());
    e.display = Utf8ToWide(display.c_str());
    e.ewts = Utf8ToWide(ewts.c_str());
    e.name = Utf8ToWide(name.c_str());
    ctx->out->push_back(std::move(e));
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

bool SymbolsPanel::IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }

void SymbolsPanel::InstallKeyHook() {
    if (keyHook_) return;
    hookOwner_ = this;
    // Same UI thread as the host app (in-proc TIP): catches Esc/arrows even if TSF
    // briefly loses the key sink after a click on this non-activating window.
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
        if (!keyUp && hookOwner_->HandleNavKey(wParam)) {
            return 1;  // eat: do not pass to the document
        }
    }
    return CallNextHookEx(hookOwner_ ? hookOwner_->keyHook_ : nullptr, code, wParam, lParam);
}

void SymbolsPanel::Hide() {
    RemoveKeyHook();
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
    if (onClose_) onClose_(onCloseUser_);
}

void SymbolsPanel::ToggleNear(POINT nearScreen) {
    if (IsVisible()) Hide();
    else ShowNear(nearScreen);
}

void SymbolsPanel::EnsureWindow() {
    if (hwnd_) return;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClass, L"Symbols",
                            WS_POPUP | WS_BORDER, 0, 0, 100, 100, nullptr, nullptr, g_hInst, this);
}

void SymbolsPanel::ReloadState() {
    entries_.clear();
    hint_.clear();
    categoryLabel_.clear();
    if (!model_) return;
    char *json = ttime_symbols_model_state_json(model_);
    if (!json) return;

    JsonIntField(json, "selected", &selected_);
    std::string cat;
    if (JsonStringField(json, "category", &cat) && !cat.empty()) {
        categoryLabel_ = Utf8ToWide(cat.c_str());
    } else {
        categoryLabel_ = L"all";
    }
    std::string hint;
    if (JsonStringField(json, "hint", &hint) && !hint.empty()) {
        hint_ = Utf8ToWide(hint.c_str());
    }

    std::vector<EntryBuild> built;
    BuildCtx ctx{&built};
    ForEachResultObject(json, OnResultObject, &ctx);
    ttime_string_free(json);

    for (auto &b : built) {
        Entry e;
        e.text = std::move(b.text);
        e.display = std::move(b.display);
        e.ewts = std::move(b.ewts);
        e.name = std::move(b.name);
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

void SymbolsPanel::Place(POINT nearScreen) {
    if (!hwnd_) return;
    const int rows = entries_.empty()
                         ? 1
                         : (static_cast<int>(entries_.size()) + kCols - 1) / kCols;
    const int gridW = kPad * 2 + kCols * kCellW + (kCols - 1) * kGap;
    const int gridH = kPad * 2 + rows * kCellH + (rows - 1) * kGap;
    const int w = gridW;
    const int h = kHeaderH + gridH + kFooterH;

    int x = nearScreen.x;
    int y = nearScreen.y + 8;
    MONITORINFO mi = {sizeof(mi)};
    HMONITOR mon = MonitorFromPoint(nearScreen, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(mon, &mi)) {
        if (x + w > mi.rcWork.right) x = mi.rcWork.right - w;
        if (x < mi.rcWork.left) x = mi.rcWork.left;
        if (y + h > mi.rcWork.bottom) y = nearScreen.y - h - 8;
        if (y < mi.rcWork.top) y = mi.rcWork.top;
    }
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void SymbolsPanel::ShowNear(POINT nearScreen) {
    EnsureWindow();
    if (model_) {
        ttime_symbols_model_clear_query(model_);
        ttime_symbols_model_set_category(model_, nullptr);
        ttime_symbols_model_select(model_, 0);
        ttime_symbols_model_set_hint(
            model_, "Click or Enter inserts · Arrows move · Tab category · Esc / Close");
    }
    ReloadState();
    Place(nearScreen);
    InstallKeyHook();
}

RECT SymbolsPanel::CloseButtonRect() const {
    RECT rc = {};
    if (hwnd_) GetClientRect(hwnd_, &rc);
    RECT close = {rc.right - 56, 2, rc.right - 4, kHeaderH - 2};
    return close;
}

bool SymbolsPanel::HitClose(int x, int y) const {
    RECT c = CloseButtonRect();
    POINT p{x, y};
    return PtInRect(&c, p) != FALSE;
}

void SymbolsPanel::InsertSelected() {
    if (selected_ < 0 || selected_ >= static_cast<int>(entries_.size())) return;
    if (model_) ttime_symbols_model_select(model_, selected_);
    if (onInsert_) onInsert_(entries_[static_cast<size_t>(selected_)].text.c_str(), onInsertUser_);
}

int SymbolsPanel::HitTest(int x, int y) const {
    const int gridTop = kHeaderH + kPad;
    const int gridLeft = kPad;
    if (y < gridTop) return -1;
    const int col = (x - gridLeft) / (kCellW + kGap);
    const int row = (y - gridTop) / (kCellH + kGap);
    if (col < 0 || col >= kCols || row < 0) return -1;
    const int index = row * kCols + col;
    if (index < 0 || index >= static_cast<int>(entries_.size())) return -1;
    // Reject clicks in the gap past the cell.
    const int cellX = gridLeft + col * (kCellW + kGap);
    const int cellY = gridTop + row * (kCellH + kGap);
    if (x >= cellX + kCellW || y >= cellY + kCellH) return -1;
    return index;
}

bool SymbolsPanel::HandleNavKey(WPARAM vk) {
    if (!IsVisible() || !model_) return false;
    switch (vk) {
    case VK_ESCAPE:
        // Post hide: do not UnhookWindowsHookEx while inside the keyboard hook.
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
    case VK_TAB: {
        ttime_symbols_model_next_category(model_);
        ReloadState();
        RECT rc = {};
        GetWindowRect(hwnd_, &rc);
        POINT p{rc.left, rc.top - 8};
        Place(p);
        return true;
    }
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
    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));

        HFONT uiFont = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        HFONT old = reinterpret_cast<HFONT>(SelectObject(hdc, uiFont));
        SetBkMode(hdc, TRANSPARENT);

        RECT header = {kPad, 4, rc.right - 60, kHeaderH};
        std::wstring title = L"Symbols — ";
        title += self->categoryLabel_;
        SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
        DrawTextW(hdc, title.c_str(), -1, &header, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT closeRc = self->CloseButtonRect();
        FrameRect(hdc, &closeRc, reinterpret_cast<HBRUSH>(COLOR_GRAYTEXT + 1));
        SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
        DrawTextW(hdc, L"Close", -1, &closeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        // Prefer a font that has Tibetan glyphs.
        HFONT glyphFont =
            CreateFontW(28, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft Himalaya");
        if (!glyphFont) {
            glyphFont =
                CreateFontW(28, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH | FF_DONTCARE, L"Noto Sans Tibetan");
        }
        HFONT captionFont = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

        for (size_t i = 0; i < self->entries_.size(); i++) {
            const int col = static_cast<int>(i) % kCols;
            const int row = static_cast<int>(i) / kCols;
            RECT cell = {kPad + col * (kCellW + kGap), kHeaderH + kPad + row * (kCellH + kGap), 0,
                         0};
            cell.right = cell.left + kCellW;
            cell.bottom = cell.top + kCellH;
            const bool on = static_cast<int>(i) == self->selected_;
            if (on) {
                FillRect(hdc, &cell, reinterpret_cast<HBRUSH>(COLOR_HIGHLIGHT + 1));
                SetTextColor(hdc, GetSysColor(COLOR_HIGHLIGHTTEXT));
            } else {
                FrameRect(hdc, &cell, reinterpret_cast<HBRUSH>(COLOR_GRAYTEXT + 1));
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
            }
            RECT glyphRc = cell;
            glyphRc.bottom = cell.top + 34;
            if (glyphFont) SelectObject(hdc, glyphFont);
            DrawTextW(hdc, self->entries_[i].display.c_str(), -1, &glyphRc,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, captionFont);
            if (!on) SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
            RECT capRc = cell;
            capRc.top = cell.top + 34;
            if (!self->entries_[i].ewts.empty()) {
                DrawTextW(hdc, self->entries_[i].ewts.c_str(), -1, &capRc,
                          DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            }
        }

        RECT footer = {kPad, rc.bottom - kFooterH + 4, rc.right - kPad, rc.bottom - 4};
        SetTextColor(hdc, GetSysColor(COLOR_GRAYTEXT));
        SelectObject(hdc, uiFont);
        DrawTextW(hdc, self->hint_.c_str(), -1, &footer,
                  DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);

        if (glyphFont) DeleteObject(glyphFont);
        SelectObject(hdc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        if (self->HitClose(x, y)) {
            self->Hide();
            return 0;
        }
        const int index = self->HitTest(x, y);
        if (index >= 0) {
            if (self->model_) ttime_symbols_model_select(self->model_, index);
            self->ReloadState();
            InvalidateRect(hwnd, nullptr, TRUE);
            UpdateWindow(hwnd);  // show the new selection before inserting
            self->InsertSelected();
        }
        return 0;
    }
    case kMsgHide:
        self->Hide();
        return 0;
    case WM_MOUSEACTIVATE:
        // Do not steal keyboard focus from the document, but still deliver the click
        // (ANDEAT would swallow Close / cell clicks). Esc/arrows use the thread hook.
        return MA_NOACTIVATE;
    case WM_DESTROY:
        self->RemoveKeyHook();
        self->hwnd_ = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}
