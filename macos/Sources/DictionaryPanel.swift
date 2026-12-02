import Cocoa
import WebKit

/// A web view that takes the first click even when its panel was not key, and
/// does not let the click move the window.
private final class PassiveWebView: WKWebView, OwnsMouse {
    override var mouseDownCanMoveWindow: Bool { false }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
}

/// The dictionary tab: Christian Steinert's Tibetan-English dictionary. By default
/// T-Time draws entries from the site's API in the shared local HTML page
/// (DictionaryLocal.swift), including personal entries and notes; with
/// `Prefs.dictionaryWebsite` it shows the website instead (no personal lexicon UI).
/// Nothing from Steinert is bundled; personal data stays in Application Support.
///
/// It does not take focus when it opens: the document keeps the caret and the term
/// comes from there. Click into the page and it takes the keyboard like any
/// window (scrolling, menus, dragging and the search box all work, and T-Time's
/// EWTS typing applies in the box). Click back into the document, or close the
/// panel, and the document's application has the keyboard again.
final class DictionaryPanel: NSObject, WKNavigationDelegate, NavigatorPage {
    static var shared = DictionaryPanel()

    /// Builds the tab again (style or website setting changed); the Navigator shows
    /// the new one if it is on show.
    static func rebuild() {
        let new = DictionaryPanel()
        new.currentContext = shared.currentContext
        shared = new
        Navigator.shared.reload(.dictionary)
    }

    /// The document text around the caret now; set by the active controller.
    var currentContext: (() -> DictionaryContext)?

    private var page: NSView?
    private var web: PassiveWebView?
    private var native: DictionaryNativeView?
    private let statusLabel = NSTextField(wrappingLabelWithString: "")
    private var loadedTerm = ""
    private var lastURL: URL?
    private var pageReady = false

    /// Whether this is the tab on show in the Navigator.
    var isOpen: Bool { Navigator.shared.isShowing(.dictionary) }
    var window: NSPanel? { Navigator.shared.window }
    /// Whether the page, not the document, has the keyboard.
    var hasKeyboard: Bool { isOpen && Navigator.shared.hasKeyboard }

    // MARK: Showing

    func open(topLeft: NSPoint? = nil) { Navigator.shared.show(.dictionary, topLeft: topLeft) }

    func pageView() -> NSView { ensurePage() }

    func pageWillShow(size: NSSize) {
        // Show the window first; look up on the next turn so switching tabs stays snappy.
        let context = currentContext?() ?? .empty
        DispatchQueue.main.async { [weak self] in
            if let native = self?.native { native.lookUp(context) } else { self?.lookUp(context.term) }
        }
    }

    // The entry view and the website both reflow to any width by themselves.
    func pageDidResize(size: NSSize) {}

    var pageMinimumHeight: CGFloat { 360 }

    func close() { if isOpen { Navigator.shared.close() } }

    func toggle() { isOpen ? close() : open() }

    /// Closes shortly after the document loses focus, unless you are reading it
    /// (see `Navigator.scheduleClose`).
    func scheduleClose() { if isOpen { Navigator.shared.scheduleClose() } }

    func cancelClose() { Navigator.shared.cancelClose() }

    // MARK: Keys

    /// Escape closes and Tab moves to the next panel; every other key goes on to
    /// the document.
    func handle(_ key: KeyInput) -> Bool {
        guard isOpen else { return false }
        // The page has the keyboard (Tab moves in it; Esc is taken by the window itself).
        if hasKeyboard { return false }
        switch key {
        case .escape:
            close()
            return true
        case .tab:
            Navigator.shared.cycle()
            return true
        default:
            return false
        }
    }

    /// Puts a key typed while the page has the keyboard straight into the page.
    /// Returns false for keys left to the system (Command shortcuts).
    func type(_ event: NSEvent) -> Bool {
        if let native = native { return native.type(event) }
        let flags = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if flags.contains(.command) || flags.contains(.control) { return false }
        let js: String
        switch event.keyCode {
        case 48:
            // Tab is handled in NavigatorWindow.sendEvent (before the page steals it).
            // Swallow a duplicate IMK delivery without cycling again.
            return true
        case 51: js = "document.execCommand('delete')"
        case 117: js = "document.execCommand('forwardDelete')"
        case 123: js = "getSelection().modify('move','backward','character')"
        case 124: js = "getSelection().modify('move','forward','character')"
        case 125, 126: return true  // up/down: the page scrolls with the wheel
        case 36, 76:  // Return
            js = """
                (function(){var e=document.activeElement;if(!e)return;
                ['keydown','keypress','keyup'].forEach(function(t){e.dispatchEvent(new KeyboardEvent(t,{key:'Enter',code:'Enter',keyCode:13,which:13,bubbles:true}))});
                if(e.tagName==='BUTTON'||e.tagName==='A')e.click();})()
                """
        default:
            guard let chars = event.characters, !chars.isEmpty,
                chars.unicodeScalars.allSatisfy({
                    $0.value >= 32 && $0.value != 127 && !(0xF700...0xF8FF).contains($0.value)
                }),
                let data = try? JSONSerialization.data(withJSONObject: [chars]),
                let arr = String(data: data, encoding: .utf8)
            else { return true }
            js = "document.execCommand('insertText', false, \(arr)[0])"
        }
        web?.evaluateJavaScript(js, completionHandler: nil)
        return true
    }

    /// Writes composed text into the page's focused text box: `insert` is committed,
    /// `marked` replaces the previous marked run.
    func compose(insert: String, marked: String) { native?.compose(insert: insert, marked: marked) }

    // MARK: Looking up

    private func lookUp(_ term: String) {
        guard let web = web else { return }
        statusLabel.stringValue =
            term.isEmpty
            ? "Click the search box to type. Select Tibetan text, or put the caret after a syllable, to look it up from the document."
            : "Dictionary: Christian Steinert, dictionary.christian-steinert.de"
        if term.isEmpty {
            // Keep a warm homepage; avoid tearing down a page the user is reading.
            if web.url == nil, let home = URL(string: DictionaryLookup.site) {
                web.load(URLRequest(url: home))
            }
            return
        }
        guard term != loadedTerm, let url = DictionaryLookup.url(for: term) else { return }
        loadedTerm = term
        lastURL = url
        // Prefer in-page hash navigation (SPA). Full reload only when the shell is not ready.
        if pageReady || web.url != nil {
            navigateToTerm(term, in: web)
        } else {
            web.load(URLRequest(url: url))
        }
    }

    /// Push a new Tibetan term into the already-loaded SPA without `location.reload()`.
    private func navigateToTerm(_ term: String, in web: WKWebView) {
        guard let data = try? JSONSerialization.data(withJSONObject: [term]),
            let arr = String(data: data, encoding: .utf8)
        else {
            if let url = DictionaryLookup.url(for: term) { web.load(URLRequest(url: url)) }
            return
        }
        let js = """
            (function(term){
              try {
                var hash = '#/search/tib/' + encodeURIComponent(term) + '?activeTerm=' + encodeURIComponent(term);
                if (location.hash !== hash) location.hash = hash;
                var input = document.querySelector('input.searchTerm');
                if (input) {
                  var setter = Object.getOwnPropertyDescriptor(window.HTMLInputElement.prototype, 'value');
                  if (setter && setter.set) setter.set.call(input, term); else input.value = term;
                  input.dispatchEvent(new Event('input', {bubbles:true}));
                  input.dispatchEvent(new Event('change', {bubbles:true}));
                }
              } catch (e) {}
            })(\(arr)[0]);
            """
        web.evaluateJavaScript(js, completionHandler: nil)
    }

    /// The page runs in a separate WebKit process, which the system can end (memory,
    /// or because T-Time is a background application). That leaves a blank page and
    /// no crash report; bring the page back instead.
    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) {
        pageReady = true
    }

    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        DebugLog.log("dictionary web process terminated")
        pageReady = false
        statusLabel.stringValue = "The page stopped; reloading…"
        if webView.url != nil {
            webView.reload()
        } else if let url = lastURL ?? URL(string: DictionaryLookup.site) {
            webView.load(URLRequest(url: url))
        }
    }

    func webView(_ webView: WKWebView, didFail navigation: WKNavigation!, withError error: Error) { failed() }
    func webView(_ webView: WKWebView, didFailProvisionalNavigation navigation: WKNavigation!, withError error: Error) {
        failed()
    }
    private func failed() {
        loadedTerm = ""  // so the next open tries again
        pageReady = false
        statusLabel.stringValue = "The dictionary website could not be reached. It needs an internet connection."
    }

    // MARK: Building

    /// The tab's content, built once: header and the entry view (or the website).
    private func ensurePage() -> NSView {
        if let page = page { return page }
        let t = Theme.current
        let body: NSView = Prefs.dictionaryWebsite ? makeWebView(t) : makeNativeView()
        let page = makePage(body, t)
        self.page = page
        return page
    }

    private func makeNativeView() -> NSView {
        let v = DictionaryNativeView(frame: .zero)
        v.setContentHuggingPriority(.init(1), for: .vertical)
        v.setContentCompressionResistancePriority(.init(1), for: .vertical)
        native = v
        return v
    }

    private func makeWebView(_ t: Theme) -> NSView {

        let config = WKWebViewConfiguration()
        config.websiteDataStore = .default()
        if #available(macOS 11.0, *) {
            config.defaultWebpagePreferences.allowsContentJavaScript = true
        }
        // The site's fixed top bar sits flush against the page edge, so the search
        // box's border and focus ring are cut off by the view; give it a margin.
        // Both refined themes inject a scoped stylesheet once at web-view creation.
        let css: String
        let dark = Theme.systemIsDark
        if t.brutal {
            let paper = dark ? "#0E0E0E" : "#FFFFFF"
            let ink = dark ? "#F2F2F2" : "#0E0E0E"
            let secondary = dark ? "#A3A3A3" : "#595959"
            let muted = dark ? "#8A8A8A" : "#767676"
            let border = dark ? "#3D3D3D" : "#CCCCCC"
            let hair = dark ? "#2A2A2A" : "#E0E0E0"
            css = """
                [class*='_topbar_']{box-sizing:border-box!important;padding:2px 0 4px 0!important;background:\(paper)!important;border-bottom:1px solid \(hair)!important;box-shadow:none!important;border-top:none!important;min-height:0!important}
                [class*='_textInputWrap_']{border:none!important;border-bottom:none!important;border-radius:0!important;background:transparent!important;box-shadow:none!important;min-height:28px!important;display:flex!important;align-items:center!important}
                input.searchTerm{font-family:Baskerville,Georgia,serif!important;font-size:17px!important;line-height:1.2!important;color:\(ink)!important;background:transparent!important;border:none!important;outline:none!important;padding:2px 2px!important;box-shadow:none!important}
                input.searchTerm:focus{box-shadow:none!important;outline:1px solid \(border)!important;outline-offset:2px!important}
                button.clear-input{color:\(muted)!important;background:transparent!important;border:none!important;box-shadow:none!important;opacity:0.9!important;font-size:14px!important;transform:none!important}
                [class*='_triggerBtn_']{color:\(muted)!important;background:transparent!important;border:none!important;box-shadow:none!important;opacity:0.7!important;transform:scale(0.88)!important}
                body,.page,.contentArea,.mainWrap{background:\(paper)!important;color:\(ink)!important}
                .definitionHead,.definitionHeadtib{font-family:'Noto Serif Tibetan',serif!important;font-size:40px!important;line-height:1.3!important;color:\(ink)!important;margin:6px 0 6px 0!important;font-weight:400!important;padding:0!important}
                .dictName{font-family:-apple-system,BlinkMacSystemFont,sans-serif!important;font-size:10px!important;font-weight:500!important;letter-spacing:0.12em!important;text-transform:uppercase!important;color:\(secondary)!important;border:none!important;text-decoration:none!important;border-bottom:none!important;margin:10px 0 1px 0!important;padding:4px 0 0 0!important;border-top:none!important}
                .dictName:first-of-type{margin-top:2px!important;padding-top:0!important}
                .dictName *{text-decoration:none!important;border-bottom:none!important}
                .definition,.definitions{font-family:Baskerville,Georgia,'Noto Serif Tibetan',serif!important;font-size:15px!important;line-height:1.38!important;color:\(ink)!important;margin:0 0 2px 0!important;padding:0!important;text-indent:0!important;margin-left:0!important;padding-left:0!important}
                .definitions{border-top:none!important;padding-left:0!important;margin-left:0!important}
                .wrapDefinitionView,.mainWrap.wrapDefinitionView{padding-left:0!important}
                a.link,.link{color:\(ink)!important;text-decoration:underline!important;text-underline-offset:2px!important}
                .sideBarInnerWrap,.title,.subtitle{color:\(muted)!important}
                .sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}
                img,video,iframe{content-visibility:auto!important;max-width:100%!important}
                *{animation:none!important;transition:none!important}
                """
        } else {
            // Bubblegum confectionery reading surface (Nunito + cream / cherry), or
            // GreenTea's enterprise reading surface (the system face, white and green).
            let gt = t.consumer
            let paper =
                t.vessel
                ? (dark ? "#1A1615" : "#EFE8DA") : gt ? (dark ? "#17221D" : "#FFFFFF") : (dark ? "#302029" : "#FBE8EC")
            let surface =
                t.vessel
                ? (dark ? "#251F1D" : "#F7F2E8") : gt ? (dark ? "#202E27" : "#FFFFFF") : (dark ? "#392630" : "#FFF8F6")
            let tile =
                t.vessel
                ? (dark ? "#251F1D" : "#E6DDCB") : gt ? (dark ? "#202E27" : "#F1F6F3") : (dark ? "#49303B" : "#FFF0E2")
            let ink =
                t.vessel
                ? (dark ? "#EFE8DA" : "#151515") : gt ? (dark ? "#EEF5F0" : "#25352E") : (dark ? "#F8DCE4" : "#773047")
            let secondary =
                t.vessel
                ? (dark ? "#BDB3A3" : "#5A5148") : gt ? (dark ? "#B6C9BE" : "#52665C") : (dark ? "#D5A5B6" : "#A65A72")
            let muted =
                t.vessel
                ? (dark ? "#978D7F" : "#786D61") : gt ? (dark ? "#92A79B" : "#718078") : (dark ? "#B88A9A" : "#C07A90")
            let border =
                t.vessel
                ? (dark ? "#4A403A" : "#CDC1AB") : gt ? (dark ? "#394E42" : "#D5E1D9") : (dark ? "#79505F" : "#EDB2BE")
            // Darker raspberry for source labels (was too bright #E98CA4).
            let source =
                t.vessel
                ? (dark ? "#E58A89" : "#A62E2F") : gt ? (dark ? "#83C6A9" : "#006341") : (dark ? "#E0A0B4" : "#A34465")
            let selection =
                t.vessel
                ? (dark ? "#E58A89" : "#A62E2F") : gt ? (dark ? "#83C6A9" : "#006341") : (dark ? "#AD4267" : "#A33D60")
            let face = gt ? "-apple-system,BlinkMacSystemFont" : "Nunito,'Avenir Next Rounded',-apple-system"
            let radius = t.vessel ? "6px" : gt ? "8px" : "12px"
            let cardRadius = t.vessel ? "6px" : gt ? "10px" : "14px"
            css = """
                [class*='_topbar_']{box-sizing:border-box!important;padding:6px 10px 8px 10px!important;background:\(paper)!important;border-bottom:1px solid \(border)!important;box-shadow:none!important;border-top:none!important;min-height:0!important;display:flex!important;align-items:center!important}
                [class*='_textInputWrap_']{border:1px solid \(border)!important;border-radius:\(radius)!important;background:\(tile)!important;box-shadow:none!important;min-height:34px!important;height:34px!important;max-height:34px!important;display:flex!important;align-items:center!important;padding:0 36px 0 10px!important;gap:0!important;box-sizing:border-box!important;position:relative!important;overflow:visible!important}
                input.searchTerm{font-family:\(face),sans-serif!important;font-size:14px!important;line-height:20px!important;height:20px!important;color:\(ink)!important;background:transparent!important;border:none!important;outline:none!important;padding:0 4px!important;margin:0!important;box-shadow:none!important;flex:1 1 auto!important;min-width:0!important;align-self:center!important}
                input.searchTerm::placeholder{color:\(muted)!important;opacity:1!important;font-family:\(face),sans-serif!important;font-size:13px!important;line-height:20px!important}
                input.searchTerm:focus{box-shadow:none!important;outline:none!important}
                button.clear-input,button.clear-input *{color:\(secondary)!important;background:transparent!important;border:none!important;box-shadow:none!important;opacity:0.95!important;font-size:14px!important;line-height:28px!important;margin:0!important;padding:0!important;vertical-align:middle!important}
                /* Pin with top/bottom + margin:auto (avoids transform/inset fights with the site). */
                button.clear-input{position:absolute!important;left:auto!important;right:30px!important;top:0!important;bottom:0!important;transform:none!important;width:28px!important;height:28px!important;min-width:28px!important;max-height:28px!important;margin:auto 0!important;padding:0!important;display:flex!important;align-items:center!important;justify-content:center!important;align-self:center!important}
                [class*='_triggerBtn_'],[class*='_triggerBtn_'] *{color:\(secondary)!important;background:transparent!important;border:none!important;box-shadow:none!important;opacity:0.85!important;margin:0!important;padding:0!important;line-height:28px!important}
                [class*='_triggerBtn_']{position:absolute!important;left:auto!important;right:4px!important;top:0!important;bottom:0!important;transform:none!important;width:28px!important;height:28px!important;min-width:28px!important;max-height:28px!important;margin:auto 0!important;padding:0!important;display:flex!important;align-items:center!important;justify-content:center!important;align-self:center!important}
                body,.page,.contentArea,.mainWrap{background:\(surface)!important;color:\(ink)!important;font-family:\(face),sans-serif!important}
                .definitionHead,.definitionHeadtib{font-family:'Noto Serif Tibetan',serif!important;font-size:36px!important;line-height:1.32!important;color:\(ink)!important;margin:10px 0 10px 0!important;font-weight:400!important;padding:0!important}
                .dictName{font-family:\(face),sans-serif!important;font-size:12px!important;font-weight:700!important;letter-spacing:0.02em!important;text-transform:none!important;color:\(source)!important;border:none!important;text-decoration:none!important;border-bottom:none!important;margin:12px 0 4px 0!important;padding:0!important;border-top:none!important}
                .dictName:first-of-type{margin-top:6px!important}
                .dictName *{text-decoration:none!important;border-bottom:none!important;color:\(source)!important}
                .definition,.definitions{font-family:\(face),'Noto Serif Tibetan',sans-serif!important;font-size:14px!important;line-height:1.42!important;color:\(ink)!important;margin:0 0 2px 0!important;padding:0!important;text-indent:0!important;margin-left:0!important;padding-left:0!important}
                .definitions{border-top:none!important;padding-left:0!important;margin-left:0!important;margin-bottom:12px!important}
                .wrapDefinitionView,.mainWrap.wrapDefinitionView{padding:10px 14px 18px 14px!important;background:\(surface)!important;border-radius:\(cardRadius)!important;box-sizing:border-box!important}
                .page,.contentArea,.mainWrap{padding-left:0!important;padding-right:0!important}
                a.link,.link{color:\(selection)!important;text-decoration:underline!important;text-underline-offset:2px!important}
                .sideBarInnerWrap,.title,.subtitle,.helpText,p,li{color:\(secondary)!important;font-family:\(face),sans-serif!important}
                .title{font-size:18px!important;font-weight:700!important;color:\(ink)!important;line-height:1.3!important;margin:10px 0 6px 0!important}
                .subtitle{font-size:13px!important;font-weight:500!important;color:\(secondary)!important;line-height:1.4!important;margin:0 0 8px 0!important}
                .sideBar,[class*='sideBar'],[class*='SideBar']{display:none!important}
                img,video,iframe{content-visibility:auto!important;max-width:100%!important}
                *{animation:none!important;transition:none!important}
                """
        }
        let escaped = css.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
            .replacingOccurrences(of: "\n", with: "")
        let js =
            "var s=document.createElement('style');s.setAttribute('data-ttime','1');s.textContent=\"\(escaped)\";(document.head||document.documentElement).appendChild(s);"
        // Inject before paint so Brutalist restyle does not flash the heavy site chrome.
        config.userContentController.addUserScript(
            WKUserScript(source: js, injectionTime: .atDocumentStart, forMainFrameOnly: true))
        config.userContentController.addUserScript(
            WKUserScript(source: js, injectionTime: .atDocumentEnd, forMainFrameOnly: true))
        let web = PassiveWebView(frame: .zero, configuration: config)
        web.navigationDelegate = self
        web.translatesAutoresizingMaskIntoConstraints = false
        web.setValue(false, forKey: "drawsBackground")
        web.wantsLayer = true
        // Not artwork: keep a slight radius so the page edge is not a hard clip.
        web.layer?.cornerRadius = t.bubblegum ? 14 : (t.brutal ? t.cellRadius : 12)
        web.layer?.masksToBounds = true
        web.setContentHuggingPriority(.init(1), for: .vertical)
        web.setContentCompressionResistancePriority(.init(1), for: .vertical)
        web.setContentHuggingPriority(.init(1), for: .horizontal)
        web.setContentCompressionResistancePriority(.init(1), for: .horizontal)
        self.web = web
        return web
    }

    private func makePage(_ page: NSView, _ t: Theme) -> NSView {
        // The same title, tabs and close button as the other tabs.
        let header = PanelTabs.makeHeader(selected: .dictionary) { Navigator.shared.close() }

        statusLabel.font = t.bubblegum ? BubblegumFonts.ui(10, weight: .medium) : NSFont.systemFont(ofSize: 10)
        statusLabel.textColor = t.mutedText
        statusLabel.maximumNumberOfLines = 2
        statusLabel.setContentCompressionResistancePriority(.init(1), for: .horizontal)

        var body: [NSView] = [header, page]
        // The native view credits the dictionary in each entry.
        if web != nil {
            if t.usesComposeLayout {
                let rule = RuleView(vertical: false)
                body.append(rule)
            }
            body.append(statusLabel)
        }
        let root = NSStackView(views: body)
        root.orientation = .vertical
        root.alignment = .leading
        root.spacing = t.rootSpacing
        root.edgeInsets = PanelTabs.insets
        root.translatesAutoresizingMaskIntoConstraints = false
        for v in body where !(v is RuleView) {
            v.widthAnchor.constraint(
                equalTo: root.widthAnchor, constant: -(PanelTabs.insets.left + PanelTabs.insets.right)
            ).isActive = true
        }

        let container = DraggableView()
        container.addSubview(root)
        NSLayoutConstraint.activate([
            root.leadingAnchor.constraint(equalTo: container.leadingAnchor),
            root.trailingAnchor.constraint(equalTo: container.trailingAnchor),
            root.topAnchor.constraint(equalTo: container.topAnchor),
            root.bottomAnchor.constraint(equalTo: container.bottomAnchor),
            page.heightAnchor.constraint(greaterThanOrEqualToConstant: 200),
        ])
        return container
    }
}
