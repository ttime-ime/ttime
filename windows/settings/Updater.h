#pragma once

// The Windows updater, in TTime.exe (the text service, loaded into every
// application, never goes on the network).
//
//   TTime.exe --update                    what the "T-Time\Update" scheduled task runs,
//                                         as SYSTEM, at startup and every 6 hours: when
//                                         the signed-in user keeps "Install updates in
//                                         the background" on, installs a newer release
//   TTime.exe --update --now [--prereleases]
//                                         the same, started elevated from Settings'
//                                         Check Now, with progress shown
//   TTime.exe --register-update-task      run by the MSI on install
//   TTime.exe --unregister-update-task    run by the MSI on uninstall
//
// An MSI is installed only when its SHA-256 matches GitHub's digest (when published)
// and it carries a valid Authenticode signature from kPublisher, so a release whose
// MSIs are not signed yet is skipped until they are. Log:
// %ProgramData%\T-Time\Updates\update.log.

#include <string>

namespace ttime_updater {

// The certificate subject the MSIs are signed with (Certum, Open Source Developer).
constexpr wchar_t kPublisher[] = L"Open Source Developer Daniel Patrick Morgan";
constexpr wchar_t kTaskName[] = L"T-Time\\Update";

enum class CheckResult { UpToDate, Available, Failed };

// A check as the signed-in user, for Settings: is there a newer release, honouring
// "Include release candidates" (`prereleases`)? Blocking; call off the UI thread.
CheckResult Check(bool prereleases, std::wstring *tag);

// TTime.exe --update. Returns the process exit code.
int RunUpdate(bool now, bool prereleasesFlag);

int RegisterTask();
int UnregisterTask();

std::wstring LogPath();

}  // namespace ttime_updater
