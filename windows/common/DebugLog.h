#pragma once

#include <windows.h>

#include <string>

namespace ttime_settings {

// %LOCALAPPDATA%\T-Time\keys.log when DebugKeys is on. Lines record events and timing,
// never typed characters. Whether logging is on is read by RefreshDebugLog (on focus and
// when prefs reload), not on every line, since the text service logs on every key.
void RefreshDebugLog();
void DebugLog(const wchar_t *line);
void DebugLogA(const char *line);

// Directory containing the log (created if needed). Empty on failure.
std::wstring DebugLogDir();
std::wstring DebugLogPath();

}  // namespace ttime_settings
