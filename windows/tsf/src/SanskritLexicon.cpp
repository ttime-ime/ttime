#include "SanskritLexicon.h"

#include "Globals.h"

#include <atomic>
#include <fstream>
#include <string>
#include <vector>

namespace SanskritLexicon {
namespace {

std::atomic<ttime_lexicon *> g_lex{nullptr};
std::atomic<bool> g_started{false};
wchar_t g_pathUsed[MAX_PATH] = {};

std::wstring ModuleDir() {
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleFileNameW(g_hInst, path, MAX_PATH)) return {};
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) *slash = 0;
    return path;
}

bool FileExists(const std::wstring &path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

// Only the DLL's own folder: this code runs inside every application, so it must not
// read files from folders other users can create (..\..\data from Program Files is
// C:\data). Development builds copy the list next to the DLL (build-windows-tsf.ps1).
std::wstring FindLexiconFile() {
    const std::wstring dir = ModuleDir();
    if (dir.empty()) return {};
    std::wstring cand = dir + L"\\iast-lexicon.tsv";
    return FileExists(cand) ? cand : std::wstring();
}

DWORD LoadLexicon() {
    std::wstring path = FindLexiconFile();
    if (path.empty()) return 0;
    wcsncpy_s(g_pathUsed, path.c_str(), _TRUNCATE);

    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(h, &size) || size.QuadPart <= 0 || size.QuadPart > 64 * 1024 * 1024) {
        CloseHandle(h);
        return 0;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    BOOL ok = ReadFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr);
    CloseHandle(h);
    if (!ok || read == 0) return 0;
    bytes.resize(read);

    ttime_lexicon *lex = ttime_lexicon_new(bytes.data(), bytes.size());
    if (!lex) return 0;
    ttime_lexicon *expected = nullptr;
    if (!g_lex.compare_exchange_strong(expected, lex)) {
        ttime_lexicon_free(lex);  // another thread won
    }
    return 0;
}

// The thread holds a reference to this DLL (taken before it starts) and gives it back
// as it exits, so COM cannot unload the DLL while the list is still being parsed.
DWORD WINAPI LoadThread(void *) {
    LoadLexicon();
    FreeLibraryAndExitThread(g_hInst, 0);
}

}  // namespace

void EnsureLoading() {
    bool expected = false;
    if (!g_started.compare_exchange_strong(expected, true)) return;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&LoadThread), &self)) {
        g_started = false;
        return;
    }
    HANDLE th = CreateThread(nullptr, 0, LoadThread, nullptr, 0, nullptr);
    if (th) {
        CloseHandle(th);
    } else {
        FreeLibrary(self);
        g_started = false;
    }
}

const ttime_lexicon *Get() { return g_lex.load(); }

const wchar_t *PathUsed() { return g_pathUsed; }

}  // namespace SanskritLexicon
