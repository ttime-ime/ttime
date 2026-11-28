#include "Globals.h"

#include <msctf.h>
#include <objbase.h>
#include <string>

namespace {

// What T-Time is to TSF: a keyboard text service that provides display attributes
// (the underline), works in Store/immersive apps, and with the taskbar input indicator.
const GUID *const kCategories[] = {
    &GUID_TFCAT_TIP_KEYBOARD,
    &GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER,
    &GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    &GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
};

// input.dll InstallLayoutOrTip flags (not in a public header).
constexpr DWORD kIlotUninstall = 0x00000001;

using InstallLayoutOrTipFn = BOOL(WINAPI *)(LPCWSTR psz, DWORD dwFlags);

// "0x0451:{clsid}{profile}" — this tip only; never other Tibetan layouts.
bool BuildTipString(wchar_t *out, size_t cch) {
    wchar_t clsid[64] = {};
    wchar_t profile[64] = {};
    if (StringFromGUID2(CLSID_TTimeTextService, clsid, 64) == 0) return false;
    if (StringFromGUID2(GUID_TTimeProfile, profile, 64) == 0) return false;
    // LANGID 0x0451 = Tibetan (PRC), same as TTIME_LANGID.
    return swprintf_s(out, cch, L"0x%04X:%s%s", static_cast<unsigned>(TTIME_LANGID), clsid,
                      profile) > 0;
}

BOOL CallInstallLayoutOrTip(LPCWSTR tip, DWORD flags) {
    HMODULE input = LoadLibraryW(L"input.dll");
    if (!input) return FALSE;
    auto fn = reinterpret_cast<InstallLayoutOrTipFn>(GetProcAddress(input, "InstallLayoutOrTip"));
    BOOL ok = FALSE;
    if (fn) ok = fn(tip, flags);
    FreeLibrary(input);
    return ok;
}

HRESULT SetLanguageProfileEnabled(BOOL enable) {
    ITfInputProcessorProfiles *profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles, (void **)&profiles);
    if (FAILED(hr)) return hr;
    hr = profiles->EnableLanguageProfile(CLSID_TTimeTextService, TTIME_LANGID, GUID_TTimeProfile,
                                         enable);
    profiles->Release();
    return hr;
}

HRESULT GetModuleFileNameWString(std::wstring *out) {
    wchar_t path[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(g_hInst, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return E_FAIL;
    *out = path;
    return S_OK;
}

HRESULT RecurseDeleteKey(HKEY hKeyParent, const wchar_t *subKey) {
    HKEY hKey = nullptr;
    LONG err = RegOpenKeyExW(hKeyParent, subKey, 0, KEY_READ | KEY_WRITE, &hKey);
    if (err != ERROR_SUCCESS) return HRESULT_FROM_WIN32(err);

    wchar_t child[256];
    DWORD childLen = 256;
    while (RegEnumKeyExW(hKey, 0, child, &childLen, nullptr, nullptr, nullptr, nullptr) ==
           ERROR_SUCCESS) {
        RecurseDeleteKey(hKey, child);
        childLen = 256;
    }
    RegCloseKey(hKey);
    err = RegDeleteKeyW(hKeyParent, subKey);
    return HRESULT_FROM_WIN32(err);
}

HRESULT RegisterClsid(const wchar_t *clsidStr, const wchar_t *dllPath) {
    std::wstring key = L"CLSID\\";
    key += clsidStr;

    HKEY hKey = nullptr;
    LONG err = RegCreateKeyExW(HKEY_CLASSES_ROOT, key.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr,
                               &hKey, nullptr);
    if (err != ERROR_SUCCESS) return HRESULT_FROM_WIN32(err);

    RegSetValueExW(hKey, nullptr, 0, REG_SZ, (const BYTE *)TTIME_TEXT_SERVICE_DESC,
                   (DWORD)((wcslen(TTIME_TEXT_SERVICE_DESC) + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);

    std::wstring inproc = key + L"\\InProcServer32";
    err = RegCreateKeyExW(HKEY_CLASSES_ROOT, inproc.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr,
                          &hKey, nullptr);
    if (err != ERROR_SUCCESS) return HRESULT_FROM_WIN32(err);

    RegSetValueExW(hKey, nullptr, 0, REG_SZ, (const BYTE *)dllPath,
                   (DWORD)((dllPath ? wcslen(dllPath) : 0) + 1) * sizeof(wchar_t));
    const wchar_t *model = L"Apartment";
    RegSetValueExW(hKey, L"ThreadingModel", 0, REG_SZ, (const BYTE *)model,
                   (DWORD)((wcslen(model) + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return S_OK;
}

HRESULT UnregisterClsid(const wchar_t *clsidStr) {
    std::wstring key = L"CLSID\\";
    key += clsidStr;
    RecurseDeleteKey(HKEY_CLASSES_ROOT, key.c_str());
    return S_OK;
}

HRESULT GuidToString(REFGUID guid, wchar_t *buf, size_t cch) {
    if (StringFromGUID2(guid, buf, (int)cch) == 0) return E_FAIL;
    return S_OK;
}

// True on an ARM64 PC, whatever this process's own architecture.
bool IsArm64Machine() {
    using IsWow64Process2Fn = BOOL(WINAPI *)(HANDLE, USHORT *, USHORT *);
    auto fn = reinterpret_cast<IsWow64Process2Fn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2"));
    USHORT process = IMAGE_FILE_MACHINE_UNKNOWN, native = IMAGE_FILE_MACHINE_UNKNOWN;
    return fn && fn(GetCurrentProcess(), &process, &native) && native == IMAGE_FILE_MACHINE_ARM64;
}

// The DLL that COM should load for 64-bit applications. On an ARM64 PC, x64 apps (run
// under emulation) and native ARM64 apps share one 64-bit registration, so it names the
// ARM64X forwarder TTimeTSF64X.dll, which hands each kind of app the matching DLL
// (TTimeTSF.dll or TTimeTSFArm64.dll) from the same folder. Mozc registers its TIP the
// same way. Elsewhere, and for the 32-bit DLL, it is this DLL itself.
std::wstring ComServerPath(const std::wstring &dllPath) {
#if defined(_M_X64) || defined(_M_ARM64)
    if (IsArm64Machine()) {
        const size_t slash = dllPath.find_last_of(L'\\');
        if (slash != std::wstring::npos) {
            std::wstring forwarder = dllPath.substr(0, slash + 1) + L"TTimeTSF64X.dll";
            const DWORD attr = GetFileAttributesW(forwarder.c_str());
            if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
                return forwarder;
            }
        }
    }
#endif
    return dllPath;
}

}  // namespace

HRESULT RegisterServer() {
    wchar_t clsidStr[64] = {};
    HRESULT hr = GuidToString(CLSID_TTimeTextService, clsidStr, 64);
    if (FAILED(hr)) return hr;

    std::wstring dllPath;
    hr = GetModuleFileNameWString(&dllPath);
    if (FAILED(hr)) return hr;

    hr = RegisterClsid(clsidStr, ComServerPath(dllPath).c_str());
    if (FAILED(hr)) return hr;

    ITfInputProcessorProfiles *profiles = nullptr;
    hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                          IID_ITfInputProcessorProfiles, (void **)&profiles);
    if (FAILED(hr)) return hr;

    hr = profiles->Register(CLSID_TTimeTextService);
    if (SUCCEEDED(hr)) {
        // No icon file yet: Windows shows the name instead. Per-user enable is a
        // separate HKCU step (EnableTTimeForCurrentUser / rundll32), not done here —
        // MSI SelfReg may run as SYSTEM.
        hr = profiles->AddLanguageProfile(
            CLSID_TTimeTextService, TTIME_LANGID, GUID_TTimeProfile, TTIME_TEXT_SERVICE_DESC,
            static_cast<ULONG>(wcslen(TTIME_TEXT_SERVICE_DESC)), nullptr, 0, 0);
    }
    profiles->Release();
    if (FAILED(hr)) return hr;

    ITfCategoryMgr *catMgr = nullptr;
    hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                          (void **)&catMgr);
    if (FAILED(hr)) return hr;
    for (const GUID *cat : kCategories) {
        hr = catMgr->RegisterCategory(CLSID_TTimeTextService, *cat, CLSID_TTimeTextService);
        if (FAILED(hr)) break;
    }
    catMgr->Release();
    return hr;
}

HRESULT UnregisterServer() {
    ITfInputProcessorProfiles *profiles = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfiles, (void **)&profiles))) {
        profiles->Unregister(CLSID_TTimeTextService);
        profiles->Release();
    }

    ITfCategoryMgr *catMgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfCategoryMgr, (void **)&catMgr))) {
        for (const GUID *cat : kCategories) {
            catMgr->UnregisterCategory(CLSID_TTimeTextService, *cat, CLSID_TTimeTextService);
        }
        catMgr->Release();
    }

    wchar_t clsidStr[64] = {};
    if (SUCCEEDED(GuidToString(CLSID_TTimeTextService, clsidStr, 64))) {
        UnregisterClsid(clsidStr);
    }
    return S_OK;
}

HRESULT EnableTTimeForCurrentUser() {
    wchar_t tip[160] = {};
    if (!BuildTipString(tip, 160)) return E_FAIL;
    // InstallLayoutOrTip with this single tip ID — does not add Microsoft Tibetan IMEs.
    if (!CallInstallLayoutOrTip(tip, 0)) {
        // Still try EnableLanguageProfile; some hosts already have the tip listed.
    }
    HRESULT hr = SetLanguageProfileEnabled(TRUE);
    return SUCCEEDED(hr) ? S_OK : hr;
}

HRESULT DisableTTimeForCurrentUser() {
    wchar_t tip[160] = {};
    if (!BuildTipString(tip, 160)) return E_FAIL;
    CallInstallLayoutOrTip(tip, kIlotUninstall);
    HRESULT hr = SetLanguageProfileEnabled(FALSE);
    return SUCCEEDED(hr) ? S_OK : hr;
}
