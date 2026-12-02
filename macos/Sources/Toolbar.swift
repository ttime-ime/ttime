import Cocoa

/// The content view of T-Time's floating panels. A click anywhere that is not on a
/// button drags the whole window. `isMovableByWindowBackground` is not enough: it
/// does not fire when the click lands on a subview such as the logo, so the drag
/// is done here, in screen coordinates, and works while the panel is not key.
/// A view inside a `DraggableView` that handles its own mouse events (the
/// dictionary's web view), so a click on it is not a window drag.
protocol OwnsMouse: NSView {}

final class DraggableView: NSView {
    private var dragStart: (mouse: NSPoint, origin: NSPoint)?

    override var mouseDownCanMoveWindow: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }

    override func hitTest(_ point: NSPoint) -> NSView? {
        guard let hit = super.hitTest(point) else { return nil }
        var v: NSView? = hit
        while let view = v, view !== self {
            // Buttons and the grip keep their clicks.
            if view is NSButton || view is ResizeGrip || view is OwnsMouse { return hit }
            v = view.superview
        }
        return self
    }

    override func mouseDown(with event: NSEvent) {
        guard let window = window else { return }
        dragStart = (NSEvent.mouseLocation, window.frame.origin)
    }

    override func mouseDragged(with event: NSEvent) {
        guard let window = window, let start = dragStart else { return }
        let now = NSEvent.mouseLocation
        window.setFrameOrigin(
            NSPoint(
                x: start.origin.x + now.x - start.mouse.x,
                y: start.origin.y + now.y - start.mouse.y))
    }

    override func mouseUp(with event: NSEvent) { dragStart = nil }
}

/// T-Time's floating toolbar: a bubblegum-pink bar with the logo, the
/// Tibetan/Latin mode (with lock), and buttons for the symbols table and the
/// stacker. The cat paw of the logo hangs below the bar. A non-activating panel,
/// so clicking it never takes focus from the document being edited.
///
/// It looks the same in light and dark mode on purpose: pink and plum are the
/// brand. One panel serves every client application; the active controller sets
/// the actions below and tells it the current state.
final class Toolbar: NSObject {
    static let shared = Toolbar()

    /// Draws the toolbar again in the current style, where it was.
    func rebuild() {
        let wasVisible = panel?.isVisible ?? false
        panel?.orderOut(nil)
        panel = nil
        if wasVisible { show(state) }
    }

    struct State: Equatable {
        var latin: Bool
        var locked: Bool
    }

    // Brand colours, from visual_design/logos/toolbar_logo.svg.
    static let bar = NSColor(srgbRed: 0xE4 / 255, green: 0xBB / 255, blue: 0xC5 / 255, alpha: 1)
    static let plum = NSColor(srgbRed: 0xA8 / 255, green: 0x44 / 255, blue: 0x5F / 255, alpha: 1)
    static let cream = NSColor(srgbRed: 0xFE / 255, green: 0xE8 / 255, blue: 0xD4 / 255, alpha: 1)

    // The logo image is the artwork at 4 pixels per SVG unit. 1 unit = 0.58 pt.
    // The artwork is taller than the pink bar: the extra is the paw hanging
    // below it. Numbers are from the SVG (bar 59.07 high, image 66.93, 208 wide).
    private static let pointsPerUnit: CGFloat = 0.58
    /// Controls are scaled less than the logo, so they stay easy to click.
    private static let c: CGFloat = 0.7
    private static let imageSize = NSSize(width: 208 * pointsPerUnit, height: 66.9267 * pointsPerUnit)
    /// The brutalist logo (a tile and a wordmark), 3.7 : 1.
    private static let brutalLogo = NSSize(width: 92, height: 25)
    /// The GreenTea logo (the teacup tile and the T-TIME wordmark, no slogan), 3.18 : 1.
    private static let greenTeaLogo = NSSize(width: 70, height: 22)
    /// The Vessel logo (red tile and wordmark, no slogan), 2.76 : 1.
    private static let vesselLogo = NSSize(width: 61, height: 22)
    private static let barHeight: CGFloat = 59.0728 * pointsPerUnit

    /// Actions, set by the active controller. A nil action disables its control.
    var chooseMode: ((_ latin: Bool) -> Void)?
    var toggleLock: (() -> Void)?
    var openSymbols: (() -> Void)? { didSet { render() } }
    var openStacker: (() -> Void)? { didSet { render() } }
    var openDictionary: (() -> Void)? { didSet { render() } }

    private static let hiddenKey = "ToolbarHidden"
    private static let originKey = "ToolbarOrigin"
    private static let margin: CGFloat = 16

    /// The user can turn the toolbar off from the input menu.
    static var isHidden: Bool {
        get { UserDefaults.standard.bool(forKey: hiddenKey) }
        set { UserDefaults.standard.set(newValue, forKey: hiddenKey) }
    }

    private(set) var state = State(latin: false, locked: false)
    private var panel: NSPanel?
    private var tibetanButton = NSButton()
    private var latinButton = NSButton()
    private var lockButton = NSButton()
    private var symbolsButton = NSButton()
    private var stackerButton = NSButton()
    private var dictionaryButton = NSButton()
    private var pendingHide: DispatchWorkItem?

    /// The panel's content, for rendering without showing it.
    var contentView: NSView? { ensurePanel().contentView }

    // MARK: Showing

    /// Shows the toolbar (unless the user turned it off) in the given state.
    func show(_ state: State) {
        pendingHide?.cancel()
        self.state = state
        guard !Self.isHidden else {
            hideNow()
            return
        }
        let panel = ensurePanel()
        render()
        if !panel.isVisible { place(panel) }
        panel.orderFrontRegardless()
        panel.invalidateShadow()
    }

    func update(_ state: State) {
        self.state = state
        render()
    }

    /// Hides shortly after, not at once: moving between fields or apps sends a
    /// deactivate then an activate, and hiding in between would flicker.
    func scheduleHide() {
        pendingHide?.cancel()
        let work = DispatchWorkItem { [weak self] in self?.panel?.orderOut(nil) }
        pendingHide = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4, execute: work)
    }

    func hideNow() {
        pendingHide?.cancel()
        panel?.orderOut(nil)
    }

    // MARK: Building

    private func ensurePanel() -> NSPanel {
        if let panel = panel { return panel }

        // The pink bar sits behind the logo and the controls. The logo image is
        // taller than the bar, so its paw hangs below the bar's edge.
        let bar = NSView()
        bar.wantsLayer = true
        let t = Theme.current
        // Brutalist and GreenTea share a flat, outlined bar; Bubblegum's paw hangs below it.
        let flat = !t.bubblegum
        bar.layer?.backgroundColor = bar.resolved(t.bar)
        bar.layer?.cornerRadius = flat ? t.toolbarRadius : 15 * Self.c
        if flat {
            bar.layer?.borderWidth = 1
            bar.layer?.borderColor = bar.resolved(t.consumer ? t.separator : t.controlBorder)
        }
        bar.translatesAutoresizingMaskIntoConstraints = false

        let logo = NSImageView()
        let logoName: String
        switch t.id {
        case .bubblegum: logoName = "toolbar-logo"
        case .brutal, .killme:
            logoName = "toolbar-logo-\(t.brutalStem)" + (Theme.systemIsDark ? "-dark" : "")
        case .greentea: logoName = Theme.systemIsDark ? "toolbar-logo-greentea-dark" : "toolbar-logo-greentea"
        case .vessel: logoName = Theme.systemIsDark ? "toolbar-logo-vessel-dark" : "toolbar-logo-vessel"
        }
        logo.image = Bundle.main.image(forResource: logoName)
        logo.imageScaling = .scaleProportionallyUpOrDown
        logo.setAccessibilityLabel("T-Time, Tibetan input method")
        logo.translatesAutoresizingMaskIntoConstraints = false

        tibetanButton = modeButton(
            "བོད", action: #selector(tibetanClicked),
            tip: "Tibetan (EWTS)", label: "Tibetan")
        latinButton = modeButton(
            "A", action: #selector(latinClicked),
            tip: "Latin: typed text passes through unchanged", label: "Latin")
        // A custom pill, not NSSegmentedControl: this panel never becomes key, and
        // native segmented controls draw their selection grey in a non-key window.
        let pill = NSStackView(views: [tibetanButton, latinButton])
        pill.orientation = .horizontal
        pill.spacing = 2 * Self.c
        pill.translatesAutoresizingMaskIntoConstraints = false
        let pillBox = NSView()
        pillBox.wantsLayer = true
        pillBox.layer?.cornerRadius = t.consumer ? t.actionRadius + 2 : (flat ? t.toolbarRadius : 12 * Self.c)
        pillBox.layer?.borderWidth = 1
        switch t.id {
        case .bubblegum:
            pillBox.layer?.borderColor = Self.plum.withAlphaComponent(0.4).cgColor
            pillBox.layer?.backgroundColor = Self.cream.withAlphaComponent(0.55).cgColor
        case .brutal, .killme:
            pillBox.layer?.borderColor = pillBox.resolved(t.controlBorder)
            pillBox.layer?.backgroundColor = NSColor.clear.cgColor
        case .greentea, .vessel:
            // A segmented control on a soft track.
            pillBox.layer?.borderColor = pillBox.resolved(t.separator)
            pillBox.layer?.backgroundColor = pillBox.resolved(t.tile)
        }
        pillBox.addSubview(pill)
        NSLayoutConstraint.activate([
            pill.leadingAnchor.constraint(equalTo: pillBox.leadingAnchor, constant: 2),
            pill.trailingAnchor.constraint(equalTo: pillBox.trailingAnchor, constant: -2),
            pill.topAnchor.constraint(equalTo: pillBox.topAnchor, constant: 2),
            pill.bottomAnchor.constraint(equalTo: pillBox.bottomAnchor, constant: -2),
        ])
        pillBox.setAccessibilityLabel("Input mode")

        lockButton = NSButton()
        lockButton.isBordered = false
        lockButton.imagePosition = .imageOnly
        lockButton.target = self
        lockButton.action = #selector(lockClicked)
        lockButton.setAccessibilityLabel("Lock the input mode")

        symbolsButton = toolButton(
            "༄", action: #selector(symbolsClicked),
            tip: "Symbols", label: "Symbols")
        stackerButton = toolButton(
            "ཀྵ", action: #selector(stackerClicked),
            tip: "Stacker", label: "Stacker")

        dictionaryButton = toolButton(
            "ཚིག", action: #selector(dictionaryClicked),
            tip: "Dictionary (looks up the selection or the last syllable online)", label: "Dictionary")

        let controls = NSStackView(views: [pillBox, lockButton, symbolsButton, stackerButton, dictionaryButton])
        controls.orientation = .horizontal
        controls.alignment = .centerY
        controls.spacing = 10 * Self.c
        controls.translatesAutoresizingMaskIntoConstraints = false

        let container = DraggableView()
        for v in [bar, logo, controls] { container.addSubview(v) }
        let logoSize =
            t.vessel ? Self.vesselLogo : t.greenTea ? Self.greenTeaLogo : (t.brutal ? Self.brutalLogo : Self.imageSize)
        let logoW = logoSize.width
        let logoH = logoSize.height
        NSLayoutConstraint.activate([
            logo.leadingAnchor.constraint(equalTo: container.leadingAnchor, constant: t.consumer ? 10 : (flat ? 8 : 0)),
            // Bubblegum hangs the paw below the bar; the flat styles centre the logo on it.
            flat
                ? logo.centerYAnchor.constraint(equalTo: bar.centerYAnchor)
                : logo.topAnchor.constraint(equalTo: container.topAnchor),
            flat
                ? container.bottomAnchor.constraint(equalTo: bar.bottomAnchor)
                : logo.bottomAnchor.constraint(equalTo: container.bottomAnchor),
            logo.widthAnchor.constraint(equalToConstant: logoW),
            logo.heightAnchor.constraint(equalToConstant: logoH),

            bar.leadingAnchor.constraint(equalTo: container.leadingAnchor),
            bar.topAnchor.constraint(equalTo: container.topAnchor),
            bar.heightAnchor.constraint(equalToConstant: flat ? 34 : Self.barHeight),
            bar.trailingAnchor.constraint(equalTo: container.trailingAnchor),

            controls.leadingAnchor.constraint(equalTo: logo.trailingAnchor, constant: flat ? 12 : 3),
            controls.centerYAnchor.constraint(equalTo: bar.centerYAnchor),
            bar.trailingAnchor.constraint(
                equalTo: controls.trailingAnchor, constant: flat ? (t.consumer ? 8 : 12) : 10),
        ])
        container.layoutSubtreeIfNeeded()

        let panel = NSPanel(
            contentRect: NSRect(origin: .zero, size: container.fittingSize),
            styleMask: [.borderless, .nonactivatingPanel],
            backing: .buffered, defer: false)
        panel.contentView = container
        panel.isFloatingPanel = true
        panel.level = .floating
        panel.hidesOnDeactivate = false
        panel.isOpaque = false
        panel.backgroundColor = .clear
        panel.hasShadow = true  // follows the artwork's outline, paw included
        panel.isMovableByWindowBackground = true
        panel.appearance = t.appearance
        panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        panel.setAccessibilityLabel("T-Time toolbar")
        NotificationCenter.default.addObserver(
            self, selector: #selector(panelMoved),
            name: NSWindow.didMoveNotification, object: panel)
        self.panel = panel
        render()
        return panel
    }

    private func modeButton(_ title: String, action: Selector, tip: String, label: String) -> NSButton {
        let b = NSButton(title: title, target: self, action: action)
        b.isBordered = false
        b.wantsLayer = true
        b.layer?.cornerRadius = 9 * Self.c
        b.toolTip = tip
        b.setAccessibilityLabel(label)
        b.translatesAutoresizingMaskIntoConstraints = false
        b.widthAnchor.constraint(greaterThanOrEqualToConstant: 44 * Self.c).isActive = true
        b.heightAnchor.constraint(equalToConstant: 30 * Self.c).isActive = true
        return b
    }

    private func toolButton(_ title: String, action: Selector, tip: String, label: String) -> NSButton {
        let b = NSButton(title: title, target: self, action: action)
        b.isBordered = false
        b.wantsLayer = true
        b.layer?.cornerRadius = 9 * Self.c
        let t = Theme.current
        if t.brutal {
            b.layer?.cornerRadius = t.actionRadius
            b.layer?.borderWidth = 1
            b.layer?.borderColor = b.resolved(t.controlBorder)
            b.layer?.backgroundColor = NSColor.clear.cgColor
        } else if t.consumer {
            b.layer?.cornerRadius = t.actionRadius
            b.layer?.borderWidth = 1
            b.layer?.borderColor = b.resolved(t.separator)
            b.layer?.backgroundColor = b.resolved(t.tile)
        } else {
            b.layer?.backgroundColor = Self.cream.withAlphaComponent(0.75).cgColor
        }
        b.attributedTitle = NSAttributedString(
            string: title,
            attributes: [
                .font: NSFont.systemFont(ofSize: 18 * Self.c),
                .foregroundColor: t.consumer ? Theme.brandInk : Self.tint(t),
            ])
        b.toolTip = tip
        b.setAccessibilityLabel(label)
        b.translatesAutoresizingMaskIntoConstraints = false
        b.widthAnchor.constraint(greaterThanOrEqualToConstant: 38 * Self.c).isActive = true
        b.heightAnchor.constraint(equalToConstant: 30 * Self.c).isActive = true
        return b
    }

    /// The colour of the toolbar's glyphs and its selected mode.
    private static func tint(_ t: Theme) -> NSColor {
        switch t.id {
        case .bubblegum: return plum
        case .brutal, .killme: return t.ink
        case .greentea, .vessel: return t.selection
        }
    }

    private func style(_ b: NSButton, selected: Bool) {
        let t = Theme.current
        b.layer?.backgroundColor = selected ? b.resolved(Self.tint(t)) : NSColor.clear.cgColor
        if t.brutal { b.layer?.cornerRadius = t.actionRadius }
        if t.consumer { b.layer?.cornerRadius = t.actionRadius }
        let idle = t.consumer ? t.secondaryText : Self.tint(t)
        b.attributedTitle = NSAttributedString(
            string: b.title,
            attributes: [
                .font: NSFont.systemFont(ofSize: 16 * Self.c, weight: .semibold),
                .foregroundColor: selected ? (t.brutal ? t.paper : NSColor.white) : idle,
            ])
        b.setAccessibilityValue(selected ? "selected" : "not selected")
    }

    private func render() {
        guard panel != nil else { return }
        style(tibetanButton, selected: !state.latin)
        style(latinButton, selected: state.latin)
        let symbol = state.locked ? "lock.fill" : "lock.open"
        lockButton.image = NSImage(systemSymbolName: symbol, accessibilityDescription: nil)
        let tint = Theme.current.consumer ? Theme.current.secondaryText : Self.tint(Theme.current)
        lockButton.contentTintColor = state.locked ? tint : tint.withAlphaComponent(0.6)
        lockButton.toolTip =
            state.locked
            ? "Locked: Shift taps do not switch, and \(state.latin ? "Latin" : "Tibetan") stays across fields and apps. The mode buttons still work. Click to unlock."
            : "Lock this mode across fields and apps (or double-tap left Shift)"
        symbolsButton.isEnabled = openSymbols != nil
        symbolsButton.alphaValue = openSymbols != nil ? 1 : 0.45
        stackerButton.isEnabled = openStacker != nil
        stackerButton.alphaValue = openStacker != nil ? 1 : 0.45
        dictionaryButton.isEnabled = openDictionary != nil
        dictionaryButton.alphaValue = openDictionary != nil ? 1 : 0.45
    }

    // MARK: Actions

    @objc private func tibetanClicked() {
        chooseMode?(false)
        render()
    }
    @objc private func latinClicked() {
        chooseMode?(true)
        render()
    }
    @objc private func lockClicked() { toggleLock?() }
    @objc private func symbolsClicked() { openSymbols?() }
    @objc private func stackerClicked() { openStacker?() }
    @objc private func dictionaryClicked() { openDictionary?() }

    // MARK: Position

    @objc private func panelMoved(_ note: Notification) {
        guard let panel = panel, panel.isVisible else { return }
        UserDefaults.standard.set(NSStringFromPoint(panel.frame.origin), forKey: Self.originKey)
    }

    /// Puts the panel where the user left it, or bottom right the first time,
    /// and pulls it back on screen if that screen has gone.
    private func place(_ panel: NSPanel) {
        let size = panel.frame.size
        var origin: NSPoint
        if let saved = UserDefaults.standard.string(forKey: Self.originKey) {
            origin = NSPointFromString(saved)
        } else {
            let area = (NSScreen.main ?? NSScreen.screens[0]).visibleFrame
            origin = NSPoint(x: area.maxX - size.width - Self.margin, y: area.minY + Self.margin)
        }
        let frame = NSRect(origin: origin, size: size)
        if !NSScreen.screens.contains(where: { $0.visibleFrame.intersects(frame) }) {
            let area = (NSScreen.main ?? NSScreen.screens[0]).visibleFrame
            origin = NSPoint(x: area.maxX - size.width - Self.margin, y: area.minY + Self.margin)
        }
        panel.setFrameOrigin(origin)
    }
}
