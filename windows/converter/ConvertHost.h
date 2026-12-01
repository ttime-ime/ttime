#pragma once

#include <windows.h>

#include <string>

namespace ttime_converter {

// Interactive converter window (macOS T-Time Tools counterpart).
// Optional seedPath: UTF-8 file to load into the input box (deleted after read).
int RunConvertWindow(HINSTANCE instance, const std::wstring &seedPath);

// Stdin → stdout convert. direction: 0=auto, 1=to-tibetan, 2=to-wylie.
int RunConvertCli(int direction);

}  // namespace ttime_converter
