#pragma once

#include <windows.h>
#include <guiddef.h>

// T-Time Text Service CLSID (stable; do not change once published).
// {AA6D6BE6-8DCF-474A-B89C-8FBE2256B2E2}
EXTERN_C const GUID CLSID_TTimeTextService;

// Language profile under en-US (EWTS is typed on a Latin keyboard).
// {BCA9FF4E-C7B1-4FF5-85CA-002F2DE7F67F}
EXTERN_C const GUID GUID_TTimeProfile;

EXTERN_C const GUID GUID_TTimeDisplayAttribute;

// Preserved Alt keys so direct schemes can claim Option before the app menu.
EXTERN_C const GUID GUID_TTimePreservedAlt;
EXTERN_C const GUID GUID_TTimePreservedLAlt;
EXTERN_C const GUID GUID_TTimePreservedRAlt;
