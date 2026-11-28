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

std::wstring FindLexiconFile() {
    const std::wstring dir = ModuleDir();
    if (dir.empty()) return {};

    // Next to the DLL (MSI / local copy).
    std::wstring cand = dir + L"\\iast-lexicon.tsv";
    if (FileExists(cand)) return cand;

    // Dev layouts: build/windows/ninja → repo data/sanskrit/
    const wchar_t *relatives[] = {
        L"\\..\\..\\..\\data\\sanskrit\\iast-lexicon.tsv",
        L"\\..\\..\\data\\sanskrit\\iast-lexicon.tsv",
        L"\\..\\data\\sanskrit\\iast-lexicon.tsv",
    };
    for (const wchar_t *rel : relatives) {
        cand = dir + rel;
        wchar_t full[MAX_PATH] = {};
        if (GetFullPathNameW(cand.c_str(), MAX_PATH, full, nullptr) && FileExists(full)) {
            return full;
        }
    }
    return {};
}

DWORD WINAPI LoadThread(void *) {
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

}  // namespace

void EnsureLoading() {
    bool expected = false;
    if (!g_started.compare_exchange_strong(expected, true)) return;
    HANDLE th = CreateThread(nullptr, 0, LoadThread, nullptr, 0, nullptr);
    if (th) CloseHandle(th);
}

const ttime_lexicon *Get() { return g_lex.load(); }

const wchar_t *PathUsed() { return g_pathUsed; }

}  // namespace SanskritLexicon
