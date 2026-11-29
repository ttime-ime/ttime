#include "DictionaryHost.h"

#include "DictionaryIpc.h"
#include "DictionaryLookup.h"
#include "Json.h"
#include "PanelChrome.h"
#include "Settings.h"
#include "StackerPanel.h"
#include "SymbolsPanel.h"
#include "ttime.h"

#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl.h>

#include <WebView2.h>

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace ttime_dictionary {
namespace {

constexpr UINT_PTR kIdleTimerId = 1;
constexpr UINT kIdleMs = 3 * 60 * 1000;
constexpr int kStatusH = 56;  // two tip lines + vertical padding (macOS status)
constexpr UINT kMsgFocusWeb = WM_USER + 90;
// A lookup finished: wParam its generation, lParam a std::string * (the page's message).
constexpr UINT kMsgLookupDone = WM_USER + 91;
// The native view's page, served from the installed assets folder.
constexpr wchar_t kAssetsHost[] = L"ttime.assets";
constexpr wchar_t kPageOrigin[] = L"https://ttime.assets/";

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
    Request pending;
    bool hasPending = false;

    // Native view (the default): T-Time's page draws entries from the API.
    bool native = false;
    bool mapped = false;
    std::wstring pageUrl;        // the native page loaded, with its style
    std::string pendingMessage;  // for the page, until it has loaded
    WPARAM generation = 0;       // of the latest lookup; older answers are dropped
    bool showedSomething = false;
    std::string lastKey;  // headword for personal-lexicon saves
    std::string lastTerm;

    // The tab on show. Symbols and Stacker are child windows that fill the navigator;
    // the Dictionary is the header strip, the WebView and the status line.
    ttime_panel::PanelTab tab = ttime_panel::PanelTab::Dictionary;
    int originX = 0;
    int originY = 0;
    int dpi = USER_DEFAULT_SCREEN_DPI;
};

Host g;

// The two pages that are child windows (made on first use, after the window).
SymbolsPanel *g_symbols = nullptr;
StackerPanel *g_stacker = nullptr;

// Every tab has the same height: the one remembered for the Stacker, the tallest.
constexpr ttime_panel::PanelTab kSharedHeight = ttime_panel::PanelTab::Stacker;

bool DictionaryOnShow() { return g.tab == ttime_panel::PanelTab::Dictionary; }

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

void OpenUserLexicon() {
    wchar_t base[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, base))) return;
    CreateDirectoryW((std::wstring(base) + L"\\T-Time").c_str(), nullptr);
    const std::wstring wpath = std::wstring(base) + L"\\T-Time\\user-lexicon.sqlite";
    const std::string path = WideToUtf8(wpath);
    ttime_user_lexicon_open(path.c_str());
}

void PostToPage(const std::string &json);

void RefreshAfterLexiconEdit() {
    if (g.lastKey.empty()) return;
    PostToPage(Recompose(g.lastKey, g.lastTerm));
}

// GreenTea's reading surface for the website view (macOS DictionaryPanel, system face).
const wchar_t *GreenTeaCss(bool dark) {
    return dark ? L"[class*='_topbar_']{box-sizing:border-box!important;padding:6px 10px 8px 10px!"
                  L"important;background:#17221D!important;border-bottom:1px solid #394E42!"
                  L"important;box-shadow:none!important}"
                  L"[class*='_textInputWrap_']{border:1px solid #394E42!important;"
                  L"border-radius:8px!important;background:#202E27!important;"
                  L"padding:0 36px 0 10px!important;min-height:34px!important}"
                  L"input.searchTerm{color:#EEF5F0!important;background:transparent!important;"
                  L"font-family:Segoe UI,sans-serif!important;font-size:14px!important;"
                  L"padding:0 4px!important}"
                  L"body,.page,.contentArea,.mainWrap{background:#202E27!important;color:#EEF5F0!"
                  L"important;font-family:Segoe UI,sans-serif!important}"
                  L".wrapDefinitionView,.mainWrap.wrapDefinitionView{padding:10px 14px 18px 14px!"
                  L"important;background:#202E27!important;border-radius:10px!important}"
                  L"a.link,.link{color:#83C6A9!important}"
                  L".title{font-size:18px!important;font-weight:700!important;color:#EEF5F0!"
                  L"important;margin:10px 0 6px!important}"
                  L".subtitle,.helpText,p,li{font-size:14px!important;line-height:1.42!important;"
                  L"color:#B6C9BE!important}"
                  L".sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}"
                : L"[class*='_topbar_']{box-sizing:border-box!important;padding:6px 10px 8px 10px!"
                  L"important;background:#FFFFFF!important;border-bottom:1px solid #D5E1D9!"
                  L"important;box-shadow:none!important}"
                  L"[class*='_textInputWrap_']{border:1px solid #D5E1D9!important;"
                  L"border-radius:8px!important;background:#F1F6F3!important;"
                  L"padding:0 36px 0 10px!important;min-height:34px!important}"
                  L"input.searchTerm{color:#25352E!important;background:transparent!important;"
                  L"font-family:Segoe UI,sans-serif!important;font-size:14px!important;"
                  L"padding:0 4px!important}"
                  L"body,.page,.contentArea,.mainWrap{background:#FFFFFF!important;color:#25352E!"
                  L"important;font-family:Segoe UI,sans-serif!important}"
                  L".wrapDefinitionView,.mainWrap.wrapDefinitionView{padding:10px 14px 18px 14px!"
                  L"important;background:#FFFFFF!important;border-radius:10px!important}"
                  L"a.link,.link{color:#006341!important}"
                  L".title{font-size:18px!important;font-weight:700!important;color:#25352E!"
                  L"important;margin:10px 0 6px!important}"
                  L".subtitle,.helpText,p,li{font-size:14px!important;line-height:1.42!important;"
                  L"color:#52665C!important}"
                  L".sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}";
}

// Vessel reads the same way as GreenTea, in its cream and red (macOS Theme.vesselTheme): the
// GreenTea sheet with each of its colours swapped.
const wchar_t *VesselCss(bool dark) {
    static std::wstring css[2];
    std::wstring &out = css[dark ? 1 : 0];
    if (!out.empty()) return out.c_str();
    out = GreenTeaCss(dark);
    static const wchar_t *const kLight[][2] = {{L"#FFFFFF", L"#EFE8DA"}, {L"#D5E1D9", L"#CDC1AB"},
                                               {L"#F1F6F3", L"#E6DDCB"}, {L"#25352E", L"#151515"},
                                               {L"#006341", L"#A62E2F"}, {L"#52665C", L"#5A5148"}};
    static const wchar_t *const kDark[][2] = {{L"#17221D", L"#1A1615"}, {L"#394E42", L"#4A403A"},
                                              {L"#202E27", L"#251F1D"}, {L"#EEF5F0", L"#EFE8DA"},
                                              {L"#83C6A9", L"#E58A89"}, {L"#B6C9BE", L"#BDB3A3"}};
    const size_t count =
        dark ? sizeof(kDark) / sizeof(kDark[0]) : sizeof(kLight) / sizeof(kLight[0]);
    for (size_t i = 0; i < count; ++i) {
        const wchar_t *from = dark ? kDark[i][0] : kLight[i][0];
        const wchar_t *to = dark ? kDark[i][1] : kLight[i][1];
        const size_t fromLen = wcslen(from);
        for (size_t at = out.find(from); at != std::wstring::npos; at = out.find(from, at + 7))
            out.replace(at, fromLen, to);
    }
    return out.c_str();
}

const wchar_t *ThemeCss(bool brutal, bool dark) {
    if (!brutal && ttime_settings::Style() == ttime_settings::kStyleVessel) return VesselCss(dark);
    if (!brutal && ttime_settings::Style() == ttime_settings::kStyleGreenTea)
        return GreenTeaCss(dark);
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
    const bool greentea = ttime_settings::Style() == ttime_settings::kStyleGreenTea ||
                          ttime_settings::Style() == ttime_settings::kStyleVessel;
    std::wstring css = (g.brutal || greentea) ? std::wstring() : NunitoFontFaceCss();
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

void LoadNative(const Request &r);

// The website view: navigates Steinert's site to the term.
void LoadWebsite(const std::wstring &url, const std::wstring &term) {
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

void LoadContent(const Request &r) {
    g.pending = r;
    g.hasPending = true;
    if (g.native) {
        LoadNative(r);
    } else {
        LoadWebsite(r.url, r.term);
    }
}

// ---- Native view ----

bool NativePageInstalled() {
    const std::wstring dir = ttime_panel::FindAssetsDir();
    return !dir.empty() &&
           GetFileAttributesW((dir + L"\\dictionary.html").c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring NativePageUrl() {
    return std::wstring(kPageOrigin) + L"dictionary.html?style=" +
           (ttime_settings::Style() == ttime_settings::kStyleVessel ? L"vessel"
            : ttime_settings::Style() == ttime_settings::kStyleGreenTea
                ? L"greentea"
                : (g.brutal ? L"brutal" : L"bubblegum")) +
           L"&dark=" + (SystemIsDark() ? L"1" : L"0");
}

void PostToPage(const std::string &json) {
    if (g.webview && g.pageReady) {
        g.webview->PostWebMessageAsJson(Utf8ToWide(json).c_str());
    } else {
        g.pendingMessage = json;
    }
}

// Opens a link from the page in the browser: only Steinert's site.
// Opens a link from the page in the browser: web links only (the dictionary's site, or a
// link in your own note), never files or other applications' schemes.
void OpenSite(const std::wstring &url) {
    if (url.rfind(L"https://", 0) != 0 && url.rfind(L"http://", 0) != 0) return;
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void LookUpNative(const LookupContext &c) {
    g.generation++;
    PostToPage("{\"type\":\"loading\"}");
    StartLookup(g.hwnd, kMsgLookupDone, g.generation, c);
}

// Loads the page (once per style), then looks up what the document's caret is in.
void LoadNative(const Request &r) {
    if (!g.webReady || !g.webview || g.envFailed) return;
    if (!g.mapped) {
        ComPtr<ICoreWebView2_3> w3;
        if (SUCCEEDED(g.webview.As(&w3)) && w3) {
            w3->SetVirtualHostNameToFolderMapping(kAssetsHost, ttime_panel::FindAssetsDir().c_str(),
                                                  COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY);
            g.mapped = true;
        }
    }
    const std::wstring url = NativePageUrl();
    if (url != g.pageUrl) {
        g.pageUrl = url;
        g.pageReady = false;
        g.webview->Navigate(url.c_str());
    }
    LookupContext c;
    c.selection = WideToUtf8(r.selection);
    c.before = WideToUtf8(r.before);
    c.after = WideToUtf8(r.after);
    // Nothing at the caret: keep what you were reading.
    if (c.selection.empty() && c.before.empty() && c.after.empty() && g.showedSomething) return;
    g.showedSomething = true;
    LookUpNative(c);
}

// {"search"|"lookup"|"open":...} or personal-lexicon edits from the page.
void PageMessage(const std::wstring &json) {
    ttime_json::Value m;
    if (!ttime_json::Parse(WideToUtf8(json).c_str(), &m)) return;
    if (const ttime_json::Value *v = m.Get("search")) {
        LookUpNative(ContextForSearch(Utf8ToWide(v->AsString())));
    } else if (const ttime_json::Value *w = m.Get("lookup")) {
        LookUpNative(ContextForWylie(w->AsString()));
    } else if (const ttime_json::Value *o = m.Get("open")) {
        OpenSite(Utf8ToWide(o->AsString()));
    } else if (const ttime_json::Value *s = m.Get("saveUserEntry")) {
        ttime_user_entry_set(s->String("key").c_str(), s->String("term").c_str(),
                             s->String("markdown").c_str());
        if (!s->String("key").empty()) {
            g.lastKey = s->String("key");
            if (!s->String("term").empty()) g.lastTerm = s->String("term");
        }
        RefreshAfterLexiconEdit();
    } else if (const ttime_json::Value *d = m.Get("deleteUserEntry")) {
        ttime_user_entry_delete(d->String("key").c_str());
        RefreshAfterLexiconEdit();
    } else if (const ttime_json::Value *n = m.Get("saveNote")) {
        ttime_user_note_set(n->String("key").c_str(), n->String("dictionaryId").c_str(),
                            n->String("markdown").c_str());
        RefreshAfterLexiconEdit();
    } else if (const ttime_json::Value *dn = m.Get("deleteNote")) {
        ttime_user_note_delete(dn->String("key").c_str(), dn->String("dictionaryId").c_str());
        RefreshAfterLexiconEdit();
    }
}

void LayoutChildren() {
    if (!g.hwnd) return;
    // Symbols or Stacker: their page fills the window, header included.
    if (!DictionaryOnShow()) {
        if (g.captionHwnd) ShowWindow(g.captionHwnd, SW_HIDE);
        if (g.statusHwnd) ShowWindow(g.statusHwnd, SW_HIDE);
        if (g.controller) g.controller->put_IsVisible(FALSE);
        if (g.tab == ttime_panel::PanelTab::Symbols && g_symbols) g_symbols->Layout();
        if (g.tab == ttime_panel::PanelTab::Stacker && g_stacker) g_stacker->Layout();
        return;
    }
    if (g.captionHwnd) ShowWindow(g.captionHwnd, SW_SHOWNA);
    RECT rc = {};
    GetClientRect(g.hwnd, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    const int cap = ttime_panel::HeaderHeight(g.dpi);
    // The native page shows its own messages; the status line is for the website view.
    const bool status = !g.native || g.envFailed;
    if (g.statusHwnd) ShowWindow(g.statusHwnd, status ? SW_SHOWNA : SW_HIDE);
    const int st = status ? S(kStatusH) : S(8);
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
    const int w = ttime_panel::LoadNavigatorWidth(g.dpi);
    const int h = ttime_panel::LoadHeight(kSharedHeight, g.dpi);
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
        ttime_panel::SaveHeight(kSharedHeight, wr.bottom - wr.top);
        ttime_panel::SaveNavigatorWidth(wr.right - wr.left);
    }
    ShowWindow(g.hwnd, SW_HIDE);
    NotifyClosed();
}

void ShowTab(ttime_panel::PanelTab tab, const Request &r);

// A tab chosen in the window (its header, or Tab). The text service answers with a Show
// for it, with the document's context (the Dictionary looks up the word at the caret);
// with no text service to ask, switch here.
void RequestOpenTab(ttime_panel::PanelTab tab) {
    if (tab == g.tab && g.visible) return;
    if (g.ownerCallback && IsWindow(g.ownerCallback)) {
        PostMessageW(g.ownerCallback, MsgOpenTab(), static_cast<WPARAM>(tab), 0);
    } else {
        ShowTab(tab, Request{});
    }
}

void OnPageInsert(const wchar_t *utf16, uint32_t kind) {
    if (!utf16 || !utf16[0] || !g.ownerCallback || !IsWindow(g.ownerCallback)) return;
    std::vector<uint8_t> buf = PackInsert(kind, utf16);
    COPYDATASTRUCT cds = {};
    cds.dwData = kCopyInsert;
    cds.cbData = static_cast<DWORD>(buf.size());
    cds.lpData = buf.data();
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(g.ownerCallback, WM_COPYDATA, reinterpret_cast<WPARAM>(g.hwnd),
                        reinterpret_cast<LPARAM>(&cds), SMTO_ABORTIFHUNG, 500, &ignored);
}

void OnSymbolInsert(const wchar_t *utf16, void *) { OnPageInsert(utf16, kInsertSymbol); }
void OnStackInsert(const wchar_t *utf16, void *) { OnPageInsert(utf16, kInsertStack); }
void OnPageClose(void *) { HidePanel(); }
void OnPageSelectTab(ttime_panel::PanelTab tab, void *) { RequestOpenTab(tab); }

void EnsurePages() {
    if (!g_symbols) {
        g_symbols = new SymbolsPanel();
        g_symbols->Attach(g.hwnd);
        g_symbols->SetOnInsert(&OnSymbolInsert, nullptr);
        g_symbols->SetOnClose(&OnPageClose, nullptr);
        g_symbols->SetOnSelectTab(&OnPageSelectTab, nullptr);
    }
    if (!g_stacker) {
        g_stacker = new StackerPanel();
        g_stacker->Attach(g.hwnd);
        g_stacker->SetOnInsert(&OnStackInsert, nullptr);
        g_stacker->SetOnClose(&OnPageClose, nullptr);
        g_stacker->SetOnSelectTab(&OnPageSelectTab, nullptr);
    }
}

// Symbols and Stacker never take the keyboard: their keys come from the document.
void ForbidHostActivation() {
    if (!g.hwnd) return;
    const LONG_PTR ex = GetWindowLongPtrW(g.hwnd, GWL_EXSTYLE);
    if (!(ex & WS_EX_NOACTIVATE)) SetWindowLongPtrW(g.hwnd, GWL_EXSTYLE, ex | WS_EX_NOACTIVATE);
}

// A key from the document while the window is open (the text service asks): Tab moves
// to the next tab, Esc closes, the rest go to the tab on show. True if it was used.
bool HandleKey(const KeyPayload &k) {
    if (!g.visible || k.version != kPayloadVersion) return false;
    const bool shift = (k.flags & kKeyShift) != 0;
    switch (g.tab) {
    case ttime_panel::PanelTab::Symbols:
        return g_symbols && g_symbols->HandleNavKey(k.vk, shift);
    case ttime_panel::PanelTab::Stacker:
        return g_stacker && g_stacker->HandleKey(k.vk, k.typed);
    case ttime_panel::PanelTab::Dictionary:
        if (k.vk == VK_ESCAPE) {
            HidePanel();
            return true;
        }
        if (k.vk == VK_TAB) {
            RequestOpenTab(ttime_panel::NextTab(g.tab));
            return true;
        }
        return false;
    }
    return false;
}

void EnsureWebView();

// Shows `tab` in the window: opens it where it was, or changes what is inside.
void ShowTab(ttime_panel::PanelTab tab, const Request &r) {
    TouchIdle();
    const bool wasVisible = g.visible;
    g.tab = tab;
    g.dpi = static_cast<int>(ttime_panel::GetWindowDpiSafe(g.hwnd));
    if (!wasVisible) PlaceNavigator();
    g.visible = true;
    EnsurePages();
    if (tab != ttime_panel::PanelTab::Symbols) g_symbols->Hide();
    if (tab != ttime_panel::PanelTab::Stacker) g_stacker->Hide();
    // Show first, then create WebView2: a controller made while the parent is hidden
    // often stays blank.
    if (!wasVisible) ShowWindow(g.hwnd, SW_SHOWNOACTIVATE);
    LayoutChildren();
    switch (tab) {
    case ttime_panel::PanelTab::Symbols:
        ForbidHostActivation();
        g_symbols->Show();
        break;
    case ttime_panel::PanelTab::Stacker:
        ForbidHostActivation();
        g_stacker->Show();
        break;
    case ttime_panel::PanelTab::Dictionary: {
        const bool native = !ttime_settings::DictionaryWebsite() && NativePageInstalled();
        if (native != g.native) {
            // Switching views: whatever page is loaded belongs to the other one.
            g.native = native;
            g.pageReady = false;
            g.pageUrl.clear();
            g.lastUrl.clear();
            g.loadedTerm.clear();
            g.showedSomething = false;
        }
        LayoutChildren();
        if (!g.webReady && !g.envFailed) SetStatus(L"Loading dictionary…");
        EnsureWebView();
        LoadContent(r);
        break;
    }
    }
    InvalidateRect(g.hwnd, nullptr, TRUE);
}

void ShowPanel(const PayloadHeader &hdr, const Request &r) {
    g.brutal = (hdr.flags & kFlagBrutal) != 0;
    ShowTab(ttime_panel::TabFromIndex(hdr.tab), r);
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
                                        if (ok && g.native) {
                                            g.pageReady = true;
                                            if (!g.pendingMessage.empty()) {
                                                const std::string m = g.pendingMessage;
                                                g.pendingMessage.clear();
                                                PostToPage(m);
                                            }
                                        } else if (ok) {
                                            g.pageReady = true;
                                            InjectTheme();
                                        } else if (g.native) {
                                            g.pageReady = false;
                                            g.pageUrl.clear();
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

                            // The page's messages, and its links: only T-Time's page loads
                            // here; Steinert's site opens in the browser.
                            EventRegistrationToken msgToken{};
                            g.webview->add_WebMessageReceived(
                                Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                    [](ICoreWebView2 *,
                                       ICoreWebView2WebMessageReceivedEventArgs *args) -> HRESULT {
                                        if (!g.native || !args) return S_OK;
                                        LPWSTR json = nullptr;
                                        if (SUCCEEDED(args->get_WebMessageAsJson(&json)) && json) {
                                            PageMessage(json);
                                            CoTaskMemFree(json);
                                        }
                                        return S_OK;
                                    })
                                    .Get(),
                                &msgToken);
                            EventRegistrationToken startToken{};
                            g.webview->add_NavigationStarting(
                                Callback<ICoreWebView2NavigationStartingEventHandler>(
                                    [](ICoreWebView2 *,
                                       ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
                                        if (!g.native || !args) return S_OK;
                                        LPWSTR uri = nullptr;
                                        if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                                            const std::wstring u = uri;
                                            CoTaskMemFree(uri);
                                            if (u.compare(0, wcslen(kPageOrigin), kPageOrigin) !=
                                                0) {
                                                args->put_Cancel(TRUE);
                                                OpenSite(u);
                                            }
                                        }
                                        return S_OK;
                                    })
                                    .Get(),
                                &startToken);
                            EventRegistrationToken windowToken{};
                            g.webview->add_NewWindowRequested(
                                Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                    [](ICoreWebView2 *,
                                       ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
                                        if (!g.native || !args) return S_OK;
                                        args->put_Handled(TRUE);
                                        LPWSTR uri = nullptr;
                                        if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                                            OpenSite(uri);
                                            CoTaskMemFree(uri);
                                        }
                                        return S_OK;
                                    })
                                    .Get(),
                                &windowToken);

                            if (g.hasPending) LoadContent(g.pending);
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
    if (msg == MsgRestyle()) {
        // Settings wrote a new Style: redraw the open tab with the new palette/art.
        g.brutal = (ttime_settings::Style() == ttime_settings::kStyleBrutal);
        if (g_symbols && g_symbols->IsVisible()) g_symbols->Show();
        if (g_stacker && g_stacker->IsVisible()) g_stacker->Show();
        InjectTheme();
        if (g.hwnd) InvalidateRect(g.hwnd, nullptr, TRUE);
        if (g.captionHwnd) InvalidateRect(g.captionHwnd, nullptr, TRUE);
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
                ttime_panel::SaveHeight(kSharedHeight, wr.bottom - wr.top);
                ttime_panel::SaveNavigatorWidth(wr.right - wr.left);
            }
        }
        return 0;
    case WM_GETMINMAXINFO: {
        // The edges resize the window, for every tab: never so narrow or short that a tab
        // stops being usable (Symbols and Stacker re-flow, and their tiles scroll).
        auto *mmi = reinterpret_cast<MINMAXINFO *>(lParam);
        const int dpi = g.dpi > 0 ? g.dpi : USER_DEFAULT_SCREEN_DPI;
        mmi->ptMinTrackSize.x = ttime_panel::MinNavigatorWidth(dpi);
        mmi->ptMinTrackSize.y = ttime_panel::ScalePx(400, dpi);
        mmi->ptMaxTrackSize.x = ttime_panel::MaxNavigatorWidth(dpi);
        return 0;
    }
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
        if (cds->dwData == kCopyKey) {
            if (cds->cbData < sizeof(KeyPayload)) return FALSE;
            KeyPayload k{};
            std::memcpy(&k, cds->lpData, sizeof(k));
            k.typed[sizeof(k.typed) - 1] = 0;
            return HandleKey(k) ? TRUE : FALSE;
        }

        PayloadHeader hdr{};
        Request request;
        if (!UnpackPayload(cds->lpData, cds->cbData, &hdr, &request)) return FALSE;

        if (cds->dwData == kCopyShow) {
            ShowPanel(hdr, request);
            return TRUE;
        }
        if (cds->dwData == kCopyLookup) {
            TouchIdle();
            g.brutal = (hdr.flags & kFlagBrutal) != 0;
            if (g.visible) {
                LoadContent(request);
            } else {
                ShowPanel(hdr, request);
            }
            return TRUE;
        }
        return FALSE;
    }
    case WM_MOUSEACTIVATE:
        // Only the Dictionary's page takes the keyboard (its search field).
        if (!DictionaryOnShow()) return MA_NOACTIVATE;
        // Clicking the dictionary must activate so the search box can receive keys
        // (macOS KeyablePanel). Other navigator tabs stay non-activating.
        AllowHostActivation();
        PostMessageW(hwnd, kMsgFocusWeb, 0, 0);
        return MA_ACTIVATE;
    case kMsgFocusWeb:
        FocusWebView();
        return 0;
    case kMsgLookupDone: {
        std::unique_ptr<std::string> message(reinterpret_cast<std::string *>(lParam));
        if (message && wParam == g.generation) {
            ttime_json::Value m;
            if (ttime_json::Parse(message->c_str(), &m)) {
                const std::string key = m.String("key");
                const std::string term = m.String("term");
                if (!key.empty()) {
                    g.lastKey = key;
                    g.lastTerm = term;
                }
            }
            PostToPage(*message);
        }
        return 0;
    }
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
    OpenUserLexicon();

    g.hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, kHostClassName, L"T-Time Dictionary",
        WS_POPUP | WS_THICKFRAME | WS_CLIPCHILDREN, 0, 0, ttime_panel::NavigatorWidth(g.dpi),
        ttime_panel::LoadHeight(kSharedHeight, g.dpi), nullptr, nullptr, instance, nullptr);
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
    ttime_user_lexicon_close();
    CoUninitialize();
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}

}  // namespace ttime_dictionary
