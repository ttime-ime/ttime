#pragma once

// What the Windows updater decides, without doing any of it: reading GitHub's release
// list, comparing versions, and picking the MSI. The same rules as the macOS updater
// (macos/Sources/Updater.swift). Standard C++ only, so windows/tests/update_test.cpp
// runs anywhere the FFI smoke does.

#include <string>
#include <vector>

namespace ttime_update {

// A version such as 1.2.0 or 1.2.0-rc.3 (a leading "v" is allowed). A prerelease
// sorts before its release.
struct Version {
    std::vector<int> numbers;
    std::vector<std::string> pre;  // empty for a release

    static bool Parse(const std::string &text, Version *out);
    bool IsPrerelease() const { return !pre.empty(); }
};
bool operator<(const Version &a, const Version &b);

struct Asset {
    std::string name;
    std::string url;
    std::string sha256;  // lowercase hex, or empty when GitHub published no digest
};

struct Release {
    std::string tag;
    std::string page;
    bool prerelease = false;
    bool draft = false;
    std::vector<Asset> assets;
};

// GET /repos/.../releases. An empty list for malformed input.
std::vector<Release> ParseReleases(const std::string &json);

// The newest release strictly newer than `current`, or nullptr. Prereleases are skipped
// unless `includePrereleases` is set or `current` is itself one (a release candidate is
// never left without a way forward).
const Release *Newest(const std::vector<Release> &releases, const std::string &current,
                      bool includePrereleases);

// The MSI for `arch` ("x64" or "arm64"): T-Time-<version>-windows-<arch>.msi.
const Asset *Installer(const Release &release, const std::string &arch);

}  // namespace ttime_update
