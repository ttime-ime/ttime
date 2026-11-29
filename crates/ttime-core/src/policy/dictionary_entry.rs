//! Reading one entry from Christian Steinert's dictionary API (`GET /term/bo/{key}`:
//! a JSON object of dictionary name -> plain-text definition) into the sections an
//! app draws, the same on every platform. See `dictionary.rs` for the lookup.

use crate::ewts::{convert, Options};
use crate::json;

/// English dictionaries most readers want first, in this order.
const PREFERRED: &[&str] = &[
    "RangjungYeshe",
    "Hopkins2015",
    "Berzin",
    "IvesWaldo",
    "JimValby",
    "84000Dict",
    "RichardBarron",
    "TsepakRigdzin",
    "DanMartin",
    "ThomasDoctor",
    "Berzin-Def",
    "Hopkins-Def2015",
    "84000Definitions",
];

/// Dictionaries an app shows before offering the rest.
pub const SHOWN_AT_FIRST: usize = 8;

#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord)]
pub enum Kind {
    /// The scholar's own entry (local lexicon); sorted first when present.
    User,
    English,
    Sanskrit,
    /// Written in Tibetan; the whole text is Wylie.
    Tibetan,
    /// A scanned dictionary: the API has only a page reference.
    Scan,
}

impl Kind {
    pub fn as_str(self) -> &'static str {
        match self {
            Kind::User => "user",
            Kind::English => "english",
            Kind::Sanskrit => "sanskrit",
            Kind::Tibetan => "tibetan",
            Kind::Scan => "scan",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Segment {
    Text(String),
    /// Tibetan, in Unicode, with the Wylie it was written in (to look it up).
    Tibetan {
        text: String,
        wylie: String,
    },
    /// A category label such as `<person>`.
    Label(String),
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Section {
    /// The API's name (RangjungYeshe).
    pub id: String,
    /// For people (Rangjung Yeshe).
    pub title: String,
    pub kind: Kind,
    /// One per sense.
    pub senses: Vec<Vec<Segment>>,
}

/// An entry's sections in reading order: English (the preferred ones first),
/// Sanskrit, Tibetan-language, scans. `None` if `api_json` isn't a JSON object.
pub fn read(api_json: &str) -> Option<Vec<Section>> {
    let fields = parse_string_object(api_json)?;
    let mut sections: Vec<Section> = fields
        .into_iter()
        .filter_map(|(id, text)| {
            let kind = kind_of(&id);
            let senses = senses(&text, kind);
            (!senses.is_empty()).then(|| Section {
                title: title(&id),
                id,
                kind,
                senses,
            })
        })
        .collect();
    sections.sort_by(|a, b| {
        let rank = |s: &Section| {
            PREFERRED
                .iter()
                .position(|p| *p == s.id)
                .unwrap_or(usize::MAX)
        };
        (a.kind, rank(a), &a.title).cmp(&(b.kind, rank(b), &b.title))
    });
    Some(sections)
}

/// [`read`] as JSON for the apps:
/// `{"shownAtFirst":8,"sections":[{"id","title","kind","senses":[[segment...]...]}...]}`
/// with each segment `{"text":"..."}`, `{"tibetan":"...","wylie":"..."}` or
/// `{"label":"..."}`. `None` if `api_json` isn't a JSON object.
pub fn read_json(api_json: &str) -> Option<String> {
    let sections = read(api_json)?;
    Some(sections_json(&sections, None))
}

/// Serialize Steinert sections (and optional per-id note markdown) for the apps.
/// `notes` maps Steinert dictionary id → markdown. Each matching section gains
/// `"note":{"markdown":"...","editable":true}`.
pub fn sections_json(sections: &[Section], notes: Option<&[(String, String)]>) -> String {
    let note_of = |id: &str| -> Option<&str> {
        notes.and_then(|ns| {
            ns.iter()
                .find(|(k, _)| k == id)
                .map(|(_, md)| md.as_str())
        })
    };
    let items: Vec<String> = sections
        .iter()
        .map(|s| {
            let senses: Vec<String> = s
                .senses
                .iter()
                .map(|sense| {
                    let segs: Vec<String> = sense
                        .iter()
                        .map(|seg| match seg {
                            Segment::Text(t) => format!("{{\"text\":{}}}", json::string(t)),
                            Segment::Tibetan { text, wylie } => format!(
                                "{{\"tibetan\":{},\"wylie\":{}}}",
                                json::string(text),
                                json::string(wylie)
                            ),
                            Segment::Label(l) => format!("{{\"label\":{}}}", json::string(l)),
                        })
                        .collect();
                    format!("[{}]", segs.join(","))
                })
                .collect();
            let mut obj = format!(
                "{{\"id\":{},\"title\":{},\"kind\":{},\"senses\":[{}]",
                json::string(&s.id),
                json::string(&s.title),
                json::string(s.kind.as_str()),
                senses.join(",")
            );
            if let Some(md) = note_of(&s.id) {
                obj.push_str(&format!(
                    ",\"note\":{{\"markdown\":{},\"editable\":true}}",
                    json::string(md)
                ));
            }
            obj.push('}');
            obj
        })
        .collect();
    format!(
        "{{\"shownAtFirst\":{SHOWN_AT_FIRST},\"sections\":[{}]}}",
        items.join(",")
    )
}

/// A `kind: "user"` section object for the composed entry JSON.
pub fn user_section_json(markdown: &str) -> String {
    format!(
        "{{\"id\":{},\"title\":{},\"kind\":{},\"markdown\":{},\"editable\":true}}",
        json::string("User"),
        json::string("Your dictionary"),
        json::string(Kind::User.as_str()),
        json::string(markdown)
    )
}

fn kind_of(id: &str) -> Kind {
    if id.contains("Scan") {
        return Kind::Scan;
    }
    // Hopkins-ExamplesTib, tshig-mdzod-chen-mo-Tib, Hopkins-TibetanSynonyms1992, ...
    if id.ends_with("Tib") || id.ends_with("Tib2015") || id.contains("Tibetan") {
        return Kind::Tibetan;
    }
    // The Tibetan-language dictionaries are named by their Wylie title (bod_yig_...).
    if id.starts_with(|c: char| c.is_ascii_lowercase()) && id.contains('_') {
        return Kind::Tibetan;
    }
    if id.contains("Skt") || id.starts_with("Mahavyutpatti") {
        return Kind::Sanskrit;
    }
    Kind::English
}

/// RangjungYeshe -> Rangjung Yeshe; Hopkins2015 -> Hopkins 2015; bod_yig_tshig_gter -> bod yig tshig gter.
fn title(id: &str) -> String {
    let mut out = String::new();
    let mut prev: Option<char> = None;
    for c in id.chars() {
        if c == '_' || c == '-' {
            out.push(' ');
        } else {
            if let Some(p) = prev {
                let boundary = (c.is_uppercase() && p.is_lowercase())
                    || (c.is_ascii_digit() && p.is_alphabetic())
                    || (c.is_alphabetic() && p.is_ascii_digit());
                if boundary {
                    out.push(' ');
                }
            }
            out.push(c);
        }
        prev = Some(c);
    }
    out.split_whitespace().collect::<Vec<_>>().join(" ")
}

/// A definition's senses: split at `\n-----\n`, literal `\n` read as a line break,
/// `[sound:…]` dropped, blank lines closed up, `{wylie}` and `<label>` marked. In a
/// Tibetan-language dictionary the whole text is Wylie.
fn senses(raw: &str, kind: Kind) -> Vec<Vec<Segment>> {
    let text = drop_sound(&raw.replace("\\n", "\n"));
    let text = close_blank_lines(&text);
    text.split("\n-----\n")
        .filter_map(|sense| {
            let s = sense.trim();
            if s.is_empty() {
                return None;
            }
            if kind == Kind::Tibetan {
                let w: String = s.chars().filter(|c| *c != '{' && *c != '}').collect();
                return Some(vec![tibetan(&w)]);
            }
            Some(segments(s))
        })
        .collect()
}

fn drop_sound(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    let mut rest = s;
    while let Some(i) = rest.find("[sound:") {
        out.push_str(&rest[..i]);
        match rest[i..].find(']') {
            Some(j) => rest = &rest[i + j + 1..],
            None => {
                rest = "";
            }
        }
    }
    out.push_str(rest);
    out
}

fn close_blank_lines(s: &str) -> String {
    let mut out: Vec<&str> = Vec::new();
    for line in s.split('\n') {
        if line.trim().is_empty() && out.last().is_some_and(|l: &&str| l.trim().is_empty()) {
            continue;
        }
        out.push(line);
    }
    // A blank line between two lines of text is not a sense break either.
    let joined = out.join("\n");
    let mut result = String::with_capacity(joined.len());
    let mut lines = joined.split('\n').peekable();
    while let Some(line) = lines.next() {
        if line.trim().is_empty() && !result.is_empty() && lines.peek().is_some() {
            continue;
        }
        result.push_str(line);
        if lines.peek().is_some() {
            result.push('\n');
        }
    }
    result
}

fn tibetan(wylie: &str) -> Segment {
    let w = wylie.trim();
    Segment::Tibetan {
        text: convert(w, Options::default()).text,
        wylie: w.to_string(),
    }
}

fn segments(s: &str) -> Vec<Segment> {
    let mut out = Vec::new();
    let mut text = String::new();
    let flush = |text: &mut String, out: &mut Vec<Segment>| {
        if !text.is_empty() {
            out.push(Segment::Text(std::mem::take(text)));
        }
    };
    let mut rest = s;
    while let Some(c) = rest.chars().next() {
        if c == '{' {
            if let Some(end) = rest.find('}') {
                flush(&mut text, &mut out);
                out.push(tibetan(&rest[1..end]));
                rest = &rest[end + 1..];
                continue;
            }
        }
        if c == '<' {
            let name_len = rest[1..]
                .find(|ch: char| !ch.is_ascii_lowercase())
                .unwrap_or(rest.len() - 1);
            if name_len > 0 && rest[1 + name_len..].starts_with('>') {
                flush(&mut text, &mut out);
                out.push(Segment::Label(rest[1..1 + name_len].to_string()));
                rest = rest[2 + name_len..].trim_start();
                continue;
            }
        }
        text.push(c);
        rest = &rest[c.len_utf8()..];
    }
    flush(&mut text, &mut out);
    out
}

/// A JSON object whose values are strings, in document order; other values are
/// skipped. `None` if the text isn't a JSON object.
fn parse_string_object(s: &str) -> Option<Vec<(String, String)>> {
    let mut p = Parser {
        b: s.as_bytes(),
        i: 0,
    };
    p.ws();
    p.eat(b'{')?;
    let mut out = Vec::new();
    p.ws();
    if p.peek() == Some(b'}') {
        return Some(out);
    }
    loop {
        p.ws();
        let key = p.string()?;
        p.ws();
        p.eat(b':')?;
        p.ws();
        if p.peek() == Some(b'"') {
            out.push((key, p.string()?));
        } else {
            p.skip_value()?;
        }
        p.ws();
        match p.next()? {
            b',' => continue,
            b'}' => return Some(out),
            _ => return None,
        }
    }
}

struct Parser<'a> {
    b: &'a [u8],
    i: usize,
}

impl Parser<'_> {
    fn peek(&self) -> Option<u8> {
        self.b.get(self.i).copied()
    }
    fn next(&mut self) -> Option<u8> {
        let c = self.peek()?;
        self.i += 1;
        Some(c)
    }
    fn eat(&mut self, c: u8) -> Option<()> {
        (self.next()? == c).then_some(())
    }
    fn ws(&mut self) {
        while matches!(self.peek(), Some(b' ' | b'\t' | b'\n' | b'\r')) {
            self.i += 1;
        }
    }
    fn hex4(&mut self) -> Option<u32> {
        let h = std::str::from_utf8(self.b.get(self.i..self.i + 4)?).ok()?;
        self.i += 4;
        u32::from_str_radix(h, 16).ok()
    }
    fn string(&mut self) -> Option<String> {
        self.eat(b'"')?;
        let mut out: Vec<u8> = Vec::new();
        loop {
            match self.next()? {
                b'"' => return String::from_utf8(out).ok(),
                b'\\' => {
                    let c = match self.next()? {
                        b'"' => '"',
                        b'\\' => '\\',
                        b'/' => '/',
                        b'b' => '\u{8}',
                        b'f' => '\u{c}',
                        b'n' => '\n',
                        b'r' => '\r',
                        b't' => '\t',
                        b'u' => {
                            let hi = self.hex4()?;
                            let code = if (0xD800..0xDC00).contains(&hi) {
                                self.eat(b'\\')?;
                                self.eat(b'u')?;
                                let lo = self.hex4()?;
                                0x10000 + ((hi - 0xD800) << 10) + (lo.checked_sub(0xDC00)? & 0x3FF)
                            } else {
                                hi
                            };
                            char::from_u32(code).unwrap_or('\u{FFFD}')
                        }
                        _ => return None,
                    };
                    let mut buf = [0u8; 4];
                    out.extend_from_slice(c.encode_utf8(&mut buf).as_bytes());
                }
                c => out.push(c),
            }
        }
    }
    /// Skips a non-string value (number, true/false/null, array, object).
    fn skip_value(&mut self) -> Option<()> {
        let mut depth = 0usize;
        loop {
            match self.peek()? {
                b'"' => {
                    self.string()?;
                    if depth == 0 {
                        return Some(());
                    }
                    continue;
                }
                b'[' | b'{' => depth += 1,
                b']' | b'}' => {
                    if depth == 0 {
                        return Some(());
                    }
                    depth -= 1;
                    self.i += 1;
                    if depth == 0 {
                        return Some(());
                    }
                    continue;
                }
                b',' if depth == 0 => return Some(()),
                _ => {}
            }
            self.i += 1;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const ENTRY: &str = r#"{"IvesWaldo":"bodhisattva; {byang sems}","RangjungYeshe":"bodhisattva\n-----\nawakening being",
        "Jaeschke_Scan":"400?","84000Dict":"<person> Sukha\n-----\n<term> bliss [sound:x.mp3]",
        "tshig-mdzod-chen-mo-Tib":"{sems can} gyi don","Hopkins-Skt2015":"[LCh]bodhisattva",
        "Empty":" ","84000Definitions":"a\\n\\nSynonyms: {mdzes pa}","n":3,"o":{"x":[1,"}"]}}"#;

    fn tib(text: &str, wylie: &str) -> Segment {
        Segment::Tibetan {
            text: text.into(),
            wylie: wylie.into(),
        }
    }

    #[test]
    fn sections_in_reading_order() {
        let s = read(ENTRY).unwrap();
        let ids: Vec<&str> = s.iter().map(|s| s.id.as_str()).collect();
        assert_eq!(
            ids,
            [
                "RangjungYeshe",
                "IvesWaldo",
                "84000Dict",
                "84000Definitions",
                "Hopkins-Skt2015",
                "tshig-mdzod-chen-mo-Tib",
                "Jaeschke_Scan"
            ]
        );
        assert_eq!(s[0].senses.len(), 2);
        assert_eq!(s[0].title, "Rangjung Yeshe");
        assert_eq!(
            s[1].senses[0],
            [
                Segment::Text("bodhisattva; ".into()),
                tib("བྱང་སེམས", "byang sems")
            ]
        );
        assert_eq!(
            s[2].senses[1],
            [Segment::Label("term".into()), Segment::Text("bliss".into())]
        );
        assert_eq!(
            s[3].senses[0],
            [
                Segment::Text("a\nSynonyms: ".into()),
                tib("མཛེས་པ", "mdzes pa")
            ]
        );
        assert_eq!(s[5].kind, Kind::Tibetan);
        assert_eq!(s[5].senses[0], [tib("སེམས་ཅན་གྱི་དོན", "sems can gyi don")]);
        assert_eq!(s[6].kind, Kind::Scan);
    }

    #[test]
    fn kinds() {
        assert_eq!(kind_of("Hopkins-ExamplesTib"), Kind::Tibetan);
        assert_eq!(kind_of("Hopkins-TibetanSynonyms1992"), Kind::Tibetan);
        assert_eq!(kind_of("dag_tshig_gsar_bsgrigs-Tib"), Kind::Tibetan);
        assert_eq!(
            kind_of("bod_rgya_nang_don_rig_pai_tshig_mdzod"),
            Kind::Tibetan
        );
        assert_eq!(kind_of("Hopkins-othersEnglish2015"), Kind::English);
        assert_eq!(kind_of("NegiSkt"), Kind::Sanskrit);
        assert_eq!(kind_of("Mahavyutpatti-Scan-1989"), Kind::Scan);
    }

    #[test]
    fn titles() {
        assert_eq!(title("Hopkins-Def2015"), "Hopkins Def 2015");
        assert_eq!(title("84000Dict"), "84000 Dict");
        assert_eq!(
            title("bod_yig_tshig_gter_rgya_mtsho"),
            "bod yig tshig gter rgya mtsho"
        );
    }

    #[test]
    fn json_strings_and_errors() {
        let s = parse_string_object(r#"{"a":"x\"\\\/é😀\n","b":[1,{"c":"]"}],"d":"y"}"#).unwrap();
        assert_eq!(
            s,
            [("a".into(), "x\"\\/é😀\n".into()), ("d".into(), "y".into())]
        );
        assert_eq!(parse_string_object("{}").unwrap(), []);
        assert!(parse_string_object("[]").is_none());
        assert!(parse_string_object(r#"{"a":"x""#).is_none());
        assert!(read("not json").is_none());
    }

    #[test]
    fn as_json() {
        let j = read_json(r#"{"Berzin":"<term> {chos}"}"#).unwrap();
        assert_eq!(
            j,
            r#"{"shownAtFirst":8,"sections":[{"id":"Berzin","title":"Berzin","kind":"english","senses":[[{"label":"term"},{"tibetan":"ཆོས","wylie":"chos"}]]}]}"#
        );
    }
}
