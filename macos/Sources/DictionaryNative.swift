import Cocoa

// The dictionary tab drawn by T-Time itself, from Christian Steinert's dictionary
// API (see DictionaryModel.swift and ttime-core's policy/dictionary.rs). Entries
// are fetched when looked up and kept in memory only while T-Time runs; nothing is
// written to disk. Every entry names its dictionaries and links to the site.

// MARK: - Fetching

/// What a lookup found.
enum DictionaryResult {
    case entry(DictionaryQuery.Candidate, DictionaryEntry)
    /// The dictionary has none of the words tried; the first is what was asked for.
    case notFound(DictionaryQuery.Candidate)
    case nothingToLookUp
    case failed
}

/// The two requests of a lookup (which word, then its entry). One lookup at a time:
/// starting another drops the answer to the last.
final class DictionaryClient {
    static let shared = DictionaryClient()

    private let session: URLSession
    private var generation = 0
    private var tasks: [URLSessionTask] = []
    /// Answers already seen this session, so going back and forth costs nothing.
    private var picks: [String: Int] = [:]
    private var entries: [String: DictionaryEntry] = [:]
    private var order: [String] = []
    private let limit = 200

    private init() {
        let c = URLSessionConfiguration.ephemeral
        c.timeoutIntervalForRequest = 12
        c.urlCache = nil
        session = URLSession(configuration: c)
    }

    func lookUp(_ context: DictionaryContext, done: @escaping (DictionaryResult) -> Void) {
        cancel()
        generation += 1
        let gen = generation
        guard let q = DictionaryLookup.query(context), let first = q.candidates.first else {
            done(.nothingToLookUp)
            return
        }
        let finish: (DictionaryResult) -> Void = { [weak self] r in
            DispatchQueue.main.async {
                guard let self = self, gen == self.generation else { return }
                done(r)
            }
        }
        let chosen: (Int?) -> Void = { [weak self] i in
            guard let self = self else { return }
            guard let i = i, i < q.candidates.count else { return finish(.notFound(first)) }
            self.entry(q.candidates[i], userAgent: q.userAgent, finish: finish)
        }
        if let i = picks[q.checkBody] {
            chosen(i)
            return
        }
        var req = URLRequest(url: q.checkURL)
        req.httpMethod = "POST"
        req.httpBody = q.checkBody.data(using: .utf8)
        req.setValue("application/json", forHTTPHeaderField: "Content-Type")
        req.setValue(q.userAgent, forHTTPHeaderField: "User-Agent")
        start(req) { [weak self] data in
            guard let data = data, let answer = String(data: data, encoding: .utf8) else { return finish(.failed) }
            let i = DictionaryLookup.pick(answer)
            DispatchQueue.main.async {
                // Keep only real answers: "none found" is an empty array, not an error object.
                if answer.trimmingCharacters(in: .whitespaces).hasPrefix("[") { self?.picks[q.checkBody] = i ?? -1 }
                chosen(i)
            }
        }
    }

    func cancel() {
        tasks.forEach { $0.cancel() }
        tasks.removeAll()
    }

    private func entry(
        _ c: DictionaryQuery.Candidate, userAgent: String, finish: @escaping (DictionaryResult) -> Void
    ) {
        if let e = entries[c.key] { return finish(.entry(c, e)) }
        guard let url = DictionaryLookup.entryURL(c.key) else { return finish(.failed) }
        var req = URLRequest(url: url)
        req.setValue(userAgent, forHTTPHeaderField: "User-Agent")
        start(req) { [weak self] data in
            guard let data = data, let e = DictionaryEntry(json: data) else { return finish(.failed) }
            DispatchQueue.main.async { self?.remember(c.key, e) }
            finish(e.sections.isEmpty ? .notFound(c) : .entry(c, e))
        }
    }

    private func start(_ req: URLRequest, _ done: @escaping (Data?) -> Void) {
        let task = session.dataTask(with: req) { data, response, error in
            let ok = (response as? HTTPURLResponse).map { (200..<300).contains($0.statusCode) } ?? false
            if let error = error as? URLError, error.code == .cancelled { return }
            done(ok && error == nil ? data : nil)
        }
        tasks.append(task)
        task.resume()
    }

    private func remember(_ key: String, _ e: DictionaryEntry) {
        if entries[key] == nil { order.append(key) }
        entries[key] = e
        while order.count > limit { entries[order.removeFirst()] = nil }
    }
}

// MARK: - Drawing an entry

/// Turns a result into styled text in the current theme.
enum DictionaryRenderer {
    /// Links inside the text: `ttime-dictionary:<wylie>` looks the word up.
    static let lookupScheme = "ttime-dictionary"

    private struct Style {
        let t = Theme.current
        var bodySize: CGFloat { t.bubblegum ? 14 : 15 }
        func body(_ size: CGFloat? = nil) -> NSFont {
            let s = size ?? bodySize
            if t.bubblegum { return BubblegumFonts.ui(s) }
            return NSFont(name: "Baskerville", size: s) ?? t.serif(s)
        }
        var heading: NSFont {
            t.bubblegum ? BubblegumFonts.ui(12, weight: .bold) : NSFont.systemFont(ofSize: 10, weight: .medium)
        }
        var headingColor: NSColor { t.bubblegum ? t.selection : t.secondaryText }
        var headingKern: CGFloat { t.bubblegum ? 0.2 : 1.2 }
        var linkColor: NSColor { t.bubblegum ? t.selection : t.ink }
    }

    static func render(_ result: DictionaryResult, showAll: Bool) -> NSAttributedString {
        let st = Style()
        let out = NSMutableAttributedString()
        switch result {
        case .nothingToLookUp:
            out.append(
                note(
                    "Select Tibetan text, or put the caret in a word, then open the dictionary. Or type a word in Wylie above and press Return.",
                    st))
        case .failed:
            out.append(note("The dictionary could not be reached. It needs an internet connection.", st))
        case .notFound(let c):
            out.append(headword(c, st))
            out.append(note("No entry in the dictionary for this word.", st))
            out.append(siteLink(c.term, st))
        case .entry(let c, let e):
            out.append(headword(c, st))
            let sections = showAll ? e.sections : Array(e.sections.prefix(e.shownAtFirst))
            for s in sections { out.append(section(s, c, st)) }
            let hidden = e.sections.count - sections.count
            if hidden > 0 {
                out.append(
                    paragraph(
                        link(
                            "\(hidden) more \(hidden == 1 ? "dictionary" : "dictionaries")",
                            URL(string: "\(lookupScheme):more")!, st.body(), st), before: 12, st))
            }
            out.append(credit(c, st))
        }
        return out
    }

    private static func headword(_ c: DictionaryQuery.Candidate, _ st: Style) -> NSAttributedString {
        // The Tibetan word, and its Wylie key beside it on the same line.
        let out = NSMutableAttributedString(
            string: c.term,
            attributes: [.font: TibetanFont.font(st.t.bubblegum ? 34 : 38), .foregroundColor: st.t.ink])
        out.append(
            NSAttributedString(
                string: "   " + c.key,
                attributes: [.font: st.body(st.bodySize - 1), .foregroundColor: st.t.mutedText]))
        out.append(NSAttributedString(string: "\n"))
        let p = NSMutableParagraphStyle()
        p.paragraphSpacing = 2
        out.addAttribute(.paragraphStyle, value: p, range: NSRange(location: 0, length: out.length))
        return out
    }

    private static func section(
        _ s: DictionaryEntry.Section, _ c: DictionaryQuery.Candidate, _ st: Style
    ) -> NSAttributedString {
        let out = NSMutableAttributedString()
        let hp = NSMutableParagraphStyle()
        hp.paragraphSpacingBefore = 12
        hp.paragraphSpacing = 3
        let title = st.t.bubblegum ? s.title : s.title.uppercased()
        out.append(
            NSAttributedString(
                string: title + "\n",
                attributes: [
                    .font: st.heading, .foregroundColor: st.headingColor, .kern: st.headingKern, .paragraphStyle: hp,
                ]))
        if s.kind == .scan {
            // Only a page number: the scan itself is on the site.
            let line = NSMutableAttributedString(
                string: "A scanned page. ", attributes: [.font: st.body(), .foregroundColor: st.t.secondaryText])
            if let url = DictionaryLookup.url(for: c.term) {
                line.append(link("See it on the website", url, st.body(), st))
            }
            out.append(paragraph(line, before: 0, st))
            return out
        }
        for (i, sense) in s.senses.enumerated() {
            let line = NSMutableAttributedString()
            if s.senses.count > 1 {
                line.append(
                    NSAttributedString(
                        string: "\(i + 1). ", attributes: [.font: st.body(), .foregroundColor: st.t.mutedText]))
            }
            for seg in sense { line.append(segment(seg, st)) }
            out.append(paragraph(line, before: i == 0 ? 0 : 3, st))
        }
        return out
    }

    private static func segment(_ seg: DictionaryEntry.Segment, _ st: Style) -> NSAttributedString {
        switch seg {
        case .text(let s):
            return NSAttributedString(string: s, attributes: [.font: st.body(), .foregroundColor: st.t.ink])
        case .label(let s):
            return NSAttributedString(
                string: s.uppercased() + "  ",
                attributes: [
                    .font: NSFont.systemFont(ofSize: 9, weight: .semibold), .foregroundColor: st.t.mutedText,
                    .kern: 0.6,
                ])
        case .tibetan(let tib, let w):
            // Tibetan runs tall: a little smaller than the text keeps lines even.
            let font = TibetanFont.font(st.bodySize * 0.92)
            guard let url = lookupURL(w) else {
                return NSAttributedString(string: tib, attributes: [.font: font, .foregroundColor: st.t.ink])
            }
            return link(tib, url, font, st)
        }
    }

    static func lookupURL(_ wylie: String) -> URL? {
        var allowed = CharacterSet.urlPathAllowed
        allowed.remove(charactersIn: "/?#&=+%")
        guard let e = wylie.addingPercentEncoding(withAllowedCharacters: allowed) else { return nil }
        return URL(string: "\(lookupScheme):\(e)")
    }

    private static func link(_ s: String, _ url: URL, _ font: NSFont, _ st: Style) -> NSAttributedString {
        NSAttributedString(
            string: s,
            attributes: [
                .font: font, .foregroundColor: st.linkColor, .link: url,
                .underlineStyle: st.t.brutal ? NSUnderlineStyle.single.rawValue : 0,
            ])
    }

    private static func paragraph(_ line: NSAttributedString, before: CGFloat, _ st: Style) -> NSAttributedString {
        let p = NSMutableParagraphStyle()
        p.paragraphSpacingBefore = before
        p.lineSpacing = 1.5
        let out = NSMutableAttributedString(attributedString: line)
        out.append(NSAttributedString(string: "\n"))
        out.addAttribute(.paragraphStyle, value: p, range: NSRange(location: 0, length: out.length))
        return out
    }

    private static func note(_ s: String, _ st: Style) -> NSAttributedString {
        paragraph(
            NSAttributedString(string: s, attributes: [.font: st.body(), .foregroundColor: st.t.secondaryText]),
            before: 6, st)
    }

    private static func siteLink(_ term: String, _ st: Style) -> NSAttributedString {
        guard let url = DictionaryLookup.url(for: term) else { return NSAttributedString() }
        return paragraph(link("Search the dictionary website", url, st.body(), st), before: 8, st)
    }

    private static func credit(_ c: DictionaryQuery.Candidate, _ st: Style) -> NSAttributedString {
        let small = st.t.bubblegum ? BubblegumFonts.ui(11) : NSFont.systemFont(ofSize: 10)
        let line = NSMutableAttributedString(
            string:
                "From Christian Steinert’s Tibetan–English dictionary; each dictionary’s text belongs to its author. ",
            attributes: [.font: small, .foregroundColor: st.t.mutedText])
        if let url = DictionaryLookup.url(for: c.term) {
            line.append(link("Open this entry on the website", url, small, st))
        }
        return paragraph(line, before: 16, st)
    }
}

// MARK: - The view

/// A search field over a scrolling entry. Keys reach the field through
/// `DictionaryPanel.type`, never through the input method (T-Time would be
/// typing into itself).
final class DictionaryNativeView: NSView, NSTextViewDelegate {
    let field = NSTextField()
    private let text = NSTextView()
    private let scroll = NSScrollView()
    private let spinner = NSProgressIndicator()
    private var last: DictionaryResult = .nothingToLookUp
    private var showAll = false
    private var lastContext: DictionaryContext?

    override init(frame: NSRect) {
        super.init(frame: frame)
        let t = Theme.current
        translatesAutoresizingMaskIntoConstraints = false

        field.placeholderString = "Type Wylie (EWTS), then Return"
        field.font = t.bubblegum ? BubblegumFonts.ui(14) : (NSFont(name: "Baskerville", size: 16) ?? t.serif(16))
        field.textColor = t.ink
        field.isBordered = true
        field.bezelStyle = .roundedBezel
        field.focusRingType = .none
        field.drawsBackground = true
        field.backgroundColor = t.tile
        field.translatesAutoresizingMaskIntoConstraints = false

        text.isEditable = false
        text.isSelectable = true
        text.drawsBackground = false
        text.textContainerInset = NSSize(width: 4, height: 6)
        text.delegate = self
        text.linkTextAttributes = [.cursor: NSCursor.pointingHand]
        text.isVerticallyResizable = true
        text.autoresizingMask = [.width]
        text.textContainer?.widthTracksTextView = true

        scroll.documentView = text
        scroll.hasVerticalScroller = true
        scroll.drawsBackground = true
        scroll.backgroundColor = t.surface
        scroll.borderType = .noBorder
        scroll.wantsLayer = true
        scroll.layer?.cornerRadius = t.bubblegum ? 14 : (t.brutal ? t.cellRadius : 12)
        scroll.layer?.masksToBounds = true
        scroll.translatesAutoresizingMaskIntoConstraints = false

        spinner.style = .spinning
        spinner.controlSize = .small
        spinner.isDisplayedWhenStopped = false
        spinner.translatesAutoresizingMaskIntoConstraints = false

        addSubview(field)
        addSubview(spinner)
        addSubview(scroll)
        NSLayoutConstraint.activate([
            field.topAnchor.constraint(equalTo: topAnchor),
            field.leadingAnchor.constraint(equalTo: leadingAnchor),
            field.trailingAnchor.constraint(equalTo: spinner.leadingAnchor, constant: -8),
            spinner.centerYAnchor.constraint(equalTo: field.centerYAnchor),
            spinner.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -4),
            scroll.topAnchor.constraint(equalTo: field.bottomAnchor, constant: 8),
            scroll.leadingAnchor.constraint(equalTo: leadingAnchor),
            scroll.trailingAnchor.constraint(equalTo: trailingAnchor),
            scroll.bottomAnchor.constraint(equalTo: bottomAnchor),
        ])
        show(.nothingToLookUp)
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    /// Looks up what the document's caret is in; does nothing if that hasn't changed.
    func lookUp(_ context: DictionaryContext) {
        if context == .empty, lastContext != nil { return }  // keep what you were reading
        if context == lastContext, case .entry = last { return }
        lastContext = context
        run(context)
    }

    /// Looks up the field's text (Wylie, or pasted Tibetan).
    func search() {
        let s = field.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !s.isEmpty else { return }
        let tibetan = s.unicodeScalars.contains { (0x0F00...0x0FFF).contains($0.value) }
        run(DictionaryContext(selection: tibetan ? s : DictionaryLookup.tibetan(s)))
    }

    private func run(_ context: DictionaryContext) {
        spinner.startAnimation(nil)
        DictionaryClient.shared.lookUp(context) { [weak self] r in
            self?.spinner.stopAnimation(nil)
            self?.showAll = false
            self?.show(r)
        }
    }

    private func show(_ r: DictionaryResult) {
        last = r
        text.textStorage?.setAttributedString(DictionaryRenderer.render(r, showAll: showAll))
        text.scroll(.zero)
        switch r {
        case .entry(let c, _), .notFound(let c): field.stringValue = c.key
        default: break
        }
    }

    func textView(_ textView: NSTextView, clickedOnLink link: Any, at charIndex: Int) -> Bool {
        guard let url = link as? URL else { return false }
        guard url.scheme == DictionaryRenderer.lookupScheme else {
            NSWorkspace.shared.open(url)
            return true
        }
        let rest = url.absoluteString.dropFirst(DictionaryRenderer.lookupScheme.count + 1)
        if rest == "more" {
            showAll = true
            let y = scroll.contentView.bounds.origin.y
            text.textStorage?.setAttributedString(DictionaryRenderer.render(last, showAll: true))
            text.scroll(NSPoint(x: 0, y: y))
            return true
        }
        let wylie = String(rest).removingPercentEncoding ?? String(rest)
        field.stringValue = wylie
        run(DictionaryContext(selection: DictionaryLookup.tibetan(wylie)))
        return true
    }

    // MARK: Typing (from DictionaryPanel.type)

    private var editor: NSTextView? {
        guard let w = window else { return nil }
        if w.firstResponder !== field.currentEditor() { w.makeFirstResponder(field) }
        return field.currentEditor() as? NSTextView
    }

    /// Edits the field directly; Return looks it up.
    func type(_ event: NSEvent) -> Bool {
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if flags.contains(.command) || flags.contains(.control) { return false }
        guard let ed = editor else { return true }
        switch event.keyCode {
        case 48: return true  // Tab: the panel cycles tabs
        case 51: ed.deleteBackward(nil)
        case 117: ed.deleteForward(nil)
        case 123: ed.moveLeft(nil)
        case 124: ed.moveRight(nil)
        case 125: scrollBy(80)
        case 126: scrollBy(-80)
        case 36, 76: search()
        default:
            guard let chars = event.characters, !chars.isEmpty,
                chars.unicodeScalars.allSatisfy({
                    $0.value >= 32 && $0.value != 127 && !(0xF700...0xF8FF).contains($0.value)
                })
            else { return true }
            ed.insertText(chars, replacementRange: ed.selectedRange())
        }
        return true
    }

    private func scrollBy(_ dy: CGFloat) {
        let clip = scroll.contentView
        let maxY = max(0, text.frame.height - clip.bounds.height)
        clip.scroll(to: NSPoint(x: 0, y: min(maxY, max(0, clip.bounds.origin.y + dy))))
        scroll.reflectScrolledClipView(clip)
    }
}
