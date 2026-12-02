#include "ConvertHost.h"

#include "ConvertLogic.h"
#include "I18n.h"
#include "Settings.h"
#include "ttime.h"

#include <commctrl.h>

#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <cstring>
#include <string>

#pragma comment(lib, "comctl32.lib")

namespace ttime_converter {
namespace {

constexpr wchar_t kClassName[] = L"TTimeConvertWindow";
constexpr int kIdInput = 1001;
constexpr int kIdOutput = 1002;
constexpr int kIdDirection = 1003;
constexpr int kIdConvert = 1004;
constexpr int kIdCopy = 1005;
constexpr int kIdUsed = 1006;

struct State {
    HWND hwnd = nullptr;
    HWND input = nullptr;
    HWND output = nullptr;
    HWND direction = nullptr;
    HWND used = nullptr;
    HFONT uiFont = nullptr;
    HFONT tibetanFont = nullptr;
};

State g;

std::wstring GetWindowTextStr(HWND hwnd) {
    const int n = GetWindowTextLengthW(hwnd);
    if (n <= 0) return {};
    std::wstring s(static_cast<size_t>(n), L'\0');
    GetWindowTextW(hwnd, s.data(), n + 1);
    return s;
}

void SetUsedLabel(ttime_convert_logic::Direction used) {
    std::wstring usedText;
    const wchar_t *label = L"";
    switch (used) {
    case ttime_convert_logic::Direction::ToTibetan:
        usedText = ttime_i18n::Trf(
            "converter.used", {{"direction", ttime_i18n::Tr("converter.direction.to_tibetan")}});
        label = usedText.c_str();
        break;
    case ttime_convert_logic::Direction::ToWylie:
        usedText = ttime_i18n::Trf("converter.used",
                                   {{"direction", ttime_i18n::Tr("converter.direction.to_wylie")}});
        label = usedText.c_str();
        break;
    default:
        label = L"";
        break;
    }
    SetWindowTextW(g.used, label);
}

void DoConvert() {
    const std::wstring in = GetWindowTextStr(g.input);
    int dirIndex = static_cast<int>(SendMessageW(g.direction, CB_GETCURSEL, 0, 0));
    if (dirIndex < 0) dirIndex = 0;
    auto dir = static_cast<ttime_convert_logic::Direction>(dirIndex);
    const bool pre = ttime_settings::OutputPrecomposed();
    auto result = ttime_convert_logic::Convert(in, dir, pre);
    SetWindowTextW(g.output, result.text.c_str());
    if (in.empty()) {
        SetWindowTextW(g.used, L"");
    } else {
        SetUsedLabel(result.used);
    }
    // Larger font when the result is Tibetan.
    const bool tib = ttime_convert_logic::ContainsTibetan(result.text);
    SendMessageW(g.output, WM_SETFONT, reinterpret_cast<WPARAM>(tib ? g.tibetanFont : g.uiFont),
                 TRUE);
}

bool IsOurSeedPath(const std::wstring &path) {
    // Only delete files the TIP created: %TEMP%\ttcXXXX.tmp from GetTempFileNameW.
    wchar_t tempDir[MAX_PATH] = {};
    if (!GetTempPathW(MAX_PATH, tempDir)) return false;
    if (_wcsnicmp(path.c_str(), tempDir, wcslen(tempDir)) != 0) return false;
    const wchar_t *name = wcsrchr(path.c_str(), L'\\');
    name = name ? name + 1 : path.c_str();
    return _wcsnicmp(name, L"ttc", 3) == 0;
}

std::wstring ReadSeedFile(const std::wstring &path) {
    if (path.empty()) return {};
    const bool ours = IsOurSeedPath(path);
    auto cleanup = [&]() {
        if (ours) DeleteFileW(path.c_str());
    };

    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        cleanup();
        return {};
    }
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(f, &size) || size.QuadPart <= 0 || size.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(f);
        cleanup();
        return {};
    }
    std::string utf8(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    ReadFile(f, utf8.data(), static_cast<DWORD>(utf8.size()), &read, nullptr);
    CloseHandle(f);
    utf8.resize(read);
    cleanup();

    if (utf8.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), n);
    return out;
}

void Layout(HWND hwnd) {
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    const int pad = 12;
    const int rowH = 28;
    const int w = rc.right - rc.left - pad * 2;
    int y = pad;

    MoveWindow(g.direction, pad, y, 220, rowH * 6, TRUE);
    MoveWindow(GetDlgItem(hwnd, kIdConvert), pad + 230, y, 100, rowH, TRUE);
    MoveWindow(GetDlgItem(hwnd, kIdCopy), pad + 340, y, 120, rowH, TRUE);
    y += rowH + 8;
    MoveWindow(g.used, pad, y, w, 20, TRUE);
    y += 24;
    const int boxH = (rc.bottom - y - pad * 2) / 2;
    MoveWindow(g.input, pad, y, w, boxH, TRUE);
    y += boxH + pad;
    MoveWindow(g.output, pad, y, w, boxH, TRUE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g.hwnd = hwnd;
        g.uiFont = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                               0, 0, L"Segoe UI");
        g.tibetanFont = CreateFontW(22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0,
                                    0, 0, 0, L"Microsoft Himalaya");

        g.direction = CreateWindowExW(
            0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, 0, 0, 0, 0,
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdDirection)),
            GetModuleHandleW(nullptr), nullptr);
        SendMessageW(g.direction, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(TT("converter.direction.auto")));
        SendMessageW(g.direction, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(TT("converter.direction.to_tibetan")));
        SendMessageW(g.direction, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(TT("converter.direction.to_wylie")));
        SendMessageW(g.direction, CB_SETCURSEL, 0, 0);

        CreateWindowExW(0, L"BUTTON", TT("converter.convert"),
                        WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 0, 0, 0, 0, hwnd,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdConvert)),
                        GetModuleHandleW(nullptr), nullptr);
        CreateWindowExW(0, L"BUTTON", TT("converter.copy"), WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdCopy)),
                        GetModuleHandleW(nullptr), nullptr);

        g.used = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hwnd,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdUsed)),
                                 GetModuleHandleW(nullptr), nullptr);

        g.input = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, 0,
            0, 0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdInput)),
            GetModuleHandleW(nullptr), nullptr);
        g.output = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY, 0, 0,
            0, 0, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdOutput)),
            GetModuleHandleW(nullptr), nullptr);

        for (HWND c : {g.direction, g.input, g.output, g.used, GetDlgItem(hwnd, kIdConvert),
                       GetDlgItem(hwnd, kIdCopy)}) {
            if (c) SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(g.uiFont), TRUE);
        }
        return 0;
    }
    case WM_SIZE:
        Layout(hwnd);
        return 0;
    case WM_COMMAND: {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == kIdConvert || (id == kIdDirection && code == CBN_SELCHANGE) ||
            (id == kIdInput && code == EN_CHANGE)) {
            DoConvert();
            return 0;
        }
        if (id == kIdCopy) {
            const std::wstring out = GetWindowTextStr(g.output);
            if (OpenClipboard(hwnd)) {
                EmptyClipboard();
                const size_t bytes = (out.size() + 1) * sizeof(wchar_t);
                HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
                if (h) {
                    void *p = GlobalLock(h);
                    if (p) {
                        memcpy(p, out.c_str(), bytes);
                        GlobalUnlock(h);
                        SetClipboardData(CF_UNICODETEXT, h);
                    }
                }
                CloseClipboard();
            }
            return 0;
        }
        break;
    }
    case WM_DESTROY:
        if (g.uiFont) DeleteObject(g.uiFont);
        if (g.tibetanFont) DeleteObject(g.tibetanFont);
        g = {};
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}  // namespace

int RunConvertWindow(HINSTANCE instance, const std::wstring &seedPath) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kClassName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, kClassName, TT("converter.window_title"),
                                WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 560,
                                420, nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;

    const std::wstring seed = ReadSeedFile(seedPath);
    if (!seed.empty() && g.input) {
        SetWindowTextW(g.input, seed.c_str());
        DoConvert();
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}

int RunConvertCli(int direction) {
    // Binary stdin/stdout: no CRT newline translation, no Ctrl+Z truncation. Input is
    // UTF-8.
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    std::string utf8;
    char buf[4096];
    size_t got;
    while ((got = fread(buf, 1, sizeof(buf), stdin)) > 0) utf8.append(buf, got);

    int used = 0;
    char *out =
        ttime_convert_directed(utf8.c_str(), ttime_settings::OutputPrecomposed(), direction, &used);
    if (!out) return 1;
    fputs(out, stdout);
    ttime_string_free(out);
    return 0;
}

}  // namespace ttime_converter
