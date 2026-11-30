import Foundation

/// Typing and display preferences, edited in the settings window.
enum Prefs {
    private static let d = UserDefaults.standard

    /// Emit the precomposed code points Unicode keeps for compatibility (U+0F43 for
    /// gha, and so on) instead of the normalised decomposed form. Off by default.
    static var precomposed: Bool {
        get { d.bool(forKey: "OutputPrecomposed") }
        set { d.set(newValue, forKey: "OutputPrecomposed") }
    }

    /// The mode a text field starts in when it gains focus (a lock overrides it).
    /// true is Latin; the default is Tibetan.
    static var startLatin: Bool {
        get { d.bool(forKey: "StartInLatin") }
        set { d.set(newValue, forKey: "StartInLatin") }
    }

    /// Sanskrit (IAST) suggestions while typing in Latin mode. On by default.
    static var sanskritSuggestions: Bool {
        get { d.object(forKey: "SanskritSuggestions") as? Bool ?? true }
        set { d.set(newValue, forKey: "SanskritSuggestions") }
    }

    /// The long-press accent palette in Latin mode (hold `a` for `ā`). On by default.
    static var accentPalette: Bool {
        get { d.object(forKey: "AccentPalette") as? Bool ?? true }
        set { d.set(newValue, forKey: "AccentPalette") }
    }

    /// The dictionary tab shows Steinert's website instead of drawing entries from
    /// its API. Off by default.
    static var dictionaryWebsite: Bool {
        get { d.bool(forKey: "DictionaryWebsite") }
        set { d.set(newValue, forKey: "DictionaryWebsite") }
    }

    /// The opt-in key log, see DebugLog.
    static var debugKeys: Bool {
        get { d.bool(forKey: "DebugKeys") }
        set { d.set(newValue, forKey: "DebugKeys") }
    }

    /// 0 EWTS, 1 Tibetan QWERTY, 2 Tibetan Otani.
    static var scheme: Int {
        get { d.integer(forKey: "InputScheme") }
        set { d.set(newValue, forKey: "InputScheme") }
    }
}
