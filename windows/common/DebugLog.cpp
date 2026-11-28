#include "DebugLog.h"

#include "Settings.h"

#include <atomic>
#include <string>

namespace ttime_settings {

namespace {
// -1 not read yet, 0 off, 1 on.
std::atomic<int> g_enabled{-1};
}  // namespace

void RefreshDebugLog() { g_enabled = DebugKeys() ? 1 : 0; }

std::wstring DebugLogDir() {
    wchar_t base[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    std::wstring dir = std::wstring(base) + L"\\T-Time";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring DebugLogPath() {
    std::wstring dir = DebugLogDir();
    if (dir.empty()) return {};
    return dir + L"\\keys.log";
}

void DebugLogA(const char *line) {
    if (!line) return;
    if (g_enabled.load() < 0) RefreshDebugLog();
    if (g_enabled.load() == 0) return;
    std::wstring path = DebugLogPath();
    if (path.empty()) return;
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    char prefix[64] = {};
    wsprintfA(prefix, "%04u-%02u-%02u %02u:%02u:%02u ", st.wYear, st.wMonth, st.wDay, st.wHour,
              st.wMinute, st.wSecond);
    std::string row = prefix;
    row += line;
    row += "\r\n";
    DWORD written = 0;
    WriteFile(h, row.data(), static_cast<DWORD>(row.size()), &written, nullptr);
    CloseHandle(h);
}

void DebugLog(const wchar_t *line) {
    if (!line) return;
    int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return;
    std::string u(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line, -1, u.data(), n, nullptr, nullptr);
    DebugLogA(u.c_str());
}

}  // namespace ttime_settings
