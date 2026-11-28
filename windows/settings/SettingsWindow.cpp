#include "SettingsWindow.h"

#include "DebugLog.h"
#include "LatinLayouts.h"
#include "Settings.h"
#include "resource.h"

#include <commctrl.h>
#include <shellapi.h>

#include <string>
#include <vector>

namespace {

constexpr int kPad = 16;
constexpr int kRow = 26;
constexpr int kGap = 8;
constexpr int kLabelW = 160;
constexpr int kCtrlW = 260;
constexpr int kWinW = 480;

enum Ids {
    IDC_OUTPUT = 1001,
    IDC_START,
    IDC_LAYOUT,
    IDC_STYLE,
    IDC_SANSKRIT,
    IDC_ACCENTS,
    IDC_UPD_BG,
    IDC_UPD_AUTO,
    IDC_UPD_PRE,
    IDC_UPD_CHECK,
    IDC_UPD_STATUS,
    IDC_TOOLBAR,
    IDC_DEBUG,
    IDC_SHOW_LOG,
    IDC_REG_TIP,
    IDC_UNREG_TIP,
    IDC_TIP_STATUS,
    IDC_VERSION,
    IDC_OK,
};

struct State {
    HWND output = nullptr;
    HWND start = nullptr;
    HWND layout = nullptr;
    HWND style = nullptr;
    HWND sanskrit = nullptr;
    HWND accents = nullptr;
    HWND updBg = nullptr;
    HWND updAuto = nullptr;
    HWND updPre = nullptr;
    HWND updStatus = nullptr;
    HWND toolbar = nullptr;
    HWND debug = nullptr;
    HWND tipStatus = nullptr;
    std::vector<ttime_settings::LatinLayoutInfo> layouts;
};

State g;

HWND AddStatic(HWND parent, HINSTANCE inst, const wchar_t *text, int x, int y, int w, int h,
               int id = -1) {
    return CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, x, y, w, h, parent,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
}

HWND AddButton(HWND parent, HINSTANCE inst, const wchar_t *text, int x, int y, int w, int h, int id,
               DWORD extra = 0) {
    return CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | extra, x, y, w,
                           h, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst,
                           nullptr);
}

HWND AddCombo(HWND parent, HINSTANCE inst, int x, int y, int w, int h, int id) {
    return CreateWindowExW(0, L"COMBOBOX", L"",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x, y,
                           w, h * 8, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           inst, nullptr);
}

void LoadIntoUi() {
    SendMessageW(g.output, CB_SETCURSEL, ttime_settings::OutputPrecomposed() ? 1 : 0, 0);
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

    SendMessageW(g.style, CB_SETCURSEL,
                 ttime_settings::Style() == ttime_settings::kStyleBrutal ? 1 : 0, 0);
    SendMessageW(g.sanskrit, BM_SETCHECK,
                 ttime_settings::SanskritSuggestions() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.accents, BM_SETCHECK,
                 ttime_settings::AccentPalette() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.updBg, BM_SETCHECK,
                 ttime_settings::UpdateInBackground() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.updAuto, BM_SETCHECK,
                 ttime_settings::UpdateAutoCheck() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.updPre, BM_SETCHECK,
                 ttime_settings::UpdatePrereleases() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.toolbar, BM_SETCHECK,
                 ttime_settings::ShowToolbar() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.debug, BM_SETCHECK, ttime_settings::DebugKeys() ? BST_CHECKED : BST_UNCHECKED,
                 0);
}

void SaveFromUi() {
    ttime_settings::SetOutputPrecomposed(SendMessageW(g.output, CB_GETCURSEL, 0, 0) == 1);
    ttime_settings::SetStartLatin(SendMessageW(g.start, CB_GETCURSEL, 0, 0) == 1);

    int layoutSel = static_cast<int>(SendMessageW(g.layout, CB_GETCURSEL, 0, 0));
    if (layoutSel <= 0) {
        ttime_settings::SetLatinLayout(ttime_settings::kLatinLayoutAuto);
    } else if (layoutSel - 1 < static_cast<int>(g.layouts.size())) {
        ttime_settings::SetLatinLayout(g.layouts[static_cast<size_t>(layoutSel - 1)].klid.c_str());
    }

    ttime_settings::SetStyle(SendMessageW(g.style, CB_GETCURSEL, 0, 0) == 1
                                 ? ttime_settings::kStyleBrutal
                                 : ttime_settings::kStyleBubblegum);
    ttime_settings::SetSanskritSuggestions(SendMessageW(g.sanskrit, BM_GETCHECK, 0, 0) ==
                                           BST_CHECKED);
    ttime_settings::SetAccentPalette(SendMessageW(g.accents, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetUpdateInBackground(SendMessageW(g.updBg, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetUpdateAutoCheck(SendMessageW(g.updAuto, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetUpdatePrereleases(SendMessageW(g.updPre, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetShowToolbar(SendMessageW(g.toolbar, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetDebugKeys(SendMessageW(g.debug, BM_GETCHECK, 0, 0) == BST_CHECKED);
}

int yNext(int &y) {
    int cur = y;
    y += kRow + kGap;
    return cur;
}

// Path to TTimeTSF.dll next to this exe (MSI, local build, or MSIX install folder).
bool TipDllPath(wchar_t *out, size_t cch) {
    if (!out || cch < 8) return false;
    if (!GetModuleFileNameW(nullptr, out, static_cast<DWORD>(cch))) return false;
    wchar_t *slash = wcsrchr(out, L'\\');
    if (!slash) return false;
    wcscpy_s(slash + 1, cch - static_cast<size_t>(slash + 1 - out), L"TTimeTSF.dll");
    return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

// Current-user only: enable/disable this tip in the input list (not other Tibetan IMEs).
void RunUserTipRundll(HWND hwnd, const wchar_t *dll, bool enable) {
    wchar_t args[MAX_PATH + 40] = {};
    swprintf_s(args, L"\"%s\",%s", dll, enable ? L"EnableLanguageForUser" : L"DisableLanguageForUser");
    ShellExecuteW(hwnd, L"open", L"rundll32.exe", args, nullptr, SW_HIDE);
}

// Elevated regsvr32 — needed because TSF writes HKLM (MSIX install alone is not enough).
// Then enables (or, on unregister, first disables) T-Time for this user only.
void RunRegsvrElevated(HWND hwnd, bool unregister) {
    wchar_t dll[MAX_PATH] = {};
    if (!TipDllPath(dll, MAX_PATH)) {
        if (g.tipStatus) {
            SetWindowTextW(g.tipStatus, L"TTimeTSF.dll not found next to this app.");
        }
        return;
    }

    if (unregister) {
        // Drop the tip from this user's list while the DLL is still loadable.
        RunUserTipRundll(hwnd, dll, false);
    }

    wchar_t args[MAX_PATH + 16] = {};
    if (unregister) {
        swprintf_s(args, L"/s /u \"%s\"", dll);
    } else {
        swprintf_s(args, L"/s \"%s\"", dll);
    }
    // "runas" triggers UAC; regsvr32 then calls DllRegisterServer / DllUnregisterServer.
    SHELLEXECUTEINFOW sei = {sizeof(sei)};
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = L"regsvr32.exe";
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        if (g.tipStatus) {
            SetWindowTextW(g.tipStatus, L"Registration cancelled or failed (need admin).");
        }
        return;
    }
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 15000);
        CloseHandle(sei.hProcess);
    }

    if (!unregister) {
        // HKCU enable as this user (not elevated SYSTEM): T-Time tip only.
        RunUserTipRundll(hwnd, dll, true);
    }

    if (g.tipStatus) {
        SetWindowTextW(g.tipStatus,
                       unregister ? L"Unregistered. T-Time removed from your input list."
                                  : L"Registered. T-Time is on your input list (this tip only). "
                                    L"Choose it with Win+Space.");
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        if (id == IDC_OK || id == IDOK) {
            SaveFromUi();
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == IDCANCEL) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == IDC_UPD_CHECK) {
            SetWindowTextW(g.updStatus,
                           L"Automatic updates are not available on Windows yet.");
            return 0;
        }
        if (id == IDC_SHOW_LOG) {
            std::wstring dir = ttime_settings::DebugLogDir();
            if (!dir.empty()) {
                ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            return 0;
        }
        if (id == IDC_REG_TIP) {
            RunRegsvrElevated(hwnd, false);
            return 0;
        }
        if (id == IDC_UNREG_TIP) {
            RunRegsvrElevated(hwnd, true);
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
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

    const wchar_t *cls = L"TTimeAppWnd";
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = cls;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_TTIME));
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassW(&wc);

    int contentH = 0;
    // Rough height: headings + rows + notes + buttons.
    contentH = kPad * 2 + (kRow + kGap) * 25 + 80;

    HWND hwnd =
        CreateWindowExW(0, cls, L"T-Time", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                        CW_USEDEFAULT, CW_USEDEFAULT, kWinW, contentH, nullptr, nullptr, instance,
                        nullptr);
    if (!hwnd) return;

    HINSTANCE inst = instance;
    int y = kPad;
    const int xLabel = kPad;
    const int xCtrl = kPad + kLabelW;

    AddStatic(hwnd, inst, L"Typing", xLabel, yNext(y), 200, kRow);
    AddStatic(hwnd, inst, L"Output form:", xLabel, y, kLabelW, kRow);
    g.output = AddCombo(hwnd, inst, xCtrl, y, kCtrlW, kRow, IDC_OUTPUT);
    yNext(y);
    SendMessageW(g.output, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"Normalised (recommended)"));
    SendMessageW(g.output, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"Precomposed compatibility characters"));

    AddStatic(hwnd, inst, L"T-Time starts in:", xLabel, y, kLabelW, kRow);
    g.start = AddCombo(hwnd, inst, xCtrl, y, kCtrlW, kRow, IDC_START);
    yNext(y);
    SendMessageW(g.start, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Tibetan"));
    SendMessageW(g.start, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Latin"));

    AddStatic(hwnd, inst, L"Latin keyboard:", xLabel, y, kLabelW, kRow);
    g.layout = AddCombo(hwnd, inst, xCtrl, y, kCtrlW, kRow, IDC_LAYOUT);
    yNext(y);
    SendMessageW(g.layout, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"Auto (first Latin layout in language list)"));
    g.layouts = ttime_settings::EnumerateLatinLayouts();
    for (const auto &e : g.layouts) {
        std::wstring label = e.label + L" (" + e.klid + L")";
        SendMessageW(g.layout, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }

    AddStatic(hwnd, inst, L"Look of toolbar/panels:", xLabel, y, kLabelW, kRow);
    g.style = AddCombo(hwnd, inst, xCtrl, y, kCtrlW, kRow, IDC_STYLE);
    yNext(y);
    SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Bubblegum (pink)"));
    SendMessageW(g.style, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"Brutalist (black and white)"));
    AddStatic(hwnd, inst, L"(Style applies when panels use it; toolbar is already available.)",
              xLabel, yNext(y), kWinW - 2 * kPad, kRow);

    g.sanskrit =
        AddButton(hwnd, inst, L"Suggest Sanskrit (IAST) words in Latin mode", xLabel, yNext(y),
                  kWinW - 2 * kPad, kRow, IDC_SANSKRIT, BS_AUTOCHECKBOX);
    g.accents = AddButton(hwnd, inst,
                          L"Hold a letter for accented variants in Latin mode", xLabel, yNext(y),
                          kWinW - 2 * kPad, kRow, IDC_ACCENTS, BS_AUTOCHECKBOX);

    y += kGap;
    AddStatic(hwnd, inst, L"Updates", xLabel, yNext(y), 200, kRow);
    g.updBg = AddButton(hwnd, inst, L"Install updates in the background", xLabel, yNext(y),
                        kWinW - 2 * kPad, kRow, IDC_UPD_BG, BS_AUTOCHECKBOX);
    g.updAuto = AddButton(hwnd, inst, L"Check for updates automatically", xLabel, yNext(y),
                          kWinW - 2 * kPad, kRow, IDC_UPD_AUTO, BS_AUTOCHECKBOX);
    g.updPre = AddButton(hwnd, inst, L"Include release candidates (pre-releases)", xLabel,
                         yNext(y), kWinW - 2 * kPad, kRow, IDC_UPD_PRE, BS_AUTOCHECKBOX);
    AddButton(hwnd, inst, L"Check Now", xLabel, y, 100, kRow, IDC_UPD_CHECK);
    g.updStatus = AddStatic(hwnd, inst, L"", xLabel + 110, y, kWinW - 2 * kPad - 110, kRow,
                            IDC_UPD_STATUS);
    yNext(y);
    AddStatic(hwnd, inst, L"(Updater prefs are stored; checking is not wired on Windows yet.)",
              xLabel, yNext(y), kWinW - 2 * kPad, kRow);

    y += kGap;
    AddStatic(hwnd, inst, L"Other", xLabel, yNext(y), 200, kRow);
    g.toolbar = AddButton(hwnd, inst, L"Show the floating toolbar", xLabel, yNext(y),
                          kWinW - 2 * kPad, kRow, IDC_TOOLBAR, BS_AUTOCHECKBOX);
    g.debug = AddButton(hwnd, inst, L"Record a key log (for troubleshooting)", xLabel, y, 280,
                        kRow, IDC_DEBUG, BS_AUTOCHECKBOX);
    AddButton(hwnd, inst, L"Show Log", xLabel + 290, y, 90, kRow, IDC_SHOW_LOG);
    yNext(y);

    y += kGap;
    AddStatic(hwnd, inst, L"Input method (admin once)", xLabel, yNext(y), 280, kRow);
    AddButton(hwnd, inst, L"Register input method…", xLabel, y, 180, kRow, IDC_REG_TIP);
    AddButton(hwnd, inst, L"Unregister…", xLabel + 190, y, 110, kRow, IDC_UNREG_TIP);
    yNext(y);
    g.tipStatus = AddStatic(hwnd, inst,
                            L"Needed after an MSIX install. The MSI registers automatically.",
                            xLabel, yNext(y), kWinW - 2 * kPad, kRow * 2, IDC_TIP_STATUS);

    std::wstring ver = L"T-Time ";
#ifndef TTIME_VERSION_STRING
#define TTIME_VERSION_STRING L"0.1.0"
#endif
    ver += TTIME_VERSION_STRING;
    ver += L". Close apps using T-Time after changing typing prefs, or switch away and back.";
    AddStatic(hwnd, inst, ver.c_str(), xLabel, yNext(y), kWinW - 2 * kPad, kRow * 2, IDC_VERSION);

    y += kGap;
    AddButton(hwnd, inst, L"OK", kWinW - kPad - 90, y, 80, kRow + 4, IDC_OK);

    LoadIntoUi();
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}
