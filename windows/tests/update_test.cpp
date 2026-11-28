// Tests windows/common/UpdateLogic: version order, the release list, which release is
// offered and which MSI is picked. The same cases as the macOS updater's tests
// (macos/Tests/main.swift), plus the Windows asset names the release workflow
// publishes. Standard C++ only; run by scripts/build-ffi-smoke.sh and .ps1.

#include "UpdateLogic.h"

#include <cstdio>
#include <string>

using ttime_update::Installer;
using ttime_update::Newest;
using ttime_update::ParseReleases;
using ttime_update::Release;
using ttime_update::Version;

static int failures = 0;

static void Check(bool ok, const char *label) {
    if (!ok) {
        failures++;
        std::fprintf(stderr, "FAIL %s\n", label);
    }
}

static Version V(const char *s) {
    Version v;
    Check(Version::Parse(s, &v), s);
    return v;
}

static std::string TagOf(const Release *r) { return r ? r->tag : std::string("(none)"); }

int main() {
    Check(V("0.1.0-rc.1") < V("0.1.0-rc.2"), "rc order");
    Check(V("0.1.0-rc.2") < V("0.1.0"), "rc before release");
    Check(V("0.1.0") < V("0.1.1"), "patch");
    Check(V("0.1.9") < V("v0.2"), "v prefix and short");
    Check(V("0.1.0-rc.9") < V("0.1.0-rc.10"), "numeric pre identifiers");
    Check(!(V("0.1.0") < V("0.1.0")), "equal is not less");
    Version junk;
    Check(!Version::Parse("junk", &junk), "junk");
    Check(!Version::Parse("1..2", &junk), "empty number");
    Check(!Version::Parse("1.2.0-", &junk), "empty prerelease");

    const std::string json = R"([
      {"tag_name":"v0.1.0","html_url":"u","prerelease":false,"draft":false,"assets":[
        {"name":"T-Time-0.1.0-macos.pkg","browser_download_url":"p"},
        {"name":"T-Time-0.1.0-windows-x64.msi","browser_download_url":"x","digest":"sha256:ABC"},
        {"name":"T-Time-0.1.0-windows-arm64.msi","browser_download_url":"a"}]},
      {"tag_name":"v0.2.0-rc.1","html_url":"u2","prerelease":true,"draft":false,"assets":[]},
      {"tag_name":"v9.9.9","html_url":"d","prerelease":false,"draft":true,"assets":[]}])";
    const auto rs = ParseReleases(json);
    Check(rs.size() == 3, "parse count");
    Check(TagOf(Newest(rs, "0.1.0-rc.2", false)) == "v0.2.0-rc.1",
          "prerelease build follows prereleases");
    Check(TagOf(Newest(rs, "0.0.9", false)) == "v0.1.0",
          "release build skips prereleases and drafts");
    Check(Newest(rs, "0.1.0", false) == nullptr, "up to date");
    Check(TagOf(Newest(rs, "0.1.0", true)) == "v0.2.0-rc.1", "opt in to release candidates");
    Check(Newest(rs, "not a version", true) == nullptr, "unreadable current version");

    const auto *x64 = Installer(rs[0], "x64");
    Check(x64 && x64->url == "x" && x64->sha256 == "abc", "x64 MSI and digest");
    const auto *arm = Installer(rs[0], "arm64");
    Check(arm && arm->url == "a" && arm->sha256.empty(), "arm64 MSI, no digest");
    Check(Installer(rs[1], "x64") == nullptr, "release without an MSI");

    Check(ParseReleases("not json").empty(), "malformed list");
    Check(ParseReleases("{\"message\":\"API rate limit exceeded\"}").empty(), "error object");

    if (failures) {
        std::fprintf(stderr, "update_test: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("update_test: all passed\n");
    return 0;
}
