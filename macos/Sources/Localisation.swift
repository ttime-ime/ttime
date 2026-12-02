import Foundation

/// Interface text, looked up by key in the core's catalogue
/// (`crates/ttime-core/data/i18n/en.po`), so every platform shows the same words and a
/// translation is one more file. `{name}` placeholders are replaced from `args`. A missing key
/// shows the key itself (and, outside English, falls back to English first).
func L(_ key: String, _ args: [String: String] = [:]) -> String {
    guard let p = ttime_i18n_get(key) else { return key }
    defer { ttime_string_free(p) }
    var text = String(cString: p)
    for (name, value) in args { text = text.replacingOccurrences(of: "{\(name)}", with: value) }
    return text
}
