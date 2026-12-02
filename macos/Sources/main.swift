import Carbon
import Cocoa
import InputMethodKit

/// `TTime --register`: tells macOS about the installed input source and enables it,
/// without selecting it, so an install or update shows up without a logout. Run by the
/// installer in the user's session.
if CommandLine.arguments.contains("--register") {
    let url = Bundle.main.bundleURL as CFURL
    let status = TISRegisterInputSource(url)
    let filter = [kTISPropertyBundleID as String: Bundle.main.bundleIdentifier ?? ""] as CFDictionary
    if let list = TISCreateInputSourceList(filter, true)?.takeRetainedValue() as? [TISInputSource] {
        for source in list { TISEnableInputSource(source) }
    }
    exit(status == noErr ? 0 : 1)
}

// The name must match InputMethodConnectionName in Info.plist.
let server = IMKServer(name: "TTime_Connection", bundleIdentifier: Bundle.main.bundleIdentifier)
_ = server
DispatchQueue.main.async { UpdateManager.shared.checkIfDue() }
BubblegumFonts.registerIfNeeded()
UserLexiconStore.open()
Theme.observeSystemAppearance()

// Switching to another input source closes our windows. The Dictionary otherwise stays
// up once you are in it (and so does the toolbar, to type in its box), so leaving
// T-Time has to be noticed here rather than in deactivateServer.
DistributedNotificationCenter.default().addObserver(
    forName: Notification.Name(kTISNotifySelectedKeyboardInputSourceChanged as String),
    object: nil, queue: .main
) { _ in
    guard let current = TISCopyCurrentKeyboardInputSource()?.takeRetainedValue(),
        let raw = TISGetInputSourceProperty(current, kTISPropertyBundleID)
    else { return }
    let bundle = Unmanaged<CFString>.fromOpaque(raw).takeUnretainedValue() as String
    if bundle == Bundle.main.bundleIdentifier { return }
    Navigator.shared.close()
    StackerPanel.shared.close()
    SymbolsPanel.shared.close()
    Toolbar.shared.hideNow()
}
NSApplication.shared.run()
