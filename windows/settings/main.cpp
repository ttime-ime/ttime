#include "Settings.h"
#include "SettingsWindow.h"

#include <shellapi.h>

#include <cstdio>
#include <string>

namespace {

void PrintUsage() {
    fwprintf(stderr,
             L"TTimeSettings — T-Time preferences (HKCU\\Software\\T-Time)\n"
             L"\n"
             L"  TTimeSettings.exe              open the settings window\n"
             L"  TTimeSettings.exe --get NAME   print a setting\n"
             L"  TTimeSettings.exe --set NAME=VALUE\n"
             L"  TTimeSettings.exe --list       list setting names\n"
             L"\n"
             L"Bool values: 0/1, true/false, on/off.\n"
             L"StartMode: 0/none, 1/tibetan, 2/latin.\n"
             L"LatinLayout: auto or an 8-digit KLID (e.g. 00010409).\n"
             L"Style: bubblegum or brutal.\n");
}

int RunCli(int argc, wchar_t **argv) {
    if (argc == 2 && (_wcsicmp(argv[1], L"--help") == 0 || _wcsicmp(argv[1], L"-h") == 0)) {
        PrintUsage();
        return 0;
    }
    if (argc == 2 && _wcsicmp(argv[1], L"--list") == 0) {
        for (const auto *s : ttime_settings::AllSettings()) {
            wprintf(L"%s\n", s->name);
        }
        return 0;
    }
    if (argc == 3 && _wcsicmp(argv[1], L"--get") == 0) {
        std::wstring value;
        if (!ttime_settings::GetSettingText(argv[2], &value)) {
            fwprintf(stderr, L"unknown setting: %s\n", argv[2]);
            return 1;
        }
        wprintf(L"%s\n", value.c_str());
        return 0;
    }
    if (argc == 3 && _wcsicmp(argv[1], L"--set") == 0) {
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
    if (argc > 1) {
        PrintUsage();
        return 1;
    }
    return -1;  // open GUI
}

}  // namespace

int wmain(int argc, wchar_t **argv) {
    int cli = RunCli(argc, argv);
    if (cli >= 0) return cli;
    ShowSettingsWindow(GetModuleHandleW(nullptr));
    return 0;
}
