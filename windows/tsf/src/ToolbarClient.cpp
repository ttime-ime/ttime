#include "ToolbarClient.h"

#include "DebugLog.h"
#include "Globals.h"
#include "ToolbarIpc.h"

#include <shellapi.h>

#include <string>
#include <vector>

namespace {

constexpr UINT_PTR kHideTimerId = 1;
constexpr UINT kHideDelayMs = 250;

bool FileExists(const wchar_t *path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }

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
    if (exe.empty()) {
        ttime_settings::DebugLogA("toolbar: TTime.exe not found next to TIP");
        return false;
    }
    const size_t slash = exe.find_last_of(L'\\');
    const std::wstring dir = (slash == std::wstring::npos) ? L"." : exe.substr(0, slash);

    // ShellExecuteEx is more reliable than CreateProcess when the TIP is loaded
    // into a host that runs inside a job object (Electron / Cursor, etc.).
    SHELLEXECUTEINFOW sei = {sizeof(sei)};
    sei.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"open";
    sei.lpFile = exe.c_str();
    sei.lpParameters = L"--toolbar";
    sei.lpDirectory = dir.c_str();
    sei.nShow = SW_HIDE;
    if (ShellExecuteExW(&sei)) {
        if (sei.hProcess) CloseHandle(sei.hProcess);
        ttime_settings::DebugLogA("toolbar: launched host via ShellExecuteEx");
        return true;
    }

    std::wstring cmd = L"\"" + exe + L"\" --toolbar";
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    DWORD flags = CREATE_BREAKAWAY_FROM_JOB | DETACHED_PROCESS;
    if (!CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, flags, nullptr,
                        dir.c_str(), &si, &pi)) {
        char line[160];
        sprintf_s(line, "toolbar: CreateProcess failed err=%lu", GetLastError());
        ttime_settings::DebugLogA(line);
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    ttime_settings::DebugLogA("toolbar: launched host via CreateProcess");
    return true;
}

}  // namespace

ToolbarClient::~ToolbarClient() {
    CancelHideTimer();
    Hide();
    if (callback_) {
        DestroyWindow(callback_);
        callback_ = nullptr;
    }
}

void ToolbarClient::SetCallbacks(ModeFn onMode, LockFn onLock, SymbolsFn onSymbols,
                                 StackerFn onStacker, DictionaryFn onDictionary,
                                 ConvertFn onConvert, void *user) {
    onMode_ = onMode;
    onLock_ = onLock;
    onSymbols_ = onSymbols;
    onStacker_ = onStacker;
    onDictionary_ = onDictionary;
    onConvert_ = onConvert;
    user_ = user;
}

void ToolbarClient::CancelHideTimer() {
    if (hideTimer_ && callback_) {
        KillTimer(callback_, hideTimer_);
        hideTimer_ = 0;
    }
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
    for (int i = 0; i < 300; ++i) {  // up to ~3s on a cold start
        host = ttime_toolbar::FindHostWindow();
        if (host) return host;
        Sleep(10);
    }
    ttime_settings::DebugLogA("toolbar: host window not found after launch");
    return nullptr;
}

void ToolbarClient::PostToHost(UINT msg, WPARAM wParam, LPARAM lParam) {
    HWND host = EnsureHost();
    if (!host) return;
    // Show must be processed before a racing Hide; SendMessageTimeout makes Show
    // synchronous enough that the bar actually appears.
    if (msg == ttime_toolbar::MsgShow()) {
        DWORD_PTR result = 0;
        if (!SendMessageTimeoutW(host, msg, wParam, lParam, SMTO_ABORTIFHUNG | SMTO_NORMAL, 2000,
                                 &result)) {
            char line[140];
            sprintf_s(line, "toolbar: SendMessageTimeout Show failed err=%lu", GetLastError());
            ttime_settings::DebugLogA(line);
            // Fall back to posted show.
            PostMessageW(host, msg, wParam, lParam);
        }
        return;
    }
    if (!PostMessageW(host, msg, wParam, lParam)) {
        char line[120];
        sprintf_s(line, "toolbar: PostMessage failed err=%lu", GetLastError());
        ttime_settings::DebugLogA(line);
    }
}

void ToolbarClient::Hide() {
    CancelHideTimer();
    EnsureCallback();
    HWND host = ttime_toolbar::FindHostWindow();
    if (!host) return;
    // wParam=1 force: Deactivate must hide even during show-grace / owner races.
    PostMessageW(host, ttime_toolbar::MsgHide(), 1, reinterpret_cast<LPARAM>(callback_));
}

void ToolbarClient::ScheduleHide() {
    EnsureCallback();
    CancelHideTimer();
    if (!callback_) {
        Hide();
        return;
    }
    hideTimer_ = SetTimer(callback_, kHideTimerId, kHideDelayMs, nullptr);
    if (!hideTimer_) Hide();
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
    CancelHideTimer();
    const WPARAM state = ttime_toolbar::PackState(latin, locked, brutal);
    const LPARAM cb = reinterpret_cast<LPARAM>(callback_);
    ttime_settings::DebugLogA("toolbar: Sync show");
    PostToHost(ttime_toolbar::MsgShow(), state, cb);
}

LRESULT CALLBACK ToolbarClient::CallbackWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ToolbarClient *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<ToolbarClient *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ToolbarClient *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    if (msg == WM_TIMER && wParam == kHideTimerId) {
        self->CancelHideTimer();
        // Soft hide (not force): respects owner + brief grace after Show.
        HWND host = ttime_toolbar::FindHostWindow();
        if (host) {
            PostMessageW(host, ttime_toolbar::MsgHide(), 0,
                         reinterpret_cast<LPARAM>(self->callback_));
        }
        return 0;
    }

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
        case ttime_toolbar::kActionConvert:
            if (self->onConvert_) self->onConvert_(self->user_);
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
