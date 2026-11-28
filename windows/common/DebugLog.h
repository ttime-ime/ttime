#pragma once

#include <windows.h>

#include <string>

namespace ttime_settings {

// %LOCALAPPDATA%\T-Time\keys.log when DebugKeys is on.
void DebugLog(const wchar_t *line);
void DebugLogA(const char *line);

// Directory containing the log (created if needed). Empty on failure.
std::wstring DebugLogDir();
std::wstring DebugLogPath();

}  // namespace ttime_settings
