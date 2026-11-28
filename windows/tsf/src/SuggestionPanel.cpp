#include "SuggestionPanel.h"

#include <mutex>
#include <unordered_map>

#include "Globals.h"

#include <windowsx.h>

namespace {

constexpr int kRowH = 24;
constexpr int kPad = 6;
constexpr wchar_t kClass[] = L"TTimeSuggestionPanel";

}  // namespace

namespace {
std::mutex g_SuggestionPanelMutex;
std::unordered_map<DWORD, SuggestionPanel *> g_SuggestionPanels;
}  // namespace

SuggestionPanel &SuggestionPanel::Instance() {
    std::lock_guard<std::mutex> lock(g_SuggestionPanelMutex);
    SuggestionPanel *&p = g_SuggestionPanels[GetCurrentThreadId()];
    if (!p) p = new SuggestionPanel();
    return *p;
}

void SuggestionPanel::DestroyForCurrentThread() {
    SuggestionPanel *p = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_SuggestionPanelMutex);
        auto it = g_SuggestionPanels.find(GetCurrentThreadId());
        if (it == g_SuggestionPanels.end()) return;
        p = it->second;
        g_SuggestionPanels.erase(it);
    }
    delete p;  // DestroyWindow, on the thread that created the window
}

SuggestionPanel::~SuggestionPanel() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void SuggestionPanel::SetOnPick(PickFn fn, void *user) {
    onPick_ = fn;
    onPickUser_ = user;
}

bool SuggestionPanel::IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }

void SuggestionPanel::EnsureWindow() {
    if (hwnd_) return;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClass, L"", WS_POPUP | WS_BORDER, 0, 0,
        100, 100, nullptr, nullptr, g_hInst, this);
}

void SuggestionPanel::Hide() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
    words_.clear();
}

void SuggestionPanel::Show(const std::vector<std::wstring> &words, int selected, POINT nearScreen) {
    if (words.empty()) {
        Hide();
        return;
    }
    EnsureWindow();
    words_ = words;
    selected_ = selected;
    if (selected_ < 0) selected_ = 0;
    if (selected_ >= static_cast<int>(words_.size()))
        selected_ = static_cast<int>(words_.size()) - 1;

    HDC hdc = GetDC(hwnd_);
    HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HFONT old = reinterpret_cast<HFONT>(SelectObject(hdc, font));
    int maxW = 120;
    for (const auto &w : words_) {
        SIZE sz = {};
        GetTextExtentPoint32W(hdc, w.c_str(), static_cast<int>(w.size()), &sz);
        if (sz.cx + 40 > maxW) maxW = sz.cx + 40;
    }
    SelectObject(hdc, old);
    ReleaseDC(hwnd_, hdc);

    const int height = kPad * 2 + kRowH * static_cast<int>(words_.size());
    int x = nearScreen.x;
    int y = nearScreen.y + 4;
    MONITORINFO mi = {sizeof(mi)};
    HMONITOR mon = MonitorFromPoint(nearScreen, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(mon, &mi)) {
        if (x + maxW > mi.rcWork.right) x = mi.rcWork.right - maxW;
        if (x < mi.rcWork.left) x = mi.rcWork.left;
        if (y + height > mi.rcWork.bottom) y = nearScreen.y - height - 4;
        if (y < mi.rcWork.top) y = mi.rcWork.top;
    }

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, maxW, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

LRESULT CALLBACK SuggestionPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SuggestionPanel *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<SuggestionPanel *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SuggestionPanel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps = {};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
        HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        HFONT old = reinterpret_cast<HFONT>(SelectObject(hdc, font));
        SetBkMode(hdc, TRANSPARENT);
        for (size_t i = 0; i < self->words_.size(); i++) {
            RECT row = {kPad, kPad + static_cast<int>(i) * kRowH, rc.right - kPad,
                        kPad + static_cast<int>(i + 1) * kRowH};
            const bool on = static_cast<int>(i) == self->selected_;
            if (on) {
                FillRect(hdc, &row, reinterpret_cast<HBRUSH>(COLOR_HIGHLIGHT + 1));
                SetTextColor(hdc, GetSysColor(COLOR_HIGHLIGHTTEXT));
            } else {
                SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
            }
            DrawTextW(hdc, self->words_[i].c_str(), -1, &row,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SelectObject(hdc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int y = GET_Y_LPARAM(lParam);
        int index = (y - kPad) / kRowH;
        if (index >= 0 && index < static_cast<int>(self->words_.size()) && self->onPick_) {
            self->onPick_(index, self->onPickUser_);
        }
        return 0;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}
