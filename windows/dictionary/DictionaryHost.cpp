#include "DictionaryHost.h"

#include "DictionaryIpc.h"
#include "PanelChrome.h"
#include "Settings.h"

#include <objbase.h>
#include <shlobj.h>
#include <wrl.h>

#include <WebView2.h>

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace ttime_dictionary {
namespace {

constexpr UINT_PTR kIdleTimerId = 1;
constexpr UINT kIdleMs = 3 * 60 * 1000;
constexpr int kStatusH = 56;  // two tip lines + vertical padding (macOS status)
constexpr UINT kMsgFocusWeb = WM_USER + 90;

struct Host {
    HWND hwnd = nullptr;
    HWND ownerCallback = nullptr;
    HWND statusHwnd = nullptr;
    HWND captionHwnd = nullptr;

    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> webview;
    bool webReady = false;
    bool webStarting = false;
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

// Dictionary must accept keyboard focus (macOS KeyablePanel). Other navigator
// tabs stay NOACTIVATE; this host drops the bit the first time the user clicks.
void AllowHostActivation() {
    if (!g.hwnd) return;
    const LONG_PTR ex = GetWindowLongPtrW(g.hwnd, GWL_EXSTYLE);
    if (ex & WS_EX_NOACTIVATE) {
        SetWindowLongPtrW(g.hwnd, GWL_EXSTYLE, ex & ~WS_EX_NOACTIVATE);
    }
}

void FocusWebView() {
    AllowHostActivation();
    if (g.hwnd && IsWindowVisible(g.hwnd)) {
        SetForegroundWindow(g.hwnd);
        SetActiveWindow(g.hwnd);
        SetFocus(g.hwnd);
    }
    if (g.controller) {
        g.controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    }
}

HFONT StatusFont() {
    static HFONT font = nullptr;
    static int dpiCached = 0;
    if (!font || dpiCached != g.dpi) {
        if (font) DeleteObject(font);
        font = ttime_panel::MakeUiFont(ttime_panel::ScalePx(13, g.dpi), false);
        dpiCached = g.dpi;
    }
    return font;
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
    // Match macOS DictionaryPanel injection (paper / ink / padding / type scale).
    if (brutal) {
        return dark
                   ? L"[class*='_topbar_']{box-sizing:border-box!important;padding:2px 16px 4px "
                     L"16px!"
                     L"important;background:#0E0E0E!important;border-bottom:1px solid #2A2A2A!"
                     L"important;box-shadow:none!important}"
                     L"input.searchTerm{color:#F2F2F2!important;background:transparent!important;"
                     L"font-family:Baskerville,Georgia,serif!important;font-size:17px!important;"
                     L"padding:4px 2px!important}"
                     L"body,.page,.contentArea,.mainWrap{background:#0E0E0E!important;color:#"
                     L"F2F2F2!"
                     L"important}"
                     L".wrapDefinitionView,.mainWrap.wrapDefinitionView{padding:12px 18px 20px "
                     L"18px!"
                     L"important}"
                     L".title{font-size:18px!important;font-weight:700!important;margin:10px 0 6px!"
                     L"important}"
                     L".subtitle,.helpText,p,li{font-size:14px!important;line-height:1.4!important;"
                     L"color:#A3A3A3!important}"
                     L".sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}"
                   : L"[class*='_topbar_']{box-sizing:border-box!important;padding:2px 16px 4px "
                     L"16px!"
                     L"important;background:#FFFFFF!important;border-bottom:1px solid #E0E0E0!"
                     L"important;box-shadow:none!important}"
                     L"input.searchTerm{color:#0E0E0E!important;background:transparent!important;"
                     L"font-family:Baskerville,Georgia,serif!important;font-size:17px!important;"
                     L"padding:4px 2px!important}"
                     L"body,.page,.contentArea,.mainWrap{background:#FFFFFF!important;color:#"
                     L"0E0E0E!"
                     L"important}"
                     L".wrapDefinitionView,.mainWrap.wrapDefinitionView{padding:12px 18px 20px "
                     L"18px!"
                     L"important}"
                     L".title{font-size:18px!important;font-weight:700!important;margin:10px 0 6px!"
                     L"important}"
                     L".subtitle,.helpText,p,li{font-size:14px!important;line-height:1.4!important;"
                     L"color:#595959!important}"
                     L".sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}";
    }
    return dark ? L"[class*='_topbar_']{box-sizing:border-box!important;padding:6px 16px 8px 16px!"
                  L"important;background:#302029!important;border-bottom:1px solid #79505F!"
                  L"important;box-shadow:none!important}"
                  L"[class*='_textInputWrap_']{border:1px solid "
                  L"#79505F!important;border-radius:12px!"
                  L"important;background:#49303B!important;padding:0 36px 0 10px!important;"
                  L"min-height:34px!important}"
                  L"input.searchTerm{color:#F8DCE4!important;background:transparent!important;"
                  L"font-family:Nunito,Segoe UI,sans-serif!important;font-size:15px!important;"
                  L"padding:0 4px!important}"
                  L"body,.page,.contentArea,.mainWrap{background:#392630!important;color:#F8DCE4!"
                  L"important;font-family:Nunito,Segoe UI,sans-serif!important}"
                  L".wrapDefinitionView,.mainWrap.wrapDefinitionView{padding:12px 18px 20px 18px!"
                  L"important;background:#392630!important;border-radius:14px!important}"
                  L".title{font-size:18px!important;font-weight:700!important;color:#F8DCE4!"
                  L"important;"
                  L"margin:10px 0 6px!important}"
                  L".subtitle,.helpText,p,li{font-size:14px!important;line-height:1.42!important;"
                  L"color:#D5A5B6!important}"
                  L".sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}"
                : L"[class*='_topbar_']{box-sizing:border-box!important;padding:6px 16px 8px 16px!"
                  L"important;background:#FBE8EC!important;border-bottom:1px solid #EDB2BE!"
                  L"important;box-shadow:none!important}"
                  L"[class*='_textInputWrap_']{border:1px solid "
                  L"#EDB2BE!important;border-radius:12px!"
                  L"important;background:#FFF0E2!important;padding:0 36px 0 10px!important;"
                  L"min-height:34px!important}"
                  L"input.searchTerm{color:#773047!important;background:transparent!important;"
                  L"font-family:Nunito,Segoe UI,sans-serif!important;font-size:15px!important;"
                  L"padding:0 4px!important}"
                  L"body,.page,.contentArea,.mainWrap{background:#FFF8F6!important;color:#773047!"
                  L"important;font-family:Nunito,Segoe UI,sans-serif!important}"
                  L".wrapDefinitionView,.mainWrap.wrapDefinitionView{padding:12px 18px 20px 18px!"
                  L"important;background:#FFF8F6!important;border-radius:14px!important}"
                  L".title{font-size:18px!important;font-weight:700!important;color:#773047!"
                  L"important;"
                  L"margin:10px 0 6px!important}"
                  L".subtitle,.helpText,p,li{font-size:14px!important;line-height:1.42!important;"
                  L"color:#A65A72!important}"
                  L".sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}";
}

bool SystemIsDark() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                      KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 1, size = sizeof(value), type = 0;
    const LONG ok = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type,
                                     reinterpret_cast<BYTE *>(&value), &size);
    RegCloseKey(key);
    return ok == ERROR_SUCCESS && type == REG_DWORD && value == 0;
}

// Nunito as data: URIs. The fonts PanelChrome loads are private to this process, and the
// WebView2 renderer is another one, so the page's `font-family:Nunito` would otherwise fall
// through to Segoe UI.
const std::wstring &NunitoFontFaceCss() {
    static std::wstring css;
    static bool built = false;
    if (built) return css;
    built = true;
    const std::wstring dir = ttime_panel::FindAssetsDir();
    if (dir.empty()) return css;
    static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    struct Face {
        const wchar_t *file;
        int weight;
    };
    for (const Face &f : {Face{L"Nunito-Regular.ttf", 400}, Face{L"Nunito-SemiBold.ttf", 600},
                          Face{L"Nunito-Bold.ttf", 700}}) {
        HANDLE h = CreateFileW((dir + L"\\fonts\\" + f.file).c_str(), GENERIC_READ, FILE_SHARE_READ,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        std::string bytes;
        char buf[8192];
        DWORD got = 0;
        while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) bytes.append(buf, got);
        CloseHandle(h);
        if (bytes.empty()) continue;
        std::wstring b64;
        b64.reserve(bytes.size() * 4 / 3 + 4);
        for (size_t i = 0; i < bytes.size(); i += 3) {
            const uint32_t n =
                (static_cast<uint8_t>(bytes[i]) << 16) |
                (i + 1 < bytes.size() ? static_cast<uint8_t>(bytes[i + 1]) << 8 : 0) |
                (i + 2 < bytes.size() ? static_cast<uint8_t>(bytes[i + 2]) : 0);
            b64.push_back(kB64[(n >> 18) & 63]);
            b64.push_back(kB64[(n >> 12) & 63]);
            b64.push_back(i + 1 < bytes.size() ? kB64[(n >> 6) & 63] : L'=');
            b64.push_back(i + 2 < bytes.size() ? kB64[n & 63] : L'=');
        }
        css += L"@font-face{font-family:Nunito;font-weight:" + std::to_wstring(f.weight) +
               L";src:url(data:font/ttf;base64," + b64 + L") format('truetype')}";
    }
    return css;
}

void InjectTheme() {
    if (!g.webview) return;
    const bool dark = SystemIsDark();
    std::wstring css = g.brutal ? std::wstring() : NunitoFontFaceCss();
    css += ThemeCss(g.brutal, dark);
    // Escape for embedding in a JS string (css has no backslashes or quotes in our constants).
    std::wstring js =
        L"(function(){var id='ttime-dict-theme';var el=document.getElementById(id);"
        L"if(!el){el=document.createElement('style');el.id=id;document.documentElement.appendChild("
        L"el);}"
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
        L"var "
        L"hash='#/search/tib/'+encodeURIComponent(term)+'?activeTerm='+encodeURIComponent(term);"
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
        SetStatus(
            L"Click the search box to type.\n"
            L"Select Tibetan text, or put the caret after a syllable, to look it up.");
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
    const int cap = ttime_panel::HeaderHeight(g.dpi);
    const int st = S(kStatusH);
    const int pad = ttime_panel::ContentInset(g.dpi);

    if (g.captionHwnd) {
        MoveWindow(g.captionHwnd, 0, 0, w, cap, TRUE);
    }
    if (g.statusHwnd) {
        // Inset like macOS; keep vertical padding so the second tip line is not clipped.
        MoveWindow(g.statusHwnd, pad, h - st + S(10), (std::max)(0, w - pad * 2), st - S(18), TRUE);
        SendMessageW(g.statusHwnd, WM_SETFONT, reinterpret_cast<WPARAM>(StatusFont()), TRUE);
    }
    if (g.controller && w > 0 && h > cap + st) {
        // Horizontal inset matches Symbols/Stacker ContentInset (macOS 22pt margins).
        RECT bounds = {pad, cap, w - pad, h - st};
        if (bounds.right > bounds.left && bounds.bottom > bounds.top) {
            g.controller->put_Bounds(bounds);
            g.controller->put_IsVisible(TRUE);
        }
    }
}

void PlaceNavigator() {
    const int w = ttime_panel::NavigatorWidth(g.dpi);
    const int h = ttime_panel::LoadHeight(ttime_panel::PanelTab::Dictionary, g.dpi);
    ttime_panel::PlaceWindow(g.hwnd, w, h);
    RECT wr = {};
    if (GetWindowRect(g.hwnd, &wr)) {
        g.originX = wr.left;
        g.originY = wr.top;
    }
    g.placed = true;
    LayoutChildren();
}

void HidePanel() {
    TouchIdle();
    if (!g.visible) return;
    g.visible = false;
    ttime_panel::SaveWindowOrigin(g.hwnd);
    RECT wr = {};
    if (GetWindowRect(g.hwnd, &wr)) {
        ttime_panel::SaveHeight(ttime_panel::PanelTab::Dictionary, wr.bottom - wr.top);
    }
    ShowWindow(g.hwnd, SW_HIDE);
    NotifyClosed();
}

void RequestOpenTab(ttime_panel::PanelTab tab) {
    if (tab == ttime_panel::PanelTab::Dictionary) return;
    // Hide without MsgClosed so TIP can open the other tab without focus restore races.
    if (g.visible) {
        ttime_panel::SaveWindowOrigin(g.hwnd);
        RECT wr = {};
        if (GetWindowRect(g.hwnd, &wr)) {
            ttime_panel::SaveHeight(ttime_panel::PanelTab::Dictionary, wr.bottom - wr.top);
        }
        g.visible = false;
        ShowWindow(g.hwnd, SW_HIDE);
    }
    if (g.ownerCallback && IsWindow(g.ownerCallback)) {
        PostMessageW(g.ownerCallback, MsgOpenTab(), static_cast<WPARAM>(tab), 0);
    }
}

void EnsureWebView();

void ShowPanel(const PayloadHeader &hdr, const std::wstring &url, const std::wstring &term) {
    TouchIdle();
    g.brutal = (hdr.flags & kFlagBrutal) != 0;
    g.dpi = static_cast<int>(ttime_panel::GetWindowDpiSafe(g.hwnd));
    PlaceNavigator();
    g.visible = true;
    // Show first, then create WebView2: a controller made while the parent is hidden
    // often stays blank.
    ShowWindow(g.hwnd, SW_SHOWNOACTIVATE);
    LayoutChildren();
    if (!g.webReady && !g.envFailed) {
        SetStatus(L"Loading dictionary…");
    }
    EnsureWebView();
    LoadContent(url, term);
    (void)hdr;
}

std::wstring HresultHex(HRESULT hr) {
    wchar_t buf[16] = {};
    swprintf_s(buf, L"%08X", static_cast<unsigned>(hr));
    return buf;
}

void EnsureWebView() {
    if (g.webReady || g.envFailed || g.webStarting) return;
    if (!g.hwnd || !IsWindow(g.hwnd)) return;

    g.webStarting = true;
    const std::wstring userData = UserDataFolder();
    const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userData.empty() ? nullptr : userData.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT result, ICoreWebView2Environment *env) -> HRESULT {
                if (FAILED(result) || !env) {
                    g.webStarting = false;
                    g.envFailed = true;
                    SetStatus((L"WebView2 is not available (0x" + HresultHex(result) +
                               L"). Install the Evergreen Runtime from "
                               L"https://developer.microsoft.com/microsoft-edge/webview2/")
                                  .c_str());
                    return S_OK;
                }
                const HRESULT ch = env->CreateCoreWebView2Controller(
                    g.hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT result, ICoreWebView2Controller *controller) -> HRESULT {
                            g.webStarting = false;
                            if (FAILED(result) || !controller) {
                                g.envFailed = true;
                                SetStatus((L"The dictionary page could not be created (0x" +
                                           HresultHex(result) + L").")
                                              .c_str());
                                return S_OK;
                            }
                            g.controller = controller;
                            // Light paper so a blank control is obvious before Navigate finishes.
                            ComPtr<ICoreWebView2Controller2> c2;
                            if (SUCCEEDED(controller->QueryInterface(IID_PPV_ARGS(&c2))) && c2) {
                                COREWEBVIEW2_COLOR paper{255, 0xD4, 0xE8, 0xFE};  // A,B,G,R cream
                                c2->put_DefaultBackgroundColor(paper);
                            }
                            controller->get_CoreWebView2(&g.webview);
                            if (!g.webview) {
                                g.envFailed = true;
                                SetStatus(L"The dictionary page could not be created.");
                                return S_OK;
                            }
                            g.webReady = true;
                            LayoutChildren();
                            controller->put_IsVisible(TRUE);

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
                                            SetStatus(
                                                L"The dictionary website could not be "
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
                                        g.webStarting = false;
                                        g.webview = nullptr;
                                        g.controller = nullptr;
                                        SetStatus(
                                            L"The page stopped; reopen the dictionary to "
                                            L"reload.");
                                        return S_OK;
                                    })
                                    .Get(),
                                &procToken);

                            if (!g.pendingUrl.empty()) {
                                const std::wstring url = g.pendingUrl;
                                const std::wstring term = g.pendingTerm;
                                LoadContent(url, term);
                            }
                            return S_OK;
                        })
                        .Get());
                if (FAILED(ch)) {
                    g.webStarting = false;
                    g.envFailed = true;
                    SetStatus(
                        (L"The dictionary page could not be created (0x" + HresultHex(ch) + L").")
                            .c_str());
                }
                return S_OK;
            })
            .Get());

    if (FAILED(hr)) {
        g.webStarting = false;
        g.envFailed = true;
        SetStatus((L"WebView2 is not available (0x" + HresultHex(hr) +
                   L"). Install the Evergreen Runtime from "
                   L"https://developer.microsoft.com/microsoft-edge/webview2/")
                      .c_str());
    }
}

ttime_panel::DragState g_captionDrag;

LRESULT CALLBACK CaptionProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_LBUTTONDOWN) {
        const int x = GET_X_LPARAM(lParam);
        const int y = GET_Y_LPARAM(lParam);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        const int hit =
            ttime_panel::HitHeader(x, y, rc.right, g.dpi, ttime_panel::PanelTab::Dictionary);
        if (hit == ttime_panel::kHitClose) {
            HidePanel();
            return 0;
        }
        if (hit >= 0 && hit < ttime_panel::kTabCount) {
            RequestOpenTab(ttime_panel::TabFromIndex(hit));
            return 0;
        }
        // Capture stays on the caption; the parent window moves (NOACTIVATE-safe).
        ttime_panel::DragBegin(&g_captionDrag, GetParent(hwnd), hwnd);
        return 0;
    }
    if (msg == WM_MOUSEMOVE && g_captionDrag.active) {
        ttime_panel::DragUpdate(&g_captionDrag, GetParent(hwnd));
        return 0;
    }
    if (msg == WM_LBUTTONUP && g_captionDrag.active) {
        ttime_panel::DragEnd(&g_captionDrag, GetParent(hwnd));
        return 0;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        ttime_panel::PaintHeader(hdc, rc.right, g.dpi, ttime_panel::PanelTab::Dictionary);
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

        g.captionHwnd =
            CreateWindowExW(0, L"TTimeDictionaryCaption", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10,
                            hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
        g.statusHwnd = CreateWindowExW(
            0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_EDITCONTROL, 0, 0,
            10, 10, hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);

        // WebView2 is created on first ShowPanel, once this window is visible.
        LayoutChildren();
        return 0;
    }
    case WM_EXITSIZEMOVE:
        ttime_panel::SaveWindowOrigin(hwnd);
        {
            RECT wr = {};
            if (GetWindowRect(hwnd, &wr)) {
                g.originX = wr.left;
                g.originY = wr.top;
                ttime_panel::SaveHeight(ttime_panel::PanelTab::Dictionary, wr.bottom - wr.top);
            }
        }
        return 0;
    case WM_SIZE:
        LayoutChildren();
        ttime_panel::ApplyRoundedCorners(hwnd);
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
        // Clicking the dictionary must activate so the search box can receive keys
        // (macOS KeyablePanel). Other navigator tabs stay non-activating.
        AllowHostActivation();
        PostMessageW(hwnd, kMsgFocusWeb, 0, 0);
        return MA_ACTIVATE;
    case kMsgFocusWeb:
        FocusWebView();
        return 0;
    case WM_CTLCOLORSTATIC: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        const ttime_panel::Theme th = ttime_panel::CurrentTheme();
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, th.mutedText.Ref());
        static HBRUSH brush = nullptr;
        static COLORREF last = 0;
        const COLORREF paper = RGB(th.paper.r, th.paper.g, th.paper.b);
        if (!brush || last != paper) {
            if (brush) DeleteObject(brush);
            brush = CreateSolidBrush(paper);
            last = paper;
        }
        return reinterpret_cast<LRESULT>(brush);
    }
    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
        return hit;
    }
    case WM_ERASEBKGND: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rc;
        GetClientRect(hwnd, &rc);
        ttime_panel::FillRectColor(hdc, rc, ttime_panel::CurrentTheme().paper);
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
                             ttime_panel::NavigatorWidth(g.dpi),
                             ttime_panel::DefaultHeight(ttime_panel::PanelTab::Dictionary, g.dpi),
                             nullptr, nullptr, instance, nullptr);
    if (!g.hwnd) {
        CoUninitialize();
        ReleaseMutex(mutex);
        CloseHandle(mutex);
        return 1;
    }

    g.dpi = static_cast<int>(GetWindowDpi(g.hwnd));
    ttime_panel::ApplyRoundedCorners(g.hwnd);
    ttime_panel::EnsurePanelFonts();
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
