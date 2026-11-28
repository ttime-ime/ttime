#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace ttime_settings {

struct LatinLayoutInfo {
    std::wstring klid;   // e.g. "00010409"
    std::wstring tip;    // e.g. "0809:00010409"
    std::wstring label;  // display name when known, else the KLID
};

// Latin (non-Tibetan, non-TIP) keyboards from the user's language list, in order.
std::vector<LatinLayoutInfo> EnumerateLatinLayouts();

// Resolve the HKL used for EWTS: explicit LatinLayout KLID, else first from the list,
// else the thread's current layout.
HKL ResolveLatinHkl();

}  // namespace ttime_settings
