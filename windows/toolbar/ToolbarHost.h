#pragma once

#include <windows.h>

// Out-of-process floating toolbar owned by TTime.exe --toolbar.
// Layered, topmost, non-activating; drag via HTCAPTION; clicks PostMessage
// actions back to the owning TIP callback HWND.
namespace ttime_toolbar {

// Runs the toolbar message loop until idle exit. Returns process exit code.
int RunToolbarHost(HINSTANCE instance);

}  // namespace ttime_toolbar
