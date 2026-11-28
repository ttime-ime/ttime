#include "AccentPanel.h"

#include <mutex>
#include <unordered_map>

#include "DebugLog.h"
#include "Globals.h"

#include <cstdio>

namespace {

constexpr int kCellW = 44;
constexpr int kCellH = 56;
constexpr int kPad = 6;
constexpr int kIdBase = 4000;

wchar_t g_className[64] = {};

const wchar_t *ClassName() {
    if (!g_className[0]) {
        swprintf_s(g_className, L"TTimeAccentPanel_%p", static_cast<void *>(g_hInst));
    }
    return g_className;
}

}  // namespace

namespace {
std::mutex g_AccentPanelMutex;
std::unordered_map<DWORD, AccentPanel *> g_AccentPanels;
}  // namespace

AccentPanel &AccentPanel::Instance() {
    std::lock_guard<std::mutex> lock(g_AccentPanelMutex);
    AccentPanel *&p = g_AccentPanels[GetCurrentThreadId()];
    if (!p) p = new AccentPanel();
    return *p;
}

void AccentPanel::DestroyForCurrentThread() {
    AccentPanel *p = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_AccentPanelMutex);
        auto it = g_AccentPanels.find(GetCurrentThreadId());
        if (it == g_AccentPanels.end()) return;
        p = it->second;
        g_AccentPanels.erase(it);
    }
    delete p;  // DestroyWindow, on the thread that created the window
}

AccentPanel::~AccentPanel() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void AccentPanel::SetOnPick(PickFn fn, void *user) {
    onPick_ = fn;
    onPickUser_ = user;
}

bool AccentPanel::IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }

void AccentPanel::EnsureWindow() {
    if (hwnd_ && IsWindow(hwnd_)) return;
    hwnd_ = nullptr;
    buttons_.clear();

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = ClassName();
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_INFOBK + 1);
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        ttime_settings::DebugLogA("accent RegisterClass failed");
        return;
    }

    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, ClassName(),
                            L"T-Time accents", WS_POPUP | WS_BORDER, 0, 0, 100, 100, nullptr,
                            nullptr, g_hInst, this);
    if (!hwnd_) ttime_settings::DebugLogA("accent CreateWindow failed");
}

void AccentPanel::Hide() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
    options_.clear();
    selected_ = -1;
}

void AccentPanel::RebuildButtons() {
    for (HWND b : buttons_) {
        if (b) DestroyWindow(b);
    }
    buttons_.clear();
    if (!hwnd_) return;

    HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    for (size_t i = 0; i < options_.size(); i++) {
        // Caption: glyph on first line feel — button text is "ā  1"
        wchar_t caption[32] = {};
        swprintf_s(caption, L"%s  %d", options_[i].c_str(), static_cast<int>(i) + 1);
        HWND btn = CreateWindowExW(
            0, L"BUTTON", caption, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, kPad + static_cast<int>(i) * kCellW,
            kPad, kCellW - 2, kCellH - 2, hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBase + static_cast<int>(i))), g_hInst,
            nullptr);
        if (btn) {
            SendMessageW(btn, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            buttons_.push_back(btn);
        }
    }
}

void AccentPanel::Show(const std::vector<std::wstring> &options, int selected, POINT nearScreen) {
    if (options.empty()) {
        Hide();
        return;
    }
    EnsureWindow();
    if (!hwnd_) return;

    const bool same = options_ == options && selected_ == selected && !buttons_.empty() &&
                      IsWindowVisible(hwnd_);
    options_ = options;
    selected_ = selected;
    if (selected_ >= static_cast<int>(options_.size())) {
        selected_ = static_cast<int>(options_.size()) - 1;
    }
    if (!same) RebuildButtons();

    const int width = kPad * 2 + kCellW * static_cast<int>(options_.size());
    const int height = kPad * 2 + kCellH;

    int x = nearScreen.x;
    int y = nearScreen.y - height - 8;
    MONITORINFO mi = {sizeof(mi)};
    HMONITOR mon = MonitorFromPoint(nearScreen, MONITOR_DEFAULTTONEAREST);
    if (GetMonitorInfoW(mon, &mi)) {
        if (x + width > mi.rcWork.right) x = mi.rcWork.right - width;
        if (x < mi.rcWork.left) x = mi.rcWork.left;
        if (y < mi.rcWork.top) y = nearScreen.y + 8;
        if (y + height > mi.rcWork.bottom) y = mi.rcWork.bottom - height;
    }

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE);
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}

LRESULT CALLBACK AccentPanel::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AccentPanel *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<AccentPanel *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<AccentPanel *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (id >= kIdBase && id < kIdBase + 32 && self->onPick_) {
            const int index = id - kIdBase;
            if (index >= 0 && index < static_cast<int>(self->options_.size())) {
                self->onPick_(index, self->onPickUser_);
            }
        }
        return 0;
    }
    case WM_MOUSEACTIVATE:
        // Deliver the click to our child buttons; do not steal document focus.
        return MA_NOACTIVATE;
    case WM_DESTROY:
        self->buttons_.clear();
        if (self->hwnd_ == hwnd) self->hwnd_ = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}
