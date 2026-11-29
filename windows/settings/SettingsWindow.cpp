#include "SettingsWindow.h"

#include "DebugLog.h"
#include "LatinLayouts.h"
#include "Settings.h"
#include "Updater.h"
#include "resource.h"
#include "ttime_version.h"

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
    IDC_TOOLBAR,
    IDC_DICT_WEBSITE,
    IDC_DEBUG,
    IDC_SHOW_LOG,
    IDC_REG_TIP,
    IDC_UNREG_TIP,
    IDC_TIP_STATUS,
    IDC_VERSION,
    IDC_OK,
    IDC_UPD_BACKGROUND,
    IDC_UPD_PRE,
    IDC_UPD_CHECK,
    IDC_UPD_RESULT,
};

// Posted by the Check Now thread: wParam is a CheckResult, lParam a new std::wstring
// (the tag) that the window frees.
constexpr UINT kMsgChecked = WM_APP + 1;

struct State {
    HWND output = nullptr;
    HWND start = nullptr;
    HWND layout = nullptr;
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
    return CreateWindowExW(
        0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x,
        y, w, h * 8, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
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
                 ttime_settings::Style() == ttime_settings::kStyleBrutal
                     ? 1
                     : (ttime_settings::Style() == ttime_settings::kStyleGreenTea
                            ? 2
                            : (ttime_settings::Style() == ttime_settings::kStyleVessel ? 3 : 0)),
                 0);
    SendMessageW(g.sanskrit, BM_SETCHECK,
                 ttime_settings::SanskritSuggestions() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.accents, BM_SETCHECK,
                 ttime_settings::AccentPalette() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.toolbar, BM_SETCHECK,
                 ttime_settings::ShowToolbar() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.debug, BM_SETCHECK, ttime_settings::DebugKeys() ? BST_CHECKED : BST_UNCHECKED,
                 0);
    SendMessageW(g.dictWebsite, BM_SETCHECK,
                 ttime_settings::DictionaryWebsite() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.updBackground, BM_SETCHECK,
                 ttime_settings::UpdateInBackground() ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(g.updPre, BM_SETCHECK,
                 ttime_settings::UpdatePrereleases() ? BST_CHECKED : BST_UNCHECKED, 0);
}

bool Checked(HWND box) { return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED; }

// Check Now: asks GitHub off the UI thread, then answers in kMsgChecked.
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
    SetWindowTextW(g.updResult, L"Checking…");
    auto *job = new CheckJob{hwnd, Checked(g.updPre)};
    HANDLE t = CreateThread(nullptr, 0, CheckThread, job, 0, nullptr);
    if (t) {
        CloseHandle(t);
    } else {
        delete job;
        EnableWindow(g.updCheck, TRUE);
        SetWindowTextW(g.updResult, L"Could not start the check.");
    }
}

// Installs through an elevated TTime.exe --update --now (one UAC prompt), which
// downloads, checks the digest and signature, and shows the installer's progress.
void InstallNow(HWND hwnd) {
    wchar_t exe[MAX_PATH] = {};
    if (!GetModuleFileNameW(nullptr, exe, MAX_PATH)) return;
    SHELLEXECUTEINFOW sei = {sizeof(sei)};
    sei.hwnd = hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.lpParameters = Checked(g.updPre) ? L"--update --now --prereleases" : L"--update --now";
    sei.nShow = SW_SHOWNORMAL;
    SetWindowTextW(g.updResult, ShellExecuteExW(&sei) ? L"Installing the update…"
                                                      : L"The update was not started.");
}

void OnChecked(HWND hwnd, WPARAM wParam, LPARAM lParam) {
    std::wstring *tag = reinterpret_cast<std::wstring *>(lParam);
    EnableWindow(g.updCheck, TRUE);
    switch (static_cast<ttime_updater::CheckResult>(wParam)) {
    case ttime_updater::CheckResult::UpToDate:
        SetWindowTextW(g.updResult, L"T-Time is up to date.");
        break;
    case ttime_updater::CheckResult::Failed:
        SetWindowTextW(g.updResult, L"Could not reach the update server.");
        break;
    case ttime_updater::CheckResult::Available: {
        std::wstring text = L"Version " + *tag + L" is available.";
        SetWindowTextW(g.updResult, text.c_str());
        std::wstring ask = L"Version " + *tag + L" is available (you have ";
        ask += TTIME_VERSION_W;
        ask +=
            L").\n\nInstall it now? Windows will ask for permission once. Typing is not "
            L"interrupted; applications pick up the new version the next time they start.";
        if (MessageBoxW(hwnd, ask.c_str(), L"T-Time update", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            InstallNow(hwnd);
        }
        break;
    }
    }
    delete tag;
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

    {
        const LRESULT sel = SendMessageW(g.style, CB_GETCURSEL, 0, 0);
        ttime_settings::SetStyle(sel == 1   ? ttime_settings::kStyleBrutal
                                 : sel == 2 ? ttime_settings::kStyleGreenTea
                                 : sel == 3 ? ttime_settings::kStyleVessel
                                            : ttime_settings::kStyleBubblegum);
    }
    ttime_settings::SetSanskritSuggestions(SendMessageW(g.sanskrit, BM_GETCHECK, 0, 0) ==
                                           BST_CHECKED);
    ttime_settings::SetAccentPalette(SendMessageW(g.accents, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetShowToolbar(SendMessageW(g.toolbar, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetDebugKeys(SendMessageW(g.debug, BM_GETCHECK, 0, 0) == BST_CHECKED);
    ttime_settings::SetDictionaryWebsite(Checked(g.dictWebsite));
    ttime_settings::SetUpdateInBackground(Checked(g.updBackground));
    ttime_settings::SetUpdatePrereleases(Checked(g.updPre));
}

int yNext(int &y) {
    int cur = y;
    y += kRow + kGap;
    return cur;
}

// True on an ARM64 PC, whatever this process's own architecture.
bool IsArm64Machine() {
    using IsWow64Process2Fn = BOOL(WINAPI *)(HANDLE, USHORT *, USHORT *);
    auto fn = reinterpret_cast<IsWow64Process2Fn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2"));
    USHORT process = IMAGE_FILE_MACHINE_UNKNOWN, native = IMAGE_FILE_MACHINE_UNKNOWN;
    return fn && fn(GetCurrentProcess(), &process, &native) && native == IMAGE_FILE_MACHINE_ARM64;
}

// `name` next to this exe (MSI, local build, or MSIX install folder).
bool PathNextToApp(const wchar_t *name, wchar_t *out, size_t cch) {
    if (!out || cch < 8) return false;
    if (!GetModuleFileNameW(nullptr, out, static_cast<DWORD>(cch))) return false;
    wchar_t *slash = wcsrchr(out, L'\\');
    if (!slash) return false;
    wcscpy_s(slash + 1, cch - static_cast<size_t>(slash + 1 - out), name);
    return GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES;
}

// The 64-bit text service for this PC: TTimeTSF.dll, or on ARM64 TTimeTSFArm64.dll
// (whose registration points 64-bit apps at the TTimeTSF64X.dll forwarder).
bool TipDllPath(wchar_t *out, size_t cch) {
    return PathNextToApp(IsArm64Machine() ? L"TTimeTSFArm64.dll" : L"TTimeTSF.dll", out, cch);
}

// Current-user only: enable/disable this tip in the input list (not other Tibetan IMEs).
void RunUserTipRundll(HWND hwnd, const wchar_t *dll, bool enable) {
    wchar_t args[MAX_PATH + 40] = {};
    swprintf_s(args, L"\"%s\",%s", dll,
               enable ? L"EnableLanguageForUser" : L"DisableLanguageForUser");
    ShellExecuteW(hwnd, L"open", L"rundll32.exe", args, nullptr, SW_HIDE);
}

// Elevated regsvr32 — needed because TSF writes HKLM (MSIX install alone is not enough).
// Then enables (or, on unregister, first disables) T-Time for this user only.
void RunRegsvrElevated(HWND hwnd, bool unregister) {
    wchar_t dll[MAX_PATH] = {};
    if (!TipDllPath(dll, MAX_PATH)) {
        if (g.tipStatus) {
            SetWindowTextW(g.tipStatus, L"The T-Time text service DLL is not next to this app.");
        }
        return;
    }

    if (unregister) {
        // Drop the tip from this user's list while the DLL is still loadable.
        RunUserTipRundll(hwnd, dll, false);
    }

    // The 64-bit DLL with System32's regsvr32 and, when present, the 32-bit one (for
    // 32-bit apps) with SysWOW64's, in one elevated cmd so there is one UAC prompt.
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
    // "runas" triggers UAC; regsvr32 then calls DllRegisterServer / DllUnregisterServer.
    SHELLEXECUTEINFOW sei = {sizeof(sei)};
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = hwnd;
    sei.lpVerb = L"runas";
    sei.lpFile = cmd;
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
        // Update choices apply at once: the scheduled task reads them, not this window.
        if (id == IDC_UPD_BACKGROUND && HIWORD(wParam) == BN_CLICKED) {
            ttime_settings::SetUpdateInBackground(Checked(g.updBackground));
            return 0;
        }
        if (id == IDC_UPD_PRE && HIWORD(wParam) == BN_CLICKED) {
            ttime_settings::SetUpdatePrereleases(Checked(g.updPre));
            return 0;
        }
        if (id == IDC_UPD_CHECK) {
            StartCheck(hwnd);
            return 0;
        }
        return 0;
    }
    case kMsgChecked:
        OnChecked(hwnd, wParam, lParam);
        return 0;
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
    contentH = kPad * 2 + (kRow + kGap) * 30 + 80;

    HWND hwnd =
        CreateWindowExW(0, cls, L"T-Time", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT,
                        CW_USEDEFAULT, kWinW, contentH, nullptr, nullptr, instance, nullptr);
    if (!hwnd) return;

    HINSTANCE inst = instance;
    int y = kPad;
    const int xLabel = kPad;
    const int xCtrl = kPad + kLabelW;

    AddStatic(hwnd, inst, L"Typing", xLabel, yNext(y), 200, kRow);
    AddStatic(hwnd, inst, L"Output form:", xLabel, y, kLabelW, kRow);
    g.output = AddCombo(hwnd, inst, xCtrl, y, kCtrlW, kRow, IDC_OUTPUT);
    yNext(y);
    SendMessageW(g.output, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Normalised (recommended)"));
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
    SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"GreenTea (white and green)"));
    SendMessageW(g.style, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Vessel (cream and red)"));
    yNext(y);

    g.sanskrit = AddButton(hwnd, inst, L"Suggest Sanskrit (IAST) words in Latin mode", xLabel,
                           yNext(y), kWinW - 2 * kPad, kRow, IDC_SANSKRIT, BS_AUTOCHECKBOX);
    g.accents = AddButton(hwnd, inst, L"Hold a letter for accented variants in Latin mode", xLabel,
                          yNext(y), kWinW - 2 * kPad, kRow, IDC_ACCENTS, BS_AUTOCHECKBOX);

    y += kGap;
    AddStatic(hwnd, inst, L"Dictionary", xLabel, yNext(y), 200, kRow);
    g.dictWebsite =
        AddButton(hwnd, inst, L"Show the dictionary website instead of T-Time\u2019s own pages",
                  xLabel, yNext(y), kWinW - 2 * kPad, kRow, IDC_DICT_WEBSITE, BS_AUTOCHECKBOX);
    AddStatic(hwnd, inst,
              L"Entries come from Christian Steinert\u2019s dictionary, read through its API "
              L"(dictionary.christian-steinert.de). The website option shows his website itself "
              L"and hides the personal lexicon.",
              xLabel, y, kWinW - 2 * kPad, kRow * 2);
    y += kRow * 2 + kGap;

    y += kGap;
    AddStatic(hwnd, inst, L"Updates", xLabel, yNext(y), 200, kRow);
    g.updBackground = AddButton(hwnd, inst, L"Install updates in the background", xLabel, yNext(y),
                                kWinW - 2 * kPad, kRow, IDC_UPD_BACKGROUND, BS_AUTOCHECKBOX);
    g.updPre = AddButton(hwnd, inst, L"Include release candidates (pre-releases)", xLabel, yNext(y),
                         kWinW - 2 * kPad, kRow, IDC_UPD_PRE, BS_AUTOCHECKBOX);
    g.updCheck = AddButton(hwnd, inst, L"Check Now", xLabel, y, 110, kRow, IDC_UPD_CHECK);
    g.updResult = AddStatic(hwnd, inst, L"", xLabel + 120, y + 4, kWinW - 2 * kPad - 120, kRow,
                            IDC_UPD_RESULT);
    yNext(y);

    y += kGap;
    AddStatic(hwnd, inst, L"Other", xLabel, yNext(y), 200, kRow);
    g.toolbar = AddButton(hwnd, inst, L"Show the floating toolbar", xLabel, yNext(y),
                          kWinW - 2 * kPad, kRow, IDC_TOOLBAR, BS_AUTOCHECKBOX);
    g.debug = AddButton(hwnd, inst, L"Record a key log (for troubleshooting)", xLabel, y, 280, kRow,
                        IDC_DEBUG, BS_AUTOCHECKBOX);
    AddButton(hwnd, inst, L"Show Log", xLabel + 290, y, 90, kRow, IDC_SHOW_LOG);
    yNext(y);

    y += kGap;
    AddStatic(hwnd, inst, L"Input method (admin once)", xLabel, yNext(y), 280, kRow);
    AddButton(hwnd, inst, L"Register input method…", xLabel, y, 180, kRow, IDC_REG_TIP);
    AddButton(hwnd, inst, L"Unregister…", xLabel + 190, y, 110, kRow, IDC_UNREG_TIP);
    yNext(y);
    g.tipStatus =
        AddStatic(hwnd, inst, L"", xLabel, yNext(y), kWinW - 2 * kPad, kRow * 2, IDC_TIP_STATUS);

    y += kGap;
    AddStatic(hwnd, inst, L"About T-Time", xLabel, yNext(y), 200, kRow);
    std::wstring ver = L"Version ";
    ver += TTIME_VERSION_W;
    AddStatic(hwnd, inst, ver.c_str(), xLabel, yNext(y), kWinW - 2 * kPad, kRow, IDC_VERSION);
    AddStatic(hwnd, inst, L"Website: https://ttime-ime.github.io/site/", xLabel, yNext(y),
              kWinW - 2 * kPad, kRow);
    AddStatic(hwnd, inst, L"Source code: https://github.com/ttime-ime/ttime", xLabel, yNext(y),
              kWinW - 2 * kPad, kRow);
    AddStatic(hwnd, inst,
              L"To uninstall, use Settings > Apps > Installed apps > T-Time (or run "
              L"msiexec /x). Unregister the input method first if you used the MSIX.",
              xLabel, yNext(y), kWinW - 2 * kPad, kRow * 2);
    y += kRow;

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
