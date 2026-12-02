import Cocoa
import WebKit

// Local Dictionary UI: shared dictionary.html in a WKWebView, with lookups through
// Christian Steinert's API composed with the personal SQLite lexicon (ttime-core).

// MARK: - Personal lexicon

enum UserLexiconStore {
    /// Open `~/Library/Application Support/T-Time/user-lexicon.sqlite` once.
    static func open() {
        let base =
            FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support")
        let dir = base.appendingPathComponent("T-Time", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        let path = dir.appendingPathComponent("user-lexicon.sqlite").path
        _ = path.withCString { ttime_user_lexicon_open($0) }
        applyChoice()
    }

    /// Hands the stored choice of dictionaries (which, in what order) to the core.
    static func applyChoice() {
        Prefs.dictionaryChoice.withCString { ttime_dictionary_prefs_set($0) }
    }

    static func close() { ttime_user_lexicon_close() }
}

// MARK: - Page messages (same shape as Windows / Linux)

enum DictionaryPage {
    static func loading() -> String { #"{"type":"loading"}"# }
    static func empty() -> String { #"{"type":"empty"}"# }

    static func compose(apiJSON: String?, key: String, term: String) -> String {
        let out: String = withOptionalCString(apiJSON) { api in
            key.withCString { k in
                term.withCString { t in
                    take(ttime_dictionary_compose_json(api, k, t))
                }
            }
        }
        return out
    }

    static func hasContent(apiJSON: String?, key: String) -> Bool {
        withOptionalCString(apiJSON) { api in
            key.withCString { k in ttime_dictionary_has_content(api, k) != 0 }
        }
    }

    static func message(type: String, term: String, key: String, entry: String?, canAddUser: Bool)
        -> String
    {
        var o: [String: Any] = [
            "type": type, "term": term, "key": key,
            "site": DictionaryLookup.url(for: term)?.absoluteString ?? DictionaryLookup.site,
            "canAddUserEntry": canAddUser,
        ]
        if let entry = entry, let data = entry.data(using: .utf8),
            let obj = try? JSONSerialization.jsonObject(with: data)
        {
            o["entry"] = obj
        }
        return jsonObject(o)
    }

    static func jsonObject(_ o: [String: Any]) -> String {
        guard let data = try? JSONSerialization.data(withJSONObject: o),
            let s = String(data: data, encoding: .utf8)
        else { return #"{"type":"failed"}"# }
        return s
    }

    private static func withOptionalCString<T>(_ s: String?, _ body: (UnsafePointer<CChar>?) -> T) -> T {
        guard let s = s else { return body(nil) }
        return s.withCString { body($0) }
    }

    private static func take(_ p: UnsafeMutablePointer<CChar>?) -> String {
        guard let p = p else { return "" }
        defer { ttime_string_free(p) }
        return String(cString: p)
    }
}

// MARK: - Fetching

/// Two-step Steinert lookup, then compose with the personal lexicon. One lookup at a time.
final class DictionaryClient {
    static let shared = DictionaryClient()

    private let session: URLSession
    private var generation = 0
    private var tasks: [URLSessionTask] = []
    private var picks: [String: Int] = [:]
    /// Raw Steinert API bodies (before compose).
    private var rawEntries: [String: String] = [:]
    private var order: [String] = []
    private let limit = 200

    private init() {
        let c = URLSessionConfiguration.ephemeral
        c.timeoutIntervalForRequest = 12
        c.urlCache = nil
        session = URLSession(configuration: c)
    }

    /// Page JSON for the shared dictionary.html.
    func lookUp(_ context: DictionaryContext, done: @escaping (String) -> Void) {
        cancel()
        generation += 1
        let gen = generation
        guard let q = DictionaryLookup.query(context), let first = q.candidates.first else {
            done(DictionaryPage.empty())
            return
        }
        let finish: (String) -> Void = { [weak self] msg in
            DispatchQueue.main.async {
                guard let self = self, gen == self.generation else { return }
                done(msg)
            }
        }
        let chosen: (Int?) -> Void = { [weak self] i in
            guard let self = self else { return }
            guard let i = i, i < q.candidates.count else {
                return finish(self.notFoundOrUser(term: first.term, key: first.key))
            }
            self.fetchEntry(q.candidates[i], userAgent: q.userAgent, finish: finish)
        }
        if let i = picks[q.checkBody] {
            chosen(i < 0 ? nil : i)
            return
        }
        var req = URLRequest(url: q.checkURL)
        req.httpMethod = "POST"
        req.httpBody = q.checkBody.data(using: .utf8)
        req.setValue("application/json", forHTTPHeaderField: "Content-Type")
        req.setValue(q.userAgent, forHTTPHeaderField: "User-Agent")
        start(req) { [weak self] data in
            guard let data = data, let answer = String(data: data, encoding: .utf8) else {
                return finish(
                    self?.failedOrUser(term: first.term, key: first.key)
                        ?? DictionaryPage.jsonObject(["type": "failed"]))
            }
            let i = DictionaryLookup.pick(answer)
            DispatchQueue.main.async {
                if answer.trimmingCharacters(in: .whitespaces).hasPrefix("[") {
                    self?.picks[q.checkBody] = i ?? -1
                }
                chosen(i)
            }
        }
    }

    func recompose(key: String, term: String) -> String {
        let raw = rawEntries[key]
        if !DictionaryPage.hasContent(apiJSON: raw, key: key) {
            return DictionaryPage.message(type: "notFound", term: term, key: key, entry: nil, canAddUser: true)
        }
        let entry = DictionaryPage.compose(apiJSON: raw, key: key, term: term)
        let canAdd: Bool = {
            guard let data = entry.data(using: .utf8),
                let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                let b = o["canAddUserEntry"] as? Bool
            else { return true }
            return b
        }()
        return DictionaryPage.message(type: "entry", term: term, key: key, entry: entry, canAddUser: canAdd)
    }

    func cancel() {
        tasks.forEach { $0.cancel() }
        tasks.removeAll()
    }

    private func notFoundOrUser(term: String, key: String) -> String {
        let entry = DictionaryPage.compose(apiJSON: nil, key: key, term: term)
        if DictionaryPage.hasContent(apiJSON: nil, key: key) {
            return DictionaryPage.message(type: "entry", term: term, key: key, entry: entry, canAddUser: false)
        }
        return DictionaryPage.message(type: "notFound", term: term, key: key, entry: nil, canAddUser: true)
    }

    private func failedOrUser(term: String, key: String) -> String {
        if DictionaryPage.hasContent(apiJSON: nil, key: key) {
            let entry = DictionaryPage.compose(apiJSON: nil, key: key, term: term)
            return DictionaryPage.message(type: "entry", term: term, key: key, entry: entry, canAddUser: false)
        }
        return DictionaryPage.jsonObject([
            "type": "failed", "term": term, "key": key, "canAddUserEntry": true,
        ])
    }

    private func fetchEntry(
        _ c: DictionaryQuery.Candidate, userAgent: String, finish: @escaping (String) -> Void
    ) {
        if let raw = rawEntries[c.key] {
            return finish(composedEntry(raw: raw, term: c.term, key: c.key))
        }
        guard let url = DictionaryLookup.entryURL(c.key) else {
            return finish(failedOrUser(term: c.term, key: c.key))
        }
        var req = URLRequest(url: url)
        req.setValue(userAgent, forHTTPHeaderField: "User-Agent")
        start(req) { [weak self] data in
            guard let self = self, let data = data, let raw = String(data: data, encoding: .utf8)
            else {
                return finish(
                    self?.failedOrUser(term: c.term, key: c.key) ?? DictionaryPage.jsonObject(["type": "failed"]))
            }
            DispatchQueue.main.async { self.remember(c.key, raw) }
            finish(self.composedEntry(raw: raw, term: c.term, key: c.key))
        }
    }

    private func composedEntry(raw: String, term: String, key: String) -> String {
        let entry = DictionaryPage.compose(apiJSON: raw, key: key, term: term)
        guard let data = entry.data(using: .utf8),
            let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
            let sections = o["sections"] as? [Any], !sections.isEmpty
        else { return notFoundOrUser(term: term, key: key) }
        let canAdd = o["canAddUserEntry"] as? Bool ?? true
        return DictionaryPage.message(type: "entry", term: term, key: key, entry: entry, canAddUser: canAdd)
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

    private func remember(_ key: String, _ raw: String) {
        if rawEntries[key] == nil { order.append(key) }
        rawEntries[key] = raw
        while order.count > limit { rawEntries[order.removeFirst()] = nil }
    }
}

// MARK: - Local HTML view

private final class DictionaryWebView: WKWebView, OwnsMouse {
    override var mouseDownCanMoveWindow: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
}

/// Shared dictionary.html: search field and entry drawing live in the page.
final class DictionaryNativeView: NSView, WKScriptMessageHandler, WKNavigationDelegate {
    private var web: DictionaryWebView!
    private var lastContext: DictionaryContext?
    private var lastKey = ""
    private var lastTerm = ""
    private var pageReady = false
    private var pending: String?

    override init(frame: NSRect) {
        super.init(frame: frame)
        translatesAutoresizingMaskIntoConstraints = false

        let cfg = WKWebViewConfiguration()
        cfg.userContentController.add(self, name: "ttime")
        // The page's interface text, in the current language, before its own script runs.
        if let p = ttime_i18n_page_script("dictionary.") {
            cfg.userContentController.addUserScript(
                WKUserScript(
                    source: String(cString: p), injectionTime: .atDocumentStart, forMainFrameOnly: true))
            ttime_string_free(p)
        }
        if #available(macOS 11.0, *) {
            cfg.defaultWebpagePreferences.allowsContentJavaScript = true
        }
        let w = DictionaryWebView(frame: .zero, configuration: cfg)
        w.navigationDelegate = self
        w.setValue(false, forKey: "drawsBackground")
        w.translatesAutoresizingMaskIntoConstraints = false
        addSubview(w)
        NSLayoutConstraint.activate([
            w.topAnchor.constraint(equalTo: topAnchor),
            w.leadingAnchor.constraint(equalTo: leadingAnchor),
            w.trailingAnchor.constraint(equalTo: trailingAnchor),
            w.bottomAnchor.constraint(equalTo: bottomAnchor),
        ])
        web = w
        loadPage()
    }

    required init?(coder: NSCoder) { fatalError("not used") }

    private func loadPage() {
        // killme borrows the Brutalist page styling.
        let style = Theme.current.brutal ? StyleID.brutal.rawValue : Theme.current.id.rawValue
        let dark = Theme.systemIsDark ? "1" : "0"
        guard let base = Bundle.main.resourceURL?.appendingPathComponent("dictionary", isDirectory: true)
        else { return }
        // resourceURL is relative to the bundle (`Contents/Resources/` against its URL):
        // resolve it, or the query-carrying URL loses its file:// scheme and
        // loadFileURL raises an exception.
        let file = base.appendingPathComponent("dictionary.html").absoluteURL
        var comps = URLComponents(url: file, resolvingAgainstBaseURL: true)
        comps?.queryItems = [
            URLQueryItem(name: "style", value: style),
            URLQueryItem(name: "settings", value: "1"),
            URLQueryItem(name: "dark", value: dark),
        ]
        if let url = comps?.url {
            web.loadFileURL(url, allowingReadAccessTo: base)
        }
    }

    func lookUp(_ context: DictionaryContext) {
        if context == .empty, lastContext != nil { return }
        if context == lastContext { return }
        lastContext = context
        post(DictionaryPage.loading())
        DictionaryClient.shared.lookUp(context) { [weak self] msg in
            self?.rememberKeys(from: msg)
            self?.post(msg)
        }
    }

    func compose(insert: String, marked: String) {
        guard let data = try? JSONSerialization.data(withJSONObject: [insert, marked]),
            let arr = String(data: data, encoding: .utf8)
        else { return }
        web.evaluateJavaScript("window.ttimeCompose && window.ttimeCompose.apply(null, \(arr))", completionHandler: nil)
    }

    func type(_ event: NSEvent) -> Bool {
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if flags.contains(.command) || flags.contains(.control) { return false }
        let js: String
        switch event.keyCode {
        case 48: return true
        case 51: js = "document.execCommand('delete')"
        case 117: js = "document.execCommand('forwardDelete')"
        case 123: js = "getSelection().modify('move','backward','character')"
        case 124: js = "getSelection().modify('move','forward','character')"
        case 125, 126: return true
        case 36, 76:
            js = """
                (function(){var a=document.activeElement;
                if(a&&a.tagName==='TEXTAREA'){document.execCommand('insertText',false,'\\n');return;}
                var e=document.getElementById('q');if(!e)return;
                ['keydown','keypress','keyup'].forEach(function(t){
                  e.dispatchEvent(new KeyboardEvent(t,{key:'Enter',code:'Enter',keyCode:13,which:13,bubbles:true}));
                });})()
                """
        default:
            guard let chars = event.characters, !chars.isEmpty,
                chars.unicodeScalars.allSatisfy({
                    $0.value >= 32 && $0.value != 127 && !(0xF700...0xF8FF).contains($0.value)
                }),
                let data = try? JSONSerialization.data(withJSONObject: [chars]),
                let arr = String(data: data, encoding: .utf8)
            else { return true }
            js = """
                (function(){var a=document.activeElement;
                var editing=a&&(a.tagName==='TEXTAREA'||a.tagName==='INPUT'||a.isContentEditable);
                var e=editing?a:document.getElementById('q');if(!e)return;
                if(!editing)e.focus();
                document.execCommand('insertText',false,\(arr)[0]);})()
                """
        }
        web.evaluateJavaScript(js, completionHandler: nil)
        return true
    }

    func userContentController(_ userContentController: WKUserContentController, didReceive message: WKScriptMessage) {
        let body: [String: Any]
        if let o = message.body as? [String: Any] {
            body = o
        } else if let s = message.body as? String,
            let data = s.data(using: .utf8),
            let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any]
        {
            body = o
        } else {
            return
        }
        if body["ready"] != nil {
            pageReady = true
            if let pending = pending {
                self.pending = nil
                post(pending)
            }
            return
        }
        if body["composeReset"] != nil {
            TTimeInputController.panelCompositionReset()
            return
        }
        if let search = body["search"] as? String {
            let tibetan = search.unicodeScalars.contains { (0x0F00...0x0FFF).contains($0.value) }
            lookUp(DictionaryContext(selection: tibetan ? search : DictionaryLookup.tibetan(search)))
            return
        }
        if let wylie = body["lookup"] as? String {
            lookUp(DictionaryContext(selection: DictionaryLookup.tibetan(wylie)))
            return
        }
        // Web links only (the dictionary's site, or a link in your own note), never
        // files or other applications' schemes.
        if let open = body["open"] as? String, let url = URL(string: open),
            ["http", "https"].contains(url.scheme?.lowercased() ?? "")
        {
            NSWorkspace.shared.open(url)
            return
        }
        if let s = body["saveUserEntry"] as? [String: Any] {
            let key = s["key"] as? String ?? ""
            let term = s["term"] as? String ?? ""
            let md = s["markdown"] as? String ?? ""
            key.withCString { k in
                term.withCString { t in
                    md.withCString { m in _ = ttime_user_entry_set(k, t, m) }
                }
            }
            if !key.isEmpty {
                lastKey = key
                if !term.isEmpty { lastTerm = term }
            }
            post(DictionaryClient.shared.recompose(key: lastKey, term: lastTerm))
            return
        }
        if let d = body["deleteUserEntry"] as? [String: Any] {
            let key = d["key"] as? String ?? lastKey
            key.withCString { _ = ttime_user_entry_delete($0) }
            post(DictionaryClient.shared.recompose(key: lastKey, term: lastTerm))
            return
        }
        // The settings list: which dictionaries are on, and their order.
        if let c = body["dictPrefs"] as? [String: Any] {
            let order = (c["order"] as? [String]) ?? []
            let off = (c["off"] as? [String]) ?? []
            if let data = try? JSONSerialization.data(withJSONObject: ["order": order, "off": off]),
                let json = String(data: data, encoding: .utf8)
            {
                Prefs.dictionaryChoice = json
                UserLexiconStore.applyChoice()
            }
            // Nothing looked up yet: the page already shows its own list.
            if !lastKey.isEmpty { post(DictionaryClient.shared.recompose(key: lastKey, term: lastTerm)) }
            return
        }
        if let n = body["saveNote"] as? [String: Any] {
            let key = n["key"] as? String ?? lastKey
            let id = n["dictionaryId"] as? String ?? ""
            let md = n["markdown"] as? String ?? ""
            key.withCString { k in
                id.withCString { i in
                    md.withCString { m in _ = ttime_user_note_set(k, i, m) }
                }
            }
            post(DictionaryClient.shared.recompose(key: lastKey, term: lastTerm))
            return
        }
        if let dn = body["deleteNote"] as? [String: Any] {
            let key = dn["key"] as? String ?? lastKey
            let id = dn["dictionaryId"] as? String ?? ""
            key.withCString { k in
                id.withCString { i in _ = ttime_user_note_delete(k, i) }
            }
            post(DictionaryClient.shared.recompose(key: lastKey, term: lastTerm))
            return
        }
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        pageReady = true
    }

    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        pageReady = false
        loadPage()
    }

    private func post(_ json: String) {
        guard pageReady else {
            pending = json
            return
        }
        guard let data = try? JSONSerialization.data(withJSONObject: [json]),
            let arr = String(data: data, encoding: .utf8)
        else { return }
        // Pass the message object (parsed) to window.ttimeShow.
        let js = "window.ttimeShow && window.ttimeShow(JSON.parse(\(arr)[0]))"
        web.evaluateJavaScript(js, completionHandler: nil)
    }

    private func rememberKeys(from msg: String) {
        guard let data = msg.data(using: .utf8),
            let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any]
        else { return }
        if let key = o["key"] as? String, !key.isEmpty {
            lastKey = key
            lastTerm = o["term"] as? String ?? lastTerm
        }
    }
}
