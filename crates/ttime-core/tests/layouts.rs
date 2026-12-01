//! Per-scheme spot checks against `tests/fixtures/layouts/*.tsv`.
//! Columns: `key`, `layer`, `expected` (UTF-8).

use std::fs;
use std::path::PathBuf;
use ttime_core::{direct_lookup, HardwareKey, InputScheme, KeyLayer, LayoutTable};

fn fixture_dir() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/layouts")
}

fn scheme_for(stem: &str) -> InputScheme {
    InputScheme::parse(stem).unwrap_or_else(|| panic!("unknown scheme fixture {stem}"))
}

#[test]
fn every_layout_fixture_matches_direct_lookup() {
    let dir = fixture_dir();
    let mut files: Vec<_> = fs::read_dir(&dir)
        .unwrap()
        .map(|e| e.unwrap().path())
        .filter(|p| p.extension().and_then(|e| e.to_str()) == Some("tsv"))
        .collect();
    files.sort();
    assert!(!files.is_empty(), "no layout fixtures in {}", dir.display());

    for path in files {
        let stem = path.file_stem().unwrap().to_str().unwrap();
        let scheme = scheme_for(stem);
        let text = fs::read_to_string(&path).unwrap();
        for (line_no, raw) in text.lines().enumerate() {
            let line = raw.trim();
            if line.is_empty() || line.starts_with('#') {
                continue;
            }
            if line.eq_ignore_ascii_case("key\tlayer\texpected")
                || line.eq_ignore_ascii_case("key\tlayer\toutput")
            {
                continue;
            }
            let parts: Vec<&str> = raw.splitn(3, '\t').collect();
            assert_eq!(
                parts.len(),
                3,
                "{}:{}: bad row",
                path.display(),
                line_no + 1
            );
            let key = HardwareKey::parse(parts[0].trim())
                .unwrap_or_else(|| panic!("{}:{}: bad key", path.display(), line_no + 1));
            let layer = KeyLayer::parse(parts[1].trim())
                .unwrap_or_else(|| panic!("{}:{}: bad layer", path.display(), line_no + 1));
            let expected = parts[2].trim_end_matches('\r');
            let got = direct_lookup(scheme, key, layer);
            assert_eq!(
                got.as_deref(),
                Some(expected),
                "{}:{}: {} {} — got {got:?}",
                path.display(),
                line_no + 1,
                key.name(),
                layer.name()
            );
        }
    }
}

#[test]
fn custom_two_layer_table_types_through_the_composer() {
    let table =
        LayoutTable::parse("key\tlayer\toutput\nD01\tbase\tཀ\nD01\tshift\tྐ\nE00\tbase\t§\n")
            .unwrap();
    let mut c = ttime_core::Composer::new(false);
    c.set_scheme(InputScheme::Dzongkha); // Caps remapping only; table is custom
    c.set_custom_layout(Some(table));
    let out = c.handle(
        ttime_core::KeyInput::Hardware {
            key: HardwareKey::D01,
            layer: KeyLayer::Base,
        },
        false,
    );
    assert_eq!(out.insert, "ཀ");
    let out = c.handle(
        ttime_core::KeyInput::Hardware {
            key: HardwareKey::D01,
            layer: KeyLayer::Shift,
        },
        false,
    );
    assert_eq!(out.insert, "ྐ");
    let out = c.handle(
        ttime_core::KeyInput::Hardware {
            key: HardwareKey::E00,
            layer: KeyLayer::Base,
        },
        false,
    );
    assert_eq!(out.insert, "§");
}

#[test]
fn user_scheme_spelling_is_not_a_named_scheme() {
    assert!(InputScheme::parse("user:/tmp/mine.tsv").is_none());
    assert_eq!(
        InputScheme::user_layout_path("user:/tmp/mine.tsv"),
        Some("/tmp/mine.tsv")
    );
}

/// Each shipped table's size, so a dropped, duplicated or stray row is caught even
/// where no spot-check fixture looks. The shipped files define no blank cells, so
/// every defined cell is also non-empty. Update the number when a layout is
/// edited on purpose.
#[test]
fn shipped_tables_have_the_expected_number_of_cells() {
    let layers = [
        KeyLayer::Base,
        KeyLayer::Shift,
        KeyLayer::Option,
        KeyLayer::OptionShift,
        KeyLayer::Caps,
        KeyLayer::CapsShift,
    ];
    let expected = [
        (InputScheme::TibetanQwerty, 200),
        (InputScheme::TibetanOtani, 198),
        (InputScheme::Dzongkha, 285),
        (InputScheme::TibetanPrc, 278),
        (InputScheme::TibetanPrcAscii, 278),
    ];
    for (scheme, want) in expected {
        let mut defined = 0;
        let mut blank = 0;
        let mut k = 0u8;
        while let Some(key) = HardwareKey::from_u8(k) {
            for layer in layers {
                if let Some(text) = direct_lookup(scheme, key, layer) {
                    defined += 1;
                    if text.is_empty() {
                        blank += 1;
                    }
                }
            }
            k += 1;
        }
        assert_eq!(defined, want, "{} defined cells", scheme.name());
        assert_eq!(blank, 0, "{} has blank cells", scheme.name());
    }
}
