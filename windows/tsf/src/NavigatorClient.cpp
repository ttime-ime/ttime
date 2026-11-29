#include "NavigatorClient.h"

#include "DictionaryIpc.h"
#include "Globals.h"
#include "LatinLayouts.h"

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

bool Down(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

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

NavigatorClient::~NavigatorClient() {
    Hide();
    if (callback_) {
        DestroyWindow(callback_);
        callback_ = nullptr;
    }
}

void NavigatorClient::SetCallbacks(ClosedFn closed, OpenTabFn openTab, InsertFn insert,
                                   void *user) {
    onClosed_ = closed;
    onOpenTab_ = openTab;
    onInsert_ = insert;
    user_ = user;
}

void NavigatorClient::EnsureCallback() {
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

HWND NavigatorClient::EnsureHost() {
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

bool NavigatorClient::SendCopy(ULONG_PTR kind, ttime_panel::PanelTab tab,
                               const ttime_dictionary::Request &request, bool brutal) {
    EnsureCallback();
    HWND host = EnsureHost();
    if (!host || !callback_) return false;

    uint32_t flags = 0;
    if (brutal) flags |= ttime_dictionary::kFlagBrutal;
    auto buf = ttime_dictionary::PackPayload(flags, 0, 0, static_cast<int>(tab), request);

    COPYDATASTRUCT cds = {};
    cds.dwData = kind;
    cds.cbData = static_cast<DWORD>(buf.size());
    cds.lpData = buf.data();
    // SendMessage so the host applies before we return; wParam is the callback HWND.
    const LRESULT ok = SendMessageW(host, WM_COPYDATA, reinterpret_cast<WPARAM>(callback_),
                                    reinterpret_cast<LPARAM>(&cds));
    return ok != FALSE;
}

void NavigatorClient::Show(ttime_panel::PanelTab tab, const ttime_dictionary::Request &request,
                           bool brutal) {
    latinHkl_ = ttime_settings::ResolveLatinHkl();
    if (SendCopy(ttime_dictionary::kCopyShow, tab, request, brutal)) {
        visible_ = true;
        current_ = tab;
    }
}

// What the key types on the Latin layout (the one EWTS is typed on), as UTF-8.
bool NavigatorClient::Typed(WPARAM vk, LPARAM lParam, char *utf8, int cap) {
    if (!utf8 || cap < 2) return false;
    utf8[0] = 0;
    // Shortcuts belong to the app; AltGr (Ctrl+Alt) can still type.
    const bool ctrl = Down(VK_CONTROL), alt = Down(VK_MENU);
    if ((ctrl || alt) && !(ctrl && alt)) return false;
    if (Down(VK_LWIN) || Down(VK_RWIN)) return false;

    BYTE state[256];
    if (!GetKeyboardState(state)) return false;
    const HKL hkl = latinHkl_ ? latinHkl_ : GetKeyboardLayout(0);
    UINT sc = (static_cast<UINT>(lParam) >> 16) & 0xFFu;
    if (lParam & (1 << 24)) sc |= 0xE000;
    UINT mapped = MapVirtualKeyExW(sc, MAPVK_VSC_TO_VK_EX, hkl);
    if (!mapped) mapped = static_cast<UINT>(vk);
    WCHAR chars[8] = {};
    const int n = ToUnicodeEx(mapped, sc & 0xFFu, state, chars, 8, 0x4, hkl);
    if (n <= 0) return false;
    for (int i = 0; i < n; i++) {
        if (chars[i] < 0x20 || chars[i] == 0x7F) return false;
    }
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, chars, n, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0 || bytes >= cap) return false;
    WideCharToMultiByte(CP_UTF8, 0, chars, n, utf8, cap, nullptr, nullptr);
    utf8[bytes] = 0;
    return true;
}

bool NavigatorClient::HandleKey(WPARAM vk, LPARAM lParam) {
    if (!visible_) return false;
    HWND host = ttime_dictionary::FindHostWindow();
    if (!host || !callback_) return false;
    ttime_dictionary::KeyPayload k{};
    k.vk = static_cast<uint32_t>(vk);
    if (Down(VK_SHIFT)) k.flags |= ttime_dictionary::kKeyShift;
    Typed(vk, lParam, k.typed, sizeof(k.typed));
    COPYDATASTRUCT cds = {};
    cds.dwData = ttime_dictionary::kCopyKey;
    cds.cbData = sizeof(k);
    cds.lpData = &k;
    DWORD_PTR used = 0;
    // The host answers at once; don't hang typing if it doesn't.
    if (!SendMessageTimeoutW(host, WM_COPYDATA, reinterpret_cast<WPARAM>(callback_),
                             reinterpret_cast<LPARAM>(&cds), SMTO_ABORTIFHUNG | SMTO_BLOCK, 300,
                             &used)) {
        return false;
    }
    return used != 0;
}

void NavigatorClient::Hide() {
    HWND host = ttime_dictionary::FindHostWindow();
    if (host) PostMessageW(host, ttime_dictionary::MsgHide(), 0, 0);
    visible_ = false;
}

LRESULT CALLBACK NavigatorClient::CallbackWndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                                  LPARAM lParam) {
    NavigatorClient *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<NavigatorClient *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<NavigatorClient *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);

    if (msg == ttime_dictionary::MsgClosed()) {
        self->visible_ = false;
        if (self->onClosed_) self->onClosed_(self->user_);
        return 0;
    }
    if (msg == ttime_dictionary::MsgOpenTab()) {
        if (self->onOpenTab_) {
            self->onOpenTab_(ttime_panel::TabFromIndex(static_cast<int>(wParam)), self->user_);
        }
        return 0;
    }
    if (msg == WM_COPYDATA) {
        auto *cds = reinterpret_cast<COPYDATASTRUCT *>(lParam);
        if (!cds || cds->dwData != ttime_dictionary::kCopyInsert) return FALSE;
        uint32_t kind = 0;
        std::wstring text;
        if (!ttime_dictionary::UnpackInsert(cds->lpData, cds->cbData, &kind, &text)) return FALSE;
        if (self->onInsert_ && !text.empty()) self->onInsert_(kind, text.c_str(), self->user_);
        return TRUE;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
