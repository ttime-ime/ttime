import Foundation

/// Interface text, looked up by key in the core's catalogue
/// (`crates/ttime-core/data/i18n/en.po`, plus a file for each translation), so every platform
/// shows the same words and a translation is one more file. `{name}` placeholders are replaced
/// from `args`. A missing key shows the key itself (and, outside English, falls back to
/// English first).
enum Localisation {
    private static var chosen = false

    /// Uses `tag` for all text from now on, instead of the system's language list. Returns false
    /// (and keeps the current language) when no catalogue has that tag.
    @discardableResult
    static func use(_ tag: String) -> Bool {
        chosen = true
        return tag.withCString { ttime_i18n_set_language($0) }
    }

    /// The first language in the system's list ("fr-FR", then "en-GB", …) that has a catalogue.
    /// English is the fallback, so a Mac set to an unsupported language shows English.
    fileprivate static func chooseFromSystem() {
        if chosen { return }
        chosen = true
        for tag in Locale.preferredLanguages where tag.withCString({ ttime_i18n_set_language($0) }) {
            return
        }
    }
}

func L(_ key: String, _ args: [String: String] = [:]) -> String {
    Localisation.chooseFromSystem()
    guard let p = ttime_i18n_get(key) else { return key }
    defer { ttime_string_free(p) }
    var text = String(cString: p)
    for (name, value) in args { text = text.replacingOccurrences(of: "{\(name)}", with: value) }
    return text
}
