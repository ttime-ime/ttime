//! Dictionary lookup: which word to look up, and the requests that look it up in
//! Christian Steinert's dictionary. Nothing from the dictionary is bundled, and
//! this module never goes on the network: each app sends the requests it builds.
//!
//! A native lookup is two requests:
//!
//! 1. `POST check_url()` with `check_body(&candidates)`: which of the words
//!    around the caret (see [`candidates`]) the dictionary has. [`pick`] reads
//!    the answer and returns the candidate to show, the longest word first.
//! 2. `GET entry_url(&candidate.key)`: that word's entry, a JSON map of
//!    dictionary name to plain-text definition.
//!
//! The API is documented at `{SITE}backend/openapi.yaml`.

use crate::ewts::unicode_to_ewts;
use crate::json;

/// Christian Steinert's Tibetan-English dictionary site. Nothing from it is bundled.
pub const SITE: &str = "https://dictionary.christian-steinert.de/";

/// The site's JSON API.
pub const API: &str = "https://dictionary.christian-steinert.de/backend/api";

/// What T-Time sends as its User-Agent, so the site can see who is calling.
pub fn user_agent() -> String {
    format!(
        "T-Time/{} (+https://github.com/ttime-ime/ttime)",
        env!("CARGO_PKG_VERSION")
    )
}

/// The longest word tried, in syllables.
const MAX_SYLLABLES: usize = 4;
/// How many syllables on each side of the caret's are considered.
const CONTEXT: usize = MAX_SYLLABLES - 1;

/// A word to look up: the Tibetan text and the dictionary's key for it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Candidate {
    /// Unicode Tibetan, syllables joined by tsheg, no trailing tsheg.
    pub term: String,
    /// The dictionary's key: EWTS, syllables separated by spaces, without `+`
    /// (the dictionary writes padma and buddha, not pad+ma and bud+dha).
    pub key: String,
    /// The word as written, or a form without a case particle (rje'i -> rje).
    pub stem: bool,
}

/// The words to try, best first. With a selection: the selection, then its form
/// without a case particle. Otherwise every run of up to four syllables that
/// includes the caret's syllable (the one the caret is in or just after), longest
/// first and, at equal length, the one that ends at the caret first; then the same
/// without a case particle on the last syllable. `before` and `after` are the
/// document text either side of the caret; a few dozen characters are enough.
pub fn candidates(
    selection: Option<&str>,
    before: Option<&str>,
    after: Option<&str>,
) -> Vec<Candidate> {
    let mut words: Vec<Vec<String>> = Vec::new();
    let sel = selection.map(trim_term).unwrap_or_default();
    if !sel.is_empty() {
        words.push(sel.split(TSHEG).map(str::to_string).collect());
    } else {
        let (run, caret) = syllables_around(before.unwrap_or(""), after.unwrap_or(""));
        if run.is_empty() {
            return Vec::new();
        }
        for len in (1..=MAX_SYLLABLES.min(run.len())).rev() {
            let first = caret.saturating_sub(len - 1);
            for start in first..=caret {
                if start + len <= run.len() {
                    words.push(run[start..start + len].to_vec());
                }
            }
        }
    }

    let mut out: Vec<Candidate> = Vec::new();
    let mut push = |syllables: &[String], stem: bool| {
        let term = syllables.join(TSHEG_STR);
        let key = key_for(&term);
        if !key.is_empty() && !out.iter().any(|c| c.key == key) {
            out.push(Candidate { term, key, stem });
        }
    };
    // A word of two or more syllables ending in a case particle is looked up
    // without it first: rgyal po'i -> rgyal po, whose entry is the useful one. A
    // single syllable keeps its own entry first (ba'i is the genitive particle).
    let mut later: Vec<Vec<String>> = Vec::new();
    for w in &words {
        let (last, rest) = w.split_last().expect("words are never empty");
        let (forms, case_particle) = stems(last);
        let stemmed: Vec<Vec<String>> = forms
            .into_iter()
            .map(|s| {
                let mut v = rest.to_vec();
                v.push(s);
                v
            })
            .collect();
        if case_particle && w.len() > 1 {
            for v in &stemmed {
                push(v, true);
            }
            push(w, false);
        } else {
            push(w, false);
            later.extend(stemmed);
        }
    }
    for v in &later {
        push(v, true);
    }
    out
}

/// Everything an app needs for the first request, as JSON:
/// `{"candidates":[{"term","key","stem"}...],"checkUrl","checkBody","userAgent"}`.
/// `candidates` is empty when there is nothing to look up.
pub fn lookup_json(selection: Option<&str>, before: Option<&str>, after: Option<&str>) -> String {
    let c = candidates(selection, before, after);
    let items: Vec<String> = c
        .iter()
        .map(|c| {
            format!(
                "{{\"term\":{},\"key\":{},\"stem\":{}}}",
                json::string(&c.term),
                json::string(&c.key),
                c.stem
            )
        })
        .collect();
    format!(
        "{{\"candidates\":[{}],\"checkUrl\":{},\"checkBody\":{},\"userAgent\":{}}}",
        items.join(","),
        json::string(&check_url()),
        json::string(&check_body(&c)),
        json::string(&user_agent())
    )
}

/// The dictionary's key for a Unicode term: EWTS without `+`, with single spaces.
pub fn key_for(term: &str) -> String {
    let ewts = unicode_to_ewts(term.trim_matches(is_separator)).text;
    ewts.replace('+', "")
        .split_whitespace()
        .collect::<Vec<_>>()
        .join(" ")
}

/// Where to send the existence check.
pub fn check_url() -> String {
    format!("{API}/check-terms/bo")
}

/// The existence check's JSON body: each candidate's key, under its index.
pub fn check_body(candidates: &[Candidate]) -> String {
    let fields: Vec<String> = candidates
        .iter()
        .enumerate()
        .map(|(i, c)| format!("{}:{}", json::string(&i.to_string()), json::string(&c.key)))
        .collect();
    format!("{{{}}}", fields.join(","))
}

/// The candidate to show, from the existence check's answer (a JSON array of the
/// indices found, such as `["0","3"]`): the first in order. `None` if the
/// dictionary has none of them or the answer can't be read.
pub fn pick(answer: &str) -> Option<usize> {
    let a = answer.trim();
    if !a.starts_with('[') || !a.ends_with(']') {
        return None;
    }
    a[1..a.len() - 1]
        .split(',')
        .filter_map(|s| s.trim().trim_matches('"').parse::<usize>().ok())
        .min()
}

/// Where to get a word's entry.
pub fn entry_url(key: &str) -> Option<String> {
    let k = key.trim();
    if k.is_empty() {
        return None;
    }
    Some(format!("{API}/term/bo/{}", percent_encode(k)))
}

const TSHEG: char = '\u{0F0B}';
const TSHEG_STR: &str = "\u{0F0B}";

/// A selection, trimmed as [`term`] trims it, with tsheg as the only separator.
fn trim_term(s: &str) -> String {
    let t = s.trim_matches(is_separator);
    if t.chars().all(|c| is_tibetan_letter(c) || c == TSHEG) {
        t.to_string()
    } else {
        String::new()
    }
}

fn is_tsheg(c: char) -> bool {
    matches!(c, '\u{0F0B}' | '\u{0F0C}')
}

/// The syllables of the phrase around the caret, and the index of the caret's
/// syllable. A phrase ends at anything but letters and tsheg (shad, space, Latin).
fn syllables_around(before: &str, after: &str) -> (Vec<String>, usize) {
    let b: Vec<char> = before.chars().collect();
    let a: Vec<char> = after.chars().collect();

    // The caret's syllable: letters on both sides if it is inside one, else the
    // syllable before it (past spaces, tsheg and shad, as `term` does).
    let tail = b
        .iter()
        .rev()
        .take_while(|&&c| is_tibetan_letter(c))
        .count();
    let (left_end, syllable, right): (usize, String, &[char]) = if tail > 0 {
        let head = a.iter().take_while(|&&c| is_tibetan_letter(c)).count();
        let s: String = b[b.len() - tail..].iter().chain(&a[..head]).collect();
        (b.len() - tail, s, &a[head..])
    } else {
        let seps = b.iter().rev().take_while(|&&c| is_separator(c)).count();
        let end = b.len() - seps;
        let letters = b[..end]
            .iter()
            .rev()
            .take_while(|&&c| is_tibetan_letter(c))
            .count();
        if letters == 0 {
            return (Vec::new(), 0);
        }
        let s: String = b[end - letters..end].iter().collect();
        // Only a tsheg between it and the caret: the words after still continue it.
        let joined = b[end..].iter().all(|&c| is_tsheg(c));
        let right: &[char] = if joined { &a } else { &[] };
        // Present the text after as following a tsheg, like the inside case.
        return assemble(&b[..end - letters], s, right, true);
    };
    assemble(&b[..left_end], syllable, right, false)
}

fn assemble(
    left: &[char],
    syllable: String,
    right: &[char],
    right_starts_syllable: bool,
) -> (Vec<String>, usize) {
    // Left: the syllables after the last phrase break, if the text reaches the
    // caret's syllable through a tsheg.
    let mut run: Vec<String> = Vec::new();
    if left.last().copied().is_some_and(is_tsheg) {
        let start = left
            .iter()
            .rposition(|&c| !is_tibetan_letter(c) && !is_tsheg(c))
            .map_or(0, |i| i + 1);
        let s: String = left[start..].iter().collect();
        let mut sylls: Vec<String> = s
            .split(is_tsheg)
            .filter(|p| !p.is_empty())
            .map(str::to_string)
            .collect();
        let keep = sylls.len().saturating_sub(CONTEXT);
        run = sylls.split_off(keep);
    }
    let caret = run.len();
    run.push(syllable);

    // Right: the syllables up to the next phrase break.
    let right: &[char] = if right_starts_syllable {
        right
    } else if right.first().copied().is_some_and(is_tsheg) {
        &right[1..]
    } else {
        &[]
    };
    let end = right
        .iter()
        .position(|&c| !is_tibetan_letter(c) && !is_tsheg(c))
        .unwrap_or(right.len());
    let s: String = right[..end].iter().collect();
    run.extend(
        s.split(is_tsheg)
            .take_while(|p| !p.is_empty())
            .take(CONTEXT)
            .map(str::to_string),
    );
    (run, caret)
}

/// Forms of a syllable without a case particle: rje'i -> rje; dga'i -> dga', dag;
/// ba'o -> ba', ba; khrir -> khri. Best first; none if there is no particle. The
/// flag says the particle was one written with a-chung ('i, 'o, 'is, 'ang, 'am),
/// which is certain; a final r or s may belong to the word itself (chos).
fn stems(syllable: &str) -> (Vec<String>, bool) {
    const A_CHUNG: char = '\u{0F60}';
    let c: Vec<char> = syllable.chars().collect();
    let n = c.len();
    let is_vowel = |ch: char| matches!(ch, '\u{0F72}' | '\u{0F74}' | '\u{0F7A}' | '\u{0F7C}');
    let mut out = Vec::new();
    // 'i, 'o, 'u and 'is, 'ang, 'am after a syllable.
    let particle = match c.as_slice() {
        [.., x, A_CHUNG, '\u{0F72}', '\u{0F66}'] if *x != A_CHUNG => Some(3), // 'is
        [.., x, A_CHUNG, v] if *x != A_CHUNG && is_vowel(*v) => Some(2),      // 'i 'o 'u
        [.., x, A_CHUNG, '\u{0F44}'] | [.., x, A_CHUNG, '\u{0F58}'] if *x != A_CHUNG => Some(2), // 'ang 'am
        _ => None,
    };
    if let Some(len) = particle {
        let base: String = c[..n - len].iter().collect();
        // Keep the a-chung (dga'i -> dga'), then without it (ba'i -> ba).
        out.push(format!("{base}{A_CHUNG}"));
        out.push(base);
    } else if n >= 2 && matches!(c[n - 1], '\u{0F62}' | '\u{0F66}') && is_vowel(c[n - 2]) {
        // r and s after a vowel sign: khrir -> khri, khris -> khri.
        out.push(c[..n - 1].iter().collect());
    }
    out.retain(|s| !s.is_empty() && s != syllable);
    let case_particle = particle.is_some() && !out.is_empty();
    (out, case_particle)
}

/// The site's search page for a Tibetan term (Unicode in the URL).
pub fn url_for(term: &str) -> Option<String> {
    let t = term.trim();
    if t.is_empty() {
        return None;
    }
    let e = percent_encode(t);
    Some(format!("{SITE}#/search/tib/{e}?activeTerm={e}"))
}

/// The term to look up: the selection if there is one (trimmed of spaces and
/// trailing marks), else the syllable just before the caret.
pub fn term(selection: Option<&str>, before: Option<&str>) -> String {
    if let Some(s) = selection {
        let mut scalars: Vec<char> = s.chars().collect();
        while scalars.last().copied().is_some_and(is_separator) {
            scalars.pop();
        }
        while scalars.first().copied().is_some_and(|c| c.is_whitespace()) {
            scalars.remove(0);
        }
        if !scalars.is_empty() {
            return scalars.into_iter().collect();
        }
    }
    let Some(b) = before else {
        return String::new();
    };
    let mut scalars: Vec<char> = b.chars().collect();
    while scalars.last().copied().is_some_and(is_separator) {
        scalars.pop();
    }
    let mut out: Vec<char> = Vec::new();
    while scalars.last().copied().is_some_and(is_tibetan_letter) {
        out.insert(0, scalars.pop().unwrap());
    }
    out.into_iter().collect()
}

fn is_tibetan_letter(c: char) -> bool {
    (0x0F40..=0x0FBC).contains(&(c as u32))
}

fn is_separator(c: char) -> bool {
    c.is_whitespace() || (0x0F0B..=0x0F14).contains(&(c as u32))
}

/// Percent-encode like Swift `addingPercentEncoding(withAllowedCharacters:)`
/// with `urlPathAllowed` minus `/?#&=+%`.
fn percent_encode(s: &str) -> String {
    let mut out = String::new();
    for b in s.bytes() {
        if is_allowed(b) {
            out.push(b as char);
        } else {
            use std::fmt::Write;
            let _ = write!(out, "%{b:02X}");
        }
    }
    out
}

fn is_allowed(b: u8) -> bool {
    // Reject explicitly removed characters and anything that is not in a
    // typical URL path allowed set.
    if matches!(b, b'/' | b'?' | b'#' | b'&' | b'=' | b'+' | b'%') {
        return false;
    }
    b.is_ascii_alphanumeric()
        || matches!(
            b,
            b'-' | b'.'
                | b'_'
                | b'~'
                | b'!'
                | b'$'
                | b'\''
                | b'('
                | b')'
                | b'*'
                | b','
                | b';'
                | b':'
                | b'@'
        )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn term_from_selection_or_caret() {
        assert_eq!(term(None, Some("བོད་སྐད་")), "སྐད");
        assert_eq!(term(None, Some("བོད་སྐད")), "སྐད");
        assert_eq!(term(None, Some("བོད་སྐད། ")), "སྐད");
        assert_eq!(term(None, Some("hello")), "");
        assert_eq!(term(Some("བོད་སྐད་"), Some("x")), "བོད་སྐད");
        assert_eq!(term(Some("  "), Some("བོད་")), "བོད");
        assert_eq!(term(None, None), "");
    }

    fn keys(c: &[Candidate]) -> Vec<&str> {
        c.iter().map(|c| c.key.as_str()).collect()
    }

    #[test]
    fn keys_are_dictionary_spellings() {
        assert_eq!(key_for("བྱང་ཆུབ་སེམས་དཔའ་"), "byang chub sems dpa'");
        assert_eq!(key_for("གནས"), "gnas");
        assert_eq!(key_for("པདྨ"), "padma");
        assert_eq!(key_for("བུདྡྷ"), "buddha");
        assert_eq!(key_for("  "), "");
    }

    #[test]
    fn longest_word_around_the_caret_first() {
        // Caret after ཆུབ་, with སེམས་དཔའ after it.
        let c = candidates(None, Some("ཀྱི་བྱང་ཆུབ་"), Some("སེམས་དཔའ།"));
        assert_eq!(
            keys(&c),
            [
                "kyi byang chub sems",
                "byang chub sems dpa'",
                "kyi byang chub",
                "byang chub sems",
                "chub sems dpa'",
                "byang chub",
                "chub sems",
                "chub",
            ]
        );
        assert!(c.iter().all(|c| !c.stem));
        assert_eq!(c[1].term, "བྱང་ཆུབ་སེམས་དཔའ");
    }

    #[test]
    fn caret_inside_a_syllable() {
        let c = candidates(None, Some("བདེ་བ་ཅ"), Some("ན་གྱི"));
        assert_eq!(c.last().unwrap().key, "can");
        assert!(keys(&c).contains(&"bde ba can"));
    }

    #[test]
    fn phrases_end_at_shad_and_space() {
        let c = candidates(None, Some("ཆོས། ཀྱི་"), Some(" གཞན"));
        assert_eq!(keys(&c), ["kyi"]);
        // After a shad the text that follows starts a new phrase.
        let c = candidates(None, Some("ཆོས།"), Some("ཀྱི་"));
        assert_eq!(keys(&c), ["chos", "cho"]);
        assert!(candidates(None, Some("hello "), Some("ཀ")).is_empty());
        assert!(candidates(None, None, None).is_empty());
    }

    #[test]
    fn case_particles_come_off_last() {
        let c = candidates(None, Some("རྗེའི་"), None);
        assert_eq!(keys(&c), ["rje'i", "rje'", "rje"]);
        assert!(c[1].stem && c[2].stem);
        assert_eq!(
            keys(&candidates(Some("དགའོ"), None, None)),
            ["dga'o", "dga'", "dag"]
        );
        assert_eq!(keys(&candidates(Some("ཁྲིར"), None, None)), ["khrir", "khri"]);
        // Two or more syllables: the form without the particle first.
        assert_eq!(
            keys(&candidates(Some("བསམ་པའང"), None, None)),
            ["bsam pa'", "bsam pa", "bsam pa'ang"]
        );
        assert_eq!(
            keys(&candidates(Some("རྒྱལ་པོའི"), None, None)),
            ["rgyal po'", "rgyal po", "rgyal po'i"]
        );
        assert_eq!(
            keys(&candidates(Some("རྒྱལ་པོའིས"), None, None)),
            ["rgyal po'", "rgyal po", "rgyal po'is"]
        );
        // A final r or s may be part of the word: it stays first.
        assert_eq!(
            keys(&candidates(Some("དེའི་ཕྱིར"), None, None)),
            ["de'i phyir", "de'i phyi"]
        );
        // The word as written always comes first: chos before the stem cho (des -> de).
        assert_eq!(keys(&candidates(Some("ཆོས"), None, None)), ["chos", "cho"]);
        assert_eq!(keys(&candidates(Some("དཀར"), None, None)), ["dkar"]);
    }

    #[test]
    fn selection_wins_and_must_be_tibetan() {
        let c = candidates(Some(" བོད་སྐད་ "), Some("ཀ"), None);
        assert_eq!(keys(&c), ["bod skad"]);
        assert!(candidates(Some("Tibet"), None, None).is_empty());
    }

    #[test]
    fn requests() {
        let c = candidates(Some("བདེ་བ"), None, None);
        assert_eq!(
            check_url(),
            "https://dictionary.christian-steinert.de/backend/api/check-terms/bo"
        );
        assert_eq!(check_body(&c), r#"{"0":"bde ba"}"#);
        assert_eq!(pick(r#"["3","1"]"#), Some(1));
        assert_eq!(pick("[]"), None);
        assert_eq!(pick(r#"{"error":"x"}"#), None);
        assert_eq!(
            entry_url("byang chub sems dpa'").as_deref(),
            Some("https://dictionary.christian-steinert.de/backend/api/term/bo/byang%20chub%20sems%20dpa'")
        );
        assert_eq!(entry_url(" "), None);
        assert!(user_agent().starts_with("T-Time/"));
    }

    #[test]
    fn search_url() {
        assert_eq!(
            url_for("སྐད").as_deref(),
            Some(
                "https://dictionary.christian-steinert.de/#/search/tib/%E0%BD%A6%E0%BE%90%E0%BD%91?activeTerm=%E0%BD%A6%E0%BE%90%E0%BD%91"
            )
        );
        assert_eq!(
            url_for("a b&c#").as_deref(),
            Some(
                "https://dictionary.christian-steinert.de/#/search/tib/a%20b%26c%23?activeTerm=a%20b%26c%23"
            )
        );
        assert_eq!(url_for("  "), None);
    }
}
