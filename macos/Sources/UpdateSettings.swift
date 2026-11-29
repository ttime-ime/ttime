import Cocoa
import ServiceManagement

/// The user's update choices. Background updates are on unless the user turns them off.
enum UpdatePrefs {
    private static let d = UserDefaults.standard
    static var background: Bool {
        get { d.object(forKey: "UpdateInBackground") as? Bool ?? true }
        set { d.set(newValue, forKey: "UpdateInBackground") }
    }
    static var autoCheck: Bool {
        get { d.object(forKey: "UpdateAutoCheck") as? Bool ?? true }
        set { d.set(newValue, forKey: "UpdateAutoCheck") }
    }
    /// Opt in to release candidates. Off by default.
    static var prereleases: Bool {
        get { d.object(forKey: "UpdatePrereleases") as? Bool ?? false }
        set { d.set(newValue, forKey: "UpdatePrereleases") }
    }
    static var lastCheck: Date? {
        get { d.object(forKey: "UpdateLastCheck") as? Date }
        set { d.set(newValue, forKey: "UpdateLastCheck") }
    }
    static var offeredTag: String? {
        get { d.string(forKey: "UpdateOfferedTag") }
        set { d.set(newValue, forKey: "UpdateOfferedTag") }
    }
    static var offeredAt: Date? {
        get { d.object(forKey: "UpdateOfferedAt") as? Date }
        set { d.set(newValue, forKey: "UpdateOfferedAt") }
    }
}

/// Registers or unregisters the background helper to match the setting, offers
/// updates the helper will not install itself, and installs on request.
final class UpdateManager {
    static let shared = UpdateManager()
    static let plistName = "io.github.ttime-ime.inputmethod.TTime.UpdateHelper.plist"
    private var service: SMAppService { SMAppService.daemon(plistName: Self.plistName) }
    private var checking = false

    var currentVersion: String { (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "0" }
    var helperStatus: SMAppService.Status { service.status }

    /// Brings the helper in line with the setting. Turning it on shows macOS's own
    /// approval notice the first time (System Settings, Login Items).
    func syncHelper() {
        let s = service
        if UpdatePrefs.background {
            if s.status == .notRegistered || s.status == .notFound {
                do { try s.register() } catch { DebugLog.log("helper register failed: \(error)") }
            }
        } else if s.status == .enabled || s.status == .requiresApproval {
            try? s.unregister()
        }
    }

    /// Called when the input method starts working: an automatic check when one is due.
    func checkIfDue() {
        syncHelper()
        guard UpdatePrefs.autoCheck, Updater.checkDue(last: UpdatePrefs.lastCheck, now: Date()) else { return }
        check(manual: false) { _ in }
    }

    enum Result {
        case upToDate
        case available(String)
        case failed
    }

    /// Looks for an update. A manual check always answers; an automatic one only
    /// speaks up for a release not offered recently, and leaves it to the helper
    /// when the helper is going to install it.
    func check(manual: Bool, done: @escaping (Result) -> Void) {
        guard !checking else { return }
        checking = true
        UpdatePrefs.lastCheck = Date()
        DispatchQueue.global(qos: .utility).async {
            let releases = try? Updater.fetchReleases()
            let found = releases.flatMap {
                Updater.newest(in: $0, than: self.currentVersion, includePrereleases: UpdatePrefs.prereleases)
            }
            DispatchQueue.main.async {
                self.checking = false
                guard releases != nil else {
                    done(.failed)
                    return
                }
                guard let release = found else {
                    done(.upToDate)
                    return
                }
                done(.available(release.tag))
                if !manual {
                    let now = Date()
                    guard
                        Updater.offerDue(
                            lastTag: UpdatePrefs.offeredTag, lastOffered: UpdatePrefs.offeredAt,
                            tag: release.tag, now: now)
                    else { return }
                    // Hold the prompt back for a day when the helper will install it.
                    let leave =
                        UpdatePrefs.background && self.helperStatus == .enabled
                        && UpdatePrefs.offeredTag != release.tag
                    UpdatePrefs.offeredTag = release.tag
                    UpdatePrefs.offeredAt = now
                    if leave { return }
                }
                self.offer(release)
            }
        }
    }

    private func offer(_ release: Release) {
        NSApp.activate(ignoringOtherApps: true)
        let alert = NSAlert()
        alert.messageText = "T-Time update available"
        alert.informativeText =
            "Version \(release.tag) is available (you have \(currentVersion))."
            + (Updater.installer(of: release) != nil
                ? "\n\nInstall it now? You'll be asked for your password once. Typing is not interrupted and nothing needs restarting."
                : "")
        if Updater.installer(of: release) != nil { _ = alert.addButton(withTitle: "Download & Install") }
        _ = alert.addButton(withTitle: "Release Notes")
        _ = alert.addButton(withTitle: "Later")
        let r = alert.runModal()
        let canInstall = Updater.installer(of: release) != nil
        if canInstall && r == .alertFirstButtonReturn {
            install(release)
        } else if (canInstall && r == .alertSecondButtonReturn) || (!canInstall && r == .alertFirstButtonReturn),
            let url = URL(string: release.page)
        {
            NSWorkspace.shared.open(url)
        }
    }

    private func install(_ release: Release) {
        guard let asset = Updater.installer(of: release) else { return }
        DispatchQueue.global(qos: .userInitiated).async {
            var message: String?
            do {
                let pkg = try Updater.download(asset, into: NSTemporaryDirectory())
                defer { try? FileManager.default.removeItem(atPath: pkg) }
                // One administrator prompt; the installer replaces the app in place.
                let script =
                    "do shell script \"/usr/sbin/installer -pkg '\(pkg)' -target /\" with administrator privileges"
                var err: NSDictionary?
                NSAppleScript(source: script)?.executeAndReturnError(&err)
                if let err = err {
                    if (err[NSAppleScript.errorNumber] as? Int) != -128 { message = "The installer did not finish." }
                }
            } catch {
                message = "The update could not be downloaded or verified."
            }
            guard let message = message else { return }
            DispatchQueue.main.async {
                let a = NSAlert()
                a.messageText = "Update failed"
                a.informativeText = message + " You can try again from the T-Time menu, Settings."
                a.runModal()
            }
        }
    }
}
