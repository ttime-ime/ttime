#include "DictionaryHost.h"

#include "DictionaryIpc.h"
#include "Settings.h"

#include <objbase.h>
#include <shlobj.h>
#include <wrl.h>

#include <WebView2.h>

#include <cmath>
#include <cstring>
#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace ttime_dictionary {
namespace {

constexpr UINT_PTR kIdleTimerId = 1;
constexpr UINT kIdleMs = 3 * 60 * 1000;
constexpr int kDefaultW = 480;
constexpr int kDefaultH = 640;
constexpr int kCaptionH = 36;
constexpr int kStatusH = 28;
constexpr int kCloseW = 36;

struct Host {
    HWND hwnd = nullptr;
    HWND ownerCallback = nullptr;
    HWND statusHwnd = nullptr;
    HWND closeHwnd = nullptr;
    HWND captionHwnd = nullptr;

    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> webview;
    bool webReady = false;
    bool pageReady = false;
    bool brutal = false;
    bool placed = false;
    bool visible = false;
    bool envFailed = false;

    std::wstring loadedTerm;
    std::wstring lastUrl;
    std::wstring pendingUrl;
    std::wstring pendingTerm;
    int originX = 0;
    int originY = 0;
    int dpi = USER_DEFAULT_SCREEN_DPI;
};

Host g;

UINT GetWindowDpi(HWND hwnd) {
    using Fn = UINT(WINAPI *)(HWND);
    static Fn fn = nullptr;
    static bool looked = false;
    if (!looked) {
        looked = true;
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll"))
            fn = reinterpret_cast<Fn>(GetProcAddress(user32, "GetDpiForWindow"));
    }
    if (fn && hwnd) return fn(hwnd);
    return USER_DEFAULT_SCREEN_DPI;
}

double Scale() { return g.dpi / 96.0; }
int S(double logical) { return static_cast<int>(std::lround(logical * Scale())); }

void TouchIdle() {
    if (g.hwnd) SetTimer(g.hwnd, kIdleTimerId, kIdleMs, nullptr);
}

void NotifyClosed() {
    if (g.ownerCallback && IsWindow(g.ownerCallback)) {
        PostMessageW(g.ownerCallback, MsgClosed(), 0, 0);
    }
}

void SetStatus(const wchar_t *text) {
    if (g.statusHwnd) SetWindowTextW(g.statusHwnd, text ? text : L"");
}

std::wstring UserDataFolder() {
    wchar_t base[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, base))) {
        return L"";
    }
    std::wstring path = std::wstring(base) + L"\\T-Time\\WebView2";
    // CreateDirectoryW for each segment is fine; ignore already-exists.
    CreateDirectoryW((std::wstring(base) + L"\\T-Time").c_str(), nullptr);
    CreateDirectoryW(path.c_str(), nullptr);
    return path;
}

const wchar_t *ThemeCss(bool brutal, bool dark) {
    // Lightweight inject: paper/ink + a little top-bar padding so the search box is not clipped.
    if (brutal) {
        return dark
                   ? L"body,.page,.contentArea,.mainWrap{background:#0E0E0E!important;color:#F2F2F2!"
                     L"important}"
                     L"[class*='_topbar_']{padding:4px 0!important;background:#0E0E0E!important;"
                     L"border-bottom:1px solid #2A2A2A!important;box-shadow:none!important}"
                     L"input.searchTerm{color:#F2F2F2!important;background:transparent!important}"
                   : L"body,.page,.contentArea,.mainWrap{background:#FFFFFF!important;color:#0E0E0E!"
                     L"important}"
                     L"[class*='_topbar_']{padding:4px 0!important;background:#FFFFFF!important;"
                     L"border-bottom:1px solid #E0E0E0!important;box-shadow:none!important}"
                     L"input.searchTerm{color:#0E0E0E!important;background:transparent!important}";
    }
    return dark
               ? L"body,.page,.contentArea,.mainWrap{background:#2A1F1C!important;color:#FEE8D4!"
                 L"important}"
                 L"[class*='_topbar_']{padding:4px 0!important;background:#2A1F1C!important;"
                 L"border-bottom:1px solid #4A3832!important;box-shadow:none!important}"
                 L"input.searchTerm{color:#FEE8D4!important;background:transparent!important}"
               : L"body,.page,.contentArea,.mainWrap{background:#FEE8D4!important;color:#3D2A24!"
                 L"important}"
                 L"[class*='_topbar_']{padding:4px 0!important;background:#FEE8D4!important;"
                 L"border-bottom:1px solid #E4BBC5!important;box-shadow:none!important}"
                 L"input.searchTerm{color:#3D2A24!important;background:transparent!important}";
}

bool SystemIsDark() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                      KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 1, size = sizeof(value), type = 0;
    const LONG ok =
        RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type, reinterpret_cast<BYTE *>(&value),
                         &size);
    RegCloseKey(key);
    return ok == ERROR_SUCCESS && type == REG_DWORD && value == 0;
}

void InjectTheme() {
    if (!g.webview) return;
    const bool dark = SystemIsDark();
    std::wstring css = ThemeCss(g.brutal, dark);
    // Escape for embedding in a JS string (css has no backslashes or quotes in our constants).
    std::wstring js =
        L"(function(){var id='ttime-dict-theme';var el=document.getElementById(id);"
        L"if(!el){el=document.createElement('style');el.id=id;document.documentElement.appendChild(el);}"
        L"el.textContent=`" +
        css + L"`;}())";
    g.webview->ExecuteScript(js.c_str(), nullptr);
}

void NavigateSpaTerm(const std::wstring &term) {
    if (!g.webview || term.empty()) return;
    // Escape term for a JS string literal.
    std::wstring esc;
    esc.reserve(term.size() + 8);
    for (wchar_t c : term) {
        if (c == L'\\' || c == L'\'' || c == L'"') esc.push_back(L'\\');
        if (c == L'\n') {
            esc += L"\\n";
            continue;
        }
        if (c == L'\r') continue;
        esc.push_back(c);
    }
    std::wstring js =
        L"(function(term){try{"
        L"var hash='#/search/tib/'+encodeURIComponent(term)+'?activeTerm='+encodeURIComponent(term);"
        L"if(location.hash!==hash)location.hash=hash;"
        L"var input=document.querySelector('input.searchTerm');"
        L"if(input){var setter=Object.getOwnPropertyDescriptor(window.HTMLInputElement.prototype,"
        L"'value');"
        L"if(setter&&setter.set)setter.set.call(input,term);else input.value=term;"
        L"input.dispatchEvent(new Event('input',{bubbles:true}));"
        L"input.dispatchEvent(new Event('change',{bubbles:true}));}"
        L"}catch(e){}})('" +
        esc + L"');";
    g.webview->ExecuteScript(js.c_str(), nullptr);
}

// Content adapter: today navigates a URL; a later API/local renderer can replace this.
void LoadContent(const std::wstring &url, const std::wstring &term) {
    g.pendingUrl = url;
    g.pendingTerm = term;

    if (term.empty()) {
        SetStatus(L"Click the search box to type. Select Tibetan text, or put the caret after a "
                  L"syllable, to look it up from the document.");
    } else {
        SetStatus(L"Dictionary: Christian Steinert, dictionary.christian-steinert.de");
    }

    if (!g.webReady || !g.webview) {
        return;
    }
    if (g.envFailed) return;

    if (url.empty()) return;

    if (term == g.loadedTerm && !term.empty()) return;

    if (!term.empty() && g.pageReady && !g.lastUrl.empty()) {
        g.loadedTerm = term;
        g.lastUrl = url;
        NavigateSpaTerm(term);
        return;
    }

    g.loadedTerm = term;
    g.lastUrl = url;
    g.pageReady = false;
    g.webview->Navigate(url.c_str());
}

void LayoutChildren() {
    if (!g.hwnd) return;
    RECT rc = {};
    GetClientRect(g.hwnd, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    const int cap = S(kCaptionH);
    const int st = S(kStatusH);
    const int close = S(kCloseW);

    if (g.captionHwnd) {
        MoveWindow(g.captionHwnd, 0, 0, w - close, cap, TRUE);
    }
    if (g.closeHwnd) {
        MoveWindow(g.closeHwnd, w - close, 0, close, cap, TRUE);
    }
    if (g.statusHwnd) {
        MoveWindow(g.statusHwnd, S(8), h - st, w - S(16), st - S(4), TRUE);
    }
    if (g.controller) {
        RECT bounds = {0, cap, w, h - st};
        g.controller->put_Bounds(bounds);
    }
}

void PlaceNear(int anchorX, int anchorY) {
    const int w = S(kDefaultW);
    const int h = S(kDefaultH);
    int x = anchorX + S(12);
    int y = anchorY + S(12);

    HMONITOR mon = MonitorFromPoint(POINT{anchorX, anchorY}, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {sizeof(mi)};
    if (GetMonitorInfoW(mon, &mi)) {
        const RECT &wa = mi.rcWork;
        if (x + w > wa.right) x = wa.right - w - S(8);
        if (y + h > wa.bottom) y = wa.bottom - h - S(8);
        if (x < wa.left) x = wa.left + S(8);
        if (y < wa.top) y = wa.top + S(8);
    }
    g.originX = x;
    g.originY = y;
    g.placed = true;
    SetWindowPos(g.hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
    LayoutChildren();
}

void HidePanel() {
    TouchIdle();
    if (!g.visible) return;
    g.visible = false;
    ShowWindow(g.hwnd, SW_HIDE);
    NotifyClosed();
}

void ShowPanel(const PayloadHeader &hdr, const std::wstring &url, const std::wstring &term) {
    TouchIdle();
    g.brutal = (hdr.flags & kFlagBrutal) != 0;
    if (!g.placed || (hdr.anchorX != 0 || hdr.anchorY != 0)) {
        PlaceNear(hdr.anchorX, hdr.anchorY);
    } else {
        LayoutChildren();
    }
    g.visible = true;
    SetWindowPos(g.hwnd, HWND_TOPMOST, g.originX, g.originY, S(kDefaultW), S(kDefaultH),
                 SWP_SHOWWINDOW | SWP_NOACTIVATE);
    LoadContent(url, term);
}

void EnsureWebView() {
    if (g.webReady || g.envFailed) return;

    const std::wstring userData = UserDataFolder();
    const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userData.empty() ? nullptr : userData.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT result, ICoreWebView2Environment *env) -> HRESULT {
                if (FAILED(result) || !env) {
                    g.envFailed = true;
                    SetStatus(L"WebView2 is not available. Install the Evergreen Runtime from "
                              L"https://developer.microsoft.com/microsoft-edge/webview2/");
                    return S_OK;
                }
                env->CreateCoreWebView2Controller(
                    g.hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT result, ICoreWebView2Controller *controller) -> HRESULT {
                            if (FAILED(result) || !controller) {
                                g.envFailed = true;
                                SetStatus(L"The dictionary page could not be created.");
                                return S_OK;
                            }
                            g.controller = controller;
                            controller->get_CoreWebView2(&g.webview);
                            if (!g.webview) {
                                g.envFailed = true;
                                SetStatus(L"The dictionary page could not be created.");
                                return S_OK;
                            }
                            g.webReady = true;
                            LayoutChildren();

                            EventRegistrationToken navToken{};
                            g.webview->add_NavigationCompleted(
                                Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                    [](ICoreWebView2 *sender,
                                       ICoreWebView2NavigationCompletedEventArgs *args) -> HRESULT {
                                        BOOL ok = FALSE;
                                        if (args) args->get_IsSuccess(&ok);
                                        if (ok) {
                                            g.pageReady = true;
                                            InjectTheme();
                                        } else {
                                            g.pageReady = false;
                                            g.loadedTerm.clear();
                                            SetStatus(L"The dictionary website could not be "
                                                      L"reached. It needs an internet connection.");
                                        }
                                        (void)sender;
                                        return S_OK;
                                    })
                                    .Get(),
                                &navToken);

                            EventRegistrationToken procToken{};
                            g.webview->add_ProcessFailed(
                                Callback<ICoreWebView2ProcessFailedEventHandler>(
                                    [](ICoreWebView2 *sender,
                                       ICoreWebView2ProcessFailedEventArgs *args) -> HRESULT {
                                        (void)sender;
                                        (void)args;
                                        g.pageReady = false;
                                        g.webReady = false;
                                        g.webview = nullptr;
                                        g.controller = nullptr;
                                        SetStatus(L"The page stopped; reopen the dictionary to "
                                                  L"reload.");
                                        return S_OK;
                                    })
                                    .Get(),
                                &procToken);

                            if (!g.pendingUrl.empty()) {
                                LoadContent(g.pendingUrl, g.pendingTerm);
                            }
                            return S_OK;
                        })
                        .Get());
                return S_OK;
            })
            .Get());

    if (FAILED(hr)) {
        g.envFailed = true;
        SetStatus(L"WebView2 is not available. Install the Evergreen Runtime from "
                  L"https://developer.microsoft.com/microsoft-edge/webview2/");
    }
}

LRESULT CALLBACK CaptionProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_LBUTTONDOWN) {
        ReleaseCapture();
        SendMessageW(GetParent(hwnd), WM_NCLBUTTONDOWN, HTCAPTION, 0);
        return 0;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        const bool dark = SystemIsDark();
        COLORREF bg, fg;
        if (g.brutal) {
            bg = dark ? RGB(14, 14, 14) : RGB(255, 255, 255);
            fg = dark ? RGB(242, 242, 242) : RGB(14, 14, 14);
        } else {
            bg = dark ? RGB(42, 31, 28) : RGB(228, 187, 197);
            fg = dark ? RGB(254, 232, 212) : RGB(168, 68, 95);
        }
        HBRUSH br = CreateSolidBrush(bg);
        FillRect(hdc, &rc, br);
        DeleteObject(br);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, fg);
        HFONT font = CreateFontW(S(16), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HGDIOBJ old = SelectObject(hdc, font);
        RECT textRc = rc;
        textRc.left += S(10);
        DrawTextW(hdc, L"Dictionary", -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, old);
        DeleteObject(font);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == MsgHide()) {
        HidePanel();
        return 0;
    }
    if (msg == MsgHeartbeat()) {
        TouchIdle();
        if (lParam && IsWindow(reinterpret_cast<HWND>(lParam)))
            g.ownerCallback = reinterpret_cast<HWND>(lParam);
        return 0;
    }

    switch (msg) {
    case WM_CREATE: {
        AllowCustomMessages(hwnd);
        TouchIdle();

        WNDCLASSW capWc = {};
        capWc.lpfnWndProc = CaptionProc;
        capWc.hInstance = GetModuleHandleW(nullptr);
        capWc.lpszClassName = L"TTimeDictionaryCaption";
        capWc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassW(&capWc);

        g.captionHwnd = CreateWindowExW(0, L"TTimeDictionaryCaption", L"", WS_CHILD | WS_VISIBLE, 0,
                                        0, 10, 10, hwnd, nullptr, GetModuleHandleW(nullptr),
                                        nullptr);
        g.closeHwnd =
            CreateWindowExW(0, L"BUTTON", L"\x2715", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10,
                            10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(1)),
                            GetModuleHandleW(nullptr), nullptr);
        g.statusHwnd =
            CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, 0, 0,
                            10, 10, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);

        EnsureWebView();
        LayoutChildren();
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == 1) {
            HidePanel();
            return 0;
        }
        break;
    case WM_SIZE:
        LayoutChildren();
        return 0;
    case WM_TIMER:
        if (wParam == kIdleTimerId) {
            if (!g.visible) {
                PostQuitMessage(0);
            } else {
                TouchIdle();
            }
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            HidePanel();
            return 0;
        }
        break;
    case WM_COPYDATA: {
        auto *cds = reinterpret_cast<COPYDATASTRUCT *>(lParam);
        if (!cds || !cds->lpData) return FALSE;
        if (wParam && IsWindow(reinterpret_cast<HWND>(wParam)))
            g.ownerCallback = reinterpret_cast<HWND>(wParam);

        PayloadHeader hdr{};
        std::wstring url, term;
        if (!UnpackPayload(cds->lpData, cds->cbData, &hdr, &url, &term)) return FALSE;

        if (cds->dwData == kCopyShow) {
            ShowPanel(hdr, url, term);
            return TRUE;
        }
        if (cds->dwData == kCopyLookup) {
            TouchIdle();
            g.brutal = (hdr.flags & kFlagBrutal) != 0;
            if (g.visible) {
                LoadContent(url, term);
            } else {
                ShowPanel(hdr, url, term);
            }
            return TRUE;
        }
        return FALSE;
    }
    case WM_MOUSEACTIVATE:
        // First open stays non-activating; a real click into chrome/WebView activates.
        return MA_NOACTIVATE;
    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
        return hit;
    }
    case WM_ERASEBKGND: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rc;
        GetClientRect(hwnd, &rc);
        const bool dark = SystemIsDark();
        COLORREF bg =
            g.brutal ? (dark ? RGB(14, 14, 14) : RGB(255, 255, 255))
                     : (dark ? RGB(42, 31, 28) : RGB(254, 232, 212));
        HBRUSH br = CreateSolidBrush(bg);
        FillRect(hdc, &rc, br);
        DeleteObject(br);
        return 1;
    }
    case WM_DPICHANGED: {
        g.dpi = HIWORD(wParam);
        const RECT *suggested = reinterpret_cast<const RECT *>(lParam);
        if (suggested) {
            g.originX = suggested->left;
            g.originY = suggested->top;
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        LayoutChildren();
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, kIdleTimerId);
        if (g.controller) {
            g.controller->Close();
            g.controller = nullptr;
        }
        g.webview = nullptr;
        g.webReady = false;
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int RunDictionaryHost(HINSTANCE instance) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kHostMutexName);
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kHostClassName;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);

    g = {};
    g.dpi = USER_DEFAULT_SCREEN_DPI;
    g.brutal = (ttime_settings::Style() == ttime_settings::kStyleBrutal);

    g.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kHostClassName,
                             L"T-Time Dictionary", WS_POPUP | WS_THICKFRAME | WS_CLIPCHILDREN, 0, 0,
                             S(kDefaultW), S(kDefaultH), nullptr, nullptr, instance, nullptr);
    if (!g.hwnd) {
        CoUninitialize();
        ReleaseMutex(mutex);
        CloseHandle(mutex);
        return 1;
    }

    g.dpi = static_cast<int>(GetWindowDpi(g.hwnd));
    ShowWindow(g.hwnd, SW_HIDE);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // Esc when a child (WebView) has focus: still close.
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE && g.visible) {
            HidePanel();
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g.hwnd) DestroyWindow(g.hwnd);
    CoUninitialize();
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}

}  // namespace ttime_dictionary
