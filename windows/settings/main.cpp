#include "ConvertHost.h"
#include "DictionaryHost.h"
#include "Settings.h"
#include "SettingsWindow.h"
#include "ToolbarHost.h"
#include "Updater.h"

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
             L"  TTime.exe --toolbar    floating IME toolbar host (started by the TIP)\n"
             L"  TTime.exe --dictionary dictionary panel host (WebView2; started by the TIP)\n"
             L"  TTime.exe --convert [--seed PATH]\n"
             L"                         converter window (Auto / Wylie ↔ Tibetan)\n"
             L"  TTime.exe --convert [--to-tibetan|--to-wylie] < input > output\n"
             L"                         convert stdin to stdout (default: Auto)\n"
             L"  TTime.exe --get NAME   print a setting\n"
             L"  TTime.exe --set NAME=VALUE\n"
             L"  TTime.exe --list       list setting names\n"
             L"  TTime.exe --update [--now] [--prereleases]\n"
             L"                         check for and install an update (log: "
             L"%%ProgramData%%\\T-Time\\Updates)\n"
             L"\n"
             L"Bool values: 0/1, true/false, on/off.\n"
             L"StartMode: 0/none, 1/tibetan, 2/latin.\n"
             L"LatinLayout: auto or an 8-digit KLID (e.g. 00010409).\n"
             L"Style: bubblegum, brutal, greentea, vessel or killme.\n");
}

int RunCli(int argc, wchar_t **argv) {
    if (argc < 2) return -1;  // open GUI

    // Warm floating toolbar host (out of process). Instant show/hide via PostMessage.
    if (_wcsicmp(argv[1], L"--toolbar") == 0) {
        return ttime_toolbar::RunToolbarHost(GetModuleHandleW(nullptr));
    }
    // Dictionary panel host (out of process WebView2).
    if (_wcsicmp(argv[1], L"--dictionary") == 0) {
        return ttime_dictionary::RunDictionaryHost(GetModuleHandleW(nullptr));
    }

    // Converter: window unless stdin is redirected (or an explicit direction flag).
    if (_wcsicmp(argv[1], L"--convert") == 0) {
        int direction = 0;  // Auto
        std::wstring seed;
        bool forceCli = false;
        for (int i = 2; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"--to-tibetan") == 0) {
                direction = 1;
                forceCli = true;
            } else if (_wcsicmp(argv[i], L"--to-wylie") == 0) {
                direction = 2;
                forceCli = true;
            } else if (_wcsicmp(argv[i], L"--seed") == 0 && i + 1 < argc) {
                seed = argv[++i];
            }
        }
        HANDLE hin = GetStdHandle(STD_INPUT_HANDLE);
        const DWORD fileType =
            (hin && hin != INVALID_HANDLE_VALUE) ? GetFileType(hin) : FILE_TYPE_UNKNOWN;
        const bool stdinRedirected = fileType == FILE_TYPE_PIPE || fileType == FILE_TYPE_DISK;
        if (forceCli || stdinRedirected) {
            EnsureConsole();
            return ttime_converter::RunConvertCli(direction);
        }
        return ttime_converter::RunConvertWindow(GetModuleHandleW(nullptr), seed);
    }

    // The updater (Updater.h): run by the scheduled task, Settings and the MSI. Silent:
    // it logs instead of printing.
    if (_wcsicmp(argv[1], L"--update") == 0) {
        bool now = false, pre = false;
        for (int i = 2; i < argc; i++) {
            if (_wcsicmp(argv[i], L"--now") == 0) now = true;
            if (_wcsicmp(argv[i], L"--prereleases") == 0) pre = true;
        }
        return ttime_updater::RunUpdate(now, pre);
    }
    if (argc == 2 && _wcsicmp(argv[1], L"--register-update-task") == 0) {
        return ttime_updater::RegisterTask();
    }
    if (argc == 2 && _wcsicmp(argv[1], L"--unregister-update-task") == 0) {
        return ttime_updater::UnregisterTask();
    }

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
    // Before any window: sharp pixels on 125%/150%/200% displays (no bitmap upscale blur).
    using SetDpiAwarenessFn = BOOL(WINAPI *)(HANDLE);
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        auto fn = reinterpret_cast<SetDpiAwarenessFn>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn) fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)));  // PER_MONITOR_AWARE_V2
    }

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
