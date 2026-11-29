import Foundation

/// What the dictionary tab looks up, and where. Entries come from Christian
/// Steinert's Tibetan-English dictionary; nothing from it is bundled. The term
/// rules, the API requests and the URLs live in `ttime-core`
/// (`ttime_dictionary_*`); this file only carries them across and reads the
/// answers. Drawing is in DictionaryLocal.swift (shared dictionary.html).
enum DictionaryLookup {
    static let site = take(ttime_dictionary_site())

    /// The site's search page for a Tibetan term (it takes Unicode in the URL).
    static func url(for term: String) -> URL? {
        let s = term.withCString { take(ttime_dictionary_url($0)) }
        return s.isEmpty ? nil : URL(string: s)
    }

    /// The term to look up: the selection if there is one (trimmed of spaces and
    /// trailing marks), else the syllable just before the caret.
    static func term(selection: String?, before: String?) -> String {
        withOptionalCString(selection) { sel in
            withOptionalCString(before) { bef in take(ttime_dictionary_term(sel, bef)) }
        }
    }

    /// The first request of a native lookup: the words around the caret, best first.
    static func query(_ context: DictionaryContext) -> DictionaryQuery? {
        let json = withOptionalCString(context.selection) { sel in
            withOptionalCString(context.before) { bef in
                withOptionalCString(context.after) { aft in take(ttime_dictionary_lookup_json(sel, bef, aft)) }
            }
        }
        return DictionaryQuery(json: json)
    }

    /// Which candidate the existence check found, or nil.
    static func pick(_ answer: String) -> Int? {
        let i = answer.withCString { ttime_dictionary_pick($0) }
        return i < 0 ? nil : Int(i)
    }

    /// The API URL of a key's entry.
    static func entryURL(_ key: String) -> URL? {
        let s = key.withCString { take(ttime_dictionary_entry_url($0)) }
        return s.isEmpty ? nil : URL(string: s)
    }

    /// EWTS to Tibetan, with T-Time's own converter.
    static func tibetan(_ ewts: String) -> String {
        ewts.withCString { take(ttime_convert($0, false)) }
    }

    private static func withOptionalCString(_ s: String?, _ body: (UnsafePointer<CChar>?) -> String) -> String {
        guard let s = s else { return body(nil) }
        return s.withCString { body($0) }
    }

    private static func take(_ p: UnsafeMutablePointer<CChar>?) -> String {
        guard let p = p else { return "" }
        defer { ttime_string_free(p) }
        return String(cString: p)
    }
}

/// The document text around the caret, for a lookup.
struct DictionaryContext: Equatable {
    var selection: String?
    var before: String?
    var after: String?

    static let empty = DictionaryContext()

    /// The single term the website view looks up.
    var term: String { DictionaryLookup.term(selection: selection, before: before) }
}

/// `ttime_dictionary_lookup_json`, read.
struct DictionaryQuery {
    struct Candidate: Equatable {
        let term: String
        let key: String
        let stem: Bool
    }
    let candidates: [Candidate]
    let checkURL: URL
    let checkBody: String
    let userAgent: String

    init?(json: String) {
        guard let data = json.data(using: .utf8),
            let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
            let list = o["candidates"] as? [[String: Any]],
            let check = (o["checkUrl"] as? String).flatMap(URL.init(string:)),
            let body = o["checkBody"] as? String,
            let ua = o["userAgent"] as? String
        else { return nil }
        candidates = list.compactMap { c in
            guard let term = c["term"] as? String, let key = c["key"] as? String else { return nil }
            return Candidate(term: term, key: key, stem: c["stem"] as? Bool ?? false)
        }
        checkURL = check
        checkBody = body
        userAgent = ua
    }
}

/// One dictionary entry from the API, read by ttime-core
/// (`ttime_dictionary_entry_json`) into sections in reading order.
struct DictionaryEntry {
    enum Segment: Equatable {
        case text(String)
        /// Tibetan (Unicode), and the Wylie it was written in, to look it up.
        case tibetan(String, wylie: String)
        /// A category label such as `<person>`.
        case label(String)
    }

    enum Kind: String {
        case user, english, sanskrit, tibetan, scan
    }

    struct Section: Equatable {
        /// The API's name for the dictionary (RangjungYeshe).
        let id: String
        /// For people (Rangjung Yeshe).
        let title: String
        let kind: Kind
        /// One per sense; each a run of segments.
        let senses: [[Segment]]
    }

    let sections: [Section]
    /// Dictionaries to show before offering the rest.
    let shownAtFirst: Int

    /// Reads the API's response body. nil if it isn't a JSON object.
    init?(json: Data) {
        guard let body = String(data: json, encoding: .utf8) else { return nil }
        let read = body.withCString { p -> String in
            guard let r = ttime_dictionary_entry_json(p) else { return "" }
            defer { ttime_string_free(r) }
            return String(cString: r)
        }
        guard let data = read.data(using: .utf8),
            let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
            let list = o["sections"] as? [[String: Any]]
        else { return nil }
        shownAtFirst = o["shownAtFirst"] as? Int ?? 8
        sections = list.compactMap { s in
            guard let id = s["id"] as? String, let title = s["title"] as? String,
                let kind = (s["kind"] as? String).flatMap(Kind.init(rawValue:)),
                let senses = s["senses"] as? [[[String: String]]]
            else { return nil }
            return Section(
                id: id, title: title, kind: kind,
                senses: senses.map { sense in
                    sense.compactMap { seg in
                        if let t = seg["text"] { return .text(t) }
                        if let t = seg["tibetan"] { return .tibetan(t, wylie: seg["wylie"] ?? "") }
                        if let l = seg["label"] { return .label(l) }
                        return nil
                    }
                })
        }
    }
}
