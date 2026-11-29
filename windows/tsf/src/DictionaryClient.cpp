#include "DictionaryClient.h"

#include "DictionaryIpc.h"
#include "Globals.h"

#include <string>
#include <vector>

namespace {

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

bool LaunchDictionaryHost() {
    const std::wstring exe = FindTTimeExe();
    if (exe.empty()) return false;

    std::wstring cmd = L"\"" + exe + L"\" --dictionary";
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    // DETACHED only: CREATE_NO_WINDOW can leave WebView2 with a blank surface.
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr,
                        nullptr, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace

DictionaryClient::~DictionaryClient() {
    Hide();
    if (callback_) {
        DestroyWindow(callback_);
        callback_ = nullptr;
    }
}

void DictionaryClient::SetOnClosed(ClosedFn fn, void *user) {
    onClosed_ = fn;
    user_ = user;
}

void DictionaryClient::SetOnOpenTab(OpenTabFn fn, void *user) {
    onOpenTab_ = fn;
    user_ = user;
}

void DictionaryClient::EnsureCallback() {
    if (callback_) return;

    WNDCLASSW wc = {};
    wc.lpfnWndProc = CallbackWndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = ttime_dictionary::kCallbackClassName;
    RegisterClassW(&wc);

    callback_ = CreateWindowExW(0, ttime_dictionary::kCallbackClassName, L"", 0, 0, 0, 0, 0,
                                HWND_MESSAGE, nullptr, g_hInst, this);
    if (callback_) ttime_dictionary::AllowCustomMessages(callback_);
}

HWND DictionaryClient::EnsureHost() {
    HWND host = ttime_dictionary::FindHostWindow();
    if (host) return host;
    if (!LaunchDictionaryHost()) return nullptr;
    for (int i = 0; i < 200; ++i) {
        host = ttime_dictionary::FindHostWindow();
        if (host) return host;
        Sleep(10);
    }
    return nullptr;
}

bool DictionaryClient::SendCopy(ULONG_PTR kind, const std::wstring &url, const std::wstring &term,
                                bool brutal, POINT anchor) {
    EnsureCallback();
    HWND host = EnsureHost();
    if (!host || !callback_) return false;

    uint32_t flags = 0;
    if (brutal) flags |= ttime_dictionary::kFlagBrutal;
    auto buf = ttime_dictionary::PackPayload(flags, anchor.x, anchor.y, url, term);

    COPYDATASTRUCT cds = {};
    cds.dwData = kind;
    cds.cbData = static_cast<DWORD>(buf.size());
    cds.lpData = buf.data();
    // SendMessage so the host applies before we return; wParam is the callback HWND.
    const LRESULT ok = SendMessageW(host, WM_COPYDATA, reinterpret_cast<WPARAM>(callback_),
                                    reinterpret_cast<LPARAM>(&cds));
    return ok != FALSE;
}

void DictionaryClient::Show(const std::wstring &url, const std::wstring &term, bool brutal,
                            POINT anchor) {
    if (SendCopy(ttime_dictionary::kCopyShow, url, term, brutal, anchor)) visible_ = true;
}

void DictionaryClient::Lookup(const std::wstring &url, const std::wstring &term, bool brutal,
                              POINT anchor) {
    if (SendCopy(ttime_dictionary::kCopyLookup, url, term, brutal, anchor)) visible_ = true;
}

void DictionaryClient::Hide() {
    HWND host = ttime_dictionary::FindHostWindow();
    if (host) PostMessageW(host, ttime_dictionary::MsgHide(), 0, 0);
    visible_ = false;
}

LRESULT CALLBACK DictionaryClient::CallbackWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                                   LPARAM lParam) {
    DictionaryClient *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<DictionaryClient *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<DictionaryClient *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    if (msg == ttime_dictionary::MsgClosed()) {
        self->visible_ = false;
        if (self->onClosed_) self->onClosed_(self->user_);
        return 0;
    }
    if (msg == ttime_dictionary::MsgOpenTab()) {
        self->visible_ = false;
        if (self->onOpenTab_) {
            self->onOpenTab_(ttime_panel::TabFromIndex(static_cast<int>(wParam)), self->user_);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
