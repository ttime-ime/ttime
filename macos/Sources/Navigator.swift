import Cocoa

/// What the Navigator needs from each of its tabs (Symbols, Stacker, Dictionary).
/// A tab builds its content once; the Navigator puts it in the one window.
protocol NavigatorPage: AnyObject {
    /// The tab's content: its header and body, without a window, background or grip.
    func pageView() -> NSView
    /// The page is in the window, which is `size`; about to be seen. The width may
    /// have changed while another tab was on show.
    func pageWillShow(size: NSSize)
    /// The window is now `size` (the grip is being dragged).
    func pageDidResize(size: NSSize)
    /// The grip was let go at `size` (a page that lays out slowly does it now).
    func pageDidFinishResize(size: NSSize)
    /// The shortest window at which the page is still usable.
    var pageMinimumHeight: CGFloat { get }
}

extension NavigatorPage {
    func pageDidFinishResize(size: NSSize) {}
}

/// A window that takes the keyboard only for the Dictionary tab (its search field
/// and its page), never for Symbols or the Stacker, whose keys come through the
/// input method so the document keeps the caret. It never activates T-Time's own
/// application, so the document's application stays frontmost.
final class NavigatorWindow: NSPanel {
    var allowsKey: () -> Bool = { false }
    override var canBecomeKey: Bool { allowsKey() }

    /// Escape closes; Tab switches tabs. Both are taken here before the page
    /// (which would otherwise steal Tab for its own focus cycle).
    var onEscape: (() -> Void)?
    var onTab: (() -> Void)?
    override func sendEvent(_ event: NSEvent) {
        if event.type == .keyDown {
            let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
            if flags.isEmpty || flags == .shift {
                if event.keyCode == 53, let onEscape = onEscape {
                    onEscape()
                    return
                }
                if event.keyCode == 48, let onTab = onTab {
                    onTab()
                    return
                }
            }
        }
        super.sendEvent(event)
    }

    /// T-Time has no menu bar, so nothing maps Command+V and friends to the
    /// editing actions; do it here, for the page's focused field.
    override func performKeyEquivalent(with event: NSEvent) -> Bool {
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        guard flags.contains(.command), !flags.contains(.option), !flags.contains(.control),
            let key = event.charactersIgnoringModifiers?.lowercased()
        else {
            return super.performKeyEquivalent(with: event)
        }
        let action: Selector?
        switch (key, flags.contains(.shift)) {
        case ("v", false): action = #selector(NSText.paste(_:))
        case ("c", false): action = #selector(NSText.copy(_:))
        case ("x", false): action = #selector(NSText.cut(_:))
        case ("a", false): action = #selector(NSText.selectAll(_:))
        case ("z", false): action = Selector(("undo:"))
        case ("z", true): action = Selector(("redo:"))
        default: action = nil
        }
        if let action = action, NSApp.sendAction(action, to: nil, from: self) { return true }
        return super.performKeyEquivalent(with: event)
    }
}

/// The one floating window that holds Symbols, the Stacker and the Dictionary as
/// tabs. It has one size and one place: switching tabs changes only what is inside,
/// the way a browser's tabs do. The window, its background, its resize grip, where
/// it sits and how tall it is all belong here; each tab owns only its content.
final class Navigator: NSObject {
    static var shared = Navigator()

    private(set) var window: NavigatorWindow?
    /// The tab on show (or last shown, when hidden).
    private(set) var current: PanelTab = .symbols
    private var frameView: DraggableView!
    private var grip: ResizeGrip!
    private var pageView: NSView?
    private var pendingClose: DispatchWorkItem?
    /// Whether you have clicked into the Dictionary since it opened. Then it stays until
    /// you close it, instead of going when the document loses focus: you were reading it.
    private(set) var engaged = false

    var isVisible: Bool { window?.isVisible ?? false }
    func isShowing(_ tab: PanelTab) -> Bool { isVisible && current == tab }
    /// Whether the Dictionary's page, not the document, has the keyboard.
    var hasKeyboard: Bool { window?.isKeyWindow ?? false }

    private func page(_ tab: PanelTab) -> NavigatorPage {
        switch tab {
        case .symbols: return SymbolsPanel.shared
        case .stacker: return StackerPanel.shared
        case .dictionary: return DictionaryPanel.shared
        }
    }

    // MARK: Showing

    /// Shows `tab`: opens the window (where it was, or at `topLeft`) or, if it is open,
    /// changes what is inside it.
    func show(_ tab: PanelTab, topLeft: NSPoint? = nil) {
        pendingClose?.cancel()
        let window = ensureWindow()
        let wasVisible = window.isVisible
        // Leaving the Dictionary: give the keyboard back to the document.
        if wasVisible, current == .dictionary, tab != .dictionary, window.isKeyWindow {
            NSWorkspace.shared.frontmostApplication?.activate(options: [])
        }
        if !wasVisible { engaged = false }
        install(tab)
        let size = NSSize(width: PanelTabs.width, height: PanelTabs.height())
        PanelTabs.setSize(window, size)
        PanelTabs.widthChanged()
        page(tab).pageWillShow(size: size)
        if !wasVisible { PanelTabs.place(window, key: PanelTabs.originKey, topLeft: topLeft) }
        window.orderFrontRegardless()
        window.invalidateShadow()
    }

    /// Puts a tab's content in the window, in place of the last one.
    private func install(_ tab: PanelTab) {
        let view = page(tab).pageView()
        current = tab
        window?.isMovableByWindowBackground = tab != .dictionary
        window?.setAccessibilityLabel(L("panel.window_label", ["tab": tab.title]))
        guard view !== pageView else { return }
        pageView?.removeFromSuperview()
        pageView = view
        view.translatesAutoresizingMaskIntoConstraints = false
        frameView.addSubview(view, positioned: .below, relativeTo: grip)
        // The far edges give way so a window mid-resize never fights a fixed-size control.
        let trailing = view.trailingAnchor.constraint(equalTo: frameView.trailingAnchor)
        let bottom = view.bottomAnchor.constraint(equalTo: frameView.bottomAnchor)
        trailing.priority = .defaultHigh
        bottom.priority = .defaultHigh
        NSLayoutConstraint.activate([
            view.leadingAnchor.constraint(equalTo: frameView.leadingAnchor),
            view.topAnchor.constraint(equalTo: frameView.topAnchor),
            trailing, bottom,
        ])
    }

    func close() {
        pendingClose?.cancel()
        guard let window = window, window.isVisible else { return }
        // If the Dictionary had the keyboard, give it back to the document's application.
        let host = window.isKeyWindow ? NSWorkspace.shared.frontmostApplication : nil
        window.orderOut(nil)
        host?.activate(options: [])
    }

    /// Tab (and Shift+Tab is the same): the next tab.
    func cycle() {
        let all = PanelTab.allCases
        show(all[(current.rawValue + 1) % all.count])
    }

    /// Closes shortly after the document loses focus; moving between fields sends a
    /// deactivate then an activate, and `cancelClose` cancels it. Not while you are
    /// reading the Dictionary (you clicked into it).
    func scheduleClose() {
        guard isVisible, !(current == .dictionary && engaged) else { return }
        pendingClose?.cancel()
        let work = DispatchWorkItem { [weak self] in
            guard let self = self, self.window?.isKeyWindow != true else { return }
            self.window?.orderOut(nil)
        }
        pendingClose = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.6, execute: work)
    }

    func cancelClose() { pendingClose?.cancel() }

    /// Builds the window again in the current style, showing what it showed, where it was.
    static func rebuild() {
        let old = shared
        let wasVisible = old.isVisible
        let tl = old.window.map { PanelTabs.topLeft(of: $0) }
        old.pendingClose?.cancel()
        old.window?.orderOut(nil)
        let new = Navigator()
        new.current = old.current
        shared = new
        if wasVisible { new.show(old.current, topLeft: tl) }
    }

    /// A tab rebuilt its content (a setting changed): show the new one if it is on show.
    func reload(_ tab: PanelTab) {
        guard isShowing(tab), let window = window else { return }
        let tl = PanelTabs.topLeft(of: window)
        pageView?.removeFromSuperview()
        pageView = nil
        show(tab, topLeft: tl)
    }

    // MARK: Building

    private func ensureWindow() -> NavigatorWindow {
        if let window = window { return window }
        let t = Theme.current
        frameView = DraggableView()
        frameView.wantsLayer = true
        frameView.layer?.backgroundColor = frameView.resolved(t.paper)
        frameView.layer?.cornerRadius = t.panelRadius
        frameView.layer?.borderWidth = t.panelBorder
        frameView.layer?.borderColor = frameView.resolved(t.panelBorderColor)

        grip = ResizeGrip()
        grip.constrain = { [weak self] wanted in
            let size = PanelTabs.proposed(wanted)
            PanelTabs.widthChanged()
            if let self = self { self.page(self.current).pageDidResize(size: size) }
            return size
        }
        grip.ended = { [weak self] in
            guard let self = self, let window = self.window else { return }
            self.page(self.current).pageDidFinishResize(size: window.frame.size)
        }
        frameView.addSubview(grip)
        NSLayoutConstraint.activate([
            grip.trailingAnchor.constraint(equalTo: frameView.trailingAnchor, constant: -9),
            grip.bottomAnchor.constraint(equalTo: frameView.bottomAnchor, constant: -9),
        ])

        let window = NavigatorWindow(
            contentRect: NSRect(origin: .zero, size: NSSize(width: PanelTabs.width, height: 560)),
            styleMask: [.borderless, .nonactivatingPanel],
            backing: .buffered, defer: false)
        window.contentView = frameView
        window.allowsKey = { [weak self] in self?.current == .dictionary }
        window.onEscape = { [weak self] in self?.close() }
        window.onTab = { [weak self] in self?.cycle() }
        window.isFloatingPanel = true
        window.level = .floating
        window.hidesOnDeactivate = false
        window.isOpaque = false
        window.backgroundColor = .clear
        window.hasShadow = true
        window.appearance = t.appearance
        window.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        for name in [NSWindow.didMoveNotification, NSWindow.didResizeNotification] {
            NotificationCenter.default.addObserver(self, selector: #selector(moved), name: name, object: window)
        }
        NotificationCenter.default.addObserver(
            forName: NSWindow.didBecomeKeyNotification, object: window, queue: .main
        ) { [weak self] _ in
            self?.engaged = true
        }
        self.window = window
        return window
    }

    @objc private func moved(_ note: Notification) {
        guard let window = window else { return }
        PanelTabs.save(window, key: PanelTabs.originKey)
    }
}
