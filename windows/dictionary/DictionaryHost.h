#pragma once

#include <windows.h>

// Out-of-process Dictionary panel owned by TTime.exe --dictionary.
// Embeds Christian Steinert's Tibetan-English dictionary (WebView2).
namespace ttime_dictionary {

// Runs the dictionary message loop until idle exit. Returns process exit code.
int RunDictionaryHost(HINSTANCE instance);

}  // namespace ttime_dictionary
