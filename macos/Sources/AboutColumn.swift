import Cocoa

/// What is true about T-Time whatever the style: version, platform, licences, sources
/// and credits. Each style presents it its own way; none of it is per style.
enum AboutFacts {
    static var version: String { UpdateManager.shared.currentVersion }

    static var platform: String {
        let v = ProcessInfo.processInfo.operatingSystemVersion
        let os = "macOS \(v.majorVersion).\(v.minorVersion)" + (v.patchVersion > 0 ? ".\(v.patchVersion)" : "")
        #if arch(arm64)
            return os + ", Apple silicon"
        #else
            return os + ", Intel"
        #endif
    }

    static let summary = "An input method for Tibetan (EWTS) and Sanskrit (IAST)."
    static let uninstall =
        "To uninstall, use the button below (it asks for your password), then log out and back in. Or remove T-Time under System Settings › Keyboard › Input Sources and delete T-Time.app from /Library/Input Methods (and T-Time Tools from Applications)."
    static let website = URL(string: "https://ttime-ime.github.io/site/")!
    static let repository = URL(string: "https://github.com/ttime-ime/ttime")!
    static let codeLicence =
        "T-Time’s code is licensed under MIT or Apache-2.0, at your option. Its illustrations and logos were made for T-Time and are not covered by that licence."

    /// Sources and bundled material, with the file or page that carries each one's terms.
    struct Credit {
        let text: String
        let link: (title: String, url: URL)?
    }

    static var credits: [Credit] {
        let out: [Credit] = [
            Credit(
                text: "Dictionary entries from Christian Steinert’s Tibetan–English dictionary.",
                link: ("dictionary.christian-steinert.de", URL(string: "https://dictionary.christian-steinert.de")!)),
            Credit(
                text:
                    "Sanskrit word list: headwords from Monier-Williams and Edgerton as digitised by the Cologne Digital Sanskrit Lexicon (CC BY-NC-SA 3.0), with counts from the Digital Corpus of Sanskrit (CC BY 4.0).",
                link: bundled("Terms of the word list", "iast-lexicon-README", "md")),
            Credit(
                text: "Noto Serif Tibetan, SIL Open Font License 1.1.",
                link: bundled("Font licence", "OFL-NotoSerifTibetan", "txt")),
            Credit(
                text: "Nunito, SIL Open Font License 1.1.",
                link: bundled("Font licence", "Fonts/OFL-Nunito", "txt")),
        ]
        return out
    }

    private static func bundled(_ title: String, _ name: String, _ ext: String) -> (String, URL)? {
        guard let url = Bundle.main.url(forResource: name, withExtension: ext) else { return nil }
        return (title, url)
    }
}

/// How a style presents the About column: its mark, its picture and its words.
/// Each style has a mark and a picture; GreenTea also has its own words.
struct AboutPresentation {
    var wordmark: NSImage?
    var wordmarkMaxWidth: CGFloat = 300
    var illustration: NSImage?
    var illustrationLabel = ""
    var headline: String?
    var subheadline: String?
    var body: String?
    var background: NSColor
    var heading: NSColor
    var text: NSColor
    var muted: NSColor
    var headlineFont: NSFont
    var artRadius: CGFloat = 0

    static func forTheme(_ t: Theme) -> AboutPresentation {
        switch t.id {
        case .greentea:
            let headlineFont =
                NSFont(name: "AvenirNext-DemiBold", size: 23) ?? .systemFont(ofSize: 23, weight: .semibold)
            return AboutPresentation(
                wordmark: Bundle.main.image(
                    forResource: Theme.systemIsDark ? "greentea-wordmark-dark" : "greentea-wordmark"),
                wordmarkMaxWidth: 300,
                illustration: art("about-greentea"),
                illustrationLabel:
                    "Two large hands in green suit sleeves cupped around five small people working with laptops, coffee, books and plants",
                headline: "You’re in good hands.",
                subheadline: "Connecting people through language.",
                body:
                    "T-Time brings Tibetan and Sanskrit typing together in one seamless experience, wherever life takes you.",
                background: dynamic(light: 0xEAF2ED, dark: 0x1D2A23),
                heading: Theme.brandInk,
                text: t.ink, muted: t.secondaryText,
                headlineFont: headlineFont, artRadius: t.artRadius)
        case .vessel:
            return AboutPresentation(
                wordmark: Bundle.main.image(
                    forResource: Theme.systemIsDark ? "vessel-wordmark-dark" : "vessel-wordmark"),
                wordmarkMaxWidth: 300,
                illustration: art("about-vessel"),
                illustrationLabel:
                    "A vast marble hall with red banners, a giant stone vessel on a stepped plinth, and people climbing the stairs",
                headline: "Beyond the self.",
                background: dynamic(light: 0xE6DDCB, dark: 0x221C1B),
                heading: Theme.brandInk,
                text: t.ink, muted: t.secondaryText,
                headlineFont: .systemFont(ofSize: 23, weight: .bold), artRadius: t.artRadius)
        case .bubblegum:
            return AboutPresentation(
                wordmark: Bundle.main.image(forResource: "toolbar-logo"), wordmarkMaxWidth: 180,
                illustration: art("about-bubblegum"),
                illustrationLabel:
                    "A cat-maid hugging a yak that carries a stack of books, under cherry blossom, with a Tibetan palace behind",
                background: t.paper, heading: t.ink, text: t.ink, muted: t.secondaryText,
                headlineFont: BubblegumFonts.ui(20, weight: .bold))
        case .brutal, .killme:
            return AboutPresentation(
                wordmark: Bundle.main.image(
                    forResource: "toolbar-logo-\(t.brutalStem)" + (Theme.systemIsDark ? "-dark" : "")),
                wordmarkMaxWidth: 180,
                illustration: art("about-\(t.brutalStem)"),
                illustrationLabel: t.killme
                    ? "Flat blocks of colour and photographs beside the words AESTHETIC OBJECT"
                    : "A lone figure sitting on a concrete bench in a vast brutalist courtyard under a cloudy sky",
                background: t.tile, heading: t.ink, text: t.ink, muted: t.secondaryText,
                headlineFont: t.serif(22))
        }
    }

    private static func art(_ name: String) -> NSImage? {
        Bundle.main.url(forResource: name, withExtension: "webp").flatMap { NSImage(contentsOf: $0) }
    }

    private static func dynamic(light: UInt32, dark: UInt32) -> NSColor {
        func c(_ hex: UInt32) -> NSColor {
            NSColor(
                srgbRed: CGFloat((hex >> 16) & 0xFF) / 255, green: CGFloat((hex >> 8) & 0xFF) / 255,
                blue: CGFloat(hex & 0xFF) / 255, alpha: 1)
        }
        return NSColor(name: nil) { $0.bestMatch(from: [.darkAqua, .aqua]) == .darkAqua ? c(dark) : c(light) }
    }
}

/// A top-left-origin view, so a scroll view's document starts at the top.
final class TopFlippedView: NSView {
    override var isFlipped: Bool { true }
}

/// The illustrated About column: the style's mark, picture and words, then the facts.
/// Lives in its own scroll view, which scrolls only when the window is too short.
enum AboutColumn {
    static let inset: CGFloat = 24
    static let maxArtWidth: CGFloat = 320

    static func makeScrollView(target: AnyObject, open: Selector) -> NSScrollView {
        let p = AboutPresentation.forTheme(Theme.current)
        let scroll = NSScrollView()
        scroll.hasVerticalScroller = true
        scroll.autohidesScrollers = true
        scroll.borderType = .noBorder
        scroll.drawsBackground = true
        scroll.backgroundColor = p.background
        scroll.setAccessibilityLabel("About T-Time")

        let doc = TopFlippedView()
        doc.translatesAutoresizingMaskIntoConstraints = false
        scroll.documentView = doc
        let clip = scroll.contentView
        NSLayoutConstraint.activate([
            doc.leadingAnchor.constraint(equalTo: clip.leadingAnchor),
            doc.trailingAnchor.constraint(equalTo: clip.trailingAnchor),
            doc.topAnchor.constraint(equalTo: clip.topAnchor),
        ])

        let stack = NSStackView()
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 10
        stack.edgeInsets = NSEdgeInsets(top: 22, left: inset, bottom: 24, right: inset)
        stack.translatesAutoresizingMaskIntoConstraints = false
        doc.addSubview(stack)
        NSLayoutConstraint.activate([
            stack.leadingAnchor.constraint(equalTo: doc.leadingAnchor),
            stack.trailingAnchor.constraint(equalTo: doc.trailingAnchor),
            stack.topAnchor.constraint(equalTo: doc.topAnchor),
            stack.bottomAnchor.constraint(equalTo: doc.bottomAnchor),
        ])
        let wide = { (v: NSView) in
            v.widthAnchor.constraint(equalTo: stack.widthAnchor, constant: -2 * inset).isActive = true
        }

        if let mark = p.wordmark, mark.size.height > 0 {
            let v = NSImageView(image: mark)
            v.imageScaling = .scaleProportionallyUpOrDown
            v.imageAlignment = .alignLeft
            v.setAccessibilityLabel("T-Time. Anywhere feels like home.")
            v.translatesAutoresizingMaskIntoConstraints = false
            stack.addArrangedSubview(v)
            aspect(v, mark.size, max: p.wordmarkMaxWidth, in: stack)
            stack.setCustomSpacing(20, after: v)
        } else {
            let title = label("T-Time", font: p.headlineFont, color: p.heading)
            stack.addArrangedSubview(title)
        }

        if let art = p.illustration, art.size.height > 0 {
            let v = NSImageView(image: art)
            v.imageScaling = .scaleProportionallyUpOrDown
            v.wantsLayer = true
            v.layer?.cornerRadius = p.artRadius
            v.layer?.masksToBounds = true
            v.setAccessibilityLabel(p.illustrationLabel)
            v.translatesAutoresizingMaskIntoConstraints = false
            stack.addArrangedSubview(v)
            aspect(v, art.size, max: maxArtWidth, in: stack)
            stack.setCustomSpacing(18, after: v)
        }

        if let h = p.headline {
            let l = wrapping(h, font: p.headlineFont, color: p.heading)
            stack.addArrangedSubview(l)
            wide(l)
            stack.setCustomSpacing(12, after: l)
        }
        if let s = p.subheadline {
            let l = wrapping(s, font: .systemFont(ofSize: 15, weight: .regular), color: p.text)
            stack.addArrangedSubview(l)
            wide(l)
        }
        if let b = p.body {
            let l = wrapping(b, font: .systemFont(ofSize: 13), color: p.muted)
            stack.addArrangedSubview(l)
            wide(l)
        }

        if p.headline != nil || p.body != nil {
            let rule = NSBox()
            rule.boxType = .separator
            stack.addArrangedSubview(rule)
            wide(rule)
            if let prev = stack.arrangedSubviews.dropLast().last { stack.setCustomSpacing(20, after: prev) }
            stack.setCustomSpacing(18, after: rule)
        }

        let aboutHeading = label(
            "About T-Time", font: .systemFont(ofSize: 15, weight: .semibold), color: p.heading)
        stack.addArrangedSubview(aboutHeading)
        stack.setCustomSpacing(8, after: aboutHeading)
        for line in ["Version \(AboutFacts.version)", AboutFacts.platform, AboutFacts.summary] {
            let l = wrapping(line, font: .systemFont(ofSize: 12), color: p.text)
            stack.addArrangedSubview(l)
            wide(l)
            stack.setCustomSpacing(3, after: l)
        }
        let repo = link("Source code: github.com/ttime-ime/ttime", AboutFacts.repository, p, target, open)
        stack.addArrangedSubview(repo)
        stack.setCustomSpacing(3, after: repo)
        let site = link("Website: ttime-ime.github.io/site", AboutFacts.website, p, target, open)
        stack.addArrangedSubview(site)
        stack.setCustomSpacing(8, after: site)
        let licence = wrapping(AboutFacts.codeLicence, font: .systemFont(ofSize: 11), color: p.muted)
        stack.addArrangedSubview(licence)
        wide(licence)
        stack.setCustomSpacing(8, after: licence)

        let un = wrapping(AboutFacts.uninstall, font: .systemFont(ofSize: 11), color: p.muted)
        stack.addArrangedSubview(un)
        wide(un)
        if Uninstaller.isAvailable {
            stack.setCustomSpacing(6, after: un)
            let b = NSButton(title: "Uninstall T-Time…", target: Uninstaller.shared, action: #selector(Uninstaller.run))
            b.bezelStyle = .rounded
            b.controlSize = .small
            stack.addArrangedSubview(b)
            stack.setCustomSpacing(16, after: b)
        } else {
            stack.setCustomSpacing(16, after: un)
        }

        let ack = label("Acknowledgements", font: .systemFont(ofSize: 12, weight: .semibold), color: p.text)
        stack.addArrangedSubview(ack)
        stack.setCustomSpacing(6, after: ack)
        for c in AboutFacts.credits {
            let l = wrapping(c.text, font: .systemFont(ofSize: 11), color: p.muted)
            stack.addArrangedSubview(l)
            wide(l)
            stack.setCustomSpacing(2, after: l)
            if let (title, url) = c.link {
                let b = link(title, url, p, target, open)
                stack.addArrangedSubview(b)
                stack.setCustomSpacing(9, after: b)
            }
        }
        return scroll
    }

    /// A picture as wide as the column (up to `max`) that keeps its shape.
    private static func aspect(_ v: NSView, _ size: NSSize, max: CGFloat, in stack: NSStackView) {
        let w = v.widthAnchor.constraint(equalTo: stack.widthAnchor, constant: -2 * inset)
        w.priority = .defaultHigh
        NSLayoutConstraint.activate([
            w,
            v.widthAnchor.constraint(lessThanOrEqualToConstant: max),
            v.heightAnchor.constraint(equalTo: v.widthAnchor, multiplier: size.height / size.width),
        ])
    }

    private static func label(_ s: String, font: NSFont, color: NSColor) -> NSTextField {
        let l = NSTextField(labelWithString: s)
        l.font = font
        l.textColor = color
        return l
    }

    private static func wrapping(_ s: String, font: NSFont, color: NSColor) -> NSTextField {
        let l = NSTextField(wrappingLabelWithString: s)
        l.font = font
        l.textColor = color
        l.isSelectable = false
        l.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        // A width of 0 lets the label wrap at whatever width the column gives it.
        l.preferredMaxLayoutWidth = 0
        return l
    }

    /// An ordinary link: a borderless button whose title is the link text. `url` is
    /// kept in the button's identifier and opened by `open` on `target`.
    private static func link(
        _ title: String, _ url: URL, _ p: AboutPresentation, _ target: AnyObject, _ open: Selector
    ) -> NSButton {
        let b = NSButton(title: title, target: target, action: open)
        b.isBordered = false
        b.identifier = NSUserInterfaceItemIdentifier(url.absoluteString)
        b.attributedTitle = NSAttributedString(
            string: title,
            attributes: [
                .font: NSFont.systemFont(ofSize: 11, weight: .medium), .foregroundColor: p.heading,
                .underlineStyle: NSUnderlineStyle.single.rawValue,
            ])
        b.toolTip = url.isFileURL ? url.lastPathComponent : url.absoluteString
        b.setAccessibilityRole(.link)
        return b
    }
}

/// Removes T-Time with the same script as macos/installer/uninstall.sh, which the app
/// carries in its Resources. Only offered for the installed copy, never a build-tree one.
final class Uninstaller: NSObject {
    static let shared = Uninstaller()

    private static var script: String? { Bundle.main.path(forResource: "uninstall", ofType: "sh") }

    static var isAvailable: Bool {
        script != nil && Bundle.main.bundlePath.hasPrefix("/Library/Input Methods/")
    }

    @objc func run() {
        guard let script = Uninstaller.script else { return }
        let alert = NSAlert()
        alert.messageText = "Uninstall T-Time?"
        alert.informativeText =
            "This removes T-Time and T-Time Tools. macOS asks for your password, and you will need to log out and back in to finish."
        alert.addButton(withTitle: "Uninstall")
        alert.addButton(withTitle: "Cancel")
        guard alert.runModal() == .alertFirstButtonReturn else { return }

        // The script stops this app, so a separate osascript process runs it, asks for
        // the password, and reports afterwards.
        let path = script.replacingOccurrences(of: "\\", with: "\\\\")
            .replacingOccurrences(of: "\"", with: "\\\"")
        let source = """
            do shell script "/bin/sh " & quoted form of "\(path)" with administrator privileges
            display dialog "T-Time was removed. Log out and back in to finish." buttons {"OK"} default button 1 with title "T-Time"
            """
        let p = Process()
        p.executableURL = URL(fileURLWithPath: "/usr/bin/osascript")
        p.arguments = ["-e", source]
        try? p.run()
    }
}
