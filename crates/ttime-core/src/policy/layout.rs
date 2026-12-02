//! Positional Tibetan and Dzongkha layouts.
//!
//! Apple Tibetan – QWERTY and Tibetan – Otani are transcribed from Unicode CLDR 43
//! `keyboards/osx/bo-t-k0-osx-qwerty.xml` and `bo-t-k0-osx.xml`. CLDR is Unicode
//! License. These are not Apple's keyboard files. Caps Lock on those two is Latin.
//!
//! Dzongkha is the October 2009 Bhutan standard, from the Linux keyboard file
//! `symbols/bt` (xkeyboard-config). Tibetan – PRC is the CNS / Windows layout,
//! from Linux `symbols/cn` section `tib`. Five rare keys use the Windows
//! sequence instead of a discouraged precomposed character. Pressing M (the key
//! right of N) latches the next key into the subjoined layer.
//!
//! Keys are named by ISO position (E00 is the key left of 1 on a US keyboard),
//! so the same physical key works on AZERTY or Dvorak. B00 is the extra key an
//! ISO keyboard has between left Shift and Z.

#[path = "layout_table.rs"]
mod layout_table;
pub use layout_table::{LayoutTable, LayoutTableError};

/// Which Tibetan typing system the composer is using.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum InputScheme {
    Ewts = 0,
    TibetanQwerty = 1,
    TibetanOtani = 2,
    Dzongkha = 3,
    TibetanPrc = 4,
    /// Same as [`Self::TibetanPrc`], but the number row types 1–0, and Shift types Tibetan digits.
    TibetanPrcAscii = 5,
}

impl InputScheme {
    pub fn from_i32(v: i32) -> Self {
        match v {
            1 => Self::TibetanQwerty,
            2 => Self::TibetanOtani,
            3 => Self::Dzongkha,
            4 => Self::TibetanPrc,
            5 => Self::TibetanPrcAscii,
            _ => Self::Ewts,
        }
    }

    pub fn is_direct(self) -> bool {
        !matches!(self, Self::Ewts)
    }

    /// The PRC layouts reach subjoined letters by pressing M, then the letter.
    pub fn uses_m_prefix(self) -> bool {
        matches!(self, Self::TibetanPrc | Self::TibetanPrcAscii)
    }

    /// Caps Lock on the Apple layouts is a US Latin layer. Dzongkha and PRC keep
    /// Caps Lock in Tibetan; Latin there is the left-Shift tap.
    pub fn caps_is_latin(self) -> bool {
        matches!(self, Self::TibetanQwerty | Self::TibetanOtani)
    }

    pub fn parse(name: &str) -> Option<Self> {
        // `user:<path>` is not a named scheme: load the TSV with
        // [`LayoutTable::from_path`] and [`Composer::set_custom_layout`].
        if name.starts_with("user:") {
            return None;
        }
        match name {
            "ewts" => Some(Self::Ewts),
            "qwerty" | "tibetan-qwerty" => Some(Self::TibetanQwerty),
            "otani" | "tibetan-otani" => Some(Self::TibetanOtani),
            "dzongkha" => Some(Self::Dzongkha),
            "prc" | "tibetan-prc" => Some(Self::TibetanPrc),
            "prc-ascii" | "tibetan-prc-ascii" => Some(Self::TibetanPrcAscii),
            _ => None,
        }
    }

    /// Path after a `user:` scheme spelling, if any.
    pub fn user_layout_path(name: &str) -> Option<&str> {
        name.strip_prefix("user:").filter(|p| !p.is_empty())
    }

    pub fn name(self) -> &'static str {
        match self {
            Self::Ewts => "ewts",
            Self::TibetanQwerty => "qwerty",
            Self::TibetanOtani => "otani",
            Self::Dzongkha => "dzongkha",
            Self::TibetanPrc => "prc",
            Self::TibetanPrcAscii => "prc-ascii",
        }
    }
}

/// A typing key by where it sits, not by the letter printed on it.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
#[repr(u8)]
pub enum HardwareKey {
    E00 = 0,
    E01,
    E02,
    E03,
    E04,
    E05,
    E06,
    E07,
    E08,
    E09,
    E10,
    E11,
    E12,
    D01,
    D02,
    D03,
    D04,
    D05,
    D06,
    D07,
    D08,
    D09,
    D10,
    D11,
    D12,
    D13,
    C01,
    C02,
    C03,
    C04,
    C05,
    C06,
    C07,
    C08,
    C09,
    C10,
    C11,
    B01,
    B02,
    B03,
    B04,
    B05,
    B06,
    B07,
    B08,
    B09,
    B10,
    A03,
    /// The extra key between left Shift and Z on an ISO keyboard.
    B00,
}

impl HardwareKey {
    pub fn from_u8(v: u8) -> Option<Self> {
        match v {
            0 => Some(Self::E00),
            1 => Some(Self::E01),
            2 => Some(Self::E02),
            3 => Some(Self::E03),
            4 => Some(Self::E04),
            5 => Some(Self::E05),
            6 => Some(Self::E06),
            7 => Some(Self::E07),
            8 => Some(Self::E08),
            9 => Some(Self::E09),
            10 => Some(Self::E10),
            11 => Some(Self::E11),
            12 => Some(Self::E12),
            13 => Some(Self::D01),
            14 => Some(Self::D02),
            15 => Some(Self::D03),
            16 => Some(Self::D04),
            17 => Some(Self::D05),
            18 => Some(Self::D06),
            19 => Some(Self::D07),
            20 => Some(Self::D08),
            21 => Some(Self::D09),
            22 => Some(Self::D10),
            23 => Some(Self::D11),
            24 => Some(Self::D12),
            25 => Some(Self::D13),
            26 => Some(Self::C01),
            27 => Some(Self::C02),
            28 => Some(Self::C03),
            29 => Some(Self::C04),
            30 => Some(Self::C05),
            31 => Some(Self::C06),
            32 => Some(Self::C07),
            33 => Some(Self::C08),
            34 => Some(Self::C09),
            35 => Some(Self::C10),
            36 => Some(Self::C11),
            37 => Some(Self::B01),
            38 => Some(Self::B02),
            39 => Some(Self::B03),
            40 => Some(Self::B04),
            41 => Some(Self::B05),
            42 => Some(Self::B06),
            43 => Some(Self::B07),
            44 => Some(Self::B08),
            45 => Some(Self::B09),
            46 => Some(Self::B10),
            47 => Some(Self::A03),
            48 => Some(Self::B00),
            _ => None,
        }
    }
}

/// Modifier layer. Caps Lock is Latin on both Apple Tibetan layouts.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
#[repr(i32)]
pub enum KeyLayer {
    Base = 0,
    Shift = 1,
    Option = 2,
    OptionShift = 3,
    Caps = 4,
    CapsShift = 5,
}

impl KeyLayer {
    pub fn from_i32(v: i32) -> Self {
        match v {
            1 => Self::Shift,
            2 => Self::Option,
            3 => Self::OptionShift,
            4 => Self::Caps,
            5 => Self::CapsShift,
            _ => Self::Base,
        }
    }
}

/// Caps Lock is Latin only on the two Apple layouts. Dzongkha ignores it.
/// PRC uses it the way Windows does: Caps Lock swaps the unshifted and shifted layers.
pub(crate) fn remap_layer(scheme: InputScheme, layer: KeyLayer) -> KeyLayer {
    match (scheme, layer) {
        (InputScheme::TibetanPrc | InputScheme::TibetanPrcAscii, KeyLayer::Caps) => KeyLayer::Shift,
        (InputScheme::TibetanPrc | InputScheme::TibetanPrcAscii, KeyLayer::CapsShift) => {
            KeyLayer::Base
        }
        (InputScheme::Dzongkha, KeyLayer::Caps) => KeyLayer::Base,
        (InputScheme::Dzongkha, KeyLayer::CapsShift) => KeyLayer::Shift,
        (_, layer) => layer,
    }
}

fn shipped_table(scheme: InputScheme) -> Option<&'static LayoutTable> {
    match scheme {
        InputScheme::TibetanOtani => Some(shipped_otani()),
        InputScheme::TibetanQwerty => Some(shipped_qwerty()),
        InputScheme::Dzongkha => Some(shipped_dzongkha()),
        InputScheme::TibetanPrc => Some(shipped_prc()),
        InputScheme::TibetanPrcAscii => Some(shipped_prc_ascii()),
        InputScheme::Ewts => None,
    }
}

fn shipped_otani() -> &'static LayoutTable {
    use std::sync::OnceLock;
    static T: OnceLock<LayoutTable> = OnceLock::new();
    T.get_or_init(|| {
        LayoutTable::parse(include_str!("../../data/layouts/otani.tsv")).expect("otani.tsv")
    })
}

fn shipped_qwerty() -> &'static LayoutTable {
    use std::sync::OnceLock;
    static T: OnceLock<LayoutTable> = OnceLock::new();
    T.get_or_init(|| {
        LayoutTable::parse(include_str!("../../data/layouts/qwerty.tsv")).expect("qwerty.tsv")
    })
}

fn shipped_dzongkha() -> &'static LayoutTable {
    use std::sync::OnceLock;
    static T: OnceLock<LayoutTable> = OnceLock::new();
    T.get_or_init(|| {
        LayoutTable::parse(include_str!("../../data/layouts/dzongkha.tsv")).expect("dzongkha.tsv")
    })
}

fn shipped_prc() -> &'static LayoutTable {
    use std::sync::OnceLock;
    static T: OnceLock<LayoutTable> = OnceLock::new();
    T.get_or_init(|| {
        LayoutTable::parse(include_str!("../../data/layouts/prc.tsv")).expect("prc.tsv")
    })
}

fn shipped_prc_ascii() -> &'static LayoutTable {
    use std::sync::OnceLock;
    static T: OnceLock<LayoutTable> = OnceLock::new();
    T.get_or_init(|| {
        LayoutTable::parse(include_str!("../../data/layouts/prc-ascii.tsv")).expect("prc-ascii.tsv")
    })
}

/// Character for this scheme, key and layer, or `None` when that key is blank.
pub fn direct_lookup(scheme: InputScheme, key: HardwareKey, layer: KeyLayer) -> Option<String> {
    let layer = remap_layer(scheme, layer);
    let table = shipped_table(scheme)?;
    table.lookup(key, layer).map(|s| s.to_string())
}

fn from_pairs(code: i32, pairs: &[(i32, HardwareKey)]) -> Option<HardwareKey> {
    pairs.iter().find(|p| p.0 == code).map(|p| p.1)
}

/// macOS virtual keyCode (ANSI positions) to a hardware key.
///
/// Callers on an ISO Mac must swap keyCodes 10 and 50 first: Apple puts left of
/// 1 on `kVK_ISO_Section` (10) and the Shift-row extra key on `kVK_ANSI_Grave`
/// (50), which is the reverse of these ANSI positions (see `MacHardwareKey` in
/// the macOS shell).
pub fn from_mac_keycode(code: i32) -> Option<HardwareKey> {
    use HardwareKey::*;
    from_pairs(
        code,
        &[
            (50, E00),
            (18, E01),
            (19, E02),
            (20, E03),
            (21, E04),
            (23, E05),
            (22, E06),
            (26, E07),
            (28, E08),
            (25, E09),
            (29, E10),
            (27, E11),
            (24, E12),
            (12, D01),
            (13, D02),
            (14, D03),
            (15, D04),
            (17, D05),
            (16, D06),
            (32, D07),
            (34, D08),
            (31, D09),
            (35, D10),
            (33, D11),
            (30, D12),
            (42, D13),
            (0, C01),
            (1, C02),
            (2, C03),
            (3, C04),
            (5, C05),
            (4, C06),
            (38, C07),
            (40, C08),
            (37, C09),
            (41, C10),
            (39, C11),
            (6, B01),
            (7, B02),
            (8, B03),
            (9, B04),
            (11, B05),
            (45, B06),
            (46, B07),
            (43, B08),
            (47, B09),
            (44, B10),
            (49, A03),
            (10, B00),
        ],
    )
}

/// X keycode (Linux evdev code + 8, what IBus and Fcitx5 report) to a hardware key.
pub fn from_x_keycode(code: i32) -> Option<HardwareKey> {
    use HardwareKey::*;
    from_pairs(
        code,
        &[
            (49, E00),
            (10, E01),
            (11, E02),
            (12, E03),
            (13, E04),
            (14, E05),
            (15, E06),
            (16, E07),
            (17, E08),
            (18, E09),
            (19, E10),
            (20, E11),
            (21, E12),
            (24, D01),
            (25, D02),
            (26, D03),
            (27, D04),
            (28, D05),
            (29, D06),
            (30, D07),
            (31, D08),
            (32, D09),
            (33, D10),
            (34, D11),
            (35, D12),
            (51, D13),
            (38, C01),
            (39, C02),
            (40, C03),
            (41, C04),
            (42, C05),
            (43, C06),
            (44, C07),
            (45, C08),
            (46, C09),
            (47, C10),
            (48, C11),
            (52, B01),
            (53, B02),
            (54, B03),
            (55, B04),
            (56, B05),
            (57, B06),
            (58, B07),
            (59, B08),
            (60, B09),
            (61, B10),
            (65, A03),
            (94, B00),
        ],
    )
}

/// AT set-1 scan code (Windows lParam bits 16–23, without the extended bit).
pub fn from_at_scan(code: i32) -> Option<HardwareKey> {
    use HardwareKey::*;
    from_pairs(
        code,
        &[
            (0x29, E00),
            (0x02, E01),
            (0x03, E02),
            (0x04, E03),
            (0x05, E04),
            (0x06, E05),
            (0x07, E06),
            (0x08, E07),
            (0x09, E08),
            (0x0A, E09),
            (0x0B, E10),
            (0x0C, E11),
            (0x0D, E12),
            (0x10, D01),
            (0x11, D02),
            (0x12, D03),
            (0x13, D04),
            (0x14, D05),
            (0x15, D06),
            (0x16, D07),
            (0x17, D08),
            (0x18, D09),
            (0x19, D10),
            (0x1A, D11),
            (0x1B, D12),
            (0x2B, D13),
            (0x1E, C01),
            (0x1F, C02),
            (0x20, C03),
            (0x21, C04),
            (0x22, C05),
            (0x23, C06),
            (0x24, C07),
            (0x25, C08),
            (0x26, C09),
            (0x27, C10),
            (0x28, C11),
            (0x2C, B01),
            (0x2D, B02),
            (0x2E, B03),
            (0x2F, B04),
            (0x30, B05),
            (0x31, B06),
            (0x32, B07),
            (0x33, B08),
            (0x34, B09),
            (0x35, B10),
            (0x39, A03),
            (0x56, B00),
        ],
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn mac_ansi_positions_map_grave_and_iso_section() {
        // ANSI contract: 50 = left of 1 (E00), 10 = B00. ISO Mac hosts swap first.
        assert_eq!(from_mac_keycode(50), Some(HardwareKey::E00));
        assert_eq!(from_mac_keycode(10), Some(HardwareKey::B00));
    }

    #[test]
    fn qwerty_and_otani_share_base_q() {
        assert_eq!(
            direct_lookup(InputScheme::TibetanOtani, HardwareKey::D01, KeyLayer::Base).as_deref(),
            Some("\u{0F68}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanQwerty, HardwareKey::D01, KeyLayer::Base).as_deref(),
            Some("\u{0F68}")
        );
    }

    #[test]
    fn qwerty_option_shift_has_head_marks_otani_does_not() {
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanQwerty,
                HardwareKey::D01,
                KeyLayer::OptionShift
            )
            .as_deref(),
            Some("\u{0F01}")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanQwerty,
                HardwareKey::C01,
                KeyLayer::OptionShift
            )
            .as_deref(),
            Some("\u{0F03}")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanOtani,
                HardwareKey::D01,
                KeyLayer::OptionShift
            )
            .as_deref(),
            None
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanOtani,
                HardwareKey::C01,
                KeyLayer::OptionShift
            )
            .as_deref(),
            None
        );
    }

    #[test]
    fn caps_is_latin() {
        assert_eq!(
            direct_lookup(InputScheme::TibetanOtani, HardwareKey::D01, KeyLayer::Caps).as_deref(),
            Some("q")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanQwerty,
                HardwareKey::D01,
                KeyLayer::CapsShift
            )
            .as_deref(),
            Some("Q")
        );
    }

    #[test]
    fn dzongkha_shift_is_subjoined_and_space_is_tsheg() {
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::D01, KeyLayer::Base).as_deref(),
            Some("\u{0F40}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::D01, KeyLayer::Shift).as_deref(),
            Some("\u{0F90}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::A03, KeyLayer::Base).as_deref(),
            Some("\u{0F0B}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::D01, KeyLayer::Caps).as_deref(),
            Some("\u{0F40}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::E00, KeyLayer::Base).as_deref(),
            Some("\u{00A7}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::E00, KeyLayer::Shift).as_deref(),
            Some("\u{00B1}")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::Dzongkha,
                HardwareKey::E00,
                KeyLayer::OptionShift
            )
            .as_deref(),
            Some("\u{00A7}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::E04, KeyLayer::Shift).as_deref(),
            None
        );
        assert_eq!(
            direct_lookup(
                InputScheme::Dzongkha,
                HardwareKey::E09,
                KeyLayer::OptionShift
            )
            .as_deref(),
            Some("[")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::Dzongkha,
                HardwareKey::D05,
                KeyLayer::OptionShift
            )
            .as_deref(),
            Some("\u{0F8B}\u{0F99}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::C05, KeyLayer::Option).as_deref(),
            None
        );
    }

    #[test]
    fn prc_q_is_ca_and_m_is_the_prefix_key() {
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::D01, KeyLayer::Base).as_deref(),
            Some("\u{0F45}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::D01, KeyLayer::Option).as_deref(),
            Some("\u{0F95}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::B07, KeyLayer::Base).as_deref(),
            None
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::B07, KeyLayer::Option).as_deref(),
            Some("\u{0F85}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::D01, KeyLayer::Caps).as_deref(),
            Some("\u{0F15}")
        );
    }

    #[test]
    fn prc_ascii_number_row_types_digits() {
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanPrcAscii,
                HardwareKey::E01,
                KeyLayer::Base
            )
            .as_deref(),
            Some("1")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanPrcAscii,
                HardwareKey::E10,
                KeyLayer::Base
            )
            .as_deref(),
            Some("0")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanPrcAscii,
                HardwareKey::E01,
                KeyLayer::Shift
            )
            .as_deref(),
            Some("\u{0F21}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::E01, KeyLayer::Base).as_deref(),
            Some("\u{0F21}")
        );
    }
}
