#include "ModeToolbar.h"

#include "Globals.h"

#include <shellapi.h>

namespace {

constexpr wchar_t kClass[] = L"TTimeModeToolbar";
constexpr int kH = 32;
constexpr int kModeW = 44;
constexpr int kSymbolsW = 64;
constexpr int kStackerW = 64;
constexpr int kSettingsW = 72;
constexpr int kPad = 4;
constexpr int kGap = 4;
constexpr int kW =
    kPad * 2 + kModeW * 2 + kSymbolsW + kStackerW + kSettingsW + kGap * 4;

constexpr int kIdTibetan = 1;
constexpr int kIdLatin = 2;
constexpr int kIdSymbols = 3;
constexpr int kIdSettings = 4;
constexpr int kIdStacker = 5;

}  // namespace

ModeToolbar::~ModeToolbar() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void ModeToolbar::SetCallbacks(ModeFn onMode, SettingsFn onSettings, SymbolsFn onSymbols,
                               StackerFn onStacker, void *user) {
    onMode_ = onMode;
    onSettings_ = onSettings;
    onSymbols_ = onSymbols;
    onStacker_ = onStacker;
    user_ = user;
}

void ModeToolbar::Hide() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void ModeToolbar::Sync(bool visible, bool latin) {
    latin_ = latin;
    if (!visible) {
        Hide();
        return;
    }
    EnsureWindow();
    RefreshButtons();
    Place();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}

void ModeToolbar::EnsureWindow() {
    if (hwnd_) return;

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = kClass;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kClass, L"T-Time",
                            WS_POPUP | WS_BORDER, 0, 0, kW, kH, nullptr, nullptr, g_hInst, this);
    if (!hwnd_) return;

    const DWORD style = WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON;
    int x = kPad;
    tibetanBtn_ = CreateWindowExW(0, L"BUTTON", L"\x0F56\x0F7C\x0F51", style, x, kPad, kModeW,
                                  kH - kPad * 2, hwnd_,
                                  reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdTibetan)),
                                  g_hInst, nullptr);
    x += kModeW + kGap;
    latinBtn_ = CreateWindowExW(0, L"BUTTON", L"A", style, x, kPad, kModeW, kH - kPad * 2, hwnd_,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLatin)), g_hInst,
                                nullptr);
    x += kModeW + kGap;
    symbolsBtn_ =
        CreateWindowExW(0, L"BUTTON", L"Symbols", style, x, kPad, kSymbolsW, kH - kPad * 2, hwnd_,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdSymbols)), g_hInst, nullptr);
    x += kSymbolsW + kGap;
    stackerBtn_ =
        CreateWindowExW(0, L"BUTTON", L"Stacker", style, x, kPad, kStackerW, kH - kPad * 2, hwnd_,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdStacker)), g_hInst, nullptr);
    x += kStackerW + kGap;
    settingsBtn_ =
        CreateWindowExW(0, L"BUTTON", L"Settings", style, x, kPad, kSettingsW, kH - kPad * 2, hwnd_,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdSettings)), g_hInst,
                        nullptr);

    HFONT font = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    if (tibetanBtn_) SendMessageW(tibetanBtn_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (latinBtn_) SendMessageW(latinBtn_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (symbolsBtn_) SendMessageW(symbolsBtn_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (stackerBtn_) SendMessageW(stackerBtn_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (settingsBtn_) SendMessageW(settingsBtn_, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

void ModeToolbar::Place() {
    if (!hwnd_) return;
    POINT pt = {};
    GetCursorPos(&pt);
    MONITORINFO mi = {sizeof(mi)};
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    int x = 40, y = 40;
    if (GetMonitorInfoW(mon, &mi)) {
        x = mi.rcWork.right - kW - 16;
        y = mi.rcWork.bottom - kH - 16;
    }
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, kW, kH, SWP_NOACTIVATE);
}

void ModeToolbar::RefreshButtons() {
    if (!hwnd_) return;
    SetWindowTextW(hwnd_, latin_ ? L"T-Time — Latin" : L"T-Time — Tibetan");
}

LRESULT CALLBACK ModeToolbar::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ModeToolbar *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<ModeToolbar *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ModeToolbar *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (id == kIdTibetan && self->onMode_) self->onMode_(false, self->user_);
        else if (id == kIdLatin && self->onMode_) self->onMode_(true, self->user_);
        else if (id == kIdSymbols && self->onSymbols_) self->onSymbols_(self->user_);
        else if (id == kIdStacker && self->onStacker_) self->onStacker_(self->user_);
        else if (id == kIdSettings && self->onSettings_) self->onSettings_(self->user_);
        return 0;
    }
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_DESTROY:
        self->hwnd_ = nullptr;
        self->tibetanBtn_ = nullptr;
        self->latinBtn_ = nullptr;
        self->symbolsBtn_ = nullptr;
        self->stackerBtn_ = nullptr;
        self->settingsBtn_ = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void LaunchTTimeSettings() {
    wchar_t dir[MAX_PATH] = {};
    if (!GetModuleFileNameW(g_hInst, dir, MAX_PATH)) return;
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (slash) *slash = 0;

    const wchar_t *names[] = {L"TTime.exe", L"TTimeSettings.exe"};
    wchar_t path[MAX_PATH] = {};
    for (const wchar_t *name : names) {
        swprintf_s(path, L"%s\\%s", dir, name);
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            ShellExecuteW(nullptr, L"open", path, nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
    }
    const wchar_t *fallbacks[] = {
        L"C:\\Program Files\\T-Time\\TTime.exe",
        L"C:\\Program Files\\T-Time\\TTimeSettings.exe",
    };
    for (const wchar_t *fb : fallbacks) {
        if (GetFileAttributesW(fb) != INVALID_FILE_ATTRIBUTES) {
            ShellExecuteW(nullptr, L"open", fb, nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
    }
}
