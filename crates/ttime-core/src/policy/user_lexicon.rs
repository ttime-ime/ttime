//! Personal dictionary: user headword entries and notes on Steinert sections.
//! Stored in a local SQLite file the host opens; never goes on the network.
//!
//! Composed entry JSON (for the Dictionary UI):
//! `{"shownAtFirst":8,"sections":[...],"canAddUserEntry":bool,"canAddNote":bool}`
//! with a leading `kind:"user"` section when the scholar has an entry, and
//! optional `"note":{"markdown","editable"}` on Steinert sections.

use std::path::Path;

use rusqlite::{params, Connection, OptionalExtension};

use crate::json;
use crate::policy::dictionary_entry::{self, Section, SHOWN_AT_FIRST};

const SCHEMA: &str = "
CREATE TABLE IF NOT EXISTS user_entries (
  key TEXT PRIMARY KEY,
  term TEXT NOT NULL,
  markdown TEXT NOT NULL,
  updated_at TEXT NOT NULL DEFAULT (datetime('now'))
);
CREATE TABLE IF NOT EXISTS user_notes (
  key TEXT NOT NULL,
  dictionary_id TEXT NOT NULL,
  markdown TEXT NOT NULL,
  updated_at TEXT NOT NULL DEFAULT (datetime('now')),
  PRIMARY KEY (key, dictionary_id)
);
";

/// A scholar's own definition for one headword.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct UserEntry {
    pub key: String,
    pub term: String,
    pub markdown: String,
    pub updated_at: String,
}

/// Note attached to one Steinert dictionary section for a headword.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct UserNote {
    pub key: String,
    pub dictionary_id: String,
    pub markdown: String,
    pub updated_at: String,
}

/// Open handle to the personal lexicon database.
pub struct UserLexicon {
    conn: Connection,
}

impl UserLexicon {
    /// Open (or create) the database at `path`. Parent directories must exist.
    pub fn open(path: impl AsRef<Path>) -> Result<Self, String> {
        let conn = Connection::open(path.as_ref()).map_err(|e| e.to_string())?;
        conn.execute_batch(SCHEMA).map_err(|e| e.to_string())?;
        Ok(Self { conn })
    }

    /// In-memory database for tests.
    pub fn open_in_memory() -> Result<Self, String> {
        let conn = Connection::open_in_memory().map_err(|e| e.to_string())?;
        conn.execute_batch(SCHEMA).map_err(|e| e.to_string())?;
        Ok(Self { conn })
    }

    pub fn entry(&self, key: &str) -> Result<Option<UserEntry>, String> {
        let k = key.trim();
        if k.is_empty() {
            return Ok(None);
        }
        self.conn
            .query_row(
                "SELECT key, term, markdown, updated_at FROM user_entries WHERE key = ?1",
                params![k],
                |row| {
                    Ok(UserEntry {
                        key: row.get(0)?,
                        term: row.get(1)?,
                        markdown: row.get(2)?,
                        updated_at: row.get(3)?,
                    })
                },
            )
            .optional()
            .map_err(|e| e.to_string())
    }

    pub fn set_entry(&self, key: &str, term: &str, markdown: &str) -> Result<(), String> {
        let k = key.trim();
        if k.is_empty() {
            return Err("empty key".into());
        }
        self.conn
            .execute(
                "INSERT INTO user_entries (key, term, markdown, updated_at)
                 VALUES (?1, ?2, ?3, datetime('now'))
                 ON CONFLICT(key) DO UPDATE SET
                   term = excluded.term,
                   markdown = excluded.markdown,
                   updated_at = datetime('now')",
                params![k, term, markdown],
            )
            .map_err(|e| e.to_string())?;
        Ok(())
    }

    pub fn delete_entry(&self, key: &str) -> Result<(), String> {
        let k = key.trim();
        if k.is_empty() {
            return Ok(());
        }
        self.conn
            .execute("DELETE FROM user_entries WHERE key = ?1", params![k])
            .map_err(|e| e.to_string())?;
        Ok(())
    }

    pub fn note(&self, key: &str, dictionary_id: &str) -> Result<Option<UserNote>, String> {
        let k = key.trim();
        let id = dictionary_id.trim();
        if k.is_empty() || id.is_empty() {
            return Ok(None);
        }
        self.conn
            .query_row(
                "SELECT key, dictionary_id, markdown, updated_at
                 FROM user_notes WHERE key = ?1 AND dictionary_id = ?2",
                params![k, id],
                |row| {
                    Ok(UserNote {
                        key: row.get(0)?,
                        dictionary_id: row.get(1)?,
                        markdown: row.get(2)?,
                        updated_at: row.get(3)?,
                    })
                },
            )
            .optional()
            .map_err(|e| e.to_string())
    }

    pub fn notes_for(&self, key: &str) -> Result<Vec<(String, String)>, String> {
        let k = key.trim();
        if k.is_empty() {
            return Ok(Vec::new());
        }
        let mut stmt = self
            .conn
            .prepare(
                "SELECT dictionary_id, markdown FROM user_notes WHERE key = ?1 ORDER BY dictionary_id",
            )
            .map_err(|e| e.to_string())?;
        let rows = stmt
            .query_map(params![k], |row| {
                Ok((row.get::<_, String>(0)?, row.get::<_, String>(1)?))
            })
            .map_err(|e| e.to_string())?;
        let mut out = Vec::new();
        for r in rows {
            out.push(r.map_err(|e| e.to_string())?);
        }
        Ok(out)
    }

    pub fn set_note(&self, key: &str, dictionary_id: &str, markdown: &str) -> Result<(), String> {
        let k = key.trim();
        let id = dictionary_id.trim();
        if k.is_empty() || id.is_empty() {
            return Err("empty key or dictionary_id".into());
        }
        if id == "User" {
            return Err("notes attach to Steinert sections, not User".into());
        }
        self.conn
            .execute(
                "INSERT INTO user_notes (key, dictionary_id, markdown, updated_at)
                 VALUES (?1, ?2, ?3, datetime('now'))
                 ON CONFLICT(key, dictionary_id) DO UPDATE SET
                   markdown = excluded.markdown,
                   updated_at = datetime('now')",
                params![k, id, markdown],
            )
            .map_err(|e| e.to_string())?;
        Ok(())
    }

    pub fn delete_note(&self, key: &str, dictionary_id: &str) -> Result<(), String> {
        let k = key.trim();
        let id = dictionary_id.trim();
        if k.is_empty() || id.is_empty() {
            return Ok(());
        }
        self.conn
            .execute(
                "DELETE FROM user_notes WHERE key = ?1 AND dictionary_id = ?2",
                params![k, id],
            )
            .map_err(|e| e.to_string())?;
        Ok(())
    }

    /// Full dump for backup: `{"entries":[...],"notes":[...]}`.
    pub fn export_json(&self) -> Result<String, String> {
        let mut entries = Vec::new();
        {
            let mut stmt = self
                .conn
                .prepare("SELECT key, term, markdown, updated_at FROM user_entries ORDER BY key")
                .map_err(|e| e.to_string())?;
            let rows = stmt
                .query_map([], |row| {
                    Ok((
                        row.get::<_, String>(0)?,
                        row.get::<_, String>(1)?,
                        row.get::<_, String>(2)?,
                        row.get::<_, String>(3)?,
                    ))
                })
                .map_err(|e| e.to_string())?;
            for r in rows {
                let (key, term, markdown, updated_at) = r.map_err(|e| e.to_string())?;
                entries.push(format!(
                    "{{\"key\":{},\"term\":{},\"markdown\":{},\"updatedAt\":{}}}",
                    json::string(&key),
                    json::string(&term),
                    json::string(&markdown),
                    json::string(&updated_at)
                ));
            }
        }
        let mut notes = Vec::new();
        {
            let mut stmt = self
                .conn
                .prepare(
                    "SELECT key, dictionary_id, markdown, updated_at
                     FROM user_notes ORDER BY key, dictionary_id",
                )
                .map_err(|e| e.to_string())?;
            let rows = stmt
                .query_map([], |row| {
                    Ok((
                        row.get::<_, String>(0)?,
                        row.get::<_, String>(1)?,
                        row.get::<_, String>(2)?,
                        row.get::<_, String>(3)?,
                    ))
                })
                .map_err(|e| e.to_string())?;
            for r in rows {
                let (key, dictionary_id, markdown, updated_at) = r.map_err(|e| e.to_string())?;
                notes.push(format!(
                    "{{\"key\":{},\"dictionaryId\":{},\"markdown\":{},\"updatedAt\":{}}}",
                    json::string(&key),
                    json::string(&dictionary_id),
                    json::string(&markdown),
                    json::string(&updated_at)
                ));
            }
        }
        Ok(format!(
            "{{\"entries\":[{}],\"notes\":[{}]}}",
            entries.join(","),
            notes.join(",")
        ))
    }

    /// Merge Steinert's API body (or none) with this lexicon into the JSON the
    /// Dictionary UI draws. Always returns a JSON object (never empty string).
    ///
    /// - Steinert sections when `api_json` parses; notes attached by id.
    /// - User section first when present.
    /// - `canAddUserEntry` when there is no user section yet.
    /// - `canAddNote` when there is at least one Steinert section.
    pub fn compose_json(&self, api_json: Option<&str>, key: &str, _term: &str) -> String {
        let k = key.trim();
        let steinert: Vec<Section> = api_json
            .and_then(|j| {
                let t = j.trim();
                if t.is_empty() || t == "null" {
                    None
                } else {
                    dictionary_entry::read(t)
                }
            })
            .unwrap_or_default();

        let user = self.entry(k).ok().flatten();
        let notes = self.notes_for(k).unwrap_or_default();
        // Your own dictionary is one of the list the reader orders and turns on or off.
        let (arranged, available) =
            dictionary_entry::arrange(steinert, &dictionary_entry::prefs(), user.is_some());

        let mut parts: Vec<String> = Vec::new();
        let mut steinert: Vec<Section> = Vec::new();
        for s in arranged {
            if s.id == dictionary_entry::USER_ID {
                if let Some(ref u) = user {
                    parts.push(dictionary_entry::user_section_json(&u.markdown));
                }
                continue;
            }
            let senses = serialize_senses(&s);
            let mut obj = format!(
                "{{\"id\":{},\"title\":{},\"kind\":{},\"senses\":[{}]",
                json::string(&s.id),
                json::string(&s.title),
                json::string(s.kind.as_str()),
                senses
            );
            if let Some((_, md)) = notes.iter().find(|(id, _)| id == &s.id) {
                obj.push_str(&format!(
                    ",\"note\":{{\"markdown\":{},\"editable\":true}}",
                    json::string(md)
                ));
            }
            obj.push('}');
            parts.push(obj);
            steinert.push(s);
        }

        let can_add_user = user.is_none();
        let can_add_note = !steinert.is_empty();
        format!(
            "{{\"shownAtFirst\":{SHOWN_AT_FIRST},\"sections\":[{}],\"canAddUserEntry\":{},\"canAddNote\":{},\"available\":{}}}",
            parts.join(","),
            if can_add_user { "true" } else { "false" },
            if can_add_note { "true" } else { "false" },
            available
        )
    }

    /// True when compose would have something to show (Steinert body or user entry).
    pub fn has_content(&self, api_json: Option<&str>, key: &str) -> bool {
        let steinert = api_json
            .and_then(|j| {
                let t = j.trim();
                if t.is_empty() || t == "null" {
                    None
                } else {
                    dictionary_entry::read(t)
                }
            })
            .map(|s| !s.is_empty())
            .unwrap_or(false);
        if steinert {
            return true;
        }
        self.entry(key).ok().flatten().is_some()
    }
}

fn serialize_senses(s: &Section) -> String {
    s.senses
        .iter()
        .map(|sense| {
            let segs: Vec<String> = sense
                .iter()
                .map(|seg| match seg {
                    dictionary_entry::Segment::Text(t) => {
                        format!("{{\"text\":{}}}", json::string(t))
                    }
                    dictionary_entry::Segment::Tibetan { text, wylie } => format!(
                        "{{\"tibetan\":{},\"wylie\":{}}}",
                        json::string(text),
                        json::string(wylie)
                    ),
                    dictionary_entry::Segment::Label(l) => {
                        format!("{{\"label\":{}}}", json::string(l))
                    }
                })
                .collect();
            format!("[{}]", segs.join(","))
        })
        .collect::<Vec<_>>()
        .join(",")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn entry_round_trip_and_compose() {
        let lex = UserLexicon::open_in_memory().unwrap();
        assert!(lex.entry("chos").unwrap().is_none());

        lex.set_entry("chos", "ཆོས", "dharma; *teaching*").unwrap();
        let e = lex.entry("chos").unwrap().unwrap();
        assert_eq!(e.term, "ཆོས");
        assert_eq!(e.markdown, "dharma; *teaching*");

        let composed = lex.compose_json(None, "chos", "ཆོས");
        assert!(composed.contains(r#""kind":"user""#));
        assert!(composed.contains(r#""canAddUserEntry":false"#));
        assert!(composed.contains(r#""canAddNote":false"#));
        assert!(composed.contains("dharma"));
        assert!(lex.has_content(None, "chos"));
        assert!(!lex.has_content(None, "missing"));
    }

    #[test]
    fn note_on_steinert_section() {
        let lex = UserLexicon::open_in_memory().unwrap();
        let api = r#"{"Berzin":"dharma","RangjungYeshe":"phenomenon"}"#;
        lex.set_note("chos", "RangjungYeshe", "cf. my edition p. 12")
            .unwrap();

        let composed = lex.compose_json(Some(api), "chos", "ཆོས");
        assert!(composed.contains(r#""kind":"english""#));
        assert!(composed.contains(r#""canAddUserEntry":true"#));
        assert!(composed.contains(r#""canAddNote":true"#));
        assert!(composed.contains("cf. my edition p. 12"));
        // User section absent → Steinert still present
        // (The settings list `available` still names it, as not here.)
        assert!(!composed.contains(r#""kind":"user","markdown""#));
        assert!(composed.contains(
            r#""id":"User","title":"Your dictionary","kind":"user","on":true,"here":false"#
        ));

        lex.set_entry("chos", "ཆོས", "my gloss").unwrap();
        let composed = lex.compose_json(Some(api), "chos", "ཆོས");
        let user_pos = composed.find(r#""kind":"user""#).unwrap();
        let berzin_pos = composed.find("Berzin").unwrap();
        assert!(user_pos < berzin_pos, "user section sorts first");
    }

    #[test]
    fn delete_clears_and_empty_markdown_path() {
        let lex = UserLexicon::open_in_memory().unwrap();
        lex.set_entry("chos", "ཆོས", "x").unwrap();
        lex.set_note("chos", "Berzin", "n").unwrap();
        lex.delete_entry("chos").unwrap();
        lex.delete_note("chos", "Berzin").unwrap();
        assert!(lex.entry("chos").unwrap().is_none());
        assert!(lex.note("chos", "Berzin").unwrap().is_none());
    }

    #[test]
    fn export_json_lists_both() {
        let lex = UserLexicon::open_in_memory().unwrap();
        lex.set_entry("a", "ཨ", "alpha").unwrap();
        lex.set_note("a", "Berzin", "note-a").unwrap();
        let dump = lex.export_json().unwrap();
        assert!(dump.contains(r#""key":"a""#));
        assert!(dump.contains("alpha"));
        assert!(dump.contains("note-a"));
        assert!(dump.contains("Berzin") || dump.contains(r#""dictionaryId":"Berzin""#));
    }

    #[test]
    fn rejects_note_on_user_id() {
        let lex = UserLexicon::open_in_memory().unwrap();
        assert!(lex.set_note("chos", "User", "nope").is_err());
    }
}
