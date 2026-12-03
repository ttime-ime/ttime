//! Interface text.
//!
//! Every sentence a person reads in a T-Time window (menus, buttons, hints, settings,
//! messages) is kept in a catalogue, not in the code of each platform. The source
//! of truth is the English catalogue `data/i18n/en.po`; the macOS, Windows and Linux
//! front ends look a string up by key, so a translation is one more file of the same shape
//! and is the same for every platform.
//!
//! # Format
//!
//! A catalogue is a gettext PO file used with message keys: `msgid` is the stable key
//! (`settings.scheme.label`), `msgstr` the text in that language. Keys never change when
//! the English wording does, so a copy edit does not invalidate a translation.
//! `#.` comments are notes for translators; `#,` flags are read (an entry flagged
//! `fuzzy` is ignored outside English, as gettext does); `msgctxt` and plural forms are
//! not used.
//!
//! # Placeholders
//!
//! A text may hold named placeholders such as `{count}`. [`tr_args`] fills them in; the
//! hosts fill them in themselves (a plain replace), so the FFI only hands out the text.
//!
//! # Fallback
//!
//! Looking up a key tries the current language (its full tag, then its first part:
//! `zh-Hans` then `zh`), then English, then returns the key itself, so a missing
//! translation shows English and a missing key shows something recognisable.
//!
//! English and French are shipped. A translation is added by putting `data/i18n/<tag>.po`
//! in [`CATALOGUES`] and its name in [`LANGUAGES`]. A shipped translation covers every key
//! (a test enforces it), so no window is half in one language.

use std::collections::HashMap;
use std::fmt;
use std::sync::{OnceLock, RwLock};

/// The English catalogue: the source of truth for every interface string.
pub const EN_PO: &str = include_str!("../data/i18n/en.po");

/// Shipped translations: (language tag, PO text). English is separate ([`EN_PO`]).
/// Add a language here when its `.po` file has been reviewed by a speaker.
pub const CATALOGUES: &[(&str, &str)] = &[("fr", include_str!("../data/i18n/fr.po"))];

/// The languages a person can choose, each as (tag, its own name). The name is written in
/// that language so a reader who cannot read the current one can still find theirs.
pub const LANGUAGES: &[(&str, &str)] = &[("en", "English"), ("fr", "Français")];

/// A catalogue: key to text.
pub type Catalogue = HashMap<String, String>;

/// Why a PO file could not be read.
#[derive(Debug, PartialEq, Eq)]
pub struct PoError {
    /// 1-based line of the problem.
    pub line: usize,
    pub message: String,
}

impl fmt::Display for PoError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "line {}: {}", self.line, self.message)
    }
}

impl std::error::Error for PoError {}

fn err<T>(line: usize, message: &str) -> Result<T, PoError> {
    Err(PoError {
        line,
        message: message.to_string(),
    })
}

/// Reads one quoted PO string (`"..."`) with its escapes.
fn unquote(s: &str, line: usize) -> Result<String, PoError> {
    let s = s.trim();
    let inner = match s.strip_prefix('"').and_then(|r| r.strip_suffix('"')) {
        Some(i) => i,
        None => return err(line, "expected a quoted string"),
    };
    let mut out = String::with_capacity(inner.len());
    let mut chars = inner.chars();
    while let Some(c) = chars.next() {
        if c != '\\' {
            out.push(c);
            continue;
        }
        match chars.next() {
            Some('n') => out.push('\n'),
            Some('t') => out.push('\t'),
            Some('"') => out.push('"'),
            Some('\\') => out.push('\\'),
            Some(_) | None => return err(line, "unknown escape in string"),
        }
    }
    Ok(out)
}

#[derive(PartialEq, Clone, Copy)]
enum Field {
    None,
    Id,
    Str,
}

/// Parses a PO file into a catalogue. `skip_fuzzy` drops entries flagged `#, fuzzy`.
/// The header entry (empty key) is skipped. A duplicate key is an error.
pub fn parse(po: &str, skip_fuzzy: bool) -> Result<Catalogue, PoError> {
    let mut out = Catalogue::new();
    let mut id = String::new();
    let mut text = String::new();
    let mut field = Field::None;
    let mut have_entry = false;
    let mut fuzzy = false;
    let mut entry_line = 0;

    fn flush(
        out: &mut Catalogue,
        id: &mut String,
        text: &mut String,
        have: &mut bool,
        fuzzy: &mut bool,
        skip_fuzzy: bool,
        line: usize,
    ) -> Result<(), PoError> {
        if *have {
            let key = std::mem::take(id);
            let value = std::mem::take(text);
            if !key.is_empty()
                && !(skip_fuzzy && *fuzzy)
                && !value.is_empty()
                && out.insert(key.clone(), value).is_some()
            {
                return err(line, &format!("duplicate key {key:?}"));
            }
        }
        *have = false;
        *fuzzy = false;
        id.clear();
        text.clear();
        Ok(())
    }

    for (i, raw) in po.lines().enumerate() {
        let n = i + 1;
        let line = raw.trim();
        if line.is_empty() {
            flush(
                &mut out,
                &mut id,
                &mut text,
                &mut have_entry,
                &mut fuzzy,
                skip_fuzzy,
                entry_line,
            )?;
            field = Field::None;
            continue;
        }
        if let Some(rest) = line.strip_prefix("#,") {
            // A flag line starts the next entry's comments.
            if have_entry && field == Field::Str {
                flush(
                    &mut out,
                    &mut id,
                    &mut text,
                    &mut have_entry,
                    &mut fuzzy,
                    skip_fuzzy,
                    entry_line,
                )?;
            }
            if rest.split([',', ' ']).any(|f| f == "fuzzy") {
                fuzzy = true;
            }
            continue;
        }
        if line.starts_with('#') {
            if have_entry && field == Field::Str {
                flush(
                    &mut out,
                    &mut id,
                    &mut text,
                    &mut have_entry,
                    &mut fuzzy,
                    skip_fuzzy,
                    entry_line,
                )?;
                field = Field::None;
            }
            continue;
        }
        if let Some(rest) = line.strip_prefix("msgid ") {
            if have_entry {
                flush(
                    &mut out,
                    &mut id,
                    &mut text,
                    &mut have_entry,
                    &mut fuzzy,
                    skip_fuzzy,
                    entry_line,
                )?;
            }
            have_entry = true;
            entry_line = n;
            id = unquote(rest, n)?;
            field = Field::Id;
        } else if let Some(rest) = line.strip_prefix("msgstr ") {
            if field != Field::Id {
                return err(n, "msgstr without a msgid");
            }
            text = unquote(rest, n)?;
            field = Field::Str;
        } else if line.starts_with("msgctxt")
            || line.starts_with("msgid_plural")
            || line.starts_with("msgstr[")
        {
            return err(n, "msgctxt and plural forms are not used");
        } else if line.starts_with('"') {
            let piece = unquote(line, n)?;
            match field {
                Field::Id => id.push_str(&piece),
                Field::Str => text.push_str(&piece),
                Field::None => return err(n, "a string with no msgid or msgstr before it"),
            }
        } else {
            return err(n, "unrecognised line");
        }
    }
    flush(
        &mut out,
        &mut id,
        &mut text,
        &mut have_entry,
        &mut fuzzy,
        skip_fuzzy,
        entry_line,
    )?;
    Ok(out)
}

fn english() -> &'static Catalogue {
    static EN: OnceLock<Catalogue> = OnceLock::new();
    // The file is part of the build and checked by tests: a failure here is a bug, not input.
    EN.get_or_init(|| {
        let mut c = parse(EN_PO, false).expect("data/i18n/en.po must parse");
        // The symbol catalogue's labels, notes and category names are English in its data file
        // (`data/symbols.tsv`), the one place they are written; a translation supplies the same
        // keys (`symbols.item.<id>.label`, `.note`, `symbols.cat.<name>`).
        for s in crate::symbols::catalogue() {
            c.insert(s.label_key(), s.label.clone());
            if !s.note.is_empty() {
                c.insert(s.note_key(), s.note.clone());
            }
            c.insert(
                crate::symbols::category_key(&s.category),
                s.category.clone(),
            );
        }
        c
    })
}

fn translations() -> &'static HashMap<String, Catalogue> {
    static ALL: OnceLock<HashMap<String, Catalogue>> = OnceLock::new();
    ALL.get_or_init(|| {
        CATALOGUES
            .iter()
            .filter_map(|(tag, po)| parse(po, true).ok().map(|c| ((*tag).to_string(), c)))
            .collect()
    })
}

fn current() -> &'static RwLock<String> {
    static LANG: OnceLock<RwLock<String>> = OnceLock::new();
    LANG.get_or_init(|| RwLock::new("en".to_string()))
}

/// Normalises a tag: `zh_Hans`, `ZH-hans` become `zh-hans`.
fn normal(tag: &str) -> String {
    tag.trim().replace('_', "-").to_ascii_lowercase()
}

/// A built-in test language: English with accents, padded by a third and wrapped in
/// brackets. Run a program in it (`LANGUAGE=x-pseudo` on Linux, or
/// `ttime_i18n_set_language("x-pseudo")`) to see which text is not in the catalogue yet (it
/// stays plain) and where longer words clip.
pub const PSEUDO: &str = "x-pseudo";

/// The pseudo-language form of `text`. `{name}` placeholders are left exactly as they are.
pub fn pseudo(text: &str) -> String {
    let mut out = String::from("⟦");
    let mut letters = 0usize;
    let mut in_placeholder = false;
    for c in text.chars() {
        match c {
            '{' => in_placeholder = true,
            '}' => in_placeholder = false,
            _ => {}
        }
        if in_placeholder || c == '}' {
            out.push(c);
            continue;
        }
        let accented = match c {
            'a' => 'á',
            'e' => 'é',
            'i' => 'í',
            'o' => 'ó',
            'u' => 'ú',
            'y' => 'ý',
            'c' => 'ç',
            'n' => 'ñ',
            's' => 'š',
            'A' => 'Á',
            'E' => 'É',
            'I' => 'Í',
            'O' => 'Ó',
            'U' => 'Ú',
            other => other,
        };
        if c.is_alphabetic() {
            letters += 1;
        }
        out.push(accented);
    }
    out.push(' ');
    out.extend(std::iter::repeat_n('·', letters / 3));
    out.push('⟧');
    out
}

/// A second test language, for tall scripts: every English word becomes a Tibetan syllable with
/// a deep stack and vowel signs, joined by tsheg. It is layout stress text and means nothing (it
/// is not a translation). Run a program in it (`LANGUAGE=x-pseudo-bo` on Linux) to see where line
/// heights clip stacks, and whether lines wrap at the tsheg.
pub const PSEUDO_TALL: &str = "x-pseudo-bo";

/// Real syllables with stacks above and below the base line.
const TALL_SYLLABLES: [&str; 5] = ["བསྒྲུབས", "རྒྱུད", "སྦྱོར", "ཧཱུྃ", "སྒྲོལ"];

/// The tall-script form of `text`. `{name}` placeholders are kept as they are; line breaks too.
pub fn pseudo_tall(text: &str) -> String {
    let mut next = 0;
    let lines: Vec<String> = text
        .split('\n')
        .map(|line| {
            let mut out = String::from("⟦");
            for word in line.split_whitespace() {
                let kept = placeholders(word);
                if kept.is_empty() {
                    out.push_str(TALL_SYLLABLES[next % TALL_SYLLABLES.len()]);
                    next += 1;
                } else {
                    for name in kept {
                        out.push_str(&format!("{{{name}}}"));
                    }
                }
                out.push('་');
            }
            out.push('⟧');
            out
        })
        .collect();
    lines.join("\n")
}

/// The name of a listed language, written in that language ("Français" for `fr`).
pub fn language_name(tag: &str) -> Option<&'static str> {
    let tag = normal(tag);
    LANGUAGES.iter().find(|(t, _)| *t == tag).map(|(_, n)| *n)
}

/// Whether text is available in this language (English always is).
pub fn has_language(tag: &str) -> bool {
    let tag = normal(tag);
    if tag == "en" || tag.starts_with("en-") || tag == PSEUDO || tag == PSEUDO_TALL {
        return true;
    }
    let t = translations();
    t.contains_key(&tag) || tag.split('-').next().is_some_and(|p| t.contains_key(p))
}

/// Chooses the language used by [`tr`]. Returns false, and keeps the current language,
/// when there is no catalogue for the tag.
pub fn set_language(tag: &str) -> bool {
    if !has_language(tag) {
        return false;
    }
    let tag = normal(tag);
    let tag = if tag.starts_with("en-") {
        "en".to_string()
    } else {
        tag
    };
    *current().write().expect("language lock") = tag;
    true
}

/// The language [`tr`] uses now (`en` unless [`set_language`] chose another).
pub fn language() -> String {
    current().read().expect("language lock").clone()
}

fn lookup(tag: &str, key: &str) -> Option<&'static str> {
    let t = translations();
    t.get(tag)
        .or_else(|| tag.split('-').next().and_then(|p| t.get(p)))
        .and_then(|c| c.get(key))
        .map(String::as_str)
}

/// The text for `key` in the current language, else in English, else the key.
pub fn tr(key: &str) -> String {
    tr_in(&language(), key)
}

/// The text for `key` in the language `tag`, else English, else the key. For code that has to
/// show text in a language other than the current one (and for tests, which must not change the
/// global language).
pub fn tr_in(tag: &str, key: &str) -> String {
    if tag == PSEUDO {
        return pseudo(&tr_in("en", key));
    }
    if tag == PSEUDO_TALL {
        return pseudo_tall(&tr_in("en", key));
    }
    if tag != "en" {
        if let Some(s) = lookup(tag, key) {
            return s.to_string();
        }
    }
    english()
        .get(key)
        .cloned()
        .unwrap_or_else(|| key.to_string())
}

/// [`tr`] with `{name}` placeholders replaced. A placeholder with no value is left as written.
pub fn tr_args(key: &str, args: &[(&str, &str)]) -> String {
    let mut s = tr(key);
    for (name, value) in args {
        s = s.replace(&format!("{{{name}}}"), value);
    }
    s
}

/// The English text for `key` with `{name}` placeholders replaced, whatever the current
/// language. For the plain-text English `message` that diagnostics keep for logs and tests.
pub fn english_args(key: &str, args: &[(&str, &str)]) -> String {
    let mut s = english()
        .get(key)
        .cloned()
        .unwrap_or_else(|| key.to_string());
    for (name, value) in args {
        s = s.replace(&format!("{{{name}}}"), value);
    }
    s
}

/// A JavaScript statement that sets `window.TTIME_STRINGS` to the texts of every key that starts
/// with `prefix`, in the current language, for a web page a host shows (the shared dictionary
/// page). The host runs it before the page's own script. The JSON is also valid JavaScript:
/// the characters that are not (U+2028, U+2029) and `<` are written as escapes.
pub fn page_script(prefix: &str) -> String {
    let mut out = String::from("window.TTIME_STRINGS=");
    out.push('{');
    let mut first = true;
    for key in keys().into_iter().filter(|k| k.starts_with(prefix)) {
        if !first {
            out.push(',');
        }
        first = false;
        json_string(&mut out, key);
        out.push(':');
        json_string(&mut out, &tr(key));
    }
    out.push_str("};");
    out
}

fn json_string(out: &mut String, s: &str) {
    out.push('"');
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            '<' | '\u{2028}' | '\u{2029}' => out.push_str(&format!("\\u{:04x}", c as u32)),
            c if (c as u32) < 0x20 => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
}

/// Every key of the English catalogue, sorted (for tools and tests).
pub fn keys() -> Vec<&'static str> {
    let mut k: Vec<&str> = english().keys().map(String::as_str).collect();
    k.sort_unstable();
    k
}

/// The placeholder names in a text: `"{a} and {b}"` gives `["a", "b"]`.
pub fn placeholders(text: &str) -> Vec<String> {
    let mut out = Vec::new();
    let mut rest = text;
    while let Some(start) = rest.find('{') {
        let after = &rest[start + 1..];
        match after.find('}') {
            Some(end) => {
                out.push(after[..end].to_string());
                rest = &after[end + 1..];
            }
            None => break,
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_comments_escapes_and_continuations() {
        let po = r#"
# translator comment
#. note for translators
msgid ""
msgstr "Language: en\n"

msgid "a.b"
msgstr "One"

#. note
msgid "long"
msgstr ""
"first line\n"
"second \"quoted\" \\ end"
"#;
        let c = parse(po, false).unwrap();
        assert_eq!(c.len(), 2);
        assert_eq!(c["a.b"], "One");
        assert_eq!(c["long"], "first line\nsecond \"quoted\" \\ end");
    }

    #[test]
    fn pseudo_language_keeps_placeholders_and_changes_every_text() {
        assert_eq!(
            pseudo("Version {tag} is available."),
            "⟦Véršíóñ {tag} íš áváíláblé. ······⟧"
        );
        for key in keys() {
            let text = tr_in("en", key);
            let shown = tr_in(PSEUDO, key);
            assert_eq!(placeholders(&shown), placeholders(&text), "{key}");
            assert!(shown.starts_with('⟦') && shown.ends_with('⟧'), "{key}");
        }
        assert!(has_language("x-pseudo"));
    }

    #[test]
    fn tall_pseudo_language_is_tibetan_and_keeps_placeholders_and_line_breaks() {
        assert_eq!(pseudo_tall("Version {tag} is"), "⟦བསྒྲུབས་{tag}་རྒྱུད་⟧");
        for key in keys() {
            let text = tr_in("en", key);
            let shown = tr_in(PSEUDO_TALL, key);
            let mut kept = placeholders(&text);
            // `{wylie}` in the editor hint is wrapped in punctuation but is still kept.
            let mut got = placeholders(&shown);
            kept.sort();
            got.sort();
            assert_eq!(got, kept, "{key}");
            assert_eq!(
                shown.matches('\n').count(),
                text.matches('\n').count(),
                "{key}"
            );
        }
        assert!(has_language("x-pseudo-bo"));
    }

    #[test]
    fn fuzzy_entries_are_skipped_when_asked() {
        let po = "#, fuzzy\nmsgid \"k\"\nmsgstr \"maybe\"\n\nmsgid \"j\"\nmsgstr \"sure\"\n";
        assert_eq!(parse(po, true).unwrap().len(), 1);
        assert_eq!(parse(po, false).unwrap().len(), 2);
    }

    #[test]
    fn empty_translations_are_left_out_so_fallback_applies() {
        let c = parse("msgid \"k\"\nmsgstr \"\"\n", false).unwrap();
        assert!(c.is_empty());
    }

    #[test]
    fn rejects_duplicates_and_unsupported_syntax() {
        let dup = "msgid \"k\"\nmsgstr \"a\"\n\nmsgid \"k\"\nmsgstr \"b\"\n";
        assert!(parse(dup, false).unwrap_err().message.contains("duplicate"));
        assert!(parse("msgctxt \"x\"\n", false).is_err());
        assert!(parse("msgid \"a\"\nmsgid_plural \"b\"\n", false).is_err());
        assert!(parse("garbage\n", false).is_err());
        assert!(parse("msgid \"bad \\q\"\nmsgstr \"x\"\n", false).is_err());
    }

    #[test]
    fn english_catalogue_is_well_formed() {
        let c = parse(EN_PO, false).expect("en.po parses");
        assert!(!c.is_empty(), "the English catalogue has no entries");
        for (key, text) in &c {
            assert!(
                key.chars().all(|ch| ch.is_ascii_lowercase()
                    || ch.is_ascii_digit()
                    || ch == '.'
                    || ch == '_'),
                "key {key:?} must be lower-case words joined by '.' or '_'"
            );
            assert!(
                key.contains('.'),
                "key {key:?} should start with an area, like settings."
            );
            assert!(!key.starts_with('.') && !key.ends_with('.') && !key.contains(".."));
            assert!(!text.trim().is_empty(), "{key} is empty");
            // Braces must pair up and hold plain names, so hosts can replace them.
            let opens = text.matches('{').count();
            let closes = text.matches('}').count();
            assert_eq!(opens, closes, "{key}: unbalanced braces");
            for p in placeholders(text) {
                assert!(
                    !p.is_empty() && p.chars().all(|ch| ch.is_ascii_lowercase() || ch == '_'),
                    "{key}: placeholder {{{p}}} must be a lower-case name"
                );
            }
        }
    }

    #[test]
    fn every_shipped_translation_parses_and_only_uses_known_keys() {
        let en = english();
        for (tag, po) in CATALOGUES {
            let c = parse(po, true).unwrap_or_else(|e| panic!("{tag}.po: {e}"));
            for (key, text) in &c {
                let base = en
                    .get(key)
                    .unwrap_or_else(|| panic!("{tag}.po has the unknown key {key}"));
                let mut a = placeholders(base);
                let mut b = placeholders(text);
                a.sort();
                b.sort();
                assert_eq!(a, b, "{tag}.po {key}: placeholders differ from English");
            }
        }
    }

    #[test]
    fn shipped_translations_cover_every_key_and_keep_line_breaks() {
        let en = english();
        for (tag, po) in CATALOGUES {
            let c = parse(po, true).unwrap();
            for (key, base) in en {
                let text = c.get(key).unwrap_or_else(|| panic!("{tag}.po lacks {key}"));
                assert_eq!(
                    base.matches('\n').count(),
                    text.matches('\n').count(),
                    "{tag}.po {key}: line breaks differ from English"
                );
            }
        }
    }

    #[test]
    fn every_listed_language_is_available() {
        assert_eq!(LANGUAGES[0].0, "en");
        for (tag, name) in LANGUAGES {
            assert!(has_language(tag), "{tag}");
            assert!(!name.is_empty());
        }
        for (tag, _) in CATALOGUES {
            assert!(
                LANGUAGES.iter().any(|(t, _)| t == tag),
                "{tag} is not listed"
            );
        }
        assert_eq!(tr_in("fr", "common.cancel"), "Annuler");
        assert_eq!(tr_in("fr-CA", "common.cancel"), "Annuler");
        assert_eq!(tr_in("de", "common.cancel"), "Cancel");
    }

    #[test]
    fn page_script_is_a_javascript_assignment_in_the_current_language() {
        let s = page_script("common.");
        assert!(s.starts_with("window.TTIME_STRINGS={"));
        assert!(s.ends_with("};"));
        assert!(s.contains("\"common.cancel\":\"Cancel\""));
        assert!(!s.contains("settings."));
        // Quotes and line breaks are escaped; `<` cannot end a script block.
        let all = page_script("dictionary.");
        assert!(all.contains("\\n"), "the Windows hint has a line break");
        assert!(!all.contains('\n'));
        assert!(!all.contains("</"));
    }

    #[test]
    fn lookup_falls_back_to_the_key() {
        assert_eq!(tr("no.such.key.here"), "no.such.key.here");
    }

    #[test]
    fn english_is_always_available_and_unknown_languages_are_refused() {
        assert!(has_language("en"));
        assert!(has_language("en_GB"));
        assert!(has_language("EN-us"));
        assert!(!has_language("xx"));
        assert!(!set_language("xx"));
        assert_eq!(language(), "en");
    }

    #[test]
    fn placeholders_are_filled_and_unknown_ones_stay() {
        assert_eq!(placeholders("{a} and {b} and {a}"), ["a", "b", "a"]);
        assert_eq!(placeholders("no braces"), Vec::<String>::new());
        // tr_args on a missing key works on the key text itself.
        assert_eq!(tr_args("x.{n}.y", &[("n", "3")]), "x.3.y");
        assert_eq!(tr_args("x.{n}.y", &[("m", "3")]), "x.{n}.y");
    }
}
