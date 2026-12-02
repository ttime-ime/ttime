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

    /// The input method's own preferences, so a language chosen in its Settings applies in T-Time
    /// Tools too.
    private static let ime = UserDefaults(suiteName: "io.github.ttime-ime.inputmethod.TTime")

    /// What the person chose in Settings: "system" (the default) or a language tag ("fr").
    /// Applies the next time the program starts.
    static var preference: String {
        get {
            let stored = UserDefaults.standard.string(forKey: "Language") ?? ime?.string(forKey: "Language")
            return stored.flatMap(canonicalPreference) ?? "system"
        }
        set { UserDefaults.standard.set(canonicalPreference(newValue) ?? "system", forKey: "Language") }
    }

    /// The tags the Settings picker offers, after "system": the languages with a catalogue.
    static var languages: [(tag: String, name: String)] {
        var out: [(String, String)] = []
        var i: Int32 = 1
        while let p = "language".withCString({ ttime_settings_value($0, i) }) {
            let tag = String(cString: p)
            let name = tag.withCString { ttime_i18n_language_name($0) }.map { String(cString: $0) } ?? tag
            out.append((tag, name))
            i += 1
        }
        return out
    }

    private static func canonicalPreference(_ value: String) -> String? {
        var buf = [CChar](repeating: 0, count: 32)
        let ok = value.withCString { ttime_settings_canonical("language", $0, &buf, Int32(buf.count)) }
        return ok == 1 ? String(cString: buf) : nil
    }

    /// The chosen language, else the first in the system's list ("fr-FR", then "en-GB", …) that
    /// has a catalogue. English is the fallback, so a Mac set to an unsupported language shows
    /// English.
    fileprivate static func chooseFromSystem() {
        if chosen { return }
        chosen = true
        let preferred = preference
        if preferred != "system", preferred.withCString({ ttime_i18n_set_language($0) }) { return }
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
