//! The settings every shell shares: their names, the kind of value, and the
//! default. Each shell still stores the file (a Mac preferences entry, a Linux
//! ini file, a Windows registry value). This module only says what is allowed
//! and what to use when a value has never been saved.
//!
//! A fixed table, not a file the user edits. Adding a setting means adding one
//! row here and teaching the three shells where they keep that row.

use super::layout::InputScheme;
use crate::i18n::LANGUAGES;

/// How a setting's value is written once it has been checked.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SettingKind {
    /// Stored as the words `true` and `false`.
    Bool,
    /// One of a fixed list of names.
    Choice,
}

/// One shared setting.
#[derive(Debug, Clone, Copy)]
pub struct Setting {
    pub name: &'static str,
    pub kind: SettingKind,
    /// The value used when the shell has nothing saved. A choice's default is
    /// one of its names (`tibetan`, `bubblegum`, `ewts`).
    pub default: &'static str,
}

/// The settings, in the order `ttime_settings_name` returns them.
pub static SETTINGS: &[Setting] = &[
    Setting {
        name: "start",
        kind: SettingKind::Choice,
        default: "tibetan",
    },
    Setting {
        name: "precomposed",
        kind: SettingKind::Bool,
        default: "false",
    },
    Setting {
        name: "show_toolbar",
        kind: SettingKind::Bool,
        default: "true",
    },
    Setting {
        name: "style",
        kind: SettingKind::Choice,
        default: "killme",
    },
    Setting {
        name: "accents",
        kind: SettingKind::Bool,
        default: "true",
    },
    Setting {
        name: "sanskrit",
        kind: SettingKind::Bool,
        default: "true",
    },
    Setting {
        name: "debug_keys",
        kind: SettingKind::Bool,
        default: "false",
    },
    Setting {
        name: "scheme",
        kind: SettingKind::Choice,
        default: "ewts",
    },
    // Last, so the rows above keep their places. `system` follows the operating system's
    // language; otherwise one of the tags in `i18n::LANGUAGES`.
    Setting {
        name: "language",
        kind: SettingKind::Choice,
        default: "system",
    },
];

/// Written into the Linux ini file the first time it is saved, so a later
/// version can tell an old file from a new one. Missing on files saved before
/// this existed; those files still load.
pub const VERSION: i32 = 1;

const STYLES: &[&str] = &["bubblegum", "brutal", "greentea", "vessel", "killme"];

/// The styles that can be chosen. The others stay in the code, with their artwork,
/// but are unplugged until further notice: `canonical` refuses their names, so a
/// saved or typed `brutal` reads as the default, and no installer or settings
/// window offers them. Add a name here to plug a style back in.
const ENABLED_STYLES: &[&str] = &["killme"];

/// The setting with this name, if it is one of the shared ones.
pub fn find(name: &str) -> Option<&'static Setting> {
    SETTINGS.iter().find(|s| s.name == name)
}

/// Turns a typed value into the one name we store for it.
///
/// `tibetan-qwerty` becomes `qwerty`. `brutalist` becomes `brutal`. `on` becomes
/// `true`. Unknown names and unknown settings return `None`. The digits `0` and
/// `1` are not accepted here: Linux and Windows already use those digits for
/// different things, so each shell keeps its own reading of them.
pub fn canonical(name: &str, value: &str) -> Option<&'static str> {
    let setting = find(name)?;
    let value = value.trim();
    if value.is_empty() {
        return None;
    }
    match setting.kind {
        SettingKind::Bool => canonical_bool(value),
        SettingKind::Choice => match name {
            "start" => canonical_start(value),
            "style" => canonical_style(value),
            "scheme" => {
                let lower = value.to_ascii_lowercase();
                InputScheme::parse(&lower).map(|s| s.name())
            }
            "language" => canonical_language(value),
            _ => None,
        },
    }
}

/// `system`, or the tag of a listed language (`FR`, `fr_FR` and `fr-ca` all give `fr`).
fn canonical_language(value: &str) -> Option<&'static str> {
    if eq(value, "system") || eq(value, "auto") {
        return Some("system");
    }
    let tag = value.replace('_', "-").to_ascii_lowercase();
    let primary = tag.split('-').next().unwrap_or("");
    LANGUAGES.iter().map(|(t, _)| *t).find(|t| *t == primary)
}

/// Where `canonical` sits in the setting's list. `bubblegum` is 0, `vessel` is
/// 3, `killme` is 4. `ewts` is 0. `None` when the name is not a choice, or the value is not one
/// of its names.
pub fn index(name: &str, canonical_value: &str) -> Option<i32> {
    match name {
        "start" => match canonical_value {
            "tibetan" => Some(0),
            "latin" => Some(1),
            _ => None,
        },
        "style" => STYLES
            .iter()
            .position(|s| *s == canonical_value)
            .map(|i| i as i32),
        "scheme" => {
            let scheme = InputScheme::parse(canonical_value)?;
            Some(scheme as i32)
        }
        // 0 is `system`; the listed languages follow in their order.
        "language" => {
            if canonical_value == "system" {
                return Some(0);
            }
            LANGUAGES
                .iter()
                .position(|(t, _)| *t == canonical_value)
                .map(|i| i as i32 + 1)
        }
        _ => None,
    }
}

/// The name at `index` in a choice setting. Out of range returns `None`.
pub fn value_at(name: &str, index: i32) -> Option<&'static str> {
    if index < 0 {
        return None;
    }
    let index = index as usize;
    match name {
        "start" => ["tibetan", "latin"].get(index).copied(),
        "style" => STYLES.get(index).copied(),
        "scheme" => {
            let scheme = InputScheme::from_i32(index as i32);
            if scheme as i32 == index as i32 {
                Some(scheme.name())
            } else {
                None
            }
        }
        "language" => {
            if index == 0 {
                Some("system")
            } else {
                LANGUAGES.get(index - 1).map(|(t, _)| *t)
            }
        }
        _ => None,
    }
}

fn eq(a: &str, b: &str) -> bool {
    a.eq_ignore_ascii_case(b)
}

fn canonical_bool(value: &str) -> Option<&'static str> {
    if eq(value, "1") || eq(value, "true") || eq(value, "on") || eq(value, "yes") {
        Some("true")
    } else if eq(value, "0") || eq(value, "false") || eq(value, "off") || eq(value, "no") {
        Some("false")
    } else {
        None
    }
}

fn canonical_start(value: &str) -> Option<&'static str> {
    if eq(value, "tibetan") {
        Some("tibetan")
    } else if eq(value, "latin") {
        Some("latin")
    } else {
        None
    }
}

fn canonical_style(value: &str) -> Option<&'static str> {
    canonical_style_any(value).filter(|s| ENABLED_STYLES.contains(s))
}

fn canonical_style_any(value: &str) -> Option<&'static str> {
    if eq(value, "bubblegum") || eq(value, "pink") {
        Some("bubblegum")
    } else if eq(value, "brutal") || eq(value, "brutalist") {
        Some("brutal")
    } else if eq(value, "greentea") || eq(value, "green") {
        Some("greentea")
    } else if eq(value, "vessel") {
        Some("vessel")
    } else if eq(value, "killme") {
        Some("killme")
    } else {
        None
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn defaults_match_what_the_shells_already_use() {
        assert_eq!(find("start").unwrap().default, "tibetan");
        assert_eq!(find("precomposed").unwrap().default, "false");
        assert_eq!(find("show_toolbar").unwrap().default, "true");
        assert_eq!(find("style").unwrap().default, "killme");
        assert_eq!(find("accents").unwrap().default, "true");
        assert_eq!(find("sanskrit").unwrap().default, "true");
        assert_eq!(find("debug_keys").unwrap().default, "false");
        assert_eq!(find("scheme").unwrap().default, "ewts");
        assert_eq!(find("language").unwrap().default, "system");
        assert!(find("dictionary").is_none());
    }

    #[test]
    fn aliases_become_one_name_and_unknown_values_are_refused() {
        assert_eq!(canonical("style", "KILLME"), Some("killme"));
        // The other looks are unplugged: their names are refused.
        assert_eq!(canonical("style", "Brutalist"), None);
        assert_eq!(canonical("style", "pink"), None);
        assert_eq!(canonical("style", "nope"), None);
        assert_eq!(canonical("scheme", "tibetan-qwerty"), Some("qwerty"));
        assert_eq!(canonical("scheme", "Tibetan-PRC-ASCII"), Some("prc-ascii"));
        assert_eq!(canonical("scheme", "sambhota"), None);
        assert_eq!(canonical("precomposed", "on"), Some("true"));
        assert_eq!(canonical("precomposed", "NO"), Some("false"));
        assert_eq!(canonical("precomposed", "maybe"), None);
        assert_eq!(canonical("start", "Latin"), Some("latin"));
        assert_eq!(canonical("start", "1"), None);
        assert_eq!(canonical("not-a-setting", "true"), None);
    }

    #[test]
    fn language_is_system_or_a_listed_tag() {
        assert_eq!(canonical("language", "System"), Some("system"));
        assert_eq!(canonical("language", "FR"), Some("fr"));
        assert_eq!(canonical("language", "fr_CA"), Some("fr"));
        assert_eq!(canonical("language", "en-GB"), Some("en"));
        assert_eq!(canonical("language", "de"), None);
        assert_eq!(index("language", "system"), Some(0));
        assert_eq!(index("language", "en"), Some(1));
        assert_eq!(index("language", "fr"), Some(2));
        assert_eq!(value_at("language", 0), Some("system"));
        assert_eq!(value_at("language", 2), Some("fr"));
        assert_eq!(value_at("language", 3), None);
    }

    #[test]
    fn choice_indexes_match_the_ids_the_shells_store() {
        assert_eq!(index("style", "vessel"), Some(3));
        assert_eq!(index("style", "killme"), Some(4));
        assert_eq!(value_at("style", 2), Some("greentea"));
        assert_eq!(index("scheme", "dzongkha"), Some(3));
        assert_eq!(value_at("scheme", 5), Some("prc-ascii"));
        assert_eq!(value_at("scheme", 6), None);
        assert_eq!(index("start", "latin"), Some(1));
    }
}
