import Cocoa
import ServiceManagement

/// The two columns of the settings window: the settings on the left, which scroll on
/// their own, and the About column on the right, which stays put (and scrolls only
/// when the window is too short for it). Narrower than `collapseBelow`, the About
/// column is hidden and opens in a window of its own from the settings instead.
private final class SettingsColumns: NSView {
    var settings: NSScrollView!
    var about: NSScrollView?
    var onCollapseChange: ((Bool) -> Void)?
    /// Wrapping labels in the settings column, re-measured when its width changes.
    var wrapping: [NSTextField] = []
    var settingsInset: CGFloat = 28

    static let collapseBelow: CGFloat = 760
    private(set) var collapsed = false

    override var isFlipped: Bool { true }

    /// 60:40, with the About column between 330 and 400 points.
    static func aboutWidth(for width: CGFloat) -> CGFloat { min(400, max(330, (width * 0.4).rounded())) }

    override func layout() {
        let w = bounds.width
        let collapse = about == nil || w < Self.collapseBelow
        let aboutW = collapse ? 0 : Self.aboutWidth(for: w)
        settings.frame = NSRect(x: 0, y: 0, width: w - aboutW, height: bounds.height)
        if let about = about {
            about.isHidden = collapse
            about.frame = NSRect(x: w - aboutW, y: 0, width: aboutW, height: bounds.height)
            setWrapWidth(about.documentView, aboutW - 2 * AboutColumn.inset)
        }
        let textW = max(200, w - aboutW - 2 * settingsInset)
        for l in wrapping where l.preferredMaxLayoutWidth != textW { l.preferredMaxLayoutWidth = textW }
        if collapse != collapsed {
            collapsed = collapse
            onCollapseChange?(collapse)
        }
        super.layout()
    }

    private func setWrapWidth(_ view: NSView?, _ width: CGFloat) {
        guard let view = view else { return }
        for v in view.subviews {
            if let t = v as? NSTextField, t.cell?.wraps == true, t.preferredMaxLayoutWidth != width {
                t.preferredMaxLayoutWidth = width
            }
            setWrapWidth(v, width)
        }
    }
}

/// The settings window: a native window with real controls (not one of the
/// non-activating panels), which may take focus. The settings are on the left; on the
/// right, the About column in the current style's presentation.
final class SettingsWindow: NSObject, NSWindowDelegate {
    static let shared = SettingsWindow()
    private var window: NSWindow?
    private var columns: SettingsColumns?
    private var aboutWindow: NSWindow?
    private let background = NSButton(checkboxWithTitle: L("settings.updates.background"), target: nil, action: nil)
    private let auto = NSButton(checkboxWithTitle: L("settings.updates.auto"), target: nil, action: nil)
    private let pre = NSButton(checkboxWithTitle: L("settings.updates.prereleases"), target: nil, action: nil)
    private let status = NSTextField(wrappingLabelWithString: "")
    private let approval = NSButton(title: L("settings.updates.open_login_items"), target: nil, action: nil)
    private let checkNow = NSButton(title: L("settings.updates.check_now"), target: nil, action: nil)
    private let result = NSTextField(labelWithString: "")
    private let aboutButton = NSButton(title: L("settings.about.button"), target: nil, action: nil)

    private let output = NSPopUpButton(frame: .zero, pullsDown: false)
    private let schemeMenu = NSPopUpButton(frame: .zero, pullsDown: false)
    private let startMode = NSPopUpButton(frame: .zero, pullsDown: false)
    private let languageMenu = NSPopUpButton(frame: .zero, pullsDown: false)
    private let styleMenu = NSPopUpButton(frame: .zero, pullsDown: false)
    private let sanskrit = NSButton(
        checkboxWithTitle: L("settings.typing.sanskrit"), target: nil, action: nil)
    private let accents = NSButton(
        checkboxWithTitle: L("settings.typing.accents"), target: nil, action: nil)
    private let toolbarBox = NSButton(checkboxWithTitle: L("settings.other.toolbar"), target: nil, action: nil)
    private let dictionaryWebsite = NSButton(
        checkboxWithTitle: L("settings.dictionary.website"), target: nil, action: nil)
    private let debug = NSButton(checkboxWithTitle: L("settings.other.debug"), target: nil, action: nil)
    private let showLog = NSButton(title: L("settings.other.show_log"), target: nil, action: nil)

    /// The size the window opens at the first time (afterwards, where the user left it).
    static let defaultSize = NSSize(width: 940, height: 760)
    static let minimumSize = NSSize(width: 560, height: 420)

    func show() {
        if window == nil { build() }
        refresh()
        NSApp.activate(ignoringOtherApps: true)
        window?.makeKeyAndOrderFront(nil)
        // No control is focused on opening (Tab still moves into them).
        window?.makeFirstResponder(nil)
    }

    /// The style changed: draw both columns again in it, keeping the window's frame.
    func restyle() {
        guard let window = window else { return }
        // The style menu's own action may be what changed the style; let it return first.
        DispatchQueue.main.async {
            self.aboutWindow?.close()
            self.aboutWindow = nil
            let scrolled = self.columns?.settings.contentView.bounds.origin ?? .zero
            self.fillContent(window)
            self.refresh()
            self.columns?.settings.contentView.scroll(to: scrolled)
        }
    }

    // MARK: Building

    private var wrapping: [NSTextField] = []

    private func heading(_ t: String) -> NSTextField {
        let h = NSTextField(labelWithString: t)
        let theme = Theme.current
        if theme.consumer {
            h.font = .systemFont(ofSize: 17, weight: .semibold)
            h.textColor = Theme.brandInk
        } else {
            h.font = .boldSystemFont(ofSize: 13)
        }
        h.setAccessibilityRole(.staticText)
        return h
    }
    private func note(_ t: String) -> NSTextField {
        let n = NSTextField(wrappingLabelWithString: t)
        n.font = .systemFont(ofSize: 11)
        n.textColor = Theme.current.consumer ? Theme.current.secondaryText : .secondaryLabelColor
        n.preferredMaxLayoutWidth = 390
        wrapping.append(n)
        return n
    }
    /// A control with its name above it (the popups).
    private func labelled(_ t: String, _ v: NSView) -> NSStackView {
        let l = NSTextField(labelWithString: t)
        l.font = .systemFont(ofSize: 13)
        if Theme.current.consumer { l.textColor = Theme.current.ink }
        let r = NSStackView(views: [l, v])
        r.orientation = .vertical
        r.alignment = .leading
        r.spacing = 5
        return r
    }

    private func build() {
        let screen =
            (NSScreen.main ?? NSScreen.screens.first)?.visibleFrame ?? NSRect(x: 0, y: 0, width: 1280, height: 800)
        let size = NSSize(
            width: min(Self.defaultSize.width, screen.width - 40),
            height: min(Self.defaultSize.height, screen.height - 40))
        let w = NSWindow(
            contentRect: NSRect(origin: .zero, size: size),
            styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
        w.title = L("settings.window.title")
        w.isReleasedWhenClosed = false
        w.contentMinSize = Self.minimumSize
        w.delegate = self

        for popup in [output, schemeMenu, startMode, styleMenu, languageMenu] {
            popup.widthAnchor.constraint(greaterThanOrEqualToConstant: 300).isActive = true
        }
        output.addItems(withTitles: [L("settings.output.normalised"), L("settings.output.precomposed")])
        output.target = self
        output.action = #selector(outputChanged)
        schemeMenu.addItems(withTitles: [
            L("settings.scheme.ewts"), L("settings.scheme.qwerty"), L("settings.scheme.otani"),
            L("settings.scheme.dzongkha"), L("settings.scheme.prc"), L("settings.scheme.prc_ascii"),
        ])
        schemeMenu.target = self
        schemeMenu.action = #selector(schemeChanged)
        startMode.addItems(withTitles: [L("settings.start.tibetan"), L("settings.start.latin")])
        languageMenu.addItems(
            withTitles: [L("settings.language.system")] + Localisation.languages.map(\.name))
        languageMenu.target = self
        languageMenu.action = #selector(languageChanged)
        styleMenu.addItems(withTitles: StyleID.allCases.map(\.title))
        styleMenu.target = self
        styleMenu.action = #selector(styleChanged)
        startMode.target = self
        startMode.action = #selector(startChanged)
        sanskrit.target = self
        sanskrit.action = #selector(toggleSanskrit)
        accents.target = self
        accents.action = #selector(toggleAccents)
        toolbarBox.target = self
        toolbarBox.action = #selector(toggleToolbarBox)
        dictionaryWebsite.target = self
        dictionaryWebsite.action = #selector(toggleDictionaryWebsite)
        debug.target = self
        debug.action = #selector(toggleDebug)
        showLog.target = self
        showLog.action = #selector(revealLog)
        background.target = self
        background.action = #selector(toggleBackground)
        auto.target = self
        auto.action = #selector(toggleAuto)
        pre.target = self
        pre.action = #selector(togglePre)
        approval.target = self
        approval.action = #selector(openLoginItems)
        checkNow.target = self
        checkNow.action = #selector(checkTapped)
        aboutButton.target = self
        aboutButton.action = #selector(showAboutWindow)
        status.font = .systemFont(ofSize: 11)
        status.preferredMaxLayoutWidth = 390
        result.font = .systemFont(ofSize: 11)

        fillContent(w)
        // Where the user left it; else centred.
        if !w.setFrameUsingName("TTimeSettings") { w.center() }
        w.setFrameAutosaveName("TTimeSettings")
        window = w
    }

    /// Builds both columns in the current style and puts them in the window.
    private func fillContent(_ w: NSWindow) {
        let t = Theme.current
        wrapping = []
        status.textColor = t.consumer ? t.secondaryText : .secondaryLabelColor
        result.textColor = t.consumer ? t.secondaryText : .secondaryLabelColor
        wrapping.append(status)

        let check = NSStackView(views: [checkNow, result])
        check.spacing = 10
        let logRow = NSStackView(views: [debug, showLog])
        logRow.spacing = 10

        let typing: [NSView] = [
            heading(L("settings.heading.typing")),
            labelled(L("settings.label.output_form"), output),
            labelled(L("settings.label.keyboard"), schemeMenu),
            labelled(L("settings.label.start_in"), startMode),
            // The Look picker is unplugged: killme is the only look for now.
            // labelled("Look of the toolbar and panels:", styleMenu),
            sanskrit,
            accents,
            labelled(L("settings.label.language"), languageMenu),
            note(L("settings.language.restart")),
        ]
        let dictionary: [NSView] = [
            heading(L("settings.heading.dictionary")),
            dictionaryWebsite,
            note(L("settings.dictionary.note")),
        ]
        let updates: [NSView] = [
            heading(L("settings.heading.updates")), background, status, approval, auto, pre, check,
        ]
        let other: [NSView] = [heading(L("settings.heading.other")), toolbarBox, logRow, aboutButton]

        let stack = NSStackView()
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 9
        let inset: CGFloat = t.consumer ? 28 : 24
        stack.edgeInsets = NSEdgeInsets(top: 22, left: inset, bottom: 24, right: inset)
        stack.translatesAutoresizingMaskIntoConstraints = false
        let sections = [typing, dictionary, updates, other]
        for (i, section) in sections.enumerated() {
            if i > 0 {
                // A hairline between sections, with room on either side.
                let rule = NSBox()
                rule.boxType = .separator
                if let last = stack.arrangedSubviews.last { stack.setCustomSpacing(18, after: last) }
                stack.addArrangedSubview(rule)
                rule.widthAnchor.constraint(equalTo: stack.widthAnchor, constant: -2 * inset).isActive = true
                stack.setCustomSpacing(16, after: rule)
            }
            for v in section {
                if v.superview != nil { v.removeFromSuperview() }
                stack.addArrangedSubview(v)
            }
            // A note belongs to the control above it: less space before it.
            for (j, v) in section.enumerated() where j > 0 && wrapping.contains(where: { $0 === v }) {
                stack.setCustomSpacing(3, after: section[j - 1])
            }
            stack.setCustomSpacing(12, after: section[0])
        }
        for n in wrapping {
            n.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
            n.widthAnchor.constraint(lessThanOrEqualTo: stack.widthAnchor, constant: -2 * inset).isActive = true
        }

        let doc = TopFlippedView()
        doc.translatesAutoresizingMaskIntoConstraints = false
        doc.addSubview(stack)
        NSLayoutConstraint.activate([
            stack.leadingAnchor.constraint(equalTo: doc.leadingAnchor),
            stack.trailingAnchor.constraint(equalTo: doc.trailingAnchor),
            stack.topAnchor.constraint(equalTo: doc.topAnchor),
            stack.bottomAnchor.constraint(equalTo: doc.bottomAnchor),
        ])
        let settings = NSScrollView()
        settings.hasVerticalScroller = true
        settings.hasHorizontalScroller = false
        settings.autohidesScrollers = true
        settings.borderType = .noBorder
        settings.documentView = doc
        settings.drawsBackground = t.consumer
        settings.backgroundColor = t.paper
        settings.setAccessibilityLabel(L("settings.accessibility.label"))
        let clip = settings.contentView
        NSLayoutConstraint.activate([
            doc.leadingAnchor.constraint(equalTo: clip.leadingAnchor),
            doc.trailingAnchor.constraint(equalTo: clip.trailingAnchor),
            doc.topAnchor.constraint(equalTo: clip.topAnchor),
        ])

        let columns = SettingsColumns()
        columns.settingsInset = inset
        columns.wrapping = wrapping
        columns.settings = settings
        columns.addSubview(settings)
        let about = AboutColumn.makeScrollView(target: self, open: #selector(openLink(_:)))
        columns.addSubview(about)
        columns.about = about
        columns.onCollapseChange = { [weak self] collapsed in
            self?.aboutButton.isHidden = !collapsed
            if !collapsed { self?.aboutWindow?.close() }
        }
        aboutButton.isHidden = true
        // The company green on the checkboxes where macOS honours a tint.
        // (The tint would colour the title too; the title keeps the text colour.)
        for b in [sanskrit, accents, dictionaryWebsite, background, auto, pre, toolbarBox, debug] {
            b.contentTintColor = t.consumer ? Theme.brandFill : nil
            b.attributedTitle = NSAttributedString(
                string: b.title,
                attributes: [
                    .font: NSFont.systemFont(ofSize: 13),
                    .foregroundColor: t.consumer ? t.ink : NSColor.labelColor,
                ])
        }
        w.contentView = columns
        self.columns = columns
        columns.needsLayout = true
    }

    /// The About column on its own, for a window too narrow to show it beside the settings.
    @objc private func showAboutWindow() {
        if aboutWindow == nil {
            let a = NSWindow(
                contentRect: NSRect(x: 0, y: 0, width: 380, height: min(720, (window?.frame.height ?? 720))),
                styleMask: [.titled, .closable, .resizable], backing: .buffered, defer: false)
            a.title = L("about.title")
            a.isReleasedWhenClosed = false
            a.contentMinSize = NSSize(width: 340, height: 300)
            a.contentView = AboutColumn.makeScrollView(target: self, open: #selector(openLink(_:)))
            aboutWindow = a
            if let parent = window {
                a.setFrameTopLeftPoint(NSPoint(x: parent.frame.maxX + 12, y: parent.frame.maxY))
            } else {
                a.center()
            }
        }
        aboutWindow?.makeKeyAndOrderFront(nil)
    }

    @objc private func openLink(_ sender: NSButton) {
        guard let s = sender.identifier?.rawValue, let url = URL(string: s) else { return }
        // Only the links the About column made: the project's pages and bundled licence files.
        if url.isFileURL || url.scheme == "https" { NSWorkspace.shared.open(url) }
    }

    func windowWillClose(_ notification: Notification) {
        aboutWindow?.close()
    }

    // MARK: Actions

    @objc private func outputChanged() { Prefs.precomposed = output.indexOfSelectedItem == 1 }
    @objc private func schemeChanged() { Prefs.scheme = max(0, schemeMenu.indexOfSelectedItem) }
    @objc private func styleChanged() {
        Prefs.style = StyleID.allCases[max(0, styleMenu.indexOfSelectedItem)]
        Theme.restyleAll()
    }
    @objc private func languageChanged() {
        let i = languageMenu.indexOfSelectedItem
        let tags = Localisation.languages.map(\.tag)
        Localisation.preference = i >= 1 && i <= tags.count ? tags[i - 1] : "system"
    }
    @objc private func startChanged() { Prefs.startLatin = startMode.indexOfSelectedItem == 1 }
    @objc private func toggleSanskrit() { Prefs.sanskritSuggestions = sanskrit.state == .on }
    @objc private func toggleAccents() { Prefs.accentPalette = accents.state == .on }
    @objc private func toggleToolbarBox() {
        Toolbar.isHidden = toolbarBox.state == .off
        if Toolbar.isHidden { Toolbar.shared.hideNow() } else { Toolbar.shared.show(Toolbar.shared.state) }
    }
    @objc private func toggleDictionaryWebsite() {
        Prefs.dictionaryWebsite = dictionaryWebsite.state == .on
        DictionaryPanel.rebuild()
    }
    @objc private func toggleDebug() { Prefs.debugKeys = debug.state == .on }
    @objc private func revealLog() {
        let url = DebugLog.url
        if FileManager.default.fileExists(atPath: url.path) {
            NSWorkspace.shared.activateFileViewerSelecting([url])
        } else {
            NSWorkspace.shared.open(url.deletingLastPathComponent())
        }
    }

    private func refresh() {
        output.selectItem(at: Prefs.precomposed ? 1 : 0)
        schemeMenu.selectItem(at: max(0, Prefs.scheme))
        startMode.selectItem(at: Prefs.startLatin ? 1 : 0)
        languageMenu.selectItem(
            at: (Localisation.languages.firstIndex { $0.tag == Localisation.preference }).map { $0 + 1 } ?? 0)
        styleMenu.selectItem(at: StyleID.allCases.firstIndex(of: Prefs.style) ?? 0)
        sanskrit.state = Prefs.sanskritSuggestions ? .on : .off
        accents.state = Prefs.accentPalette ? .on : .off
        toolbarBox.state = Toolbar.isHidden ? .off : .on
        dictionaryWebsite.state = Prefs.dictionaryWebsite ? .on : .off
        debug.state = Prefs.debugKeys ? .on : .off
        background.state = UpdatePrefs.background ? .on : .off
        auto.state = UpdatePrefs.autoCheck ? .on : .off
        pre.state = UpdatePrefs.prereleases ? .on : .off
        var text = ""
        var needsApproval = false
        if UpdatePrefs.background {
            switch UpdateManager.shared.helperStatus {
            case .enabled:
                text = L("settings.updates.status_enabled")
            case .requiresApproval:
                text = L("settings.updates.status_needs_approval")
                needsApproval = true
            default: text = L("settings.updates.status_not_running")
            }
        } else {
            text = L("settings.updates.status_ask")
        }
        status.stringValue = text
        approval.isHidden = !needsApproval
    }

    @objc private func toggleBackground() {
        UpdatePrefs.background = background.state == .on
        UpdateManager.shared.syncHelper()
        refresh()
    }
    @objc private func togglePre() { UpdatePrefs.prereleases = pre.state == .on }
    @objc private func toggleAuto() { UpdatePrefs.autoCheck = auto.state == .on }
    @objc private func openLoginItems() { SMAppService.openSystemSettingsLoginItems() }
    @objc private func checkTapped() {
        result.stringValue = L("settings.updates.checking")
        UpdateManager.shared.check(manual: true) { [weak self] r in
            switch r {
            case .upToDate: self?.result.stringValue = L("settings.updates.up_to_date")
            case .available(let tag): self?.result.stringValue = L("settings.updates.available", ["tag": tag])
            case .failed: self?.result.stringValue = L("settings.updates.unreachable")
            }
        }
    }
}
