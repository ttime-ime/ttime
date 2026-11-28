#include "Settings.h"
#include "SettingsWindow.h"

#include <shellapi.h>

#include <cstdio>
#include <string>

// T-Time companion app: Start Menu / Store-facing GUI. The TIP DLL is separate;
// this program edits shared prefs under HKCU\Software\T-Time and is the
// executable you can later wrap in an MSIX for Store sideload testing.

namespace {

void EnsureConsole() {
    // Prefer the caller's console (PowerShell / cmd) so --get/--set print inline.
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        if (GetConsoleWindow()) return;
        if (!AllocConsole()) return;
    }
    FILE *fp = nullptr;
    freopen_s(&fp, "CONOUT$", "w", stdout);
    freopen_s(&fp, "CONOUT$", "w", stderr);
    freopen_s(&fp, "CONIN$", "r", stdin);
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
}

void PrintUsage() {
    EnsureConsole();
    fwprintf(stderr,
             L"T-Time — preferences (HKCU\\Software\\T-Time)\n"
             L"\n"
             L"  TTime.exe              open the settings window\n"
             L"  TTime.exe --get NAME   print a setting\n"
             L"  TTime.exe --set NAME=VALUE\n"
             L"  TTime.exe --list       list setting names\n"
             L"\n"
             L"Bool values: 0/1, true/false, on/off.\n"
             L"StartMode: 0/none, 1/tibetan, 2/latin.\n"
             L"LatinLayout: auto or an 8-digit KLID (e.g. 00010409).\n"
             L"Style: bubblegum or brutal.\n");
}

int RunCli(int argc, wchar_t **argv) {
    if (argc < 2) return -1;  // open GUI

    if (_wcsicmp(argv[1], L"--help") == 0 || _wcsicmp(argv[1], L"-h") == 0) {
        PrintUsage();
        return 0;
    }
    if (_wcsicmp(argv[1], L"--list") == 0) {
        EnsureConsole();
        for (const auto *s : ttime_settings::AllSettings()) {
            wprintf(L"%s\n", s->name);
        }
        return 0;
    }
    if (argc == 3 && _wcsicmp(argv[1], L"--get") == 0) {
        EnsureConsole();
        std::wstring value;
        if (!ttime_settings::GetSettingText(argv[2], &value)) {
            fwprintf(stderr, L"unknown setting: %s\n", argv[2]);
            return 1;
        }
        wprintf(L"%s\n", value.c_str());
        return 0;
    }
    if (argc == 3 && _wcsicmp(argv[1], L"--set") == 0) {
        EnsureConsole();
        wchar_t *eq = wcschr(argv[2], L'=');
        if (!eq || eq == argv[2]) {
            fwprintf(stderr, L"expected NAME=VALUE\n");
            return 1;
        }
        *eq = 0;
        const wchar_t *name = argv[2];
        const wchar_t *value = eq + 1;
        if (!ttime_settings::SetSettingText(name, value)) {
            fwprintf(stderr, L"could not set %s (unknown name or bad value)\n", name);
            return 1;
        }
        return 0;
    }
    PrintUsage();
    return 1;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int cli = -1;
    if (argv) {
        cli = RunCli(argc, argv);
        LocalFree(argv);
    }
    if (cli >= 0) return cli;

    ShowSettingsWindow(instance);
    return 0;
}
