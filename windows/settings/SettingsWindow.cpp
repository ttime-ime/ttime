#include "SettingsWindow.h"

#include "DebugLog.h"
#include "DictionaryIpc.h"
#include "I18n.h"
#include "LatinLayouts.h"
#include "PanelChrome.h"
#include "Settings.h"
#include "ToolbarIpc.h"
#include "Updater.h"
#include "resource.h"
#include "ttime.h"
#include "ttime_version.h"

#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <string>
#include <vector>

// Layout follows macOS SettingsWindow / Linux ttime-settings: scrolling prefs on
// the left, illustrated About on the right. Below 760 px the About column hides
// and opens from a button. Bubblegum/Brutal keep the system control look on the
// left (like Linux); GreenTea/Vessel paint that column in theme paper.

namespace {

constexpr int kCollapseBelow = 760;
constexpr int kAboutMin = 330;
constexpr int kAboutMax = 400;
constexpr int kDefaultW = 940;
constexpr int kDefaultH = 760;
constexpr int kMinW = 560;
constexpr int kMinH = 420;
constexpr int kInset = 28;
constexpr int kAboutInset = 24;
constexpr int kRow = 26;
constexpr int kGap = 9;
constexpr int kCtrlMinW = 300;

constexpr UINT kMsgChecked = WM_APP + 1;
constexpr UINT kMsgRestyleUi = WM_APP + 2;

enum Ids {
    IDC_OUTPUT = 1001,
    IDC_SCHEME,
    IDC_START,
    IDC_LAYOUT,
    IDC_LANGUAGE,
    IDC_STYLE,
    IDC_SANSKRIT,
    IDC_ACCENTS,
    IDC_TOOLBAR,
    IDC_DICT_WEBSITE,
    IDC_DEBUG,
    IDC_SHOW_LOG,
    IDC_REG_TIP,
    IDC_UNREG_TIP,
    IDC_TIP_STATUS,
    IDC_UPD_BACKGROUND,
    IDC_UPD_PRE,
    IDC_UPD_CHECK,
    IDC_UPD_RESULT,
    IDC_ABOUT_BTN,
    IDC_CLOSE,
};

struct State {
    HWND hwnd = nullptr;
    HWND left = nullptr;        // clip + scrollbar
    HWND leftCanvas = nullptr;  // all prefs controls; moved as one piece when scrolling
    HWND about = nullptr;
    HWND aboutWin = nullptr;
    HWND output = nullptr;
    HWND scheme = nullptr;
    HWND start = nullptr;
    HWND layout = nullptr;
    HWND language = nullptr;
    HWND style = nullptr;
    HWND sanskrit = nullptr;
    HWND accents = nullptr;
    HWND toolbar = nullptr;
    HWND dictWebsite = nullptr;
    HWND debug = nullptr;
    HWND tipStatus = nullptr;
    HWND updBackground = nullptr;
    HWND updPre = nullptr;
    HWND updCheck = nullptr;
    HWND updResult = nullptr;
    HWND aboutBtn = nullptr;
    HFONT uiFont = nullptr;
    HFONT headingFont = nullptr;
    HFONT noteFont = nullptr;
    HFONT linkFont = nullptr;
    struct Link {
        RECT rc;
        const wchar_t *url;
    };
    std::vector<Link> links;  // About links, in client coordinates as last painted
    HBRUSH leftBrush = nullptr;
    HBRUSH aboutBrush = nullptr;
    bool loading = false;
    bool collapsed = false;
    int contentH = 0;
    int scrollY = 0;
    int aboutContentH = 0;
    int aboutScrollY = 0;
    int dpi = 96;
    std::vector<HWND> headings;
    std::vector<ttime_settings::LatinLayoutInfo> layouts;
    ttime_panel::ImageBits wordmark;
    ttime_panel::ImageBits art;
    int wordmarkMaxW = 180;
    std::wstring headline;
    std::wstring subheadline;
    std::wstring body;
};

State g;

int S(int logical) { return ttime_panel::ScalePx(logical, g.dpi > 0 ? g.dpi : 96); }

// Dark controls: comboboxes, buttons and scroll bars take their dark look from the
// "DarkMode_Explorer" visual style (Windows 10 1809 and later; harmless where missing).
void ThemeControl(HWND hwnd) {
    using Fn = HRESULT(WINAPI *)(HWND, LPCWSTR, LPCWSTR);
    static Fn fn = [] {
        HMODULE ux = LoadLibraryW(L"uxtheme.dll");
        return ux ? reinterpret_cast<Fn>(GetProcAddress(ux, "SetWindowTheme")) : nullptr;
    }();
    if (!fn || !hwnd) return;
    if (ttime_panel::SystemDark()) {
        fn(hwnd, L"DarkMode_Explorer", nullptr);
    } else {
        fn(hwnd, L"Explorer", nullptr);
    }
}

BOOL CALLBACK ThemeChild(HWND child, LPARAM) {
    ThemeControl(child);
    return TRUE;
}

// Checkboxes are drawn here (BS_OWNERDRAW) so their text and box follow the look and dark
// mode on every Windows version; the themed ones ignore a custom text colour. The state is
// kept in the window's user data.
bool Checked(HWND box) { return GetWindowLongPtrW(box, GWLP_USERDATA) != 0; }
void SetChecked(HWND box, bool on) {
    SetWindowLongPtrW(box, GWLP_USERDATA, on ? 1 : 0);
    InvalidateRect(box, nullptr, FALSE);
}

bool IsCheckboxId(int id) {
    switch (id) {
    case IDC_SANSKRIT:
    case IDC_ACCENTS:
    case IDC_TOOLBAR:
    case IDC_DICT_WEBSITE:
    case IDC_DEBUG:
    case IDC_UPD_BACKGROUND:
    case IDC_UPD_PRE:
        return true;
    default:
        return false;
    }
}

void DrawCheckbox(const DRAWITEMSTRUCT *di) {
    const ttime_panel::Theme th = ttime_panel::CurrentTheme();
    auto ref = [](const ttime_panel::Color &c) { return RGB(c.r, c.g, c.b); };
    HDC hdc = di->hDC;
    RECT rc = di->rcItem;
    HBRUSH bg = CreateSolidBrush(ref(th.paper));
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    const bool on = Checked(di->hwndItem);
    const int box = S(16);
    const int top = rc.top + (rc.bottom - rc.top - box) / 2;
    RECT b{rc.left, top, rc.left + box, top + box};
    const COLORREF accent = th.brutal ? ref(th.ink) : ref(th.selection);
    HPEN pen = CreatePen(PS_SOLID, (std::max)(1, S(1)), on ? accent : ref(th.controlBorder));
    HBRUSH fill = CreateSolidBrush(on ? accent : ref(th.surface));
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    HGDIOBJ oldBrush = SelectObject(hdc, fill);
    RoundRect(hdc, b.left, b.top, b.right, b.bottom, S(4), S(4));
    if (on) {
        // A check mark in the colour that reads on the fill.
        HPEN tick = CreatePen(PS_SOLID, (std::max)(2, S(2)),
                              th.brutal ? ref(th.paper) : RGB(0xFF, 0xFF, 0xFF));
        SelectObject(hdc, tick);
        MoveToEx(hdc, b.left + box * 22 / 100, b.top + box * 52 / 100, nullptr);
        LineTo(hdc, b.left + box * 43 / 100, b.top + box * 72 / 100);
        LineTo(hdc, b.left + box * 78 / 100, b.top + box * 30 / 100);
        SelectObject(hdc, pen);
        DeleteObject(tick);
    }
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(fill);

    wchar_t text[256] = {};
    GetWindowTextW(di->hwndItem, text, 256);
    RECT tr{b.right + S(8), rc.top, rc.right, rc.bottom};
    HGDIOBJ oldFont = SelectObject(hdc, g.uiFont);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, ref(th.ink));
    DrawTextW(hdc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
    if (di->itemState & ODS_FOCUS) {
        RECT f = tr;
        DrawTextW(hdc, text, -1, &f,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_CALCRECT);
        f.left -= S(3);
        f.right += S(3);
        f.top = rc.top + 2;
        f.bottom = rc.bottom - 2;
        DrawFocusRect(hdc, &f);
    }
}

// The Look drop-down is unplugged: killme is the only look for now. Set this to true, and
// add the names back to ENABLED_STYLES in the core, to bring the picker back.
constexpr bool kLookPickerPlugged = false;

// The Look drop-down lists the styles in this order, as the core's list does.
const wchar_t *const kStyleChoices[] = {
    ttime_settings::kStyleBubblegum, ttime_settings::kStyleBrutal, ttime_settings::kStyleGreenTea,
    ttime_settings::kStyleVessel, ttime_settings::kStyleKillme};

int StyleComboIndex() {
    const std::wstring s = ttime_settings::Style();
    for (int i = 0; i < 5; ++i) {
        if (s == kStyleChoices[i]) return i;
    }
    return 0;
}

bool IsConsumer() {
    const auto s = ttime_settings::Style();
    return s == ttime_settings::kStyleGreenTea || s == ttime_settings::kStyleVessel;
}

void BroadcastRestyle() {
    if (HWND tb = ttime_toolbar::FindHostWindow()) {
        PostMessageW(tb, ttime_toolbar::MsgRestyle(), 0, 0);
    }
    if (HWND nav = ttime_dictionary::FindHostWindow()) {
        PostMessageW(nav, ttime_dictionary::MsgRestyle(), 0, 0);
    }
}

std::wstring ExeDir() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) *slash = 0;
    return path;
}

bool LoadAsset(const wchar_t *name, ttime_panel::ImageBits *out) {
    if (!out || !name) return false;
    *out = {};
    const std::wstring exe = ExeDir();
    const std::wstring tries[] = {
        exe + L"\\assets\\" + name,
        exe + L"\\" + name,
        exe + L"\\..\\..\\..\\..\\windows\\settings\\assets\\" + name,
        exe + L"\\..\\..\\..\\..\\windows\\toolbar\\assets\\" + name,
        exe + L"\\..\\..\\..\\..\\linux\\settings\\assets\\" + name,
    };
    for (const auto &p : tries) {
        if (ttime_panel::LoadImageFile(p, out)) return true;
    }
    return false;
}

COLORREF AboutBackground() {
    const ttime_panel::Theme th = ttime_panel::CurrentTheme();
    if (th.vessel) return th.dark ? RGB(0x22, 0x1C, 0x1B) : RGB(0xE6, 0xDD, 0xCB);
    if (th.greentea) return th.dark ? RGB(0x1D, 0x2A, 0x23) : RGB(0xEA, 0xF2, 0xED);
    if (th.brutal) return RGB(th.tile.r, th.tile.g, th.tile.b);
    return RGB(th.paper.r, th.paper.g, th.paper.b);
}

COLORREF HeadingInk() {
    const ttime_panel::Theme th = ttime_panel::CurrentTheme();
    if (th.vessel) return th.dark ? RGB(0xE5, 0x8A, 0x89) : RGB(0xA6, 0x2E, 0x2F);
    if (th.greentea) return th.dark ? RGB(0x83, 0xC6, 0xA9) : RGB(0x00, 0x63, 0x41);
    return RGB(th.ink.r, th.ink.g, th.ink.b);
}

void LoadAboutAssets() {
    g.wordmark = {};
    g.art = {};
    g.headline.clear();
    g.subheadline.clear();
    g.body.clear();
    const auto style = ttime_settings::Style();
    const bool dark = ttime_panel::SystemDark();
    if (style == ttime_settings::kStyleGreenTea) {
        g.wordmarkMaxW = 280;
        LoadAsset(dark ? L"greentea-wordmark-dark.png" : L"greentea-wordmark.png", &g.wordmark);
        LoadAsset(L"about-greentea.jpg", &g.art);
        g.headline = ttime_i18n::Tr("about.greentea.headline");
        g.subheadline = ttime_i18n::Tr("about.greentea.subheadline");
        g.body = ttime_i18n::Tr("about.greentea.body");
    } else if (style == ttime_settings::kStyleVessel) {
        g.wordmarkMaxW = 280;
        LoadAsset(dark ? L"vessel-wordmark-dark.png" : L"vessel-wordmark.png", &g.wordmark);
        LoadAsset(L"about-vessel.jpg", &g.art);
        g.headline = ttime_i18n::Tr("about.vessel.headline");
    } else if (style == ttime_settings::kStyleKillme) {
        g.wordmarkMaxW = 180;
        LoadAsset(dark ? L"toolbar-logo-killme-dark.png" : L"toolbar-logo-killme.png", &g.wordmark);
        LoadAsset(L"about-killme.jpg", &g.art);
    } else if (style == ttime_settings::kStyleBrutal) {
        g.wordmarkMaxW = 180;
        LoadAsset(dark ? L"toolbar-logo-brutal-dark.png" : L"toolbar-logo-brutal.png", &g.wordmark);
        LoadAsset(L"about-brutal.jpg", &g.art);
    } else {
        g.wordmarkMaxW = 180;
        LoadAsset(L"toolbar-logo.png", &g.wordmark);
        LoadAsset(L"about-bubblegum.jpg", &g.art);
    }
}

void RecreateFonts() {
    if (g.uiFont) DeleteObject(g.uiFont);
    if (g.headingFont) DeleteObject(g.headingFont);
    if (g.noteFont) DeleteObject(g.noteFont);
    if (g.linkFont) DeleteObject(g.linkFont);
    const ttime_panel::Theme th = ttime_panel::CurrentTheme();
    const int dpi = g.dpi > 0 ? g.dpi : 96;
    const int ui = ttime_panel::ScalePx(13, dpi);
    const int head = ttime_panel::ScalePx(IsConsumer() ? 17 : 13, dpi);
    const int note = ttime_panel::ScalePx(11, dpi);
    g.uiFont =
        th.brutal ? ttime_panel::MakeSerifFont(ui, false) : ttime_panel::MakeUiFont(ui, false);
    g.headingFont = th.brutal ? ttime_panel::MakeSerifFont(ttime_panel::ScalePx(15, dpi), true)
                              : ttime_panel::MakeUiFont(head, true);
    g.noteFont =
        th.brutal ? ttime_panel::MakeSerifFont(note, false) : ttime_panel::MakeUiFont(note, false);
    // Links are the note face, underlined.
    LOGFONTW lf{};
    GetObjectW(g.noteFont, sizeof(lf), &lf);
    lf.lfUnderline = TRUE;
    g.linkFont = CreateFontIndirectW(&lf);
}

bool g_leftBrushOwned = false;

void ApplyLeftBrush() {
    if (g.leftBrush && g_leftBrushOwned) DeleteObject(g.leftBrush);
    g.leftBrush = nullptr;
    g_leftBrushOwned = false;
    // Every look paints the settings column in its own paper (and follows dark mode).
    const ttime_panel::Theme th = ttime_panel::CurrentTheme();
    g.leftBrush = CreateSolidBrush(RGB(th.paper.r, th.paper.g, th.paper.b));
    g_leftBrushOwned = true;
    if (g.aboutBrush) DeleteObject(g.aboutBrush);
    g.aboutBrush = CreateSolidBrush(AboutBackground());
}

void SetChildFont(HWND child, bool heading, bool note) {
    HFONT f = heading ? g.headingFont : (note ? g.noteFont : g.uiFont);
    if (f) SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
}

bool IsHeading(HWND child) {
    for (HWND h : g.headings)
        if (h == child) return true;
    return false;
}

HWND AddStatic(HWND parent, HINSTANCE inst, const wchar_t *text, int x, int y, int w, int h,
               int id = -1) {
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX, x, y,
                           w, h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst,
                           nullptr);
}

HWND AddButton(HWND parent, HINSTANCE inst, const wchar_t *text, int x, int y, int w, int h, int id,
               DWORD extra = 0) {
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | extra, x, y, w,
                           h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst,
                           nullptr);
}

HWND AddCombo(HWND parent, HINSTANCE inst, int x, int y, int w, int h, int id) {
    return CreateWindowExW(
        0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x,
        y, w, h * 10, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
}

// y and the sizes below are device pixels; `step` is logical and scaled to the display.
int yNext(int &y, int step = kRow + kGap) {
    int cur = y;
    y += S(step);
    return cur;
}

void LoadIntoUi() {
    SendMessageW(g.output, CB_SETCURSEL, ttime_settings::OutputPrecomposed() ? 1 : 0, 0);
    int schemeSel = ttime_settings::SchemeId();
    if (schemeSel < 0) schemeSel = 0;
    SendMessageW(g.scheme, CB_SETCURSEL, schemeSel, 0);
    SendMessageW(g.start, CB_SETCURSEL, ttime_settings::StartLatin() ? 1 : 0, 0);
    std::wstring layout = ttime_settings::LatinLayout();
    int layoutSel = 0;
    if (_wcsicmp(layout.c_str(), ttime_settings::kLatinLayoutAuto) != 0) {
        for (size_t i = 0; i < g.layouts.size(); i++) {
            if (_wcsicmp(g.layouts[i].klid.c_str(), layout.c_str()) == 0) {
                layoutSel = static_cast<int>(i + 1);
                break;
            }
        }
    }
    SendMessageW(g.layout, CB_SETCURSEL, layoutSel, 0);
    SendMessageW(g.language, CB_SETCURSEL, ttime_settings::LanguageId(), 0);
    if (g.style) SendMessageW(g.style, CB_SETCURSEL, StyleComboIndex(), 0);
    SetChecked(g.sanskrit, ttime_settings::SanskritSuggestions());
    SetChecked(g.accents, ttime_settings::AccentPalette());
    SetChecked(g.toolbar, ttime_settings::ShowToolbar());
    SetChecked(g.debug, ttime_settings::DebugKeys());
    SetChecked(g.dictWebsite, ttime_settings::DictionaryWebsite());
    SetChecked(g.updBackground, ttime_settings::UpdateInBackground());
    SetChecked(g.updPre, ttime_settings::UpdatePrereleases());
}

void SaveFromUi(bool restyleIfNeeded) {
    const std::wstring before = ttime_settings::Style();
    ttime_settings::SetOutputPrecomposed(SendMessageW(g.output, CB_GETCURSEL, 0, 0) == 1);
    const wchar_t *schemeNames[] = {L"ewts",     L"qwerty", L"otani",
                                    L"dzongkha", L"prc",    L"prc-ascii"};
    LRESULT schemeSel = SendMessageW(g.scheme, CB_GETCURSEL, 0, 0);
    if (schemeSel < 0 || schemeSel > 5) schemeSel = 0;
    ttime_settings::SetString(ttime_settings::kScheme, schemeNames[schemeSel]);
    ttime_settings::SetStartLatin(SendMessageW(g.start, CB_GETCURSEL, 0, 0) == 1);
    int layoutSel = static_cast<int>(SendMessageW(g.layout, CB_GETCURSEL, 0, 0));
    if (layoutSel <= 0) {
        ttime_settings::SetLatinLayout(ttime_settings::kLatinLayoutAuto);
    } else if (layoutSel - 1 < static_cast<int>(g.layouts.size())) {
        ttime_settings::SetLatinLayout(g.layouts[static_cast<size_t>(layoutSel - 1)].klid.c_str());
    }
    const LRESULT languageSel = SendMessageW(g.language, CB_GETCURSEL, 0, 0);
    if (const char *tag =
            ttime_settings_value("language", languageSel < 0 ? 0 : static_cast<int>(languageSel))) {
        const std::string ascii(tag);
        ttime_settings::SetString(ttime_settings::kLanguage,
                                  std::wstring(ascii.begin(), ascii.end()).c_str());
    }
    // The Look picker is unplugged (see kLookPickerPlugged), so the style is left alone.
    if (g.style) {
        const LRESULT sel = SendMessageW(g.style, CB_GETCURSEL, 0, 0);
        ttime_settings::SetStyle(kStyleChoices[sel >= 0 && sel < 5 ? sel : 0]);
    }
    ttime_settings::SetSanskritSuggestions(Checked(g.sanskrit));
    ttime_settings::SetAccentPalette(Checked(g.accents));
    ttime_settings::SetShowToolbar(Checked(g.toolbar));
    ttime_settings::SetDebugKeys(Checked(g.debug));
    ttime_settings::SetDictionaryWebsite(Checked(g.dictWebsite));
    ttime_settings::SetUpdateInBackground(Checked(g.updBackground));
    ttime_settings::SetUpdatePrereleases(Checked(g.updPre));
    if (!ttime_settings::ShowToolbar()) {
        if (HWND tb = ttime_toolbar::FindHostWindow()) {
            PostMessageW(tb, ttime_toolbar::MsgHide(), 1, 0);
        }
    }
    if (restyleIfNeeded && ttime_settings::Style() != before) {
        PostMessageW(g.hwnd, kMsgRestyleUi, 0, 0);
        BroadcastRestyle();
    }
}

struct CheckJob {
    HWND hwnd;
    bool prereleases;
};

DWORD WINAPI CheckThread(void *param) {
    CheckJob *job = static_cast<CheckJob *>(param);
    auto *tag = new std::wstring();
    const auto result = ttime_updater::Check(job->prereleases, tag);
    if (!PostMessageW(job->hwnd, kMsgChecked, static_cast<WPARAM>(result),
                      reinterpret_cast<LPARAM>(tag))) {
        delete tag;
    }
    delete job;
    return 0;
}

void StartCheck(HWND hwnd) {
    EnableWindow(g.updCheck, FALSE);
    SetWindowTextW(g.updResult, TT("settings.updates.checking"));
    auto *job = new CheckJob{hwnd, Checked(g.updPre)};
    HANDLE t = CreateThread(nullptr, 0, CheckThread, job, 0, nullptr);
    if (t) {
        CloseHandle(t);
    } else {
        delete job;
        EnableWindow(g.updCheck, TRUE);
        SetWindowTextW(g.updResult, TT("settings.updates.start_failed"));
    }
}

void InstallNow(HWND hwnd) {
    wchar_t exe[MAX_PATH] = {};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return;
    SHELLEXECUTEINFOW sei = {sizeof(sei)};
    sei.hwnd = hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.lpParameters = Checked(g.updPre) ? L"--update --now --prereleases" : L"--update --now";
    sei.nShow = SW_SHOWNORMAL;
    SetWindowTextW(g.updResult, ShellExecuteExW(&sei) ? TT("settings.updates.installing")
                                                      : TT("settings.updates.not_started"));
}

void OnChecked(HWND hwnd, WPARAM wParam, LPARAM lParam) {
    std::wstring *tag = reinterpret_cast<std::wstring *>(lParam);
    EnableWindow(g.updCheck, TRUE);
    switch (static_cast<ttime_updater::CheckResult>(wParam)) {
    case ttime_updater::CheckResult::UpToDate:
        SetWindowTextW(g.updResult, TT("settings.updates.up_to_date"));
        break;
    case ttime_updater::CheckResult::Failed:
        SetWindowTextW(g.updResult, TT("settings.updates.unreachable"));
        break;
    case ttime_updater::CheckResult::Available: {
        const std::wstring text = ttime_i18n::Trf("settings.updates.available", {{"tag", *tag}});
        SetWindowTextW(g.updResult, text.c_str());
        std::wstring ask =
            ttime_i18n::Trf("update.alert.body", {{"tag", *tag}, {"current", TTIME_VERSION_W}});
        ask += L"\n\n";
        ask += ttime_i18n::Tr("update.alert.install_prompt.windows");
        if (MessageBoxW(hwnd, ask.c_str(), TT("update.title"), MB_YESNO | MB_ICONQUESTION) ==
            IDYES) {
            InstallNow(hwnd);
        }
        break;
    }
    }
    delete tag;
}

bool IsArm64Machine() {
    using IsWow64Process2Fn = BOOL(WINAPI *)(HANDLE, USHORT *, USHORT *);
    auto fn = reinterpret_cast<IsWow64Process2Fn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2"));
    USHORT process = IMAGE_FILE_MACHINE_UNKNOWN, native = IMAGE_FILE_MACHINE_UNKNOWN;
    return fn && fn(GetCurrentProcess(), &process, &native) && native == IMAGE_FILE_MACHINE_ARM64;
}

bool PathNextToApp(const wchar_t *name, wchar_t *out, size_t cch) {
    if (!out || cch < 8) return false;
    if (!GetModuleFileNameW(nullptr, out, static_cast<DWORD>(cch))) return false;
    wchar_t *slash = wcsrchr(out, L'\\');
    if (!slash) return false;
    wcscpy_s(slash + 1, cch - static_cast<size_t>(slash + 1 - out), name);
    return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

bool TipDllPath(wchar_t *out, size_t cch) {
    return PathNextToApp(IsArm64Machine() ? L"TTimeTSFArm64.dll" : L"TTimeTSF.dll", out, cch);
}

void RunUserTipRundll(HWND hwnd, const wchar_t *dll, bool enable) {
    wchar_t args[MAX_PATH + 40] = {};
    swprintf_s(args, L"\"%s\",%s", dll,
               enable ? L"EnableLanguageForUser" : L"DisableLanguageForUser");
    ShellExecuteW(hwnd, L"open", L"rundll32.exe", args, nullptr, SW_HIDE);
}

void RunRegsvrElevated(HWND hwnd, bool unregister) {
    wchar_t dll[MAX_PATH] = {};
    if (!TipDllPath(dll, MAX_PATH)) {
        if (g.tipStatus) {
            SetWindowTextW(g.tipStatus, TT("settings.register.missing_dll"));
        }
        return;
    }
    if (unregister) RunUserTipRundll(hwnd, dll, false);
    wchar_t dll32[MAX_PATH] = {};
    const bool has32 = PathNextToApp(L"TTimeTSF32.dll", dll32, MAX_PATH);
    wchar_t windir[MAX_PATH] = {};
    GetWindowsDirectoryW(windir, MAX_PATH);
    const wchar_t *flags = unregister ? L"/s /u" : L"/s";
    wchar_t args[4 * MAX_PATH + 64] = {};
    if (has32) {
        swprintf_s(args,
                   L"/c \"\"%s\\System32\\regsvr32.exe\" %s \"%s\" & "
                   L"\"%s\\SysWOW64\\regsvr32.exe\" %s \"%s\"\"",
                   windir, flags, dll, windir, flags, dll32);
    } else {
        swprintf_s(args, L"/c \"\"%s\\System32\\regsvr32.exe\" %s \"%s\"\"", windir, flags, dll);
    }
    wchar_t cmd[MAX_PATH] = {};
    swprintf_s(cmd, L"%s\\System32\\cmd.exe", windir);
    SHELLEXECUTEINFOW sei = {sizeof(sei)};
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = cmd;
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        if (g.tipStatus) {
            SetWindowTextW(g.tipStatus, TT("settings.register.failed"));
        }
        return;
    }
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 15000);
        CloseHandle(sei.hProcess);
    }
    if (!unregister) RunUserTipRundll(hwnd, dll, true);
    if (g.tipStatus) {
        SetWindowTextW(g.tipStatus, unregister ? TT("settings.register.done_unregistered")
                                               : TT("settings.register.done"));
    }
}

void UpdateScrollBar(HWND hwnd, int contentH, int scrollY) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    SCROLLINFO si{sizeof(si)};
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMin = 0;
    si.nMax = (std::max)(0, contentH);
    si.nPage = static_cast<UINT>((std::max)(1, static_cast<int>(rc.bottom)));
    si.nPos = scrollY;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
}

void PlaceLeftCanvas() {
    if (!g.left || !g.leftCanvas) return;
    RECT rc{};
    GetClientRect(g.left, &rc);
    const int w = (std::max)(1, static_cast<int>(rc.right));
    const int canvasH = (std::max)(static_cast<int>(rc.bottom), g.contentH);
    // One window moves; its children keep their positions. Avoids ScrollWindowEx trails
    // and the “labels vanish” bug from moving dozens of STATIC controls by hand.
    SetWindowPos(g.leftCanvas, nullptr, 0, -g.scrollY, w, canvasH, SWP_NOZORDER | SWP_NOACTIVATE);
}

void ScrollLeftTo(HWND left, int pos) {
    RECT rc{};
    GetClientRect(left, &rc);
    const int maxScroll = (std::max)(0, g.contentH - static_cast<int>(rc.bottom));
    if (pos < 0) pos = 0;
    if (pos > maxScroll) pos = maxScroll;
    g.scrollY = pos;
    PlaceLeftCanvas();
    UpdateScrollBar(left, g.contentH, g.scrollY);
    InvalidateRect(left, nullptr, TRUE);
}

void ScrollAboutTo(HWND about, int pos) {
    RECT rc{};
    GetClientRect(about, &rc);
    const int maxScroll = (std::max)(0, g.aboutContentH - static_cast<int>(rc.bottom));
    if (pos < 0) pos = 0;
    if (pos > maxScroll) pos = maxScroll;
    if (pos == g.aboutScrollY) return;
    g.aboutScrollY = pos;
    InvalidateRect(about, nullptr, TRUE);
    UpdateScrollBar(about, g.aboutContentH, g.aboutScrollY);
}

int ScrollPosFromMessage(HWND hwnd, WPARAM wParam, int cur) {
    SCROLLINFO si{sizeof(si)};
    si.fMask = SIF_ALL;
    GetScrollInfo(hwnd, SB_VERT, &si);
    int pos = cur;
    switch (LOWORD(wParam)) {
    case SB_LINEUP:
        pos -= 32;
        break;
    case SB_LINEDOWN:
        pos += 32;
        break;
    case SB_PAGEUP:
        pos -= static_cast<int>(si.nPage);
        break;
    case SB_PAGEDOWN:
        pos += static_cast<int>(si.nPage);
        break;
    case SB_THUMBTRACK:
        pos = si.nTrackPos;
        break;
    default:
        break;
    }
    return pos;
}

void LayoutColumns() {
    if (!g.hwnd) return;
    RECT rc{};
    GetClientRect(g.hwnd, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    const bool collapse = w < S(kCollapseBelow);
    int aboutW = 0;
    if (!collapse) {
        aboutW = static_cast<int>(w * 0.4);
        if (aboutW < S(kAboutMin)) aboutW = S(kAboutMin);
        if (aboutW > S(kAboutMax)) aboutW = S(kAboutMax);
        if (aboutW > w / 2) aboutW = w / 2;
    }
    g.collapsed = collapse;
    if (g.aboutBtn) ShowWindow(g.aboutBtn, collapse ? SW_SHOW : SW_HIDE);
    if (g.about) {
        ShowWindow(g.about, collapse ? SW_HIDE : SW_SHOW);
        if (!collapse) {
            SetWindowPos(g.about, nullptr, w - aboutW, 0, aboutW, h, SWP_NOZORDER | SWP_NOACTIVATE);
            ScrollAboutTo(g.about, g.aboutScrollY);  // clamp + scrollbar
            InvalidateRect(g.about, nullptr, TRUE);
        }
    }
    if (g.left) {
        SetWindowPos(g.left, nullptr, 0, 0, w - aboutW, h, SWP_NOZORDER | SWP_NOACTIVATE);
        ScrollLeftTo(g.left, g.scrollY);  // clamp + place canvas
    }
}

int DrawWrapped(HDC hdc, const wchar_t *text, int x, int y, int maxW, COLORREF color, HFONT font) {
    if (!text || !text[0]) return 0;
    HGDIOBJ old = SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    RECT r{x, y, x + maxW, y + 4000};
    const int h = DrawTextW(hdc, text, -1, &r, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
    r.bottom = r.top + h;
    DrawTextW(hdc, text, -1, &r, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    SelectObject(hdc, old);
    return h;
}

void PaintAbout(HWND hwnd) {
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const ttime_panel::Theme th = ttime_panel::CurrentTheme();
    ttime_panel::Color paper{GetRValue(AboutBackground()), GetGValue(AboutBackground()),
                             GetBValue(AboutBackground())};
    ttime_panel::FillRectColor(hdc, rc, paper);
    g.links.clear();
    const int x = S(kAboutInset);
    int y = S(22) - g.aboutScrollY;
    const int maxW = (std::max)(S(80), static_cast<int>(rc.right) - 2 * S(kAboutInset));
    const COLORREF ink = RGB(th.ink.r, th.ink.g, th.ink.b);
    const COLORREF muted = RGB(th.secondaryText.r, th.secondaryText.g, th.secondaryText.b);
    const COLORREF head = HeadingInk();

    if (g.wordmark.w > 0) {
        const double s = (std::min)(1.0, static_cast<double>(S(g.wordmarkMaxW)) / g.wordmark.w);
        const int dw = (std::max)(1, static_cast<int>(g.wordmark.w * s));
        const int dh = (std::max)(1, static_cast<int>(g.wordmark.h * s));
        ttime_panel::DrawImage(hdc, g.wordmark, x, y, dw, dh, &paper);
        y += dh + S(20);
    } else {
        const int dpiMark = g.dpi > 0 ? g.dpi : 96;
        HFONT big =
            IsConsumer()
                ? ttime_panel::MakeUiFont(ttime_panel::ScalePx(23, dpiMark), true)
                : (th.brutal ? ttime_panel::MakeSerifFont(ttime_panel::ScalePx(22, dpiMark), true)
                             : ttime_panel::MakeUiFont(ttime_panel::ScalePx(20, dpiMark), true));
        y += DrawWrapped(hdc, L"T-Time", x, y, maxW, head, big) + S(20);
        DeleteObject(big);
    }

    if (g.art.w > 0) {
        const int artMax = (std::min)(S(320), maxW);
        const double s = (std::min)(1.0, static_cast<double>(artMax) / g.art.w);
        const int dw = (std::max)(1, static_cast<int>(g.art.w * s));
        const int dh = (std::max)(1, static_cast<int>(g.art.h * s));
        ttime_panel::DrawImage(hdc, g.art, x, y, dw, dh, &paper);
        y += dh + S(18);
    }

    const int dpi = g.dpi > 0 ? g.dpi : 96;
    HFONT headlineF =
        IsConsumer() ? ttime_panel::MakeUiFont(ttime_panel::ScalePx(23, dpi), true)
                     : (th.brutal ? ttime_panel::MakeSerifFont(ttime_panel::ScalePx(22, dpi), true)
                                  : ttime_panel::MakeUiFont(ttime_panel::ScalePx(20, dpi), true));
    if (!g.headline.empty()) {
        y += DrawWrapped(hdc, g.headline.c_str(), x, y, maxW, head, headlineF) + 12;
    }
    if (!g.subheadline.empty()) {
        y += DrawWrapped(hdc, g.subheadline.c_str(), x, y, maxW, ink, g.uiFont) + 6;
    }
    if (!g.body.empty()) {
        y += DrawWrapped(hdc, g.body.c_str(), x, y, maxW, muted, g.noteFont) + 0;
    }
    if (!g.headline.empty() || !g.body.empty()) {
        y += S(20);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(th.separator.r, th.separator.g, th.separator.b));
        HGDIOBJ oldPen = SelectObject(hdc, pen);
        MoveToEx(hdc, x, y, nullptr);
        LineTo(hdc, x + maxW, y);
        SelectObject(hdc, oldPen);
        DeleteObject(pen);
        y += S(18);
    }
    DeleteObject(headlineF);

    y += DrawWrapped(hdc, TT("about.heading"), x, y, maxW, head, g.headingFont) + 8;
    const std::wstring ver = ttime_i18n::Trf("about.version", {{"version", TTIME_VERSION_W}});
    y += DrawWrapped(hdc, ver.c_str(), x, y, maxW, ink, g.noteFont) + 3;
    y += DrawWrapped(hdc, TT("about.platform.windows"), x, y, maxW, ink, g.noteFont) + 3;
    y += DrawWrapped(hdc, TT("about.summary"), x, y, maxW, ink, g.noteFont) + 6;
    auto link = [&](const wchar_t *text, const wchar_t *url) {
        const int h = DrawWrapped(hdc, text, x, y, maxW, head, g.linkFont);
        g.links.push_back({RECT{x, y, x + maxW, y + h}, url});
        y += h + S(3);
    };
    link(ttime_i18n::Trf("about.website", {{"address", L"https://ttime-ime.github.io/site/"}})
             .c_str(),
         L"https://ttime-ime.github.io/site/");
    link(ttime_i18n::Trf("about.source", {{"address", L"https://github.com/ttime-ime/ttime"}})
             .c_str(),
         L"https://github.com/ttime-ime/ttime");
    y += S(5);
    y += DrawWrapped(hdc, TT("about.licence"), x, y, maxW, muted, g.noteFont) + 8;
    y += DrawWrapped(hdc, TT("about.uninstall.help.windows"), x, y, maxW, muted, g.noteFont) + 16;
    y += DrawWrapped(hdc, TT("about.acknowledgements"), x, y, maxW, ink, g.headingFont) + 6;
    y += DrawWrapped(hdc, TT("about.credits.steinert"), x, y, maxW, muted, g.noteFont) + 10;
    y += DrawWrapped(hdc, TT("about.credits.fonts_combined"), x, y, maxW, muted, g.noteFont);
    y += 24;
    g.aboutContentH = y + g.aboutScrollY;
    UpdateScrollBar(hwnd, g.aboutContentH, g.aboutScrollY);

    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK AboutProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PaintAbout(hwnd);
        return 0;
    case WM_SETCURSOR: {
        POINT pt{};
        GetCursorPos(&pt);
        ScreenToClient(hwnd, &pt);
        for (const auto &l : g.links) {
            if (PtInRect(&l.rc, pt)) {
                SetCursor(LoadCursor(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        return TRUE;
    }
    case WM_LBUTTONUP: {
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        for (const auto &l : g.links) {
            if (PtInRect(&l.rc, pt)) {
                ShellExecuteW(hwnd, L"open", l.url, nullptr, nullptr, SW_SHOWNORMAL);
                break;
            }
        }
        return 0;
    }
    case WM_VSCROLL:
        ScrollAboutTo(hwnd, ScrollPosFromMessage(hwnd, wParam, g.aboutScrollY));
        return 0;
    case WM_MOUSEWHEEL: {
        const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        ScrollAboutTo(hwnd, g.aboutScrollY - delta / 2);
        return 0;
    }
    case WM_SIZE:
        ScrollAboutTo(hwnd, g.aboutScrollY);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

LRESULT CALLBACK LeftProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == IDC_CLOSE || id == IDOK) {
            SaveFromUi(true);
            if (g.hwnd) DestroyWindow(g.hwnd);
            return 0;
        }
        if (id == IDC_SHOW_LOG) {
            std::wstring dir = ttime_settings::DebugLogDir();
            if (!dir.empty())
                ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        if (id == IDC_REG_TIP) {
            RunRegsvrElevated(g.hwnd, false);
            return 0;
        }
        if (id == IDC_UNREG_TIP) {
            RunRegsvrElevated(g.hwnd, true);
            return 0;
        }
        if (id == IDC_UPD_CHECK) {
            StartCheck(g.hwnd);
            return 0;
        }
        if (id == IDC_ABOUT_BTN) {
            if (!g.aboutWin) {
                g.aboutWin = CreateWindowExW(
                    0, L"TTimeAboutPane", TT("about.title"),
                    WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, CW_USEDEFAULT,
                    CW_USEDEFAULT, 380, 720, g.hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            }
            if (g.aboutWin) {
                ShowWindow(g.aboutWin, SW_SHOW);
                InvalidateRect(g.aboutWin, nullptr, TRUE);
            }
            return 0;
        }
        if (code == BN_CLICKED && IsCheckboxId(id)) {
            HWND box = reinterpret_cast<HWND>(lParam);
            SetChecked(box, !Checked(box));
        }
        if (!g.loading && (code == CBN_SELCHANGE || code == BN_CLICKED)) {
            SaveFromUi(true);
            return 0;
        }
        return 0;
    }
    case WM_DRAWITEM: {
        const auto *di = reinterpret_cast<const DRAWITEMSTRUCT *>(lParam);
        if (di && di->CtlType == ODT_BUTTON && IsCheckboxId(static_cast<int>(di->CtlID))) {
            DrawCheckbox(di);
            return TRUE;
        }
        return FALSE;
    }
    case WM_VSCROLL:
        ScrollLeftTo(hwnd, ScrollPosFromMessage(hwnd, wParam, g.scrollY));
        return 0;
    case WM_MOUSEWHEEL: {
        const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        ScrollLeftTo(hwnd, g.scrollY - delta / 2);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        HWND child = reinterpret_cast<HWND>(lParam);
        if (!g.leftBrush) ApplyLeftBrush();
        const ttime_panel::Theme th = ttime_panel::CurrentTheme();
        const COLORREF paper = RGB(th.paper.r, th.paper.g, th.paper.b);
        SetBkMode(hdc, OPAQUE);
        SetBkColor(hdc, paper);
        SetTextColor(hdc, IsHeading(child) ? HeadingInk() : RGB(th.ink.r, th.ink.g, th.ink.b));
        return reinterpret_cast<LRESULT>(g.leftBrush);
    }
    case WM_ERASEBKGND: {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        if (!g.leftBrush) ApplyLeftBrush();
        FillRect(hdc, &rc, g.leftBrush);
        return 1;
    }
    case WM_SIZE:
        if (hwnd == g.left) PlaceLeftCanvas();
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void BuildLeftControls(HINSTANCE inst) {
    HWND p = g.leftCanvas ? g.leftCanvas : g.left;
    int y = S(22);
    const int x = S(kInset);
    const int inner = S(480);  // width of control column; parent may be wider

    auto heading = [&](const wchar_t *t) {
        HWND h = AddStatic(p, inst, t, x, yNext(y, kRow + 4), S(240), S(kRow));
        SetChildFont(h, true, false);
        g.headings.push_back(h);
    };
    auto labelled = [&](const wchar_t *label, HWND *comboOut, int id) {
        HWND lab = AddStatic(p, inst, label, x, yNext(y, kRow - 4), inner, S(kRow));
        SetChildFont(lab, false, false);
        HWND c = AddCombo(p, inst, x, y, (std::max)(S(kCtrlMinW), inner - S(40)), S(kRow), id);
        SetChildFont(c, false, false);
        yNext(y, kRow + 14);
        *comboOut = c;
        return c;
    };
    auto note = [&](const wchar_t *t, int lines) {
        HWND n = AddStatic(p, inst, t, x, y, inner, S(kRow) * lines);
        SetChildFont(n, false, true);
        y += S(kRow) * lines + S(kGap);
        return n;
    };
    auto rule = [&]() {
        y += S(8);
        // Hairline: a 1px static is enough.
        HWND r = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ, x, y,
                                 inner, 2, p, nullptr, inst, nullptr);
        y += S(14);
        return r;
    };

    heading(TT("settings.heading.typing"));
    labelled(TT("settings.label.output_form"), &g.output, IDC_OUTPUT);
    SendMessageW(g.output, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(TT("settings.output.normalised")));
    SendMessageW(g.output, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(TT("settings.output.precomposed")));
    labelled(TT("settings.label.keyboard"), &g.scheme, IDC_SCHEME);
    const wchar_t *schemeLabels[] = {TT("settings.scheme.ewts"),  TT("settings.scheme.qwerty"),
                                     TT("settings.scheme.otani"), TT("settings.scheme.dzongkha"),
                                     TT("settings.scheme.prc"),   TT("settings.scheme.prc_ascii")};
    for (const wchar_t *label : schemeLabels) {
        SendMessageW(g.scheme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
    }
    labelled(TT("settings.label.start_in"), &g.start, IDC_START);
    SendMessageW(g.start, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("settings.start.tibetan")));
    SendMessageW(g.start, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("settings.start.latin")));
    labelled(TT("settings.label.latin_layout"), &g.layout, IDC_LAYOUT);
    SendMessageW(g.layout, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("settings.layout.auto")));
    g.layouts = ttime_settings::EnumerateLatinLayouts();
    for (const auto &e : g.layouts) {
        std::wstring label = e.label + L" (" + e.klid + L")";
        SendMessageW(g.layout, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
    labelled(TT("settings.label.language"), &g.language, IDC_LANGUAGE);
    SendMessageW(g.language, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(TT("settings.language.system")));
    for (int i = 1; const char *tag = ttime_settings_value("language", i); i++) {
        const std::wstring name = ttime_i18n::LanguageName(tag);
        SendMessageW(g.language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
    }
    note(TT("settings.language.restart"), 2);
    if (kLookPickerPlugged) {
        labelled(TT("settings.label.look"), &g.style, IDC_STYLE);
        SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("style.bubblegum")));
        SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("style.brutal")));
        SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("style.greentea")));
        SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("style.vessel")));
        SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TT("style.killme")));
    }

    g.sanskrit = AddButton(p, inst, TT("settings.typing.sanskrit"), x, yNext(y), inner, S(kRow),
                           IDC_SANSKRIT, BS_OWNERDRAW);
    SetChildFont(g.sanskrit, false, false);
    g.accents = AddButton(p, inst, TT("settings.typing.accents"), x, yNext(y), inner, S(kRow),
                          IDC_ACCENTS, BS_OWNERDRAW);
    SetChildFont(g.accents, false, false);

    rule();
    heading(TT("settings.heading.dictionary"));
    g.dictWebsite = AddButton(p, inst, TT("settings.dictionary.website"), x, yNext(y), inner,
                              S(kRow), IDC_DICT_WEBSITE, BS_OWNERDRAW);
    SetChildFont(g.dictWebsite, false, false);
    note(TT("settings.dictionary.note"), 3);

    rule();
    heading(TT("settings.heading.updates"));
    g.updBackground = AddButton(p, inst, TT("settings.updates.background"), x, yNext(y), inner,
                                S(kRow), IDC_UPD_BACKGROUND, BS_OWNERDRAW);
    SetChildFont(g.updBackground, false, false);
    g.updPre = AddButton(p, inst, TT("settings.updates.prereleases"), x, yNext(y), inner, S(kRow),
                         IDC_UPD_PRE, BS_OWNERDRAW);
    SetChildFont(g.updPre, false, false);
    g.updCheck =
        AddButton(p, inst, TT("settings.updates.check_now"), x, y, S(110), S(kRow), IDC_UPD_CHECK);
    SetChildFont(g.updCheck, false, false);
    g.updResult =
        AddStatic(p, inst, L"", x + S(120), y + S(4), inner - S(120), S(kRow), IDC_UPD_RESULT);
    SetChildFont(g.updResult, false, true);
    yNext(y);

    rule();
    heading(TT("settings.heading.other"));
    g.toolbar = AddButton(p, inst, TT("settings.other.toolbar"), x, yNext(y), inner, kRow,
                          IDC_TOOLBAR, BS_OWNERDRAW);
    SetChildFont(g.toolbar, false, false);
    g.debug = AddButton(p, inst, TT("settings.other.debug"), x, y, S(300), S(kRow), IDC_DEBUG,
                        BS_OWNERDRAW);
    SetChildFont(g.debug, false, false);
    HWND showLog = AddButton(p, inst, TT("settings.other.show_log"), x + S(310), y, S(90), S(kRow),
                             IDC_SHOW_LOG);
    SetChildFont(showLog, false, false);
    yNext(y);
    g.aboutBtn = AddButton(p, inst, TT("settings.about.button"), x, yNext(y), S(140), S(kRow),
                           IDC_ABOUT_BTN);
    SetChildFont(g.aboutBtn, false, false);
    ShowWindow(g.aboutBtn, SW_HIDE);

    rule();
    heading(TT("settings.heading.input_method"));
    HWND reg =
        AddButton(p, inst, TT("settings.register.button"), x, y, S(180), S(kRow), IDC_REG_TIP);
    SetChildFont(reg, false, false);
    HWND unreg = AddButton(p, inst, TT("settings.unregister.button"), x + S(190), y, S(110),
                           S(kRow), IDC_UNREG_TIP);
    SetChildFont(unreg, false, false);
    yNext(y);
    g.tipStatus =
        AddStatic(p, inst, L"", x, yNext(y, kRow * 2), inner, S(kRow) * 2, IDC_TIP_STATUS);
    SetChildFont(g.tipStatus, false, true);

    y += S(16);
    HWND close = AddButton(p, inst, TT("common.close"), x, y, S(90), S(kRow + 4), IDC_CLOSE);
    SetChildFont(close, false, false);
    // Close is handled on the left; forward by making it post to parent via command id.
    // Remap: use BN_CLICKED IDC_CLOSE in LeftProc → destroy main.
    y += S(kRow + 24);
    g.contentH = y;
    EnumChildWindows(p, ThemeChild, 0);
}

// Controls are placed in device pixels, so a new DPI means laying them out again.
void RebuildLeft() {
    if (!g.leftCanvas) return;
    while (HWND child = GetWindow(g.leftCanvas, GW_CHILD)) DestroyWindow(child);
    g.headings.clear();
    BuildLeftControls(GetModuleHandleW(nullptr));
    g.loading = true;
    LoadIntoUi();
    g.loading = false;
    PlaceLeftCanvas();
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_DPICHANGED: {
        g.dpi = HIWORD(wParam);
        const RECT *suggested = reinterpret_cast<const RECT *>(lParam);
        if (suggested) {
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        RecreateFonts();
        RebuildLeft();
        if (g.about) InvalidateRect(g.about, nullptr, TRUE);
        LayoutColumns();
        return 0;
    }
    case WM_SIZE:
        LayoutColumns();
        return 0;
    case WM_GETMINMAXINFO: {
        auto *mmi = reinterpret_cast<MINMAXINFO *>(lParam);
        mmi->ptMinTrackSize.x = S(kMinW);
        mmi->ptMinTrackSize.y = S(kMinH);
        return 0;
    }
    case WM_COMMAND: {
        // Close from left pane bubbles here if we set DS - actually left handles most.
        if (LOWORD(wParam) == IDC_CLOSE || LOWORD(wParam) == IDOK) {
            SaveFromUi(true);
            DestroyWindow(hwnd);
            return 0;
        }
        // Forward Close button clicks that were sent to left — LeftProc should handle IDC_CLOSE.
        return 0;
    }
    case WM_SETTINGCHANGE:
        // Windows switched between light and dark: restyle like a change of look.
        if (lParam &&
            wcscmp(reinterpret_cast<const wchar_t *>(lParam), L"ImmersiveColorSet") == 0) {
            PostMessageW(hwnd, kMsgRestyleUi, 0, 0);
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    case kMsgChecked:
        OnChecked(hwnd, wParam, lParam);
        return 0;
    case kMsgRestyleUi:
        RecreateFonts();
        ApplyLeftBrush();
        LoadAboutAssets();
        g.aboutScrollY = 0;
        EnumChildWindows(
            g.leftCanvas ? g.leftCanvas : g.left,
            [](HWND child, LPARAM) -> BOOL {
                ThemeControl(child);
                SetChildFont(child, IsHeading(child), false);
                InvalidateRect(child, nullptr, TRUE);
                return TRUE;
            },
            0);
        if (g.about) InvalidateRect(g.about, nullptr, TRUE);
        if (g.aboutWin) InvalidateRect(g.aboutWin, nullptr, TRUE);
        if (g.left) InvalidateRect(g.left, nullptr, TRUE);
        if (g.leftCanvas) InvalidateRect(g.leftCanvas, nullptr, TRUE);
        return 0;
    case WM_CLOSE:
        SaveFromUi(true);
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (g.aboutWin) {
            DestroyWindow(g.aboutWin);
            g.aboutWin = nullptr;
        }
        if (g.uiFont) {
            DeleteObject(g.uiFont);
            g.uiFont = nullptr;
        }
        if (g.headingFont) {
            DeleteObject(g.headingFont);
            g.headingFont = nullptr;
        }
        if (g.noteFont) {
            DeleteObject(g.noteFont);
            g.noteFont = nullptr;
        }
        if (g.linkFont) {
            DeleteObject(g.linkFont);
            g.linkFont = nullptr;
        }
        if (g.leftBrush && g_leftBrushOwned) DeleteObject(g.leftBrush);
        g.leftBrush = nullptr;
        g_leftBrushOwned = false;
        if (g.aboutBrush) {
            DeleteObject(g.aboutBrush);
            g.aboutBrush = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

}  // namespace

void ShowSettingsWindow(HINSTANCE instance) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    // WIC (JPEG/PNG About art and wordmarks) needs COM in this process.
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ttime_panel::EnsurePanelFonts();
    g = {};

    WNDCLASSW mainWc = {};
    mainWc.lpfnWndProc = MainProc;
    mainWc.hInstance = instance;
    mainWc.lpszClassName = L"TTimeSettingsMain";
    mainWc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    mainWc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    mainWc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_TTIME));
    if (!mainWc.hIcon) mainWc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassW(&mainWc);

    WNDCLASSW leftWc = {};
    leftWc.lpfnWndProc = LeftProc;
    leftWc.hInstance = instance;
    leftWc.lpszClassName = L"TTimeSettingsLeft";
    leftWc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    leftWc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    leftWc.style = CS_DBLCLKS;
    RegisterClassW(&leftWc);

    WNDCLASSW canvasWc = {};
    canvasWc.lpfnWndProc = LeftProc;  // same CTLCOLOR / COMMAND handling
    canvasWc.hInstance = instance;
    canvasWc.lpszClassName = L"TTimeSettingsCanvas";
    canvasWc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    canvasWc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    canvasWc.style = CS_DBLCLKS;
    RegisterClassW(&canvasWc);

    WNDCLASSW aboutWc = {};
    aboutWc.lpfnWndProc = AboutProc;
    aboutWc.hInstance = instance;
    aboutWc.lpszClassName = L"TTimeAboutPane";
    aboutWc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    aboutWc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(NULL_BRUSH));
    aboutWc.hIcon = mainWc.hIcon;
    RegisterClassW(&aboutWc);

    ApplyLeftBrush();
    LoadAboutAssets();

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    // Logical sizes; with per-monitor DPI awareness Windows maps them to physical pixels.
    using SysDpiFn = UINT(WINAPI *)();
    UINT sysDpi = 96;
    if (auto fn = reinterpret_cast<SysDpiFn>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem")))
        sysDpi = fn();
    const int winW = (std::min)(ttime_panel::ScalePx(kDefaultW, static_cast<int>(sysDpi)),
                                static_cast<int>(work.right - work.left) - 40);
    const int winH = (std::min)(ttime_panel::ScalePx(kDefaultH, static_cast<int>(sysDpi)),
                                static_cast<int>(work.bottom - work.top) - 40);

    g.hwnd = CreateWindowExW(0, L"TTimeSettingsMain", TT("settings.window.title"),
                             WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, winW, winH, nullptr,
                             nullptr, instance, nullptr);
    if (!g.hwnd) return;
    g.dpi = static_cast<int>(ttime_panel::GetWindowDpiSafe(g.hwnd));
    RecreateFonts();

    g.left = CreateWindowExW(0, L"TTimeSettingsLeft", L"",
                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN, 0, 0, 100, 100,
                             g.hwnd, nullptr, instance, nullptr);
    g.leftCanvas =
        CreateWindowExW(0, L"TTimeSettingsCanvas", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0,
                        0, 100, 100, g.left, nullptr, instance, nullptr);
    g.about = CreateWindowExW(0, L"TTimeAboutPane", L"",
                              WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN, 0, 0, 100, 100,
                              g.hwnd, nullptr, instance, nullptr);

    BuildLeftControls(instance);
    PlaceLeftCanvas();

    // Close button: LeftProc doesn't destroy — wire IDC_CLOSE here via subclass of command.
    // Patch: handle IDC_CLOSE in LeftProc by posting to main.
    // Easiest: replace Close with a note that X closes; or handle in LeftProc:
    // Already need fix - add to LeftProc before return.

    g.loading = true;
    LoadIntoUi();
    g.loading = false;

    LayoutColumns();
    ShowWindow(g.hwnd, SW_SHOW);
    UpdateWindow(g.hwnd);

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(g.hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (SUCCEEDED(comHr)) CoUninitialize();
}
