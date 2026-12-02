//! The symbol catalogue: Tibetan punctuation, marks and Sanskrit letters with
//! the EWTS that produces each. The data lives in `data/symbols.tsv` and is
//! embedded here, so every front end (web palette, macOS panel) shows the same
//! entries and the same search results.
//!
//! The catalogue is a draft. Tests check that each entry's EWTS converts to
//! exactly its code points, but labels and notes have not been reviewed by a
//! Tibetologist.

use crate::i18n;
use std::sync::OnceLock;

const DATA: &str = include_str!("../data/symbols.tsv");

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Symbol {
    /// Stable identifier, for example `"shad"`.
    pub id: String,
    pub category: String,
    /// The Tibetan text this entry inserts (one or more code points).
    pub text: String,
    /// The EWTS that produces `text`, when the engine has one.
    pub ewts: Option<String>,
    /// Unicode character name(s), without the "TIBETAN " prefix.
    pub name: String,
    pub label: String,
    pub note: String,
    /// The fixture file that lists the same EWTS to Unicode pair, or `engine`.
    pub evidence: String,
}

/// The catalogue key of a category's title: `symbols.cat.head_marks` for `head marks`.
pub fn category_key(category: &str) -> String {
    format!("symbols.cat.{}", category.replace(' ', "_"))
}

/// A category's title in the language `tag` (`en` shows the category as written in the data).
pub fn category_title_in(tag: &str, category: &str) -> String {
    i18n::tr_in(tag, &category_key(category))
}

/// A category's title in the current interface language.
pub fn category_title(category: &str) -> String {
    category_title_in(&i18n::language(), category)
}

impl Symbol {
    /// The catalogue key of this entry's label (`symbols.item.<id>.label`). The English text is
    /// the `label` column of the data file; a translation supplies the same key.
    pub fn label_key(&self) -> String {
        format!("symbols.item.{}.label", self.id)
    }

    /// The catalogue key of this entry's note, for an entry that has one.
    pub fn note_key(&self) -> String {
        format!("symbols.item.{}.note", self.id)
    }

    /// The label in the language `tag`, else English.
    pub fn label_in(&self, tag: &str) -> String {
        i18n::tr_in(tag, &self.label_key())
    }

    /// The note in the language `tag`, else English; empty when the entry has no note.
    pub fn note_in(&self, tag: &str) -> String {
        if self.note.is_empty() {
            String::new()
        } else {
            i18n::tr_in(tag, &self.note_key())
        }
    }

    /// The label in the current interface language.
    pub fn localised_label(&self) -> String {
        self.label_in(&i18n::language())
    }

    /// The note in the current interface language.
    pub fn localised_note(&self) -> String {
        self.note_in(&i18n::language())
    }

    /// Code points as `U+0F0B`-style hex, space separated.
    pub fn code_points(&self) -> String {
        self.text
            .chars()
            .map(|c| format!("U+{:04X}", c as u32))
            .collect::<Vec<_>>()
            .join(" ")
    }
}

/// Parses catalogue text. Returns the first malformed line as an error.
pub fn parse(data: &str) -> Result<Vec<Symbol>, String> {
    let mut out = Vec::new();
    for (n, line) in data.lines().enumerate() {
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        let f: Vec<&str> = line.split('\t').collect();
        if f.len() != 8 {
            return Err(format!(
                "line {}: expected 8 fields, found {}",
                n + 1,
                f.len()
            ));
        }
        let mut text = String::new();
        for hex in f[2].split_whitespace() {
            let cp = u32::from_str_radix(hex, 16)
                .ok()
                .and_then(char::from_u32)
                .ok_or_else(|| format!("line {}: bad code point {hex:?}", n + 1))?;
            text.push(cp);
        }
        if text.is_empty() {
            return Err(format!("line {}: no code points", n + 1));
        }
        let ewts = match f[3] {
            "" => None,
            "\\s" => Some(" ".to_string()),
            e => Some(e.to_string()),
        };
        out.push(Symbol {
            id: f[0].to_string(),
            category: f[1].to_string(),
            text,
            ewts,
            name: f[4].to_string(),
            label: f[5].to_string(),
            note: f[6].to_string(),
            evidence: f[7].to_string(),
        });
    }
    Ok(out)
}

/// All catalogue entries, in file order.
pub fn catalogue() -> &'static [Symbol] {
    static CATALOGUE: OnceLock<Vec<Symbol>> = OnceLock::new();
    CATALOGUE.get_or_init(|| parse(DATA).expect("data/symbols.tsv is malformed (see tests)"))
}

/// Category names in order of first appearance.
pub fn categories() -> Vec<&'static str> {
    let mut seen: Vec<&'static str> = Vec::new();
    for s in catalogue() {
        if !seen.contains(&s.category.as_str()) {
            seen.push(&s.category);
        }
    }
    seen
}

/// Entries matching `query`. Every whitespace-separated word must appear
/// somewhere in the entry's id, category, label, Unicode name, note, EWTS,
/// code points (`0F0B` or `U+0F0B`) or text, ignoring case. An empty query
/// returns everything. An exact, case-sensitive EWTS match (EWTS distinguishes
/// `Ta` from `ta`) is listed first; otherwise the catalogue order is kept.
pub fn search(query: &str) -> Vec<&'static Symbol> {
    search_in(&i18n::language(), query)
}

/// [`search`] as a reader of the language `tag` would run it: the translated labels, notes and
/// category titles match as well as the English ones.
pub fn search_in(lang: &str, query: &str) -> Vec<&'static Symbol> {
    let q = query.trim();
    let words: Vec<String> = q
        .split_whitespace()
        .map(|w| w.to_lowercase().trim_start_matches("u+").to_string())
        .collect();
    let mut hits: Vec<&'static Symbol> = catalogue()
        .iter()
        .filter(|s| {
            let mut hay = format!(
                "{} {} {} {} {} {} {} {}",
                s.id,
                s.category,
                s.label,
                s.name,
                s.note,
                s.ewts.as_deref().unwrap_or(""),
                s.code_points(),
                s.text
            );
            // In another language the translated words match too, besides the English ones.
            if lang != "en" {
                hay.push_str(&format!(
                    " {} {} {}",
                    s.label_in(lang),
                    s.note_in(lang),
                    category_title_in(lang, &s.category)
                ));
            }
            let hay = hay.to_lowercase();
            words.iter().all(|w| hay.contains(w.as_str()))
        })
        .collect();
    if !q.is_empty() {
        hits.sort_by_key(|s| if s.ewts.as_deref() == Some(q) { 0 } else { 1 });
    }
    hits
}

/// [`search`] as a JSON array in display order:
/// `[{"id","category","categoryTitle","text","ewts"(or null),"name","label","note","evidence","codePoints"}]`.
/// `label`, `note` and `categoryTitle` are in the current interface language; `category` is the
/// stable name to filter by.
pub fn search_json(query: &str) -> String {
    use crate::json::string;
    let items: Vec<String> = search(query)
        .iter()
        .map(|s| {
            format!(
                "{{\"id\":{},\"category\":{},\"categoryTitle\":{},\"text\":{},\"ewts\":{},\"name\":{},\"label\":{},\"note\":{},\"evidence\":{},\"codePoints\":{}}}",
                string(&s.id),
                string(&s.category),
                string(&category_title(&s.category)),
                string(&s.text),
                s.ewts.as_deref().map_or("null".to_string(), string),
                string(&s.name),
                string(&s.localised_label()),
                string(&s.localised_note()),
                string(&s.evidence),
                string(&s.code_points())
            )
        })
        .collect();
    format!("[{}]", items.join(","))
}

/// [`categories`] as a JSON array of strings.
pub fn categories_json() -> String {
    let items: Vec<String> = categories().into_iter().map(crate::json::string).collect();
    format!("[{}]", items.join(","))
}
