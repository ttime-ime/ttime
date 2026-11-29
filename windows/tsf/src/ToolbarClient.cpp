#include "ToolbarClient.h"

#include "Globals.h"
#include "ToolbarIpc.h"

#include <shellapi.h>

#include <string>
#include <vector>

namespace {

bool FileExists(const wchar_t *path) {
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

std::wstring ModuleDirectory(HMODULE mod) {
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleFileNameW(mod, path, MAX_PATH)) return {};
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) *slash = 0;
    return path;
}

std::wstring FindTTimeExe() {
    const std::wstring dir = ModuleDirectory(g_hInst);
    if (!dir.empty()) {
        std::wstring p = dir + L"\\TTime.exe";
        if (FileExists(p.c_str())) return p;
    }
    const wchar_t *fallbacks[] = {
        L"C:\\Program Files\\T-Time\\TTime.exe",
        L"C:\\Program Files (x86)\\T-Time\\TTime.exe",
    };
    for (const wchar_t *fb : fallbacks) {
        if (FileExists(fb)) return fb;
    }
    return {};
}

bool LaunchToolbarHost() {
    const std::wstring exe = FindTTimeExe();
    if (exe.empty()) return false;

    // Quote path; argument starts the warm host mode.
    std::wstring cmd = L"\"" + exe + L"\" --toolbar";
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    // DETACHED so the host outlives the brief CreateProcess caller thread.
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE,
                        DETACHED_PROCESS | CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace

ToolbarClient::~ToolbarClient() {
    Hide();
    if (callback_) {
        DestroyWindow(callback_);
        callback_ = nullptr;
    }
}

void ToolbarClient::SetCallbacks(ModeFn onMode, LockFn onLock, SymbolsFn onSymbols,
                                 StackerFn onStacker, DictionaryFn onDictionary, void *user) {
    onMode_ = onMode;
    onLock_ = onLock;
    onSymbols_ = onSymbols;
    onStacker_ = onStacker;
    onDictionary_ = onDictionary;
    user_ = user;
}

void ToolbarClient::EnsureCallback() {
    if (callback_) return;

    WNDCLASSW wc = {};
    wc.lpfnWndProc = CallbackWndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = ttime_toolbar::kCallbackClassName;
    RegisterClassW(&wc);

    callback_ = CreateWindowExW(0, ttime_toolbar::kCallbackClassName, L"", 0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, g_hInst, this);
    if (callback_) ttime_toolbar::AllowCustomMessages(callback_);
}

HWND ToolbarClient::EnsureHost() {
    HWND host = ttime_toolbar::FindHostWindow();
    if (host) return host;
    if (!LaunchToolbarHost()) return nullptr;
    // First show only: wait briefly for the host class to appear.
    for (int i = 0; i < 200; ++i) {
        host = ttime_toolbar::FindHostWindow();
        if (host) return host;
        Sleep(10);
    }
    return nullptr;
}

void ToolbarClient::PostToHost(UINT msg, WPARAM wParam, LPARAM lParam) {
    HWND host = EnsureHost();
    if (!host) return;
    PostMessageW(host, msg, wParam, lParam);
}

void ToolbarClient::Hide() {
    HWND host = ttime_toolbar::FindHostWindow();
    if (!host) return;
    PostMessageW(host, ttime_toolbar::MsgHide(), 0, 0);
}

void ToolbarClient::Sync(bool visible, bool latin, bool locked, bool brutal) {
    latin_ = latin;
    locked_ = locked;
    brutal_ = brutal;
    EnsureCallback();
    if (!visible) {
        Hide();
        return;
    }
    const WPARAM state = ttime_toolbar::PackState(latin, locked, brutal);
    const LPARAM cb = reinterpret_cast<LPARAM>(callback_);
    // SHOW carries state + owner callback so one PostMessage lights the bar.
    PostToHost(ttime_toolbar::MsgShow(), state, cb);
}

LRESULT CALLBACK ToolbarClient::CallbackWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                                LPARAM lParam) {
    ToolbarClient *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<ToolbarClient *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ToolbarClient *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    if (msg == ttime_toolbar::MsgAction()) {
        switch (static_cast<ttime_toolbar::Action>(wParam)) {
        case ttime_toolbar::kActionTibetan:
            if (self->onMode_) self->onMode_(false, self->user_);
            break;
        case ttime_toolbar::kActionLatin:
            if (self->onMode_) self->onMode_(true, self->user_);
            break;
        case ttime_toolbar::kActionToggleLock:
            if (self->onLock_) self->onLock_(self->user_);
            break;
        case ttime_toolbar::kActionSymbols:
            if (self->onSymbols_) self->onSymbols_(self->user_);
            break;
        case ttime_toolbar::kActionStacker:
            if (self->onStacker_) self->onStacker_(self->user_);
            break;
        case ttime_toolbar::kActionDictionary:
            if (self->onDictionary_) self->onDictionary_(self->user_);
            break;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void LaunchTTimeSettings() {
    const std::wstring exe = FindTTimeExe();
    if (!exe.empty()) {
        ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}
