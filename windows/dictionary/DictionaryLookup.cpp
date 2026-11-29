#include "DictionaryLookup.h"

#include "Json.h"
#include "ttime.h"

#include <winhttp.h>

#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace ttime_dictionary {
namespace {

std::string Take(char *p) {
    std::string s = p ? p : "";
    if (p) ttime_string_free(p);
    return s;
}

const char *OrNull(const std::string &s) { return s.empty() ? nullptr : s.c_str(); }

std::string JsonString(const std::string &s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    return out + "\"";
}

// One HTTPS request. True with the body for a 2xx answer.
bool Https(const wchar_t *method, const std::string &url, const std::string &userAgent,
           const std::string &body, std::string *answer) {
    const std::wstring wurl = Utf8ToWide(url);
    URL_COMPONENTSW parts = {sizeof(parts)};
    wchar_t host[256] = {}, path[2048] = {};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
        return false;
    }
    const std::wstring agent = Utf8ToWide(userAgent);
    HINTERNET session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!session) return false;
    WinHttpSetTimeouts(session, 10000, 10000, 12000, 12000);
    HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0);
    HINTERNET request = connect
                            ? WinHttpOpenRequest(connect, method, path, nullptr, WINHTTP_NO_REFERER,
                                                 WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                            : nullptr;
    bool ok = false;
    if (request) {
        const wchar_t *headers =
            body.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : L"Content-Type: application/json\r\n";
        const DWORD headerLen = body.empty() ? 0 : static_cast<DWORD>(-1L);
        void *data = body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char *>(body.data());
        const DWORD len = static_cast<DWORD>(body.size());
        if (WinHttpSendRequest(request, headers, headerLen, data, len, len, 0) &&
            WinHttpReceiveResponse(request, nullptr)) {
            DWORD status = 0, size = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &size,
                                WINHTTP_NO_HEADER_INDEX);
            if (status >= 200 && status < 300) {
                ok = true;
                std::vector<char> chunk(16 * 1024);
                for (;;) {
                    DWORD read = 0;
                    if (!WinHttpReadData(request, chunk.data(), static_cast<DWORD>(chunk.size()),
                                         &read)) {
                        ok = false;
                        break;
                    }
                    if (read == 0) break;
                    answer->append(chunk.data(), read);
                    if (answer->size() > 4 * 1024 * 1024) {  // no entry is this big
                        ok = false;
                        break;
                    }
                }
            }
        }
        WinHttpCloseHandle(request);
    }
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

// Answers seen while the host runs: which candidate a check picked, and raw
// Steinert API bodies (before compose with the personal lexicon). Bounded.
std::mutex g_cacheLock;
std::map<std::string, int> g_picks;
std::map<std::string, std::string> g_rawEntries;

std::string Compose(const char *apiJsonOrNull, const std::string &key, const std::string &term) {
    return Take(ttime_dictionary_compose_json(apiJsonOrNull, key.c_str(), term.c_str()));
}

std::string Message(const char *type, const std::string &term, const std::string &key,
                    const std::string &entry = std::string(), bool canAddUser = true) {
    std::string m = std::string("{\"type\":\"") + type + "\",\"term\":" + JsonString(term) +
                    ",\"key\":" + JsonString(key) +
                    ",\"site\":" + JsonString(WideToUtf8(SiteUrl(term))) +
                    ",\"canAddUserEntry\":" + (canAddUser ? "true" : "false");
    if (!entry.empty()) m += ",\"entry\":" + entry;
    return m + "}";
}

std::string NotFoundOrUser(const std::string &term, const std::string &key) {
    const std::string composed = Compose(nullptr, key, term);
    if (ttime_dictionary_has_content(nullptr, key.c_str())) {
        return Message("entry", term, key, composed, false);
    }
    return Message("notFound", term, key, std::string(), true);
}

std::string LookUp(const LookupContext &c) {
    const std::string queryJson =
        Take(ttime_dictionary_lookup_json(OrNull(c.selection), OrNull(c.before), OrNull(c.after)));
    ttime_json::Value q;
    if (!ttime_json::Parse(queryJson.c_str(), &q)) return "{\"type\":\"failed\"}";
    const auto &candidates = q.Array("candidates");
    if (candidates.empty()) return "{\"type\":\"empty\"}";
    const std::string checkBody = q.String("checkBody");
    const std::string userAgent = q.String("userAgent");

    int pick = -2;  // not known yet
    {
        std::lock_guard<std::mutex> lock(g_cacheLock);
        auto it = g_picks.find(checkBody);
        if (it != g_picks.end()) pick = it->second;
    }
    if (pick == -2) {
        std::string answer;
        if (!Https(L"POST", q.String("checkUrl"), userAgent, checkBody, &answer)) {
            return "{\"type\":\"failed\"}";
        }
        pick = ttime_dictionary_pick(answer.c_str());
        // An empty array is a real "none"; anything else unreadable isn't cached.
        if (answer.find('[') != std::string::npos) {
            std::lock_guard<std::mutex> lock(g_cacheLock);
            if (g_picks.size() > 500) g_picks.clear();
            g_picks[checkBody] = pick;
        }
    }
    const ttime_json::Value &first = candidates[0];
    if (pick < 0 || pick >= static_cast<int>(candidates.size())) {
        return NotFoundOrUser(first.String("term"), first.String("key"));
    }
    const ttime_json::Value &chosen = candidates[static_cast<size_t>(pick)];
    const std::string key = chosen.String("key");
    const std::string term = chosen.String("term");

    std::string raw;
    {
        std::lock_guard<std::mutex> lock(g_cacheLock);
        auto it = g_rawEntries.find(key);
        if (it != g_rawEntries.end()) raw = it->second;
    }
    if (raw.empty()) {
        const std::string url = Take(ttime_dictionary_entry_url(key.c_str()));
        std::string answer;
        if (url.empty() || !Https(L"GET", url, userAgent, std::string(), &answer)) {
            // Offline: still show a personal entry when we have one.
            if (ttime_dictionary_has_content(nullptr, key.c_str())) {
                return Message("entry", term, key, Compose(nullptr, key, term), false);
            }
            return std::string("{\"type\":\"failed\",\"term\":") + JsonString(term) +
                   ",\"key\":" + JsonString(key) + ",\"canAddUserEntry\":true}";
        }
        raw = answer;
        std::lock_guard<std::mutex> lock(g_cacheLock);
        if (g_rawEntries.size() > 200) g_rawEntries.clear();
        g_rawEntries[key] = raw;
    }
    const std::string entry = Compose(raw.c_str(), key, term);
    ttime_json::Value e;
    if (ttime_json::Parse(entry.c_str(), &e) && e.Array("sections").empty()) {
        return NotFoundOrUser(term, key);
    }
    const bool canAdd = e.Bool("canAddUserEntry", true);
    return Message("entry", term, key, entry, canAdd);
}

bool HasTibetan(const std::wstring &s) {
    for (wchar_t c : s) {
        if (c >= 0x0F00 && c <= 0x0FFF) return true;
    }
    return false;
}

}  // namespace

std::string WideToUtf8(const std::wstring &w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0,
                                      nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr,
                        nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string &s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::wstring SiteUrl(const std::string &termUtf8) {
    return Utf8ToWide(termUtf8.empty() ? Take(ttime_dictionary_site())
                                       : Take(ttime_dictionary_url(termUtf8.c_str())));
}

LookupContext ContextForWylie(const std::string &wylie) {
    LookupContext c;
    c.selection = Take(ttime_convert(wylie.c_str(), false));
    return c;
}

LookupContext ContextForSearch(const std::wstring &text) {
    const std::string utf8 = WideToUtf8(text);
    if (HasTibetan(text)) {
        LookupContext c;
        c.selection = utf8;
        return c;
    }
    return ContextForWylie(utf8);
}

void StartLookup(HWND notify, UINT doneMsg, WPARAM generation, const LookupContext &context) {
    std::thread([notify, doneMsg, generation, context]() {
        auto *message = new std::string(LookUp(context));
        if (!PostMessageW(notify, doneMsg, generation, reinterpret_cast<LPARAM>(message))) {
            delete message;
        }
    }).detach();
}

std::string Recompose(const std::string &key, const std::string &term) {
    std::string raw;
    {
        std::lock_guard<std::mutex> lock(g_cacheLock);
        auto it = g_rawEntries.find(key);
        if (it != g_rawEntries.end()) raw = it->second;
    }
    const char *api = raw.empty() ? nullptr : raw.c_str();
    if (!ttime_dictionary_has_content(api, key.c_str())) {
        return Message("notFound", term, key, std::string(), true);
    }
    const std::string entry = Compose(api, key, term);
    ttime_json::Value e;
    const bool canAdd =
        ttime_json::Parse(entry.c_str(), &e) ? e.Bool("canAddUserEntry", true) : true;
    return Message("entry", term, key, entry, canAdd);
}

}  // namespace ttime_dictionary
