import Foundation

/// Typing and display preferences, edited in the settings window.
enum Prefs {
    private static let d = UserDefaults.standard

    /// The shared schema's default, when this Mac has never saved the key.
    /// The key names in UserDefaults stay as they are, so an existing preferences
    /// file is read unchanged.
    static func coreDefault(_ name: String) -> String? {
        name.withCString { cname in
            guard let p = ttime_settings_default(cname) else { return nil }
            return String(cString: p)
        }
    }

    /// The stored spelling of a typed value, or nil if the shared schema does not
    /// allow it for that setting ("Brutalist" is "brutal", "sambhota" is nil).
    static func canonical(_ setting: String, _ value: String) -> String? {
        var buf = [CChar](repeating: 0, count: 32)
        let ok = setting.withCString { name in
            value.withCString { text in
                ttime_settings_canonical(name, text, &buf, Int32(buf.count))
            }
        }
        return ok == 1 ? String(cString: buf) : nil
    }

    /// Whether `index` is one of the keyboards in the shared schema.
    static func isKnownScheme(_ index: Int) -> Bool {
        guard index >= 0, index <= Int(Int32.max) else { return false }
        return "scheme".withCString { ttime_settings_value($0, Int32(index)) } != nil
    }

    private static func storedBool(_ key: String, setting: String) -> Bool {
        if d.object(forKey: key) == nil {
            return coreDefault(setting) == "true"
        }
        return d.bool(forKey: key)
    }

    /// Emit the precomposed code points Unicode keeps for compatibility (U+0F43 for
    /// gha, and so on) instead of the normalised decomposed form. Off by default.
    static var precomposed: Bool {
        get { storedBool("OutputPrecomposed", setting: "precomposed") }
        set { d.set(newValue, forKey: "OutputPrecomposed") }
    }

    /// The mode a text field starts in when it gains focus (a lock overrides it).
    /// true is Latin; the default is Tibetan.
    static var startLatin: Bool {
        get {
            if d.object(forKey: "StartInLatin") == nil {
                return coreDefault("start") == "latin"
            }
            return d.bool(forKey: "StartInLatin")
        }
        set { d.set(newValue, forKey: "StartInLatin") }
    }

    /// Sanskrit (IAST) suggestions while typing in Latin mode. On by default.
    static var sanskritSuggestions: Bool {
        get { storedBool("SanskritSuggestions", setting: "sanskrit") }
        set { d.set(newValue, forKey: "SanskritSuggestions") }
    }

    /// The long-press accent palette in Latin mode (hold `a` for `ā`). On by default.
    static var accentPalette: Bool {
        get { storedBool("AccentPalette", setting: "accents") }
        set { d.set(newValue, forKey: "AccentPalette") }
    }

    /// The dictionary tab shows Steinert's website instead of drawing entries from
    /// its API. Off by default.
    static var dictionaryWebsite: Bool {
        get { d.bool(forKey: "DictionaryWebsite") }
        set { d.set(newValue, forKey: "DictionaryWebsite") }
    }

    /// Which dictionaries the Dictionary tab shows and in what order, as the JSON
    /// `ttime_dictionary_prefs_set` reads (`{"order":[...],"off":[...]}`).
    static var dictionaryChoice: String {
        get { d.string(forKey: "DictionaryChoice") ?? "{}" }
        set { d.set(newValue, forKey: "DictionaryChoice") }
    }

    /// The opt-in key log, see DebugLog.
    static var debugKeys: Bool {
        get { storedBool("DebugKeys", setting: "debug_keys") }
        set { d.set(newValue, forKey: "DebugKeys") }
    }

    /// 0 EWTS, then the direct layouts in the shared schema's order. A saved number
    /// the schema does not know reads as the default keyboard, and is not saved.
    static var scheme: Int {
        get {
            if d.object(forKey: "InputScheme") != nil, isKnownScheme(d.integer(forKey: "InputScheme")) {
                return d.integer(forKey: "InputScheme")
            }
            let name = coreDefault("scheme") ?? "ewts"
            let i = name.withCString { ttime_settings_index("scheme", $0) }
            return i < 0 ? 0 : Int(i)
        }
        set {
            guard isKnownScheme(newValue) else { return }
            d.set(newValue, forKey: "InputScheme")
        }
    }
}
