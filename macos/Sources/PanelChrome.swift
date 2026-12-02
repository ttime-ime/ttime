import Cocoa

/// The panels that share the tab bar, in tab order.
enum PanelTab: Int, CaseIterable {
    case symbols, stacker, dictionary

    var title: String {
        switch self {
        case .symbols: return L("tab.symbols")
        case .stacker: return L("tab.stacker")
        case .dictionary: return L("tab.dictionary")
        }
    }
}

/// What the symbols and stacker windows have in common: the tab bar, remembering
/// where they sit, and whether they are one column or two.
enum PanelTabs {
    /// The three panels are one navigator: the same width, the same height, the same
    /// position and the same header, so switching tabs changes only what is inside.
    /// They are always one column (the two-column layouts are no longer used).
    static var compact: Bool {
        get { true }
        set { _ = newValue }
    }

    /// The navigator's width when the user has not set one: fits the widest letter row
    /// (nine Marks cells + category rail) for the active theme.
    static var defaultWidth: CGFloat {
        // Brutalist: 9×40 + 8×2 + 92 + 8 + 44 insets = 520.
        // Bubblegum: 9×42 + 8×4 + 88 + 8 + 44 insets = 550.
        // GreenTea: 9×40 + 8×3 + 88 + 8 + 44 insets = 524.
        switch Theme.current.id {
        case .bubblegum: return 550
        case .brutal, .killme: return 520
        case .greentea, .vessel: return 524
        }
    }
    /// The widest the grip may make the navigator.
    static let maximumWidth: CGFloat = 1100

    /// The navigator's width, the same for every tab: the user's when they have dragged
    /// the grip, else the default. Tabs lay out to it (Symbols adds columns, the Stacker's
    /// picture and composition grow).
    static var width: CGFloat {
        let remembered = draggingWidth ?? CGFloat(UserDefaults.standard.double(forKey: widthKey))
        let w = remembered > 0 ? remembered : defaultWidth
        return min(max(w, minimumWidth()), maximumWidth)
    }

    /// The narrowest the navigator may be: the Stacker's widest letter row (its rows are
    /// phonetic, so they do not wrap), and never under 440.
    static func minimumWidth() -> CGFloat {
        if let m = cachedMinimumWidth { return m }
        // Building the Stacker to measure it reads `width`, which asks here again.
        if measuringWidth { return defaultWidth }
        measuringWidth = true
        defer { measuringWidth = false }
        let rows = StackerPanel.shared.naturalContentWidth + insets.left + insets.right
        let m = min(defaultWidth, max(440, ceil(rows)))
        cachedMinimumWidth = m
        return m
    }
    private static var cachedMinimumWidth: CGFloat?
    private static var measuringWidth = false
    private static let widthKey = "NavigatorWidth.shared"

    /// Headers stretch across the content; their width follows the window's.
    private static let headerWidths = NSHashTable<NSLayoutConstraint>.weakObjects()

    /// The window's width changed: headers follow (the tabs lay out their own content).
    static func widthChanged() {
        for c in headerWidths.allObjects { c.constant = innerWidth }
    }

    /// The Stacker's picture and composition share the content width, half each.
    static var composeColumnWidth: CGFloat {
        floor((innerWidth - Theme.current.composeGutter) / 2)
    }
    /// Horizontal content margins are shared; compose themes use a tighter top inset.
    static var insets: NSEdgeInsets {
        Theme.current.usesComposeLayout
            ? NSEdgeInsets(
                top: Theme.current.bubblegum ? 12 : 12, left: 22,
                bottom: Theme.current.bubblegum ? 16 : 20, right: 22)
            : NSEdgeInsets(top: 20, left: 22, bottom: 20, right: 22)
    }
    static var innerWidth: CGFloat { width - insets.left - insets.right }
    /// Where the navigator sits; shared, so opening any tab puts it in the same place.
    static let originKey = "NavigatorTopLeft"

    /// The one height every tab shares, as the user last left it.
    private static let heightKey = "NavigatorHeight.shared"
    /// Before tabs shared one size, each remembered its own; the Stacker's was the
    /// one people sized, so it seeds the shared height.
    private static let legacyStackerHeightKey = "NavigatorHeight.1"

    /// Visible height available for a floating panel on the main screen.
    static func availableHeight(on screen: NSScreen? = NSScreen.main) -> CGFloat {
        (screen ?? NSScreen.screens.first)?.visibleFrame.height ?? 900
    }

    /// The shortest the window may be: tall enough for every tab to be usable (the
    /// Stacker's composition and a few rows of letters, as a rule).
    static func minimumHeight() -> CGFloat {
        if let m = cachedMinimum { return m }
        let pages: [NavigatorPage] = [SymbolsPanel.shared, StackerPanel.shared, DictionaryPanel.shared]
        let m = ceil(pages.map(\.pageMinimumHeight).max() ?? 360)
        cachedMinimum = m
        return m
    }
    private static var cachedMinimum: CGFloat?
    /// The tabs were rebuilt (a style change): measure again.
    static func forgetMeasurements() {
        cachedMinimum = nil
        cachedMinimumWidth = nil
    }

    /// The window's height, the same for every tab: the user's size when there is
    /// one, else the Stacker's natural height (the tallest tab), clamped to the screen.
    static func height() -> CGFloat {
        let floor = minimumHeight()
        var remembered = dragging ?? CGFloat(UserDefaults.standard.double(forKey: heightKey))
        if remembered <= 0 { remembered = CGFloat(UserDefaults.standard.double(forKey: legacyStackerHeightKey)) }
        let screen = availableHeight()
        // First time: tall enough for the answer and a good part of the letters (which
        // scroll), not the whole alphabet; the user's own size is remembered afterwards.
        let ideal = remembered > 0 ? remembered : min(StackerPanel.shared.naturalHeight, screen - 24, 780)
        return min(max(ideal, floor), max(floor, screen - 16))
    }

    /// The size being dragged to; written to the defaults once, when the mouse is released.
    private static var dragging: CGFloat?
    private static var draggingWidth: CGFloat?

    /// Called when a resize drag ends: remembers the size.
    static func commitDrag() {
        if let d = dragging { UserDefaults.standard.set(Double(d), forKey: heightKey) }
        if let w = draggingWidth { UserDefaults.standard.set(Double(w), forKey: widthKey) }
        dragging = nil
        draggingWidth = nil
    }

    /// The size the window takes for a drag to `wanted`, within the limits.
    static func proposed(_ wanted: NSSize) -> NSSize {
        let floor = minimumHeight()
        let screen = availableHeight()
        let h = min(max(wanted.height, floor), min(1400, max(floor, screen - 16)))
        let visibleWidth = (NSScreen.main ?? NSScreen.screens.first)?.visibleFrame.width ?? maximumWidth
        let w = min(max(wanted.width, minimumWidth()), min(maximumWidth, visibleWidth - 16))
        dragging = h
        draggingWidth = w
        return NSSize(width: w, height: h)
    }

    /// The same title, tabs and close button on every panel.
    static func makeHeader(selected: PanelTab, close: @escaping () -> Void) -> NSStackView {
        let t = Theme.current
        let tabs = makeBar(selected: selected)
        let spacer = NSView()
        spacer.setContentHuggingPriority(.init(1), for: .horizontal)
        let closeButton = BubbleButton(
            glyph: "✕", glyphSize: t.bubblegum ? 12 : (t.brutal ? 12 : 13),
            tip: L("panel.close.tip"), label: L("panel.close"), onClick: close)
        closeButton.quietChrome = t.usesComposeLayout
        closeButton.widthAnchor.constraint(equalToConstant: 28).isActive = true
        closeButton.heightAnchor.constraint(equalToConstant: 28).isActive = true
        var views: [NSView] = [tabs, spacer, closeButton]
        if t.brutal {
            // Single-line header: wordmark | navigation · close. No subtitle.
            let title = NSTextField(labelWithString: "T-Time")
            title.font = t.serif(28)
            title.textColor = t.ink
            title.setContentHuggingPriority(.required, for: .vertical)
            // Didot's line box sits low relative to visible caps; slight optical lift.
            let titleWrap = NSView()
            titleWrap.translatesAutoresizingMaskIntoConstraints = false
            title.translatesAutoresizingMaskIntoConstraints = false
            titleWrap.addSubview(title)
            NSLayoutConstraint.activate([
                title.leadingAnchor.constraint(equalTo: titleWrap.leadingAnchor),
                title.trailingAnchor.constraint(equalTo: titleWrap.trailingAnchor),
                title.centerYAnchor.constraint(equalTo: titleWrap.centerYAnchor, constant: -1),
                titleWrap.heightAnchor.constraint(equalToConstant: 28),
            ])
            let rule = RuleView(vertical: true)
            rule.heightAnchor.constraint(equalToConstant: 20).isActive = true
            views = [titleWrap, rule] + views
        } else if t.consumer {
            // The company's mark (tile and wordmark, no slogan) beside the tabs.
            let logo = NSImageView()
            logo.image = Bundle.main.image(
                forResource: Theme.systemIsDark
                    ? "toolbar-logo-\(t.assetStem)-dark" : "toolbar-logo-\(t.assetStem)")
            logo.imageScaling = .scaleProportionallyUpOrDown
            logo.setAccessibilityLabel(L("panel.logo.alt"))
            logo.translatesAutoresizingMaskIntoConstraints = false
            let aspect = logo.image.map { $0.size.width / max($0.size.height, 1) } ?? 3.18
            logo.heightAnchor.constraint(equalToConstant: 22).isActive = true
            logo.widthAnchor.constraint(equalToConstant: (22 * aspect).rounded()).isActive = true
            logo.setContentHuggingPriority(.required, for: .horizontal)
            let rule = RuleView(vertical: true)
            rule.heightAnchor.constraint(equalToConstant: 18).isActive = true
            views = [logo, rule] + views
        } else if t.bubblegum, Theme.bubblegumPawMotif {
            // Optional decorative paw (echoes toolbar wordmark); not interactive.
            let paw = NSTextField(labelWithString: "🐾")
            paw.font = NSFont.systemFont(ofSize: 11)
            paw.textColor = t.accent.withAlphaComponent(0.7)
            paw.setContentHuggingPriority(.required, for: .horizontal)
            paw.setAccessibilityElement(false)
            views = [tabs, spacer, paw, closeButton]
        }
        let header = NSStackView(views: views)
        header.alignment = .centerY
        header.spacing = t.usesComposeLayout ? 12 : 10
        let headerWidth = header.widthAnchor.constraint(equalToConstant: innerWidth)
        headerWidth.isActive = true
        headerWidths.add(headerWidth)
        if t.usesComposeLayout {
            header.heightAnchor.constraint(equalToConstant: t.bubblegum ? 32 : 34).isActive = true
        }
        return header
    }

    // MARK: Tabs

    /// The pills at the top of a panel. Custom, not NSSegmentedControl: these
    /// panels never become key, and native controls draw their selection grey then.
    static func makeBar(selected: PanelTab) -> NSStackView {
        let bar = TabBar()
        var buttons: [NSView] = []
        for tab in PanelTab.allCases {
            let b = BubbleButton(
                glyph: tab.title, glyphSize: 13,
                tip: tab == selected ? tab.title : L("panel.tab.tip", ["tab": tab.title]),
                label: L("panel.tab.label", ["tab": tab.title])
            ) {
                guard tab != selected else { return }
                Navigator.shared.show(tab)
            }
            b.filled = tab == selected
            let t = Theme.current
            if t.brutal {
                b.look = .heading
                b.glyphSize = 16
            } else if t.bubblegum || t.consumer {
                b.look = .heading
                b.glyphSize = 13
            }
            b.heightAnchor.constraint(equalToConstant: t.bubblegum || t.brutal ? 28 : (t.consumer ? 26 : 30)).isActive =
                true
            b.widthAnchor.constraint(greaterThanOrEqualToConstant: t.brutal ? 20 : (t.consumer ? 76 : 82)).isActive =
                true
            buttons.append(b)
        }
        for b in buttons { bar.addArrangedSubview(b) }
        if Theme.current.consumer {
            // A segmented control: the tabs sit in one soft-mint track.
            let t = Theme.current
            bar.edgeInsets = NSEdgeInsets(top: 2, left: 2, bottom: 2, right: 2)
            bar.wantsLayer = true
            bar.layer?.cornerRadius = t.actionRadius + 2
            bar.layer?.backgroundColor = bar.resolved(t.tile)
            bar.layer?.borderWidth = 1
            bar.layer?.borderColor = bar.resolved(t.separator)
        }
        bar.spacing = Theme.current.bubblegum ? 6 : (Theme.current.brutal ? 14 : (Theme.current.consumer ? 2 : 5))
        return bar
    }

    // MARK: Position

    /// The top-left is what is remembered: a window grows and shrinks downwards.
    static func topLeft(of panel: NSPanel) -> NSPoint { NSPoint(x: panel.frame.minX, y: panel.frame.maxY) }

    static func save(_ panel: NSPanel, key: String) {
        guard panel.isVisible else { return }
        UserDefaults.standard.set(NSStringFromPoint(topLeft(of: panel)), forKey: key)
    }

    /// Puts a hidden panel at `topLeft`, else where it was last, else in the middle.
    static func place(_ panel: NSPanel, key: String, topLeft: NSPoint?) {
        let size = panel.frame.size
        var tl: NSPoint
        if let t = topLeft {
            tl = t
        } else if let saved = UserDefaults.standard.string(forKey: key),
            NSScreen.screens.contains(where: { $0.visibleFrame.contains(NSPointFromString(saved)) })
        {
            tl = NSPointFromString(saved)
        } else {
            let area = (NSScreen.main ?? NSScreen.screens[0]).visibleFrame
            tl = NSPoint(x: area.midX - size.width / 2, y: area.midY + size.height / 2)
        }
        panel.setFrame(
            fit(NSRect(x: tl.x, y: tl.y - size.height, width: size.width, height: size.height)), display: false)
    }

    /// Resizes keeping the top-left corner (and the window on screen).
    static func setSize(_ panel: NSPanel, _ size: NSSize) {
        let tl = topLeft(of: panel)
        panel.setFrame(
            fit(NSRect(x: tl.x, y: tl.y - size.height, width: size.width, height: size.height)),
            display: panel.isVisible)
        panel.invalidateShadow()
    }

    /// Slides a frame back inside the visible part of the screen it mostly sits on.
    static func fit(_ r: NSRect) -> NSRect {
        let screen =
            NSScreen.screens.max { a, b in
                let ia = a.visibleFrame.intersection(r)
                let ib = b.visibleFrame.intersection(r)
                return ia.width * ia.height < ib.width * ib.height
            } ?? NSScreen.main
        guard let v = screen?.visibleFrame else { return r }
        var f = r
        if f.maxX > v.maxX { f.origin.x = v.maxX - f.width }
        if f.minX < v.minX { f.origin.x = v.minX }
        if f.maxY > v.maxY { f.origin.y = v.maxY - f.height }
        if f.minY < v.minY { f.origin.y = v.minY }
        return f
    }
}

/// The row of tab pills; a class of its own so a panel's bar can be found.
final class TabBar: NSStackView {}

extension NSStackView {
    /// Replaces the arranged views. The ones that are dropped leave the window
    /// altogether, so a view can move between two stacks.
    func arrange(_ views: [NSView]) {
        for v in arrangedSubviews {
            removeArrangedSubview(v)
            v.removeFromSuperview()
        }
        for v in views { addArrangedSubview(v) }
    }
}

/// A grip in the bottom-right corner. The panels are borderless and never key, so
/// there is no native resize edge; this does it in screen coordinates, like
/// `DraggableView` does the moving. The panel decides what size it will accept
/// (`constrain`), which is how the stacker snaps between one and two columns.
final class ResizeGrip: NSView {
    /// Turns the size the mouse asks for into the size the window takes.
    var constrain: ((NSSize) -> NSSize)?
    /// The mouse was released (after the size is remembered).
    var ended: (() -> Void)?
    private var start: (mouse: NSPoint, frame: NSRect)?

    init() {
        super.init(frame: NSRect(x: 0, y: 0, width: 14, height: 14))
        translatesAutoresizingMaskIntoConstraints = false
        widthAnchor.constraint(equalToConstant: 14).isActive = true
        heightAnchor.constraint(equalToConstant: 14).isActive = true
        toolTip = L("panel.resize.tip")
        setAccessibilityLabel(L("panel.resize.label"))
    }
    required init?(coder: NSCoder) { fatalError() }

    override var mouseDownCanMoveWindow: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

    override func resetCursorRects() {
        addCursorRect(bounds, cursor: .crosshair)
    }

    override func draw(_ dirtyRect: NSRect) {
        (Theme.current.bubblegum ? StackerPanel.pinkStrong : Theme.current.mutedText).setStroke()
        let path = NSBezierPath()
        path.lineWidth = 1.6
        path.lineCapStyle = .round
        for i in 0..<3 {
            let o = CGFloat(3 + i * 4)
            path.move(to: NSPoint(x: bounds.maxX - o, y: 2))
            path.line(to: NSPoint(x: bounds.maxX - 2, y: o))
        }
        path.stroke()
    }

    override func mouseDown(with event: NSEvent) {
        guard let window = window else { return }
        start = (NSEvent.mouseLocation, window.frame)
    }

    override func mouseDragged(with event: NSEvent) {
        guard let window = window, let start = start else { return }
        let now = NSEvent.mouseLocation
        // Screen y points up: dragging down makes the window taller.
        let wanted = NSSize(
            width: start.frame.width + now.x - start.mouse.x,
            height: start.frame.height - (now.y - start.mouse.y))
        let size = constrain?(wanted) ?? wanted
        guard size != window.frame.size else { return }
        window.setFrame(
            NSRect(
                x: start.frame.minX, y: start.frame.maxY - size.height,
                width: size.width, height: size.height), display: true)
        window.invalidateShadow()
    }

    override func mouseUp(with event: NSEvent) {
        start = nil
        PanelTabs.commitDrag()
        ended?()
    }
}
