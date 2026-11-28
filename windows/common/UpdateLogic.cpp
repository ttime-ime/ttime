#include "UpdateLogic.h"

#include "Json.h"

#include <algorithm>
#include <cctype>

namespace ttime_update {
namespace {

std::vector<std::string> Split(const std::string &s, char sep) {
    std::vector<std::string> parts;
    size_t start = 0;
    for (;;) {
        size_t at = s.find(sep, start);
        parts.push_back(s.substr(start, at == std::string::npos ? std::string::npos : at - start));
        if (at == std::string::npos) return parts;
        start = at + 1;
    }
}

bool AllDigits(const std::string &s) {
    return !s.empty() &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
}

bool EndsWith(const std::string &s, const std::string &suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

}  // namespace

bool Version::Parse(const std::string &text, Version *out) {
    std::string s = text;
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
    size_t plus = s.find('+');
    if (plus != std::string::npos) s.resize(plus);
    size_t dash = s.find('-');
    std::string core = s.substr(0, dash);
    Version v;
    for (const std::string &n : Split(core, '.')) {
        if (!AllDigits(n) || n.size() > 9) return false;
        v.numbers.push_back(std::stoi(n));
    }
    if (dash != std::string::npos) {
        v.pre = Split(s.substr(dash + 1), '.');
        for (const std::string &p : v.pre) {
            if (p.empty()) return false;
        }
    }
    *out = v;
    return true;
}

bool operator<(const Version &a, const Version &b) {
    const size_t n = std::max(a.numbers.size(), b.numbers.size());
    for (size_t i = 0; i < n; i++) {
        const int x = i < a.numbers.size() ? a.numbers[i] : 0;
        const int y = i < b.numbers.size() ? b.numbers[i] : 0;
        if (x != y) return x < y;
    }
    if (a.pre.empty() != b.pre.empty()) return !a.pre.empty();  // 1.0-rc < 1.0
    const size_t m = std::min(a.pre.size(), b.pre.size());
    for (size_t i = 0; i < m; i++) {
        const std::string &p = a.pre[i];
        const std::string &q = b.pre[i];
        if (p == q) continue;
        const bool pn = AllDigits(p) && p.size() <= 9, qn = AllDigits(q) && q.size() <= 9;
        if (pn && qn) return std::stoi(p) < std::stoi(q);
        if (pn) return true;  // numeric identifiers sort first
        if (qn) return false;
        return p < q;
    }
    return a.pre.size() < b.pre.size();
}

std::vector<Release> ParseReleases(const std::string &json) {
    std::vector<Release> out;
    ttime_json::Value root;
    if (!ttime_json::Parse(json.c_str(), &root)) return out;
    for (const ttime_json::Value &d : root.AsArray()) {
        Release r;
        r.tag = d.String("tag_name");
        if (r.tag.empty()) continue;
        r.page = d.String("html_url");
        r.prerelease = d.Bool("prerelease");
        r.draft = d.Bool("draft");
        for (const ttime_json::Value &a : d.Array("assets")) {
            Asset asset;
            asset.name = a.String("name");
            asset.url = a.String("browser_download_url");
            if (asset.name.empty() || asset.url.empty()) continue;
            std::string digest = a.String("digest");
            if (digest.rfind("sha256:", 0) == 0) digest.erase(0, 7);
            std::transform(digest.begin(), digest.end(), digest.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            asset.sha256 = digest;
            r.assets.push_back(asset);
        }
        out.push_back(r);
    }
    return out;
}

const Release *Newest(const std::vector<Release> &releases, const std::string &current,
                      bool includePrereleases) {
    Version cur;
    if (!Version::Parse(current, &cur)) return nullptr;
    const bool allowPre = cur.IsPrerelease() || includePrereleases;
    const Release *best = nullptr;
    Version bestVersion;
    for (const Release &r : releases) {
        if (r.draft) continue;
        Version v;
        if (!Version::Parse(r.tag, &v) || !(cur < v)) continue;
        if ((v.IsPrerelease() || r.prerelease) && !allowPre) continue;
        if (!best || bestVersion < v) {
            best = &r;
            bestVersion = v;
        }
    }
    return best;
}

const Asset *Installer(const Release &release, const std::string &arch) {
    const std::string suffix = "-windows-" + arch + ".msi";
    for (const Asset &a : release.assets) {
        if (a.name.rfind("T-Time-", 0) == 0 && EndsWith(a.name, suffix)) return &a;
    }
    return nullptr;
}

}  // namespace ttime_update
