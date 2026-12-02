#include "Updater.h"

#include "I18n.h"
#include "Settings.h"
#include "UpdateLogic.h"
#include "ttime_version.h"

#include <windows.h>

#include <aclapi.h>
#include <bcrypt.h>
#include <msi.h>
#include <sddl.h>
#include <softpub.h>
#include <wintrust.h>
#include <winhttp.h>
#include <wtsapi32.h>

#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif

namespace ttime_updater {
namespace {

constexpr wchar_t kReleasesUrl[] =
    L"https://api.github.com/repos/ttime-ime/ttime/releases?per_page=30";
constexpr size_t kMaxListBytes = 8u << 20;   // the release list
constexpr size_t kMaxMsiBytes = 512u << 20;  // an installer

// ---- Strings ----

std::wstring Widen(const std::string &s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

std::string Narrow(const std::wstring &w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0,
                                nullptr, nullptr);
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr,
                        nullptr);
    return s;
}

// ---- Where things live ----

std::wstring ProgramData() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"ProgramData", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"C:\\ProgramData";
    return buf;
}

std::wstring BaseDir() { return ProgramData() + L"\\T-Time"; }
std::wstring WorkDir() { return BaseDir() + L"\\Updates"; }

// A directory only SYSTEM and administrators can change (users may read it). Refuses
// one that a user made first, or a link: the MSI downloaded there is installed as
// SYSTEM, so nobody else may be able to swap it after it is checked.
bool SecureDirectory(const std::wstring &path) {
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200a9;;;BU)", SDDL_REVISION_1, &sd,
            nullptr)) {
        return false;
    }
    SECURITY_ATTRIBUTES sa = {sizeof(sa), sd, FALSE};
    const bool made = CreateDirectoryW(path.c_str(), &sa) != 0;
    const DWORD err = made ? ERROR_SUCCESS : GetLastError();
    LocalFree(sd);
    if (!made && err != ERROR_ALREADY_EXISTS) return false;

    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY) ||
        (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return false;
    }
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR got = nullptr;
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner,
                              nullptr, nullptr, nullptr, &got) != ERROR_SUCCESS) {
        return false;
    }
    const bool trusted = owner && (IsWellKnownSid(owner, WinLocalSystemSid) ||
                                   IsWellKnownSid(owner, WinBuiltinAdministratorsSid));
    LocalFree(got);
    return trusted;
}

bool PrepareWorkDir() { return SecureDirectory(BaseDir()) && SecureDirectory(WorkDir()); }

// ---- Log ----

void Log(const std::wstring &message) {
    const std::wstring path = LogPath();
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetSystemTime(&t);
    wchar_t stamp[40];
    swprintf_s(stamp, L"%04u-%02u-%02u %02u:%02u:%02uZ ", t.wYear, t.wMonth, t.wDay, t.wHour,
               t.wMinute, t.wSecond);
    const std::string line = Narrow(stamp + message) + "\r\n";
    DWORD written = 0;
    WriteFile(f, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(f);
}

// ---- Who we are, and the signed-in user's choices ----

bool IsLocalSystem() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    BYTE buf[256];
    DWORD len = 0;
    bool system = false;
    if (GetTokenInformation(token, TokenUser, buf, sizeof(buf), &len)) {
        system = IsWellKnownSid(reinterpret_cast<TOKEN_USER *>(buf)->User.Sid, WinLocalSystemSid);
    }
    CloseHandle(token);
    return system;
}

// The string SID of the user at the console, or "" when nobody is signed in there.
std::wstring ConsoleUserSid() {
    const DWORD session = WTSGetActiveConsoleSessionId();
    if (session == 0xFFFFFFFF) return std::wstring();
    HANDLE token = nullptr;
    if (!WTSQueryUserToken(session, &token)) return std::wstring();
    BYTE buf[256];
    DWORD len = 0;
    std::wstring sid;
    if (GetTokenInformation(token, TokenUser, buf, sizeof(buf), &len)) {
        wchar_t *text = nullptr;
        if (ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buf)->User.Sid, &text)) {
            sid = text;
            LocalFree(text);
        }
    }
    CloseHandle(token);
    return sid;
}

// A setting from HKCU, or, when running as SYSTEM, from the console user's hive (as
// the macOS helper reads the console user's preferences).
bool UserBool(const wchar_t *name, bool def) {
    if (!IsLocalSystem()) return ttime_settings::GetBool(name, def);
    const std::wstring sid = ConsoleUserSid();
    if (sid.empty()) return def;
    const std::wstring key = sid + L"\\" + ttime_settings::kRoot;
    DWORD v = 0, size = sizeof(v);
    if (RegGetValueW(HKEY_USERS, key.c_str(), name, RRF_RT_REG_DWORD, nullptr, &v, &size) !=
        ERROR_SUCCESS) {
        return def;
    }
    return v != 0;
}

// ---- Machine ----

// "arm64" on an ARM64 PC, whatever this process's own architecture; else "x64".
std::string MachineArch() {
    using IsWow64Process2Fn = BOOL(WINAPI *)(HANDLE, USHORT *, USHORT *);
    auto fn = reinterpret_cast<IsWow64Process2Fn>(reinterpret_cast<void *>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2")));
    USHORT process = IMAGE_FILE_MACHINE_UNKNOWN, native = IMAGE_FILE_MACHINE_UNKNOWN;
    if (fn && fn(GetCurrentProcess(), &process, &native) && native == IMAGE_FILE_MACHINE_ARM64) {
        return "arm64";
    }
    return "x64";
}

std::wstring ExePath() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return (n == 0 || n >= MAX_PATH) ? std::wstring() : std::wstring(buf);
}

// ---- HTTPS ----

// GET `url` (https only) into `body`, or into the file `toFile` when it is not empty.
bool HttpGet(const std::wstring &url, std::string *body, const std::wstring &toFile, size_t limit,
             std::wstring *err) {
    URL_COMPONENTSW parts = {sizeof(parts)};
    wchar_t host[256] = {}, path[2048] = {};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
        *err = L"not an https URL";
        return false;
    }
    std::wstring agent = L"T-Time-Updater/";
    agent += TTIME_VERSION_W;
    HINTERNET session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!session) {
        *err = L"WinHttpOpen failed";
        return false;
    }
    WinHttpSetTimeouts(session, 30000, 30000, 30000, 120000);
    HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0);
    HINTERNET request = connect
                            ? WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                            : nullptr;
    bool ok = false;
    HANDLE file = INVALID_HANDLE_VALUE;
    if (!request) {
        *err = L"could not open the request";
    } else if (!WinHttpSendRequest(request, L"Accept: application/vnd.github+json\r\n",
                                   static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
               !WinHttpReceiveResponse(request, nullptr)) {
        *err = L"no response (error " + std::to_wstring(GetLastError()) + L")";
    } else {
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        if (status != 200) {
            *err = L"HTTP " + std::to_wstring(status);
        } else {
            if (!toFile.empty()) {
                file = CreateFileW(toFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
            }
            if (!toFile.empty() && file == INVALID_HANDLE_VALUE) {
                *err = L"could not create " + toFile;
            } else {
                size_t total = 0;
                ok = true;
                std::vector<char> chunk(64 * 1024);
                for (;;) {
                    DWORD read = 0;
                    if (!WinHttpReadData(request, chunk.data(), static_cast<DWORD>(chunk.size()),
                                         &read)) {
                        *err = L"download interrupted";
                        ok = false;
                        break;
                    }
                    if (read == 0) break;
                    total += read;
                    if (total > limit) {
                        *err = L"response too large";
                        ok = false;
                        break;
                    }
                    if (file != INVALID_HANDLE_VALUE) {
                        DWORD written = 0;
                        if (!WriteFile(file, chunk.data(), read, &written, nullptr) ||
                            written != read) {
                            *err = L"could not write the download";
                            ok = false;
                            break;
                        }
                    } else if (body) {
                        body->append(chunk.data(), read);
                    }
                }
            }
        }
    }
    if (file != INVALID_HANDLE_VALUE) {
        CloseHandle(file);
        if (!ok) DeleteFileW(toFile.c_str());
    }
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

bool FetchReleases(std::vector<ttime_update::Release> *out, std::wstring *err) {
    std::string body;
    if (!HttpGet(kReleasesUrl, &body, std::wstring(), kMaxListBytes, err)) return false;
    *out = ttime_update::ParseReleases(body);
    if (out->empty()) {
        *err = L"no releases in GitHub's answer";
        return false;
    }
    return true;
}

// ---- Checking the download ----

std::string Sha256OfFile(const std::wstring &path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        std::vector<unsigned char> buf(1 << 20);
        DWORD read = 0;
        bool ok = true;
        while (ReadFile(f, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr) && read) {
            if (BCryptHashData(hash, buf.data(), read, 0) != 0) {
                ok = false;
                break;
            }
        }
        unsigned char digest[32];
        if (ok && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
            static const char kHex[] = "0123456789abcdef";
            for (unsigned char b : digest) {
                hex += kHex[b >> 4];
                hex += kHex[b & 15];
            }
        }
    }
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return hex;
}

// A valid Authenticode signature whose signer is kPublisher. `signer` gets the name found.
bool SignedByPublisher(const std::wstring &path, std::wstring *signer) {
    WINTRUST_FILE_INFO file = {sizeof(file)};
    file.pcwszFilePath = path.c_str();
    WINTRUST_DATA data = {sizeof(data)};
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG status = WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    bool ok = false;
    if (status == ERROR_SUCCESS) {
        CRYPT_PROVIDER_DATA *prov = WTHelperProvDataFromStateData(data.hWVTStateData);
        CRYPT_PROVIDER_SGNR *sgnr =
            prov ? WTHelperGetProvSignerFromChain(prov, 0, FALSE, 0) : nullptr;
        if (sgnr && sgnr->csCertChain > 0 && sgnr->pasCertChain && sgnr->pasCertChain[0].pCert) {
            wchar_t name[512] = {};
            CertGetNameStringW(sgnr->pasCertChain[0].pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0,
                               nullptr, name, 512);
            *signer = name;
            ok = *signer == kPublisher;
        }
    } else {
        wchar_t code[16];
        swprintf_s(code, L"%08lx", static_cast<unsigned long>(status));
        *signer = std::wstring(L"(no valid signature, status 0x") + code + L")";
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(static_cast<HWND>(INVALID_HANDLE_VALUE), &action, &data);
    return ok;
}

// ---- Processes ----

DWORD RunAndWait(const std::wstring &exe, const std::wstring &args) {
    std::wstring cmd = L"\"" + exe + L"\" " + args;
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &si, &pi)) {
        return static_cast<DWORD>(-1);
    }
    WaitForSingleObject(pi.hProcess, 120000);
    DWORD code = static_cast<DWORD>(-1);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code;
}

std::wstring System32(const wchar_t *name) {
    wchar_t dir[MAX_PATH] = {};
    GetSystemDirectoryW(dir, MAX_PATH);
    return std::wstring(dir) + L"\\" + name;
}

std::wstring XmlEscape(const std::wstring &s) {
    std::wstring out;
    for (wchar_t c : s) {
        switch (c) {
        case L'&':
            out += L"&amp;";
            break;
        case L'<':
            out += L"&lt;";
            break;
        case L'>':
            out += L"&gt;";
            break;
        case L'"':
            out += L"&quot;";
            break;
        default:
            out += c;
        }
    }
    return out;
}

void Tell(bool now, const std::wstring &text, UINT icon) {
    if (now)
        MessageBoxW(nullptr, text.c_str(), TT("update.title"), MB_OK | icon | MB_SETFOREGROUND);
}

}  // namespace

std::wstring LogPath() { return WorkDir() + L"\\update.log"; }

CheckResult Check(bool prereleases, std::wstring *tag) {
    std::vector<ttime_update::Release> releases;
    std::wstring err;
    if (!FetchReleases(&releases, &err)) return CheckResult::Failed;
    const ttime_update::Release *r = ttime_update::Newest(releases, TTIME_VERSION_A, prereleases);
    if (!r) return CheckResult::UpToDate;
    *tag = Widen(r->tag);
    return CheckResult::Available;
}

int RunUpdate(bool now, bool prereleasesFlag) {
    // One at a time (the task and Check Now could meet).
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Global\\TTimeUpdate");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (mutex) CloseHandle(mutex);
        Tell(now, ttime_i18n::Tr("update.windows.in_progress"), MB_ICONINFORMATION);
        return 0;
    }
    struct MutexHold {
        HANDLE h;
        ~MutexHold() {
            ReleaseMutex(h);
            CloseHandle(h);
        }
    } hold{mutex};

    if (!PrepareWorkDir()) {
        Tell(now, ttime_i18n::Trf("update.windows.prepare_failed", {{"dir", WorkDir()}}),
             MB_ICONERROR);
        return 1;
    }
    const std::wstring current = TTIME_VERSION_W;
    if (!now && !UserBool(ttime_settings::kUpdateInBackground, true)) {
        Log(L"background updates are off (current " + current + L")");
        return 0;
    }
    const bool pre = now ? prereleasesFlag : UserBool(ttime_settings::kUpdatePrereleases, false);
    Log(L"checking (current " + current + L", release candidates " + (pre ? L"on" : L"off") + L")");

    std::vector<ttime_update::Release> releases;
    std::wstring err;
    if (!FetchReleases(&releases, &err)) {
        Log(L"FAILED: " + err);
        Tell(now, ttime_i18n::Tr("settings.updates.unreachable"), MB_ICONERROR);
        return 1;
    }
    const ttime_update::Release *release = ttime_update::Newest(releases, TTIME_VERSION_A, pre);
    if (!release) {
        Log(L"up to date");
        Tell(now, ttime_i18n::Tr("settings.updates.up_to_date"), MB_ICONINFORMATION);
        return 0;
    }
    const std::wstring tag = Widen(release->tag);
    const ttime_update::Asset *asset = ttime_update::Installer(*release, MachineArch());
    if (!asset) {
        Log(tag + L" has no MSI for " + Widen(MachineArch()));
        Tell(now, ttime_i18n::Trf("update.windows.no_installer", {{"tag", tag}}),
             MB_ICONINFORMATION);
        return 0;
    }

    const std::wstring msi = WorkDir() + L"\\" + Widen(asset->name);
    Log(L"downloading " + Widen(asset->name));
    if (!HttpGet(Widen(asset->url), nullptr, msi, kMaxMsiBytes, &err)) {
        Log(L"FAILED: download: " + err);
        Tell(now, ttime_i18n::Tr("update.windows.download_failed"), MB_ICONERROR);
        return 1;
    }
    if (!asset->sha256.empty() && Sha256OfFile(msi) != asset->sha256) {
        DeleteFileW(msi.c_str());
        Log(L"FAILED: SHA-256 does not match GitHub's digest");
        Tell(now, ttime_i18n::Tr("update.windows.digest_mismatch"), MB_ICONERROR);
        return 1;
    }
    std::wstring signer;
    if (!SignedByPublisher(msi, &signer)) {
        DeleteFileW(msi.c_str());
        // Expected for a while after each release: the MSIs are signed after publishing.
        Log(tag + L" is not signed by " + kPublisher + L" yet (signer: " + signer + L"); skipped");
        Tell(now, ttime_i18n::Trf("update.windows.unsigned", {{"tag", tag}}), MB_ICONINFORMATION);
        return 0;
    }

    Log(L"installing " + tag);
    MsiSetInternalUI(now ? INSTALLUILEVEL_BASIC : INSTALLUILEVEL_NONE, nullptr);
    const std::wstring msiLog = WorkDir() + L"\\msi.log";
    MsiEnableLogW(INSTALLLOGMODE_VERBOSE, msiLog.c_str(), 0);
    // Files in use (the text service in running applications, this program) are
    // replaced for every program started from now on; no restart is forced.
    const UINT result = MsiInstallProductW(msi.c_str(), L"REBOOT=ReallySuppress");
    DeleteFileW(msi.c_str());
    if (result != ERROR_SUCCESS && result != ERROR_SUCCESS_REBOOT_REQUIRED) {
        Log(L"FAILED: installer returned " + std::to_wstring(result) + L" (see msi.log)");
        Tell(
            now,
            ttime_i18n::Trf("update.windows.installer_failed", {{"code", std::to_wstring(result)}}),
            MB_ICONERROR);
        return 1;
    }
    Log(L"installed " + tag);
    Tell(now, ttime_i18n::Trf("update.windows.installed", {{"tag", tag}}), MB_ICONINFORMATION);
    return 0;
}

int RegisterTask() {
    const std::wstring exe = ExePath();
    if (exe.empty() || !PrepareWorkDir()) return 1;
    // At startup (after 10 minutes) and every 6 hours, as SYSTEM, as on macOS. Missed
    // runs happen when the PC is next on; it runs only with a network.
    const std::wstring xml =
        L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n"
        L"<Task version=\"1.2\" "
        L"xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">\r\n"
        L"  <RegistrationInfo><Description>Checks for and installs T-Time updates (TTime.exe "
        L"--update). Settings, Updates, turns installing off.</Description></RegistrationInfo>\r\n"
        L"  <Triggers>\r\n"
        L"    <BootTrigger><Delay>PT10M</Delay><Enabled>true</Enabled></BootTrigger>\r\n"
        L"    <TimeTrigger><StartBoundary>2026-01-01T00:00:00</StartBoundary>"
        L"<Repetition><Interval>PT6H</Interval><StopAtDurationEnd>false</StopAtDurationEnd>"
        L"</Repetition><RandomDelay>PT30M</RandomDelay><Enabled>true</Enabled></TimeTrigger>\r\n"
        L"  </Triggers>\r\n"
        L"  <Principals><Principal id=\"System\"><UserId>S-1-5-18</UserId>"
        L"<RunLevel>HighestAvailable</RunLevel></Principal></Principals>\r\n"
        L"  <Settings>\r\n"
        L"    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>\r\n"
        L"    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>\r\n"
        L"    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>\r\n"
        L"    <StartWhenAvailable>true</StartWhenAvailable>\r\n"
        L"    <RunOnlyIfNetworkAvailable>true</RunOnlyIfNetworkAvailable>\r\n"
        L"    <ExecutionTimeLimit>PT1H</ExecutionTimeLimit>\r\n"
        L"    <Enabled>true</Enabled>\r\n"
        L"  </Settings>\r\n"
        L"  <Actions Context=\"System\"><Exec><Command>" +
        XmlEscape(exe) +
        L"</Command><Arguments>--update</Arguments></Exec></Actions>\r\n"
        L"</Task>\r\n";
    const std::wstring file = WorkDir() + L"\\task.xml";
    HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        Log(L"FAILED: could not write " + file);
        return 1;
    }
    const wchar_t bom = 0xFEFF;
    DWORD written = 0;
    WriteFile(f, &bom, sizeof(bom), &written, nullptr);
    WriteFile(f, xml.data(), static_cast<DWORD>(xml.size() * sizeof(wchar_t)), &written, nullptr);
    CloseHandle(f);
    const DWORD code =
        RunAndWait(System32(L"schtasks.exe"),
                   L"/Create /TN \"" + std::wstring(kTaskName) + L"\" /XML \"" + file + L"\" /F");
    DeleteFileW(file.c_str());
    Log(code == 0 ? L"scheduled task registered"
                  : L"FAILED: schtasks /Create returned " + std::to_wstring(code));
    return code == 0 ? 0 : 1;
}

int UnregisterTask() {
    const DWORD code = RunAndWait(System32(L"schtasks.exe"),
                                  L"/Delete /TN \"" + std::wstring(kTaskName) + L"\" /F");
    if (PrepareWorkDir()) {
        Log(code == 0 ? L"scheduled task removed"
                      : L"schtasks /Delete returned " + std::to_wstring(code));
    }
    return 0;
}

}  // namespace ttime_updater
