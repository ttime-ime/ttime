//! On-disk direct-layout tables (`key`, `layer`, `output`).
//!
//! Shipped layouts live in `data/layouts/*.tsv`. A custom layout is the same
//! format, loaded unsigned (signing is a later packaging question).

use super::{HardwareKey, KeyLayer};
use std::collections::HashMap;
use std::fmt;
use std::path::Path;

/// One direct layout: physical key + modifier layer → Unicode string.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct LayoutTable {
    cells: HashMap<(HardwareKey, KeyLayer), String>,
}

/// Why a layout TSV could not be read.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct LayoutTableError {
    pub line: usize,
    pub message: String,
}

impl fmt::Display for LayoutTableError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "line {}: {}", self.line, self.message)
    }
}

impl std::error::Error for LayoutTableError {}

impl LayoutTable {
    pub fn new() -> Self {
        Self::default()
    }

    pub fn len(&self) -> usize {
        self.cells.len()
    }

    pub fn is_empty(&self) -> bool {
        self.cells.is_empty()
    }

    pub fn insert(&mut self, key: HardwareKey, layer: KeyLayer, output: impl Into<String>) {
        self.cells.insert((key, layer), output.into());
    }

    pub fn lookup(&self, key: HardwareKey, layer: KeyLayer) -> Option<&str> {
        self.cells.get(&(key, layer)).map(|s| s.as_str())
    }

    /// Parse a TSV document. Comment lines (`#`) and a header row `key\tlayer\toutput`
    /// are skipped. An empty output column is a defined blank cell. A leading
    /// UTF-8 byte order mark (some Windows editors add one) is ignored. A key and
    /// layer given twice is an error, not a silent override.
    pub fn parse(text: &str) -> Result<Self, LayoutTableError> {
        let text = text.strip_prefix('\u{feff}').unwrap_or(text);
        let mut table = Self::new();
        let mut first_seen: HashMap<(HardwareKey, KeyLayer), usize> = HashMap::new();
        for (idx, raw) in text.lines().enumerate() {
            let line_no = idx + 1;
            let line = raw.trim();
            if line.is_empty() || line.starts_with('#') {
                continue;
            }
            if line.eq_ignore_ascii_case("key\tlayer\toutput") {
                continue;
            }
            let parts: Vec<&str> = raw.splitn(3, '\t').collect();
            if parts.len() != 3 {
                return Err(LayoutTableError {
                    line: line_no,
                    message: "expected key, layer, output (tab-separated)".into(),
                });
            }
            let key = HardwareKey::parse(parts[0].trim()).ok_or_else(|| LayoutTableError {
                line: line_no,
                message: format!("unknown key {:?}", parts[0].trim()),
            })?;
            let layer = KeyLayer::parse(parts[1].trim()).ok_or_else(|| LayoutTableError {
                line: line_no,
                message: format!("unknown layer {:?}", parts[1].trim()),
            })?;
            if let Some(first) = first_seen.insert((key, layer), line_no) {
                return Err(LayoutTableError {
                    line: line_no,
                    message: format!(
                        "{} {} is already defined on line {first}",
                        key.name(),
                        layer.name()
                    ),
                });
            }
            // Keep trailing spaces in the cell; only strip a Windows CR if present.
            let output = parts[2].trim_end_matches('\r').to_string();
            table.insert(key, layer, output);
        }
        Ok(table)
    }

    pub fn from_path(path: &Path) -> Result<Self, String> {
        let text =
            std::fs::read_to_string(path).map_err(|e| format!("read {}: {e}", path.display()))?;
        Self::parse(&text).map_err(|e| format!("{}: {e}", path.display()))
    }
}

impl HardwareKey {
    pub fn name(self) -> &'static str {
        match self {
            Self::E00 => "E00",
            Self::E01 => "E01",
            Self::E02 => "E02",
            Self::E03 => "E03",
            Self::E04 => "E04",
            Self::E05 => "E05",
            Self::E06 => "E06",
            Self::E07 => "E07",
            Self::E08 => "E08",
            Self::E09 => "E09",
            Self::E10 => "E10",
            Self::E11 => "E11",
            Self::E12 => "E12",
            Self::D01 => "D01",
            Self::D02 => "D02",
            Self::D03 => "D03",
            Self::D04 => "D04",
            Self::D05 => "D05",
            Self::D06 => "D06",
            Self::D07 => "D07",
            Self::D08 => "D08",
            Self::D09 => "D09",
            Self::D10 => "D10",
            Self::D11 => "D11",
            Self::D12 => "D12",
            Self::D13 => "D13",
            Self::C01 => "C01",
            Self::C02 => "C02",
            Self::C03 => "C03",
            Self::C04 => "C04",
            Self::C05 => "C05",
            Self::C06 => "C06",
            Self::C07 => "C07",
            Self::C08 => "C08",
            Self::C09 => "C09",
            Self::C10 => "C10",
            Self::C11 => "C11",
            Self::B01 => "B01",
            Self::B02 => "B02",
            Self::B03 => "B03",
            Self::B04 => "B04",
            Self::B05 => "B05",
            Self::B06 => "B06",
            Self::B07 => "B07",
            Self::B08 => "B08",
            Self::B09 => "B09",
            Self::B10 => "B10",
            Self::A03 => "A03",
            Self::B00 => "B00",
        }
    }

    pub fn parse(name: &str) -> Option<Self> {
        match name {
            "E00" => Some(Self::E00),
            "E01" => Some(Self::E01),
            "E02" => Some(Self::E02),
            "E03" => Some(Self::E03),
            "E04" => Some(Self::E04),
            "E05" => Some(Self::E05),
            "E06" => Some(Self::E06),
            "E07" => Some(Self::E07),
            "E08" => Some(Self::E08),
            "E09" => Some(Self::E09),
            "E10" => Some(Self::E10),
            "E11" => Some(Self::E11),
            "E12" => Some(Self::E12),
            "D01" => Some(Self::D01),
            "D02" => Some(Self::D02),
            "D03" => Some(Self::D03),
            "D04" => Some(Self::D04),
            "D05" => Some(Self::D05),
            "D06" => Some(Self::D06),
            "D07" => Some(Self::D07),
            "D08" => Some(Self::D08),
            "D09" => Some(Self::D09),
            "D10" => Some(Self::D10),
            "D11" => Some(Self::D11),
            "D12" => Some(Self::D12),
            "D13" => Some(Self::D13),
            "C01" => Some(Self::C01),
            "C02" => Some(Self::C02),
            "C03" => Some(Self::C03),
            "C04" => Some(Self::C04),
            "C05" => Some(Self::C05),
            "C06" => Some(Self::C06),
            "C07" => Some(Self::C07),
            "C08" => Some(Self::C08),
            "C09" => Some(Self::C09),
            "C10" => Some(Self::C10),
            "C11" => Some(Self::C11),
            "B01" => Some(Self::B01),
            "B02" => Some(Self::B02),
            "B03" => Some(Self::B03),
            "B04" => Some(Self::B04),
            "B05" => Some(Self::B05),
            "B06" => Some(Self::B06),
            "B07" => Some(Self::B07),
            "B08" => Some(Self::B08),
            "B09" => Some(Self::B09),
            "B10" => Some(Self::B10),
            "A03" => Some(Self::A03),
            "B00" => Some(Self::B00),
            _ => None,
        }
    }
}

impl KeyLayer {
    pub fn name(self) -> &'static str {
        match self {
            Self::Base => "base",
            Self::Shift => "shift",
            Self::Option => "option",
            Self::OptionShift => "option-shift",
            Self::Caps => "caps",
            Self::CapsShift => "caps-shift",
        }
    }

    pub fn parse(name: &str) -> Option<Self> {
        match name {
            "base" => Some(Self::Base),
            "shift" => Some(Self::Shift),
            "option" => Some(Self::Option),
            "option-shift" => Some(Self::OptionShift),
            "caps" => Some(Self::Caps),
            "caps-shift" => Some(Self::CapsShift),
            _ => None,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parse_two_layer_sample() {
        let t = LayoutTable::parse(
            "# sample\nkey\tlayer\toutput\nD01\tbase\tཀ\nD01\tshift\tྐ\nE00\tbase\t\n",
        )
        .unwrap();
        assert_eq!(t.lookup(HardwareKey::D01, KeyLayer::Base), Some("ཀ"));
        assert_eq!(t.lookup(HardwareKey::D01, KeyLayer::Shift), Some("ྐ"));
        assert_eq!(t.lookup(HardwareKey::E00, KeyLayer::Base), Some(""));
        assert_eq!(t.lookup(HardwareKey::D02, KeyLayer::Base), None);
    }

    #[test]
    fn duplicate_key_and_layer_is_an_error() {
        let err = LayoutTable::parse("D01\tbase\tཀ\nD02\tbase\tཁ\nD01\tbase\tག\n").unwrap_err();
        assert_eq!(err.line, 3);
        assert!(err.message.contains("already defined on line 1"), "{err}");
        // Same key on another layer is fine.
        assert!(LayoutTable::parse("D01\tbase\tཀ\nD01\tshift\tྐ\n").is_ok());
    }

    #[test]
    fn leading_byte_order_mark_is_ignored() {
        let t = LayoutTable::parse("\u{feff}# sample\nD01\tbase\tཀ\n").unwrap();
        assert_eq!(t.lookup(HardwareKey::D01, KeyLayer::Base), Some("ཀ"));
        let t = LayoutTable::parse("\u{feff}key\tlayer\toutput\nD01\tbase\tཀ\n").unwrap();
        assert_eq!(t.len(), 1);
    }

    #[test]
    fn every_key_and_layer_name_round_trips() {
        let mut count = 0u8;
        while let Some(key) = HardwareKey::from_u8(count) {
            assert_eq!(HardwareKey::parse(key.name()), Some(key), "{}", key.name());
            count += 1;
        }
        assert_eq!(count, 49, "HardwareKey count changed: update name/parse");
        for layer in [
            KeyLayer::Base,
            KeyLayer::Shift,
            KeyLayer::Option,
            KeyLayer::OptionShift,
            KeyLayer::Caps,
            KeyLayer::CapsShift,
        ] {
            assert_eq!(
                KeyLayer::parse(layer.name()),
                Some(layer),
                "{}",
                layer.name()
            );
        }
    }

    #[test]
    fn reject_bad_key() {
        let err = LayoutTable::parse("ZZ\tbase\tx").unwrap_err();
        assert!(err.message.contains("unknown key"));
    }
}
