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
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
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
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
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

#[derive(Clone, Copy, PartialEq, Eq)]
enum Layout {
    Otani,
    Qwerty,
    Dzongkha,
    Prc,
}

fn layout_of(scheme: InputScheme) -> Option<Layout> {
    match scheme {
        InputScheme::TibetanOtani => Some(Layout::Otani),
        InputScheme::TibetanQwerty => Some(Layout::Qwerty),
        InputScheme::Dzongkha => Some(Layout::Dzongkha),
        InputScheme::TibetanPrc | InputScheme::TibetanPrcAscii => Some(Layout::Prc),
        InputScheme::Ewts => None,
    }
}

/// Caps Lock is Latin only on the two Apple layouts. Dzongkha ignores it.
/// PRC uses it the way Windows does: Caps Lock swaps the unshifted and shifted layers.
fn layer_for(scheme: InputScheme, layer: KeyLayer) -> KeyLayer {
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

/// Number row of Tibetan – PRC (ASCII numerals): 1–0, Shift for Tibetan digits.
fn prc_ascii_digit(key: HardwareKey, layer: KeyLayer) -> Option<&'static str> {
    let index = match key {
        HardwareKey::E01 => 0,
        HardwareKey::E02 => 1,
        HardwareKey::E03 => 2,
        HardwareKey::E04 => 3,
        HardwareKey::E05 => 4,
        HardwareKey::E06 => 5,
        HardwareKey::E07 => 6,
        HardwareKey::E08 => 7,
        HardwareKey::E09 => 8,
        HardwareKey::E10 => 9,
        _ => return None,
    };
    match layer {
        KeyLayer::Base => Some(["1", "2", "3", "4", "5", "6", "7", "8", "9", "0"][index]),
        KeyLayer::Shift => Some(
            [
                "\u{F21}", "\u{F22}", "\u{F23}", "\u{F24}", "\u{F25}", "\u{F26}", "\u{F27}",
                "\u{F28}", "\u{F29}", "\u{F20}",
            ][index],
        ),
        _ => None,
    }
}

static MAP: &[(Layout, HardwareKey, KeyLayer, &str)] = &[
    (Layout::Otani, HardwareKey::E00, KeyLayer::Base, "\u{F88}"),
    (Layout::Otani, HardwareKey::E01, KeyLayer::Base, "\u{F21}"),
    (Layout::Otani, HardwareKey::E02, KeyLayer::Base, "\u{F22}"),
    (Layout::Otani, HardwareKey::E03, KeyLayer::Base, "\u{F23}"),
    (Layout::Otani, HardwareKey::E04, KeyLayer::Base, "\u{F24}"),
    (Layout::Otani, HardwareKey::E05, KeyLayer::Base, "\u{F25}"),
    (Layout::Otani, HardwareKey::E06, KeyLayer::Base, "\u{F26}"),
    (Layout::Otani, HardwareKey::E07, KeyLayer::Base, "\u{F27}"),
    (Layout::Otani, HardwareKey::E08, KeyLayer::Base, "\u{F28}"),
    (Layout::Otani, HardwareKey::E09, KeyLayer::Base, "\u{F29}"),
    (Layout::Otani, HardwareKey::E10, KeyLayer::Base, "\u{F20}"),
    (Layout::Otani, HardwareKey::E11, KeyLayer::Base, "\u{F37}"),
    (Layout::Otani, HardwareKey::E12, KeyLayer::Base, "\u{F04}"),
    (Layout::Otani, HardwareKey::D01, KeyLayer::Base, "\u{F68}"),
    (Layout::Otani, HardwareKey::D02, KeyLayer::Base, "\u{F5D}"),
    (Layout::Otani, HardwareKey::D03, KeyLayer::Base, "\u{F7A}"),
    (Layout::Otani, HardwareKey::D04, KeyLayer::Base, "\u{F62}"),
    (Layout::Otani, HardwareKey::D05, KeyLayer::Base, "\u{F4F}"),
    (Layout::Otani, HardwareKey::D06, KeyLayer::Base, "\u{F61}"),
    (Layout::Otani, HardwareKey::D07, KeyLayer::Base, "\u{F74}"),
    (Layout::Otani, HardwareKey::D08, KeyLayer::Base, "\u{F72}"),
    (Layout::Otani, HardwareKey::D09, KeyLayer::Base, "\u{F7C}"),
    (Layout::Otani, HardwareKey::D10, KeyLayer::Base, "\u{F54}"),
    (Layout::Otani, HardwareKey::D11, KeyLayer::Base, "\u{F3C}"),
    (Layout::Otani, HardwareKey::D12, KeyLayer::Base, "\u{F3D}"),
    (Layout::Otani, HardwareKey::D13, KeyLayer::Base, "\u{FBE}"),
    (Layout::Otani, HardwareKey::C01, KeyLayer::Base, "\u{F60}"),
    (Layout::Otani, HardwareKey::C02, KeyLayer::Base, "\u{F66}"),
    (Layout::Otani, HardwareKey::C03, KeyLayer::Base, "\u{F51}"),
    (Layout::Otani, HardwareKey::C04, KeyLayer::Base, "\u{F84}"),
    (Layout::Otani, HardwareKey::C05, KeyLayer::Base, "\u{F42}"),
    (Layout::Otani, HardwareKey::C06, KeyLayer::Base, "\u{F67}"),
    (Layout::Otani, HardwareKey::C07, KeyLayer::Base, "\u{F47}"),
    (Layout::Otani, HardwareKey::C08, KeyLayer::Base, "\u{F40}"),
    (Layout::Otani, HardwareKey::C09, KeyLayer::Base, "\u{F63}"),
    (Layout::Otani, HardwareKey::C10, KeyLayer::Base, "\u{F84}"),
    (Layout::Otani, HardwareKey::C11, KeyLayer::Base, " "),
    (Layout::Otani, HardwareKey::B01, KeyLayer::Base, "\u{F5F}"),
    (Layout::Otani, HardwareKey::B02, KeyLayer::Base, "\u{F5B}"),
    (Layout::Otani, HardwareKey::B03, KeyLayer::Base, "\u{F45}"),
    (Layout::Otani, HardwareKey::B04, KeyLayer::Base, "\u{F59}"),
    (Layout::Otani, HardwareKey::B05, KeyLayer::Base, "\u{F56}"),
    (Layout::Otani, HardwareKey::B06, KeyLayer::Base, "\u{F53}"),
    (Layout::Otani, HardwareKey::B07, KeyLayer::Base, "\u{F58}"),
    (Layout::Otani, HardwareKey::B08, KeyLayer::Base, "\u{F44}"),
    (Layout::Otani, HardwareKey::B09, KeyLayer::Base, "\u{F49}"),
    (Layout::Otani, HardwareKey::B10, KeyLayer::Base, "\u{F0D}"),
    (Layout::Otani, HardwareKey::A03, KeyLayer::Base, "\u{F0B}"),
    (Layout::Otani, HardwareKey::E03, KeyLayer::Shift, "\u{F85}"),
    (Layout::Otani, HardwareKey::E07, KeyLayer::Shift, "\u{F38}"),
    (Layout::Otani, HardwareKey::E08, KeyLayer::Shift, "\u{F7F}"),
    (Layout::Otani, HardwareKey::E09, KeyLayer::Shift, "\u{F34}"),
    (Layout::Otani, HardwareKey::E11, KeyLayer::Shift, "\u{F35}"),
    (Layout::Otani, HardwareKey::E12, KeyLayer::Shift, "\u{F05}"),
    (Layout::Otani, HardwareKey::D05, KeyLayer::Shift, "\u{F50}"),
    (Layout::Otani, HardwareKey::D10, KeyLayer::Shift, "\u{F55}"),
    (Layout::Otani, HardwareKey::D13, KeyLayer::Shift, "\u{F11}"),
    (Layout::Otani, HardwareKey::C02, KeyLayer::Shift, "\u{F64}"),
    (Layout::Otani, HardwareKey::C04, KeyLayer::Shift, "\u{F84}"),
    (Layout::Otani, HardwareKey::C05, KeyLayer::Shift, "\u{F43}"),
    (Layout::Otani, HardwareKey::C08, KeyLayer::Shift, "\u{F41}"),
    (Layout::Otani, HardwareKey::B01, KeyLayer::Shift, "\u{F5E}"),
    (Layout::Otani, HardwareKey::B02, KeyLayer::Shift, "\u{F5C}"),
    (Layout::Otani, HardwareKey::B03, KeyLayer::Shift, "\u{F46}"),
    (Layout::Otani, HardwareKey::B04, KeyLayer::Shift, "\u{F5A}"),
    (Layout::Otani, HardwareKey::B05, KeyLayer::Shift, "\u{F57}"),
    (Layout::Otani, HardwareKey::B10, KeyLayer::Shift, "\u{F0F}"),
    (Layout::Otani, HardwareKey::A03, KeyLayer::Shift, " "),
    (Layout::Otani, HardwareKey::E00, KeyLayer::Caps, "`"),
    (Layout::Otani, HardwareKey::E01, KeyLayer::Caps, "1"),
    (Layout::Otani, HardwareKey::E02, KeyLayer::Caps, "2"),
    (Layout::Otani, HardwareKey::E03, KeyLayer::Caps, "3"),
    (Layout::Otani, HardwareKey::E04, KeyLayer::Caps, "4"),
    (Layout::Otani, HardwareKey::E05, KeyLayer::Caps, "5"),
    (Layout::Otani, HardwareKey::E06, KeyLayer::Caps, "6"),
    (Layout::Otani, HardwareKey::E07, KeyLayer::Caps, "7"),
    (Layout::Otani, HardwareKey::E08, KeyLayer::Caps, "8"),
    (Layout::Otani, HardwareKey::E09, KeyLayer::Caps, "9"),
    (Layout::Otani, HardwareKey::E10, KeyLayer::Caps, "0"),
    (Layout::Otani, HardwareKey::E11, KeyLayer::Caps, "-"),
    (Layout::Otani, HardwareKey::E12, KeyLayer::Caps, "="),
    (Layout::Otani, HardwareKey::D01, KeyLayer::Caps, "q"),
    (Layout::Otani, HardwareKey::D02, KeyLayer::Caps, "w"),
    (Layout::Otani, HardwareKey::D03, KeyLayer::Caps, "e"),
    (Layout::Otani, HardwareKey::D04, KeyLayer::Caps, "r"),
    (Layout::Otani, HardwareKey::D05, KeyLayer::Caps, "t"),
    (Layout::Otani, HardwareKey::D06, KeyLayer::Caps, "y"),
    (Layout::Otani, HardwareKey::D07, KeyLayer::Caps, "u"),
    (Layout::Otani, HardwareKey::D08, KeyLayer::Caps, "i"),
    (Layout::Otani, HardwareKey::D09, KeyLayer::Caps, "o"),
    (Layout::Otani, HardwareKey::D10, KeyLayer::Caps, "p"),
    (Layout::Otani, HardwareKey::D11, KeyLayer::Caps, "["),
    (Layout::Otani, HardwareKey::D12, KeyLayer::Caps, "]"),
    (Layout::Otani, HardwareKey::D13, KeyLayer::Caps, "\\"),
    (Layout::Otani, HardwareKey::C01, KeyLayer::Caps, "a"),
    (Layout::Otani, HardwareKey::C02, KeyLayer::Caps, "s"),
    (Layout::Otani, HardwareKey::C03, KeyLayer::Caps, "d"),
    (Layout::Otani, HardwareKey::C04, KeyLayer::Caps, "f"),
    (Layout::Otani, HardwareKey::C05, KeyLayer::Caps, "g"),
    (Layout::Otani, HardwareKey::C06, KeyLayer::Caps, "h"),
    (Layout::Otani, HardwareKey::C07, KeyLayer::Caps, "j"),
    (Layout::Otani, HardwareKey::C08, KeyLayer::Caps, "k"),
    (Layout::Otani, HardwareKey::C09, KeyLayer::Caps, "l"),
    (Layout::Otani, HardwareKey::C10, KeyLayer::Caps, ";"),
    (Layout::Otani, HardwareKey::C11, KeyLayer::Caps, "'"),
    (Layout::Otani, HardwareKey::B01, KeyLayer::Caps, "z"),
    (Layout::Otani, HardwareKey::B02, KeyLayer::Caps, "x"),
    (Layout::Otani, HardwareKey::B03, KeyLayer::Caps, "c"),
    (Layout::Otani, HardwareKey::B04, KeyLayer::Caps, "v"),
    (Layout::Otani, HardwareKey::B05, KeyLayer::Caps, "b"),
    (Layout::Otani, HardwareKey::B06, KeyLayer::Caps, "n"),
    (Layout::Otani, HardwareKey::B07, KeyLayer::Caps, "m"),
    (Layout::Otani, HardwareKey::B08, KeyLayer::Caps, ","),
    (Layout::Otani, HardwareKey::B09, KeyLayer::Caps, "."),
    (Layout::Otani, HardwareKey::B10, KeyLayer::Caps, "/"),
    (Layout::Otani, HardwareKey::A03, KeyLayer::Caps, " "),
    (Layout::Otani, HardwareKey::E00, KeyLayer::CapsShift, "~"),
    (Layout::Otani, HardwareKey::E01, KeyLayer::CapsShift, "!"),
    (Layout::Otani, HardwareKey::E02, KeyLayer::CapsShift, "@"),
    (Layout::Otani, HardwareKey::E03, KeyLayer::CapsShift, "#"),
    (Layout::Otani, HardwareKey::E04, KeyLayer::CapsShift, "$"),
    (Layout::Otani, HardwareKey::E05, KeyLayer::CapsShift, "%"),
    (Layout::Otani, HardwareKey::E06, KeyLayer::CapsShift, "^"),
    (Layout::Otani, HardwareKey::E07, KeyLayer::CapsShift, "&"),
    (Layout::Otani, HardwareKey::E08, KeyLayer::CapsShift, "*"),
    (Layout::Otani, HardwareKey::E09, KeyLayer::CapsShift, "("),
    (Layout::Otani, HardwareKey::E10, KeyLayer::CapsShift, ")"),
    (Layout::Otani, HardwareKey::E11, KeyLayer::CapsShift, "_"),
    (Layout::Otani, HardwareKey::E12, KeyLayer::CapsShift, "+"),
    (Layout::Otani, HardwareKey::D01, KeyLayer::CapsShift, "Q"),
    (Layout::Otani, HardwareKey::D02, KeyLayer::CapsShift, "W"),
    (Layout::Otani, HardwareKey::D03, KeyLayer::CapsShift, "E"),
    (Layout::Otani, HardwareKey::D04, KeyLayer::CapsShift, "R"),
    (Layout::Otani, HardwareKey::D05, KeyLayer::CapsShift, "T"),
    (Layout::Otani, HardwareKey::D06, KeyLayer::CapsShift, "Y"),
    (Layout::Otani, HardwareKey::D07, KeyLayer::CapsShift, "U"),
    (Layout::Otani, HardwareKey::D08, KeyLayer::CapsShift, "I"),
    (Layout::Otani, HardwareKey::D09, KeyLayer::CapsShift, "O"),
    (Layout::Otani, HardwareKey::D10, KeyLayer::CapsShift, "P"),
    (Layout::Otani, HardwareKey::D11, KeyLayer::CapsShift, "{"),
    (Layout::Otani, HardwareKey::D12, KeyLayer::CapsShift, "}"),
    (Layout::Otani, HardwareKey::D13, KeyLayer::CapsShift, "|"),
    (Layout::Otani, HardwareKey::C01, KeyLayer::CapsShift, "A"),
    (Layout::Otani, HardwareKey::C02, KeyLayer::CapsShift, "S"),
    (Layout::Otani, HardwareKey::C03, KeyLayer::CapsShift, "D"),
    (Layout::Otani, HardwareKey::C04, KeyLayer::CapsShift, "F"),
    (Layout::Otani, HardwareKey::C05, KeyLayer::CapsShift, "G"),
    (Layout::Otani, HardwareKey::C06, KeyLayer::CapsShift, "H"),
    (Layout::Otani, HardwareKey::C07, KeyLayer::CapsShift, "J"),
    (Layout::Otani, HardwareKey::C08, KeyLayer::CapsShift, "K"),
    (Layout::Otani, HardwareKey::C09, KeyLayer::CapsShift, "L"),
    (Layout::Otani, HardwareKey::C10, KeyLayer::CapsShift, ":"),
    (Layout::Otani, HardwareKey::C11, KeyLayer::CapsShift, "\""),
    (Layout::Otani, HardwareKey::B01, KeyLayer::CapsShift, "Z"),
    (Layout::Otani, HardwareKey::B02, KeyLayer::CapsShift, "X"),
    (Layout::Otani, HardwareKey::B03, KeyLayer::CapsShift, "C"),
    (Layout::Otani, HardwareKey::B04, KeyLayer::CapsShift, "V"),
    (Layout::Otani, HardwareKey::B05, KeyLayer::CapsShift, "B"),
    (Layout::Otani, HardwareKey::B06, KeyLayer::CapsShift, "N"),
    (Layout::Otani, HardwareKey::B07, KeyLayer::CapsShift, "M"),
    (Layout::Otani, HardwareKey::B08, KeyLayer::CapsShift, "<"),
    (Layout::Otani, HardwareKey::B09, KeyLayer::CapsShift, ">"),
    (Layout::Otani, HardwareKey::B10, KeyLayer::CapsShift, "?"),
    (Layout::Otani, HardwareKey::A03, KeyLayer::CapsShift, " "),
    (Layout::Otani, HardwareKey::E08, KeyLayer::Option, "\u{F14}"),
    (Layout::Otani, HardwareKey::E11, KeyLayer::Option, "\u{F35}"),
    (Layout::Otani, HardwareKey::D01, KeyLayer::Option, "\u{F85}"),
    (Layout::Otani, HardwareKey::D03, KeyLayer::Option, "\u{F7B}"),
    (Layout::Otani, HardwareKey::D05, KeyLayer::Option, "\u{F4A}"),
    (Layout::Otani, HardwareKey::D08, KeyLayer::Option, "\u{F80}"),
    (Layout::Otani, HardwareKey::D09, KeyLayer::Option, "\u{F7D}"),
    (Layout::Otani, HardwareKey::D11, KeyLayer::Option, "\u{F3A}"),
    (Layout::Otani, HardwareKey::D12, KeyLayer::Option, "\u{F3B}"),
    (Layout::Otani, HardwareKey::D13, KeyLayer::Option, "\u{F39}"),
    (Layout::Otani, HardwareKey::C03, KeyLayer::Option, "\u{F4C}"),
    (Layout::Otani, HardwareKey::C06, KeyLayer::Option, "\u{F7F}"),
    (Layout::Otani, HardwareKey::C11, KeyLayer::Option, "\u{A0}"),
    (Layout::Otani, HardwareKey::B06, KeyLayer::Option, "\u{F4E}"),
    (Layout::Otani, HardwareKey::B07, KeyLayer::Option, "\u{F7E}"),
    (Layout::Otani, HardwareKey::A03, KeyLayer::Option, "\u{F0C}"),
    (
        Layout::Otani,
        HardwareKey::E01,
        KeyLayer::OptionShift,
        "\u{F2A}",
    ),
    (
        Layout::Otani,
        HardwareKey::E02,
        KeyLayer::OptionShift,
        "\u{F2B}",
    ),
    (
        Layout::Otani,
        HardwareKey::E03,
        KeyLayer::OptionShift,
        "\u{F2C}",
    ),
    (
        Layout::Otani,
        HardwareKey::E04,
        KeyLayer::OptionShift,
        "\u{F2D}",
    ),
    (
        Layout::Otani,
        HardwareKey::E05,
        KeyLayer::OptionShift,
        "\u{F2E}",
    ),
    (
        Layout::Otani,
        HardwareKey::E06,
        KeyLayer::OptionShift,
        "\u{F2F}",
    ),
    (
        Layout::Otani,
        HardwareKey::E07,
        KeyLayer::OptionShift,
        "\u{F30}",
    ),
    (
        Layout::Otani,
        HardwareKey::E08,
        KeyLayer::OptionShift,
        "\u{F31}",
    ),
    (
        Layout::Otani,
        HardwareKey::E09,
        KeyLayer::OptionShift,
        "\u{F32}",
    ),
    (
        Layout::Otani,
        HardwareKey::E10,
        KeyLayer::OptionShift,
        "\u{F33}",
    ),
    (
        Layout::Otani,
        HardwareKey::E12,
        KeyLayer::OptionShift,
        "\u{F08}",
    ),
    (
        Layout::Otani,
        HardwareKey::D05,
        KeyLayer::OptionShift,
        "\u{F4B}",
    ),
    (
        Layout::Otani,
        HardwareKey::D11,
        KeyLayer::OptionShift,
        "\u{F3F}",
    ),
    (
        Layout::Otani,
        HardwareKey::D12,
        KeyLayer::OptionShift,
        "\u{F3E}",
    ),
    (
        Layout::Otani,
        HardwareKey::C02,
        KeyLayer::OptionShift,
        "\u{F65}",
    ),
    (
        Layout::Otani,
        HardwareKey::C08,
        KeyLayer::OptionShift,
        "\u{F69}",
    ),
    (
        Layout::Otani,
        HardwareKey::B07,
        KeyLayer::OptionShift,
        "\u{F83}",
    ),
    (
        Layout::Otani,
        HardwareKey::B10,
        KeyLayer::OptionShift,
        "\u{F10}",
    ),
    (Layout::Qwerty, HardwareKey::E00, KeyLayer::Base, "\u{F88}"),
    (Layout::Qwerty, HardwareKey::E01, KeyLayer::Base, "\u{F21}"),
    (Layout::Qwerty, HardwareKey::E02, KeyLayer::Base, "\u{F22}"),
    (Layout::Qwerty, HardwareKey::E03, KeyLayer::Base, "\u{F23}"),
    (Layout::Qwerty, HardwareKey::E04, KeyLayer::Base, "\u{F24}"),
    (Layout::Qwerty, HardwareKey::E05, KeyLayer::Base, "\u{F25}"),
    (Layout::Qwerty, HardwareKey::E06, KeyLayer::Base, "\u{F26}"),
    (Layout::Qwerty, HardwareKey::E07, KeyLayer::Base, "\u{F27}"),
    (Layout::Qwerty, HardwareKey::E08, KeyLayer::Base, "\u{F28}"),
    (Layout::Qwerty, HardwareKey::E09, KeyLayer::Base, "\u{F29}"),
    (Layout::Qwerty, HardwareKey::E10, KeyLayer::Base, "\u{F20}"),
    (Layout::Qwerty, HardwareKey::E11, KeyLayer::Base, "\u{F37}"),
    (Layout::Qwerty, HardwareKey::E12, KeyLayer::Base, "\u{F04}"),
    (Layout::Qwerty, HardwareKey::D01, KeyLayer::Base, "\u{F68}"),
    (Layout::Qwerty, HardwareKey::D02, KeyLayer::Base, "\u{F5D}"),
    (Layout::Qwerty, HardwareKey::D03, KeyLayer::Base, "\u{F7A}"),
    (Layout::Qwerty, HardwareKey::D04, KeyLayer::Base, "\u{F62}"),
    (Layout::Qwerty, HardwareKey::D05, KeyLayer::Base, "\u{F4F}"),
    (Layout::Qwerty, HardwareKey::D06, KeyLayer::Base, "\u{F61}"),
    (Layout::Qwerty, HardwareKey::D07, KeyLayer::Base, "\u{F74}"),
    (Layout::Qwerty, HardwareKey::D08, KeyLayer::Base, "\u{F72}"),
    (Layout::Qwerty, HardwareKey::D09, KeyLayer::Base, "\u{F7C}"),
    (Layout::Qwerty, HardwareKey::D10, KeyLayer::Base, "\u{F54}"),
    (Layout::Qwerty, HardwareKey::D11, KeyLayer::Base, "\u{F3C}"),
    (Layout::Qwerty, HardwareKey::D12, KeyLayer::Base, "\u{F3D}"),
    (Layout::Qwerty, HardwareKey::D13, KeyLayer::Base, "\u{FBE}"),
    (Layout::Qwerty, HardwareKey::C01, KeyLayer::Base, "\u{F60}"),
    (Layout::Qwerty, HardwareKey::C02, KeyLayer::Base, "\u{F66}"),
    (Layout::Qwerty, HardwareKey::C03, KeyLayer::Base, "\u{F51}"),
    (Layout::Qwerty, HardwareKey::C04, KeyLayer::Base, "\u{F84}"),
    (Layout::Qwerty, HardwareKey::C05, KeyLayer::Base, "\u{F42}"),
    (Layout::Qwerty, HardwareKey::C06, KeyLayer::Base, "\u{F67}"),
    (Layout::Qwerty, HardwareKey::C07, KeyLayer::Base, "\u{F47}"),
    (Layout::Qwerty, HardwareKey::C08, KeyLayer::Base, "\u{F40}"),
    (Layout::Qwerty, HardwareKey::C09, KeyLayer::Base, "\u{F63}"),
    (Layout::Qwerty, HardwareKey::C10, KeyLayer::Base, "\u{F84}"),
    (Layout::Qwerty, HardwareKey::C11, KeyLayer::Base, " "),
    (Layout::Qwerty, HardwareKey::B01, KeyLayer::Base, "\u{F5F}"),
    (Layout::Qwerty, HardwareKey::B02, KeyLayer::Base, "\u{F5B}"),
    (Layout::Qwerty, HardwareKey::B03, KeyLayer::Base, "\u{F45}"),
    (Layout::Qwerty, HardwareKey::B04, KeyLayer::Base, "\u{F59}"),
    (Layout::Qwerty, HardwareKey::B05, KeyLayer::Base, "\u{F56}"),
    (Layout::Qwerty, HardwareKey::B06, KeyLayer::Base, "\u{F53}"),
    (Layout::Qwerty, HardwareKey::B07, KeyLayer::Base, "\u{F58}"),
    (Layout::Qwerty, HardwareKey::B08, KeyLayer::Base, "\u{F44}"),
    (Layout::Qwerty, HardwareKey::B09, KeyLayer::Base, "\u{F49}"),
    (Layout::Qwerty, HardwareKey::B10, KeyLayer::Base, "\u{F0D}"),
    (Layout::Qwerty, HardwareKey::A03, KeyLayer::Base, "\u{F0B}"),
    (Layout::Qwerty, HardwareKey::E03, KeyLayer::Shift, "\u{F85}"),
    (Layout::Qwerty, HardwareKey::E07, KeyLayer::Shift, "\u{F38}"),
    (Layout::Qwerty, HardwareKey::E08, KeyLayer::Shift, "\u{F7F}"),
    (Layout::Qwerty, HardwareKey::E12, KeyLayer::Shift, "\u{F05}"),
    (Layout::Qwerty, HardwareKey::D05, KeyLayer::Shift, "\u{F50}"),
    (Layout::Qwerty, HardwareKey::D10, KeyLayer::Shift, "\u{F55}"),
    (Layout::Qwerty, HardwareKey::D13, KeyLayer::Shift, "\u{F11}"),
    (Layout::Qwerty, HardwareKey::C02, KeyLayer::Shift, "\u{F64}"),
    (Layout::Qwerty, HardwareKey::C04, KeyLayer::Shift, "\u{F84}"),
    (Layout::Qwerty, HardwareKey::C05, KeyLayer::Shift, "\u{F43}"),
    (Layout::Qwerty, HardwareKey::C08, KeyLayer::Shift, "\u{F41}"),
    (Layout::Qwerty, HardwareKey::B01, KeyLayer::Shift, "\u{F5E}"),
    (Layout::Qwerty, HardwareKey::B02, KeyLayer::Shift, "\u{F5C}"),
    (Layout::Qwerty, HardwareKey::B03, KeyLayer::Shift, "\u{F46}"),
    (Layout::Qwerty, HardwareKey::B04, KeyLayer::Shift, "\u{F5A}"),
    (Layout::Qwerty, HardwareKey::B05, KeyLayer::Shift, "\u{F57}"),
    (Layout::Qwerty, HardwareKey::B10, KeyLayer::Shift, "\u{F0F}"),
    (Layout::Qwerty, HardwareKey::A03, KeyLayer::Shift, " "),
    (Layout::Qwerty, HardwareKey::E00, KeyLayer::Caps, "`"),
    (Layout::Qwerty, HardwareKey::E01, KeyLayer::Caps, "1"),
    (Layout::Qwerty, HardwareKey::E02, KeyLayer::Caps, "2"),
    (Layout::Qwerty, HardwareKey::E03, KeyLayer::Caps, "3"),
    (Layout::Qwerty, HardwareKey::E04, KeyLayer::Caps, "4"),
    (Layout::Qwerty, HardwareKey::E05, KeyLayer::Caps, "5"),
    (Layout::Qwerty, HardwareKey::E06, KeyLayer::Caps, "6"),
    (Layout::Qwerty, HardwareKey::E07, KeyLayer::Caps, "7"),
    (Layout::Qwerty, HardwareKey::E08, KeyLayer::Caps, "8"),
    (Layout::Qwerty, HardwareKey::E09, KeyLayer::Caps, "9"),
    (Layout::Qwerty, HardwareKey::E10, KeyLayer::Caps, "0"),
    (Layout::Qwerty, HardwareKey::E11, KeyLayer::Caps, "-"),
    (Layout::Qwerty, HardwareKey::E12, KeyLayer::Caps, "="),
    (Layout::Qwerty, HardwareKey::D01, KeyLayer::Caps, "q"),
    (Layout::Qwerty, HardwareKey::D02, KeyLayer::Caps, "w"),
    (Layout::Qwerty, HardwareKey::D03, KeyLayer::Caps, "e"),
    (Layout::Qwerty, HardwareKey::D04, KeyLayer::Caps, "r"),
    (Layout::Qwerty, HardwareKey::D05, KeyLayer::Caps, "t"),
    (Layout::Qwerty, HardwareKey::D06, KeyLayer::Caps, "y"),
    (Layout::Qwerty, HardwareKey::D07, KeyLayer::Caps, "u"),
    (Layout::Qwerty, HardwareKey::D08, KeyLayer::Caps, "i"),
    (Layout::Qwerty, HardwareKey::D09, KeyLayer::Caps, "o"),
    (Layout::Qwerty, HardwareKey::D10, KeyLayer::Caps, "p"),
    (Layout::Qwerty, HardwareKey::D11, KeyLayer::Caps, "["),
    (Layout::Qwerty, HardwareKey::D12, KeyLayer::Caps, "]"),
    (Layout::Qwerty, HardwareKey::D13, KeyLayer::Caps, "\\"),
    (Layout::Qwerty, HardwareKey::C01, KeyLayer::Caps, "a"),
    (Layout::Qwerty, HardwareKey::C02, KeyLayer::Caps, "s"),
    (Layout::Qwerty, HardwareKey::C03, KeyLayer::Caps, "d"),
    (Layout::Qwerty, HardwareKey::C04, KeyLayer::Caps, "f"),
    (Layout::Qwerty, HardwareKey::C05, KeyLayer::Caps, "g"),
    (Layout::Qwerty, HardwareKey::C06, KeyLayer::Caps, "h"),
    (Layout::Qwerty, HardwareKey::C07, KeyLayer::Caps, "j"),
    (Layout::Qwerty, HardwareKey::C08, KeyLayer::Caps, "k"),
    (Layout::Qwerty, HardwareKey::C09, KeyLayer::Caps, "l"),
    (Layout::Qwerty, HardwareKey::C10, KeyLayer::Caps, ";"),
    (Layout::Qwerty, HardwareKey::C11, KeyLayer::Caps, "'"),
    (Layout::Qwerty, HardwareKey::B01, KeyLayer::Caps, "z"),
    (Layout::Qwerty, HardwareKey::B02, KeyLayer::Caps, "x"),
    (Layout::Qwerty, HardwareKey::B03, KeyLayer::Caps, "c"),
    (Layout::Qwerty, HardwareKey::B04, KeyLayer::Caps, "v"),
    (Layout::Qwerty, HardwareKey::B05, KeyLayer::Caps, "b"),
    (Layout::Qwerty, HardwareKey::B06, KeyLayer::Caps, "n"),
    (Layout::Qwerty, HardwareKey::B07, KeyLayer::Caps, "m"),
    (Layout::Qwerty, HardwareKey::B08, KeyLayer::Caps, ","),
    (Layout::Qwerty, HardwareKey::B09, KeyLayer::Caps, "."),
    (Layout::Qwerty, HardwareKey::B10, KeyLayer::Caps, "/"),
    (Layout::Qwerty, HardwareKey::A03, KeyLayer::Caps, " "),
    (Layout::Qwerty, HardwareKey::E00, KeyLayer::CapsShift, "~"),
    (Layout::Qwerty, HardwareKey::E01, KeyLayer::CapsShift, "!"),
    (Layout::Qwerty, HardwareKey::E02, KeyLayer::CapsShift, "@"),
    (Layout::Qwerty, HardwareKey::E03, KeyLayer::CapsShift, "#"),
    (Layout::Qwerty, HardwareKey::E04, KeyLayer::CapsShift, "$"),
    (Layout::Qwerty, HardwareKey::E05, KeyLayer::CapsShift, "%"),
    (Layout::Qwerty, HardwareKey::E06, KeyLayer::CapsShift, "^"),
    (Layout::Qwerty, HardwareKey::E07, KeyLayer::CapsShift, "&"),
    (Layout::Qwerty, HardwareKey::E08, KeyLayer::CapsShift, "*"),
    (Layout::Qwerty, HardwareKey::E09, KeyLayer::CapsShift, "("),
    (Layout::Qwerty, HardwareKey::E10, KeyLayer::CapsShift, ")"),
    (Layout::Qwerty, HardwareKey::E11, KeyLayer::CapsShift, "_"),
    (Layout::Qwerty, HardwareKey::E12, KeyLayer::CapsShift, "+"),
    (Layout::Qwerty, HardwareKey::D01, KeyLayer::CapsShift, "Q"),
    (Layout::Qwerty, HardwareKey::D02, KeyLayer::CapsShift, "W"),
    (Layout::Qwerty, HardwareKey::D03, KeyLayer::CapsShift, "E"),
    (Layout::Qwerty, HardwareKey::D04, KeyLayer::CapsShift, "R"),
    (Layout::Qwerty, HardwareKey::D05, KeyLayer::CapsShift, "T"),
    (Layout::Qwerty, HardwareKey::D06, KeyLayer::CapsShift, "Y"),
    (Layout::Qwerty, HardwareKey::D07, KeyLayer::CapsShift, "U"),
    (Layout::Qwerty, HardwareKey::D08, KeyLayer::CapsShift, "I"),
    (Layout::Qwerty, HardwareKey::D09, KeyLayer::CapsShift, "O"),
    (Layout::Qwerty, HardwareKey::D10, KeyLayer::CapsShift, "P"),
    (Layout::Qwerty, HardwareKey::D11, KeyLayer::CapsShift, "{"),
    (Layout::Qwerty, HardwareKey::D12, KeyLayer::CapsShift, "}"),
    (Layout::Qwerty, HardwareKey::D13, KeyLayer::CapsShift, "|"),
    (Layout::Qwerty, HardwareKey::C01, KeyLayer::CapsShift, "A"),
    (Layout::Qwerty, HardwareKey::C02, KeyLayer::CapsShift, "S"),
    (Layout::Qwerty, HardwareKey::C03, KeyLayer::CapsShift, "D"),
    (Layout::Qwerty, HardwareKey::C04, KeyLayer::CapsShift, "F"),
    (Layout::Qwerty, HardwareKey::C05, KeyLayer::CapsShift, "G"),
    (Layout::Qwerty, HardwareKey::C06, KeyLayer::CapsShift, "H"),
    (Layout::Qwerty, HardwareKey::C07, KeyLayer::CapsShift, "J"),
    (Layout::Qwerty, HardwareKey::C08, KeyLayer::CapsShift, "K"),
    (Layout::Qwerty, HardwareKey::C09, KeyLayer::CapsShift, "L"),
    (Layout::Qwerty, HardwareKey::C10, KeyLayer::CapsShift, ":"),
    (Layout::Qwerty, HardwareKey::C11, KeyLayer::CapsShift, "\""),
    (Layout::Qwerty, HardwareKey::B01, KeyLayer::CapsShift, "Z"),
    (Layout::Qwerty, HardwareKey::B02, KeyLayer::CapsShift, "X"),
    (Layout::Qwerty, HardwareKey::B03, KeyLayer::CapsShift, "C"),
    (Layout::Qwerty, HardwareKey::B04, KeyLayer::CapsShift, "V"),
    (Layout::Qwerty, HardwareKey::B05, KeyLayer::CapsShift, "B"),
    (Layout::Qwerty, HardwareKey::B06, KeyLayer::CapsShift, "N"),
    (Layout::Qwerty, HardwareKey::B07, KeyLayer::CapsShift, "M"),
    (Layout::Qwerty, HardwareKey::B08, KeyLayer::CapsShift, "<"),
    (Layout::Qwerty, HardwareKey::B09, KeyLayer::CapsShift, ">"),
    (Layout::Qwerty, HardwareKey::B10, KeyLayer::CapsShift, "?"),
    (Layout::Qwerty, HardwareKey::A03, KeyLayer::CapsShift, " "),
    (
        Layout::Qwerty,
        HardwareKey::E08,
        KeyLayer::Option,
        "\u{F14}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E11,
        KeyLayer::Option,
        "\u{F35}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D01,
        KeyLayer::Option,
        "\u{F85}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D03,
        KeyLayer::Option,
        "\u{F7B}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D05,
        KeyLayer::Option,
        "\u{F4A}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D08,
        KeyLayer::Option,
        "\u{F80}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D09,
        KeyLayer::Option,
        "\u{F7D}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D11,
        KeyLayer::Option,
        "\u{F3A}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D12,
        KeyLayer::Option,
        "\u{F3B}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D13,
        KeyLayer::Option,
        "\u{F39}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::C01,
        KeyLayer::Option,
        "\u{F02}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::C03,
        KeyLayer::Option,
        "\u{F4C}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::C06,
        KeyLayer::Option,
        "\u{F7F}",
    ),
    (Layout::Qwerty, HardwareKey::C11, KeyLayer::Option, "\u{A0}"),
    (
        Layout::Qwerty,
        HardwareKey::B06,
        KeyLayer::Option,
        "\u{F4E}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::B07,
        KeyLayer::Option,
        "\u{F7E}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::B10,
        KeyLayer::Option,
        "\u{F0E}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::A03,
        KeyLayer::Option,
        "\u{F0C}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E01,
        KeyLayer::OptionShift,
        "\u{F2A}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E02,
        KeyLayer::OptionShift,
        "\u{F2B}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E03,
        KeyLayer::OptionShift,
        "\u{F2C}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E04,
        KeyLayer::OptionShift,
        "\u{F2D}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E05,
        KeyLayer::OptionShift,
        "\u{F2E}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E06,
        KeyLayer::OptionShift,
        "\u{F2F}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E07,
        KeyLayer::OptionShift,
        "\u{F30}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E08,
        KeyLayer::OptionShift,
        "\u{F31}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E09,
        KeyLayer::OptionShift,
        "\u{F32}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E10,
        KeyLayer::OptionShift,
        "\u{F33}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::E12,
        KeyLayer::OptionShift,
        "\u{F08}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D01,
        KeyLayer::OptionShift,
        "\u{F01}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D05,
        KeyLayer::OptionShift,
        "\u{F4B}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D11,
        KeyLayer::OptionShift,
        "\u{F3F}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::D12,
        KeyLayer::OptionShift,
        "\u{F3E}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::C01,
        KeyLayer::OptionShift,
        "\u{F03}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::C02,
        KeyLayer::OptionShift,
        "\u{F65}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::C08,
        KeyLayer::OptionShift,
        "\u{F69}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::B07,
        KeyLayer::OptionShift,
        "\u{F83}",
    ),
    (
        Layout::Qwerty,
        HardwareKey::B10,
        KeyLayer::OptionShift,
        "\u{F10}",
    ),
    // Dzongkha (October 2009) and Tibetan PRC.
    (Layout::Dzongkha, HardwareKey::E00, KeyLayer::Base, "\u{A7}"),
    (
        Layout::Dzongkha,
        HardwareKey::E00,
        KeyLayer::Shift,
        "\u{B1}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E00,
        KeyLayer::Option,
        "\u{A7}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E00,
        KeyLayer::OptionShift,
        "\u{A7}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E01,
        KeyLayer::Base,
        "\u{F21}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E01,
        KeyLayer::Shift,
        "\u{F04}",
    ),
    (Layout::Dzongkha, HardwareKey::E01, KeyLayer::Option, "1"),
    (
        Layout::Dzongkha,
        HardwareKey::E01,
        KeyLayer::OptionShift,
        "\u{FD3}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E02,
        KeyLayer::Base,
        "\u{F22}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E02,
        KeyLayer::Shift,
        "\u{F05}",
    ),
    (Layout::Dzongkha, HardwareKey::E02, KeyLayer::Option, "2"),
    (
        Layout::Dzongkha,
        HardwareKey::E02,
        KeyLayer::OptionShift,
        "\u{FD4}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E03,
        KeyLayer::Base,
        "\u{F23}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E03,
        KeyLayer::Shift,
        "\u{F06}",
    ),
    (Layout::Dzongkha, HardwareKey::E03, KeyLayer::Option, "3"),
    (
        Layout::Dzongkha,
        HardwareKey::E03,
        KeyLayer::OptionShift,
        "\u{F3A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E04,
        KeyLayer::Base,
        "\u{F24}",
    ),
    (Layout::Dzongkha, HardwareKey::E04, KeyLayer::Option, "4"),
    (
        Layout::Dzongkha,
        HardwareKey::E04,
        KeyLayer::OptionShift,
        "\u{F3B}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E05,
        KeyLayer::Base,
        "\u{F25}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E05,
        KeyLayer::Shift,
        "\u{F0E}",
    ),
    (Layout::Dzongkha, HardwareKey::E05, KeyLayer::Option, "5"),
    (
        Layout::Dzongkha,
        HardwareKey::E05,
        KeyLayer::OptionShift,
        "\u{F85}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E06,
        KeyLayer::Base,
        "\u{F26}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E06,
        KeyLayer::Shift,
        "\u{F08}",
    ),
    (Layout::Dzongkha, HardwareKey::E06, KeyLayer::Option, "6"),
    (
        Layout::Dzongkha,
        HardwareKey::E06,
        KeyLayer::OptionShift,
        "\u{F01}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E07,
        KeyLayer::Base,
        "\u{F27}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E07,
        KeyLayer::Shift,
        "\u{F38}",
    ),
    (Layout::Dzongkha, HardwareKey::E07, KeyLayer::Option, "7"),
    (
        Layout::Dzongkha,
        HardwareKey::E07,
        KeyLayer::OptionShift,
        "\u{F8A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E08,
        KeyLayer::Base,
        "\u{F28}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E08,
        KeyLayer::Shift,
        "\u{F34}",
    ),
    (Layout::Dzongkha, HardwareKey::E08, KeyLayer::Option, "8"),
    (
        Layout::Dzongkha,
        HardwareKey::E08,
        KeyLayer::OptionShift,
        "*",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E09,
        KeyLayer::Base,
        "\u{F29}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E09,
        KeyLayer::Shift,
        "\u{F3C}",
    ),
    (Layout::Dzongkha, HardwareKey::E09, KeyLayer::Option, "9"),
    (
        Layout::Dzongkha,
        HardwareKey::E09,
        KeyLayer::OptionShift,
        "[",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E10,
        KeyLayer::Base,
        "\u{F20}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E10,
        KeyLayer::Shift,
        "\u{F3D}",
    ),
    (Layout::Dzongkha, HardwareKey::E10, KeyLayer::Option, "0"),
    (
        Layout::Dzongkha,
        HardwareKey::E10,
        KeyLayer::OptionShift,
        "]",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E11,
        KeyLayer::Base,
        "\u{F14}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E11,
        KeyLayer::Shift,
        "\u{F7F}",
    ),
    (Layout::Dzongkha, HardwareKey::E11, KeyLayer::Option, "-"),
    (
        Layout::Dzongkha,
        HardwareKey::E11,
        KeyLayer::OptionShift,
        "\u{FD2}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E12,
        KeyLayer::Base,
        "\u{F0D}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::E12,
        KeyLayer::Shift,
        "\u{F11}",
    ),
    (Layout::Dzongkha, HardwareKey::E12, KeyLayer::Option, "="),
    (
        Layout::Dzongkha,
        HardwareKey::E12,
        KeyLayer::OptionShift,
        "+",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D13,
        KeyLayer::Base,
        "\u{F5D}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D13,
        KeyLayer::Shift,
        "\u{FAD}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D13,
        KeyLayer::Option,
        "\u{5C}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D13,
        KeyLayer::OptionShift,
        "\u{FBA}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D01,
        KeyLayer::Base,
        "\u{F40}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D01,
        KeyLayer::Shift,
        "\u{F90}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D01,
        KeyLayer::Option,
        "\u{F88}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D01,
        KeyLayer::OptionShift,
        "\u{F8D}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D02,
        KeyLayer::Base,
        "\u{F41}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D02,
        KeyLayer::Shift,
        "\u{F91}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D02,
        KeyLayer::Option,
        "\u{F89}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D02,
        KeyLayer::OptionShift,
        "\u{F8E}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D03,
        KeyLayer::Base,
        "\u{F42}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D03,
        KeyLayer::Shift,
        "\u{F92}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D03,
        KeyLayer::Option,
        "\u{F8C}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D03,
        KeyLayer::OptionShift,
        "\u{F8F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D04,
        KeyLayer::Base,
        "\u{F44}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D04,
        KeyLayer::Shift,
        "\u{F94}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D04,
        KeyLayer::Option,
        "\u{F83}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D04,
        KeyLayer::OptionShift,
        "\u{F82}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D05,
        KeyLayer::Base,
        "\u{F72}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D05,
        KeyLayer::Shift,
        "\u{F80}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D05,
        KeyLayer::Option,
        "\u{F1A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D05,
        KeyLayer::OptionShift,
        "\u{F8B}\u{F99}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D06,
        KeyLayer::Base,
        "\u{F74}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D06,
        KeyLayer::Shift,
        "\u{F84}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D06,
        KeyLayer::Option,
        "\u{F1B}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D07,
        KeyLayer::Base,
        "\u{F7A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D07,
        KeyLayer::Shift,
        "\u{F7B}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D07,
        KeyLayer::Option,
        "\u{F1C}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D08,
        KeyLayer::Base,
        "\u{F7C}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D08,
        KeyLayer::Shift,
        "\u{F7D}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D08,
        KeyLayer::Option,
        "\u{F1D}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D08,
        KeyLayer::OptionShift,
        "\u{F17}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D09,
        KeyLayer::Base,
        "\u{F45}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D09,
        KeyLayer::Shift,
        "\u{F95}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D09,
        KeyLayer::Option,
        "\u{F1E}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D09,
        KeyLayer::OptionShift,
        "\u{F18}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D10,
        KeyLayer::Base,
        "\u{F46}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D10,
        KeyLayer::Shift,
        "\u{F96}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D10,
        KeyLayer::Option,
        "\u{F1F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D10,
        KeyLayer::OptionShift,
        "\u{F19}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D11,
        KeyLayer::Base,
        "\u{F47}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D11,
        KeyLayer::Shift,
        "\u{F97}",
    ),
    (Layout::Dzongkha, HardwareKey::D11, KeyLayer::Option, "("),
    (
        Layout::Dzongkha,
        HardwareKey::D11,
        KeyLayer::OptionShift,
        "\u{F3F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D12,
        KeyLayer::Base,
        "\u{F49}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::D12,
        KeyLayer::Shift,
        "\u{F99}",
    ),
    (Layout::Dzongkha, HardwareKey::D12, KeyLayer::Option, ")"),
    (
        Layout::Dzongkha,
        HardwareKey::D12,
        KeyLayer::OptionShift,
        "\u{F3E}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C01,
        KeyLayer::Base,
        "\u{F4F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C01,
        KeyLayer::Shift,
        "\u{F9F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C01,
        KeyLayer::Option,
        "\u{F4A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C01,
        KeyLayer::OptionShift,
        "\u{F9A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C02,
        KeyLayer::Base,
        "\u{F50}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C02,
        KeyLayer::Shift,
        "\u{FA0}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C02,
        KeyLayer::Option,
        "\u{F4B}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C02,
        KeyLayer::OptionShift,
        "\u{F9B}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C03,
        KeyLayer::Base,
        "\u{F51}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C03,
        KeyLayer::Shift,
        "\u{FA1}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C03,
        KeyLayer::Option,
        "\u{F4C}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C03,
        KeyLayer::OptionShift,
        "\u{F9C}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C04,
        KeyLayer::Base,
        "\u{F53}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C04,
        KeyLayer::Shift,
        "\u{FA3}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C04,
        KeyLayer::Option,
        "\u{F4E}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C04,
        KeyLayer::OptionShift,
        "\u{F9E}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C05,
        KeyLayer::Base,
        "\u{F54}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C05,
        KeyLayer::Shift,
        "\u{FA4}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C06,
        KeyLayer::Base,
        "\u{F55}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C06,
        KeyLayer::Shift,
        "\u{FA5}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C07,
        KeyLayer::Base,
        "\u{F56}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C07,
        KeyLayer::Shift,
        "\u{FA6}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C07,
        KeyLayer::Option,
        "\u{F37}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C07,
        KeyLayer::OptionShift,
        "\u{F35}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C08,
        KeyLayer::Base,
        "\u{F58}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C08,
        KeyLayer::Shift,
        "\u{FA8}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C08,
        KeyLayer::Option,
        "\u{F7E}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C08,
        KeyLayer::OptionShift,
        "\u{F87}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C09,
        KeyLayer::Base,
        "\u{F59}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C09,
        KeyLayer::Shift,
        "\u{FA9}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C09,
        KeyLayer::Option,
        "\u{F39}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C09,
        KeyLayer::OptionShift,
        "\u{F86}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C10,
        KeyLayer::Base,
        "\u{F5A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C10,
        KeyLayer::Shift,
        "\u{FAA}",
    ),
    (Layout::Dzongkha, HardwareKey::C10, KeyLayer::Option, ";"),
    (
        Layout::Dzongkha,
        HardwareKey::C10,
        KeyLayer::OptionShift,
        ":",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C11,
        KeyLayer::Base,
        "\u{F5B}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::C11,
        KeyLayer::Shift,
        "\u{FAB}",
    ),
    (Layout::Dzongkha, HardwareKey::C11, KeyLayer::Option, "'"),
    (
        Layout::Dzongkha,
        HardwareKey::C11,
        KeyLayer::OptionShift,
        "\u{22}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B00,
        KeyLayer::Base,
        "\u{F0D}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B00,
        KeyLayer::Shift,
        "\u{F11}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B00,
        KeyLayer::Option,
        "\u{F10}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B00,
        KeyLayer::OptionShift,
        "\u{F0F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B01,
        KeyLayer::Base,
        "\u{F5E}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B01,
        KeyLayer::Shift,
        "\u{FAE}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B01,
        KeyLayer::Option,
        "\u{F13}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B01,
        KeyLayer::OptionShift,
        "\u{F36}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B02,
        KeyLayer::Base,
        "\u{F5F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B02,
        KeyLayer::Shift,
        "\u{FAF}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B02,
        KeyLayer::Option,
        "\u{FBE}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B02,
        KeyLayer::OptionShift,
        "\u{FBF}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B03,
        KeyLayer::Base,
        "\u{F60}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B03,
        KeyLayer::Shift,
        "\u{F71}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B03,
        KeyLayer::Option,
        "\u{F03}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B03,
        KeyLayer::OptionShift,
        "\u{FB0}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B04,
        KeyLayer::Base,
        "\u{F61}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B04,
        KeyLayer::Shift,
        "\u{FB1}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B04,
        KeyLayer::Option,
        "\u{F0F}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B04,
        KeyLayer::OptionShift,
        "\u{FBB}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B05,
        KeyLayer::Base,
        "\u{F62}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B05,
        KeyLayer::Shift,
        "\u{FB2}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B05,
        KeyLayer::Option,
        "\u{F6A}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B05,
        KeyLayer::OptionShift,
        "\u{FBC}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B06,
        KeyLayer::Base,
        "\u{F63}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B06,
        KeyLayer::Shift,
        "\u{FB3}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B06,
        KeyLayer::Option,
        "\u{F12}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B07,
        KeyLayer::Base,
        "\u{F64}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B07,
        KeyLayer::Shift,
        "\u{FB4}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B07,
        KeyLayer::Option,
        "\u{F65}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B07,
        KeyLayer::OptionShift,
        "\u{FB5}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B08,
        KeyLayer::Base,
        "\u{F66}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B08,
        KeyLayer::Shift,
        "\u{FB6}",
    ),
    (Layout::Dzongkha, HardwareKey::B08, KeyLayer::Option, ","),
    (
        Layout::Dzongkha,
        HardwareKey::B08,
        KeyLayer::OptionShift,
        "\u{FD9}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B09,
        KeyLayer::Base,
        "\u{F67}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B09,
        KeyLayer::Shift,
        "\u{FB7}",
    ),
    (Layout::Dzongkha, HardwareKey::B09, KeyLayer::Option, "."),
    (
        Layout::Dzongkha,
        HardwareKey::B09,
        KeyLayer::OptionShift,
        "\u{FDA}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B10,
        KeyLayer::Base,
        "\u{F68}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::B10,
        KeyLayer::Shift,
        "\u{FB8}",
    ),
    (Layout::Dzongkha, HardwareKey::B10, KeyLayer::Option, "/"),
    (
        Layout::Dzongkha,
        HardwareKey::B10,
        KeyLayer::OptionShift,
        "?",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::A03,
        KeyLayer::Base,
        "\u{F0B}",
    ),
    (Layout::Dzongkha, HardwareKey::A03, KeyLayer::Shift, " "),
    (
        Layout::Dzongkha,
        HardwareKey::A03,
        KeyLayer::Option,
        "\u{F0C}",
    ),
    (
        Layout::Dzongkha,
        HardwareKey::A03,
        KeyLayer::OptionShift,
        "\u{A0}",
    ),
    (Layout::Prc, HardwareKey::E00, KeyLayer::Base, "\u{F68}"),
    (Layout::Prc, HardwareKey::E00, KeyLayer::Shift, "\u{F01}"),
    (Layout::Prc, HardwareKey::E00, KeyLayer::Option, "\u{FB8}"),
    (
        Layout::Prc,
        HardwareKey::E00,
        KeyLayer::OptionShift,
        "\u{F00}",
    ),
    (Layout::Prc, HardwareKey::E01, KeyLayer::Base, "\u{F21}"),
    (Layout::Prc, HardwareKey::E01, KeyLayer::Shift, "\u{F2A}"),
    (Layout::Prc, HardwareKey::E01, KeyLayer::Option, "\u{F04}"),
    (
        Layout::Prc,
        HardwareKey::E01,
        KeyLayer::OptionShift,
        "\u{F76}",
    ),
    (Layout::Prc, HardwareKey::E02, KeyLayer::Base, "\u{F22}"),
    (Layout::Prc, HardwareKey::E02, KeyLayer::Shift, "\u{F2B}"),
    (Layout::Prc, HardwareKey::E02, KeyLayer::Option, "\u{F05}"),
    (
        Layout::Prc,
        HardwareKey::E02,
        KeyLayer::OptionShift,
        "\u{FB2}\u{F71}\u{F80}",
    ),
    (Layout::Prc, HardwareKey::E03, KeyLayer::Base, "\u{F23}"),
    (Layout::Prc, HardwareKey::E03, KeyLayer::Shift, "\u{F2C}"),
    (Layout::Prc, HardwareKey::E03, KeyLayer::Option, "\u{F7E}"),
    (
        Layout::Prc,
        HardwareKey::E03,
        KeyLayer::OptionShift,
        "\u{F78}",
    ),
    (Layout::Prc, HardwareKey::E04, KeyLayer::Base, "\u{F24}"),
    (Layout::Prc, HardwareKey::E04, KeyLayer::Shift, "\u{F2D}"),
    (Layout::Prc, HardwareKey::E04, KeyLayer::Option, "\u{F83}"),
    (
        Layout::Prc,
        HardwareKey::E04,
        KeyLayer::OptionShift,
        "\u{FB3}\u{F71}\u{F80}",
    ),
    (Layout::Prc, HardwareKey::E05, KeyLayer::Base, "\u{F25}"),
    (Layout::Prc, HardwareKey::E05, KeyLayer::Shift, "\u{F2E}"),
    (Layout::Prc, HardwareKey::E05, KeyLayer::Option, "\u{F37}"),
    (
        Layout::Prc,
        HardwareKey::E05,
        KeyLayer::OptionShift,
        "\u{F71}\u{F80}",
    ),
    (Layout::Prc, HardwareKey::E06, KeyLayer::Base, "\u{F26}"),
    (Layout::Prc, HardwareKey::E06, KeyLayer::Shift, "\u{F2F}"),
    (Layout::Prc, HardwareKey::E06, KeyLayer::Option, "\u{F35}"),
    (
        Layout::Prc,
        HardwareKey::E06,
        KeyLayer::OptionShift,
        "\u{F09}",
    ),
    (Layout::Prc, HardwareKey::E07, KeyLayer::Base, "\u{F27}"),
    (Layout::Prc, HardwareKey::E07, KeyLayer::Shift, "\u{F30}"),
    (Layout::Prc, HardwareKey::E07, KeyLayer::Option, "\u{F7F}"),
    (
        Layout::Prc,
        HardwareKey::E07,
        KeyLayer::OptionShift,
        "\u{F0A}",
    ),
    (Layout::Prc, HardwareKey::E08, KeyLayer::Base, "\u{F28}"),
    (Layout::Prc, HardwareKey::E08, KeyLayer::Shift, "\u{F31}"),
    (Layout::Prc, HardwareKey::E08, KeyLayer::Option, "\u{F14}"),
    (
        Layout::Prc,
        HardwareKey::E08,
        KeyLayer::OptionShift,
        "\u{F0F}",
    ),
    (Layout::Prc, HardwareKey::E09, KeyLayer::Base, "\u{F29}"),
    (Layout::Prc, HardwareKey::E09, KeyLayer::Shift, "\u{F32}"),
    (Layout::Prc, HardwareKey::E09, KeyLayer::Option, "\u{F11}"),
    (
        Layout::Prc,
        HardwareKey::E09,
        KeyLayer::OptionShift,
        "\u{F10}",
    ),
    (Layout::Prc, HardwareKey::E10, KeyLayer::Base, "\u{F20}"),
    (Layout::Prc, HardwareKey::E10, KeyLayer::Shift, "\u{F33}"),
    (Layout::Prc, HardwareKey::E10, KeyLayer::Option, "\u{F08}"),
    (
        Layout::Prc,
        HardwareKey::E10,
        KeyLayer::OptionShift,
        "\u{F12}",
    ),
    (Layout::Prc, HardwareKey::E11, KeyLayer::Base, "\u{F67}"),
    (Layout::Prc, HardwareKey::E11, KeyLayer::Shift, "\u{F3C}"),
    (Layout::Prc, HardwareKey::E11, KeyLayer::Option, "\u{FB7}"),
    (
        Layout::Prc,
        HardwareKey::E11,
        KeyLayer::OptionShift,
        "\u{F0C}",
    ),
    (Layout::Prc, HardwareKey::E12, KeyLayer::Base, "\u{F5D}"),
    (Layout::Prc, HardwareKey::E12, KeyLayer::Shift, "\u{F3D}"),
    (Layout::Prc, HardwareKey::E12, KeyLayer::Option, "\u{FBA}"),
    (
        Layout::Prc,
        HardwareKey::E12,
        KeyLayer::OptionShift,
        "\u{F13}",
    ),
    (Layout::Prc, HardwareKey::D01, KeyLayer::Base, "\u{F45}"),
    (Layout::Prc, HardwareKey::D01, KeyLayer::Shift, "\u{F15}"),
    (Layout::Prc, HardwareKey::D01, KeyLayer::Option, "\u{F95}"),
    (
        Layout::Prc,
        HardwareKey::D01,
        KeyLayer::OptionShift,
        "\u{F89}",
    ),
    (Layout::Prc, HardwareKey::D02, KeyLayer::Base, "\u{F46}"),
    (Layout::Prc, HardwareKey::D02, KeyLayer::Shift, "\u{F16}"),
    (Layout::Prc, HardwareKey::D02, KeyLayer::Option, "\u{F96}"),
    (
        Layout::Prc,
        HardwareKey::D02,
        KeyLayer::OptionShift,
        "\u{F88}",
    ),
    (Layout::Prc, HardwareKey::D03, KeyLayer::Base, "\u{F7A}"),
    (Layout::Prc, HardwareKey::D03, KeyLayer::Shift, "\u{F17}"),
    (Layout::Prc, HardwareKey::D03, KeyLayer::Option, "\u{F7B}"),
    (
        Layout::Prc,
        HardwareKey::D03,
        KeyLayer::OptionShift,
        "\u{FBE}",
    ),
    (Layout::Prc, HardwareKey::D04, KeyLayer::Base, "\u{F62}"),
    (Layout::Prc, HardwareKey::D04, KeyLayer::Shift, "\u{FBC}"),
    (Layout::Prc, HardwareKey::D04, KeyLayer::Option, "\u{FB2}"),
    (
        Layout::Prc,
        HardwareKey::D04,
        KeyLayer::OptionShift,
        "\u{F6A}",
    ),
    (Layout::Prc, HardwareKey::D05, KeyLayer::Base, "\u{F4F}"),
    (Layout::Prc, HardwareKey::D05, KeyLayer::Shift, "\u{F4A}"),
    (Layout::Prc, HardwareKey::D05, KeyLayer::Option, "\u{F9F}"),
    (
        Layout::Prc,
        HardwareKey::D05,
        KeyLayer::OptionShift,
        "\u{F9A}",
    ),
    (Layout::Prc, HardwareKey::D06, KeyLayer::Base, "\u{F61}"),
    (Layout::Prc, HardwareKey::D06, KeyLayer::Shift, "\u{FBB}"),
    (Layout::Prc, HardwareKey::D06, KeyLayer::Option, "\u{FB1}"),
    (
        Layout::Prc,
        HardwareKey::D06,
        KeyLayer::OptionShift,
        "\u{FBF}",
    ),
    (Layout::Prc, HardwareKey::D07, KeyLayer::Base, "\u{F74}"),
    (Layout::Prc, HardwareKey::D07, KeyLayer::Shift, "\u{F18}"),
    (Layout::Prc, HardwareKey::D07, KeyLayer::Option, "\u{FAD}"),
    (
        Layout::Prc,
        HardwareKey::D07,
        KeyLayer::OptionShift,
        "\u{F71}\u{F74}",
    ),
    (Layout::Prc, HardwareKey::D08, KeyLayer::Base, "\u{F72}"),
    (Layout::Prc, HardwareKey::D08, KeyLayer::Shift, "\u{F19}"),
    (Layout::Prc, HardwareKey::D08, KeyLayer::Option, "\u{F80}"),
    (
        Layout::Prc,
        HardwareKey::D08,
        KeyLayer::OptionShift,
        "\u{F71}\u{F72}",
    ),
    (Layout::Prc, HardwareKey::D09, KeyLayer::Base, "\u{F7C}"),
    (Layout::Prc, HardwareKey::D09, KeyLayer::Shift, "\u{F1A}"),
    (Layout::Prc, HardwareKey::D09, KeyLayer::Option, "\u{F7D}"),
    (
        Layout::Prc,
        HardwareKey::D09,
        KeyLayer::OptionShift,
        "\u{FC0}",
    ),
    (Layout::Prc, HardwareKey::D10, KeyLayer::Base, "\u{F55}"),
    (Layout::Prc, HardwareKey::D10, KeyLayer::Shift, "\u{F1B}"),
    (Layout::Prc, HardwareKey::D10, KeyLayer::Option, "\u{FA5}"),
    (
        Layout::Prc,
        HardwareKey::D10,
        KeyLayer::OptionShift,
        "\u{FC1}",
    ),
    (Layout::Prc, HardwareKey::D11, KeyLayer::Base, "\u{F59}"),
    (Layout::Prc, HardwareKey::D11, KeyLayer::Shift, "\u{F1C}"),
    (Layout::Prc, HardwareKey::D11, KeyLayer::Option, "\u{FA9}"),
    (
        Layout::Prc,
        HardwareKey::D11,
        KeyLayer::OptionShift,
        "\u{FC2}",
    ),
    (Layout::Prc, HardwareKey::D12, KeyLayer::Base, "\u{F5A}"),
    (Layout::Prc, HardwareKey::D12, KeyLayer::Shift, "\u{F1D}"),
    (Layout::Prc, HardwareKey::D12, KeyLayer::Option, "\u{FAA}"),
    (
        Layout::Prc,
        HardwareKey::D12,
        KeyLayer::OptionShift,
        "\u{FC3}",
    ),
    (Layout::Prc, HardwareKey::D13, KeyLayer::Base, "\u{F5B}"),
    (Layout::Prc, HardwareKey::D13, KeyLayer::Shift, "\u{F1E}"),
    (Layout::Prc, HardwareKey::D13, KeyLayer::Option, "\u{FAB}"),
    (
        Layout::Prc,
        HardwareKey::D13,
        KeyLayer::OptionShift,
        "\u{F5C}",
    ),
    (Layout::Prc, HardwareKey::C01, KeyLayer::Base, "\u{F60}"),
    (Layout::Prc, HardwareKey::C01, KeyLayer::Shift, "\u{F71}"),
    (Layout::Prc, HardwareKey::C01, KeyLayer::Option, "\u{FB0}"),
    (
        Layout::Prc,
        HardwareKey::C01,
        KeyLayer::OptionShift,
        "\u{FC4}",
    ),
    (Layout::Prc, HardwareKey::C02, KeyLayer::Base, "\u{F66}"),
    (Layout::Prc, HardwareKey::C02, KeyLayer::Shift, "\u{F1F}"),
    (Layout::Prc, HardwareKey::C02, KeyLayer::Option, "\u{FB6}"),
    (
        Layout::Prc,
        HardwareKey::C02,
        KeyLayer::OptionShift,
        "\u{FC5}",
    ),
    (Layout::Prc, HardwareKey::C03, KeyLayer::Base, "\u{F51}"),
    (Layout::Prc, HardwareKey::C03, KeyLayer::Shift, "\u{F4C}"),
    (Layout::Prc, HardwareKey::C03, KeyLayer::Option, "\u{FA1}"),
    (
        Layout::Prc,
        HardwareKey::C03,
        KeyLayer::OptionShift,
        "\u{F9C}",
    ),
    (Layout::Prc, HardwareKey::C04, KeyLayer::Base, "\u{F56}"),
    (Layout::Prc, HardwareKey::C04, KeyLayer::Shift, "\u{F3E}"),
    (Layout::Prc, HardwareKey::C04, KeyLayer::Option, "\u{FA6}"),
    (
        Layout::Prc,
        HardwareKey::C04,
        KeyLayer::OptionShift,
        "\u{F57}",
    ),
    (Layout::Prc, HardwareKey::C05, KeyLayer::Base, "\u{F44}"),
    (Layout::Prc, HardwareKey::C05, KeyLayer::Shift, "\u{F3F}"),
    (Layout::Prc, HardwareKey::C05, KeyLayer::Option, "\u{F94}"),
    (
        Layout::Prc,
        HardwareKey::C05,
        KeyLayer::OptionShift,
        "\u{FC6}",
    ),
    (Layout::Prc, HardwareKey::C06, KeyLayer::Base, "\u{F58}"),
    (Layout::Prc, HardwareKey::C06, KeyLayer::Shift, "\u{FCF}"),
    (Layout::Prc, HardwareKey::C06, KeyLayer::Option, "\u{FA8}"),
    (
        Layout::Prc,
        HardwareKey::C06,
        KeyLayer::OptionShift,
        "\u{FC7}",
    ),
    (Layout::Prc, HardwareKey::C07, KeyLayer::Base, "\u{F0B}"),
    (Layout::Prc, HardwareKey::C07, KeyLayer::Shift, "\u{F02}"),
    (Layout::Prc, HardwareKey::C07, KeyLayer::Option, "\u{F84}"),
    (
        Layout::Prc,
        HardwareKey::C07,
        KeyLayer::OptionShift,
        "\u{FC8}",
    ),
    (Layout::Prc, HardwareKey::C08, KeyLayer::Base, "\u{F42}"),
    (Layout::Prc, HardwareKey::C08, KeyLayer::Shift, "\u{F03}"),
    (Layout::Prc, HardwareKey::C08, KeyLayer::Option, "\u{F92}"),
    (
        Layout::Prc,
        HardwareKey::C08,
        KeyLayer::OptionShift,
        "\u{F43}",
    ),
    (Layout::Prc, HardwareKey::C09, KeyLayer::Base, "\u{F63}"),
    (Layout::Prc, HardwareKey::C09, KeyLayer::Shift, "\u{F06}"),
    (Layout::Prc, HardwareKey::C09, KeyLayer::Option, "\u{FB3}"),
    (
        Layout::Prc,
        HardwareKey::C09,
        KeyLayer::OptionShift,
        "\u{FC9}",
    ),
    (Layout::Prc, HardwareKey::C10, KeyLayer::Base, "\u{F5E}"),
    (Layout::Prc, HardwareKey::C10, KeyLayer::Shift, "\u{F07}"),
    (Layout::Prc, HardwareKey::C10, KeyLayer::Option, "\u{FAE}"),
    (
        Layout::Prc,
        HardwareKey::C10,
        KeyLayer::OptionShift,
        "\u{FCA}",
    ),
    (Layout::Prc, HardwareKey::C11, KeyLayer::Base, "\u{F0D}"),
    (Layout::Prc, HardwareKey::C11, KeyLayer::Shift, "\u{F38}"),
    (Layout::Prc, HardwareKey::C11, KeyLayer::Option, "\u{F0E}"),
    (
        Layout::Prc,
        HardwareKey::C11,
        KeyLayer::OptionShift,
        "\u{FCB}",
    ),
    (Layout::Prc, HardwareKey::B01, KeyLayer::Base, "\u{F5F}"),
    (Layout::Prc, HardwareKey::B01, KeyLayer::Shift, "\u{F34}"),
    (Layout::Prc, HardwareKey::B01, KeyLayer::Option, "\u{FAF}"),
    (
        Layout::Prc,
        HardwareKey::B01,
        KeyLayer::OptionShift,
        "\u{FCC}",
    ),
    (Layout::Prc, HardwareKey::B02, KeyLayer::Base, "\u{F64}"),
    (Layout::Prc, HardwareKey::B02, KeyLayer::Shift, "\u{F65}"),
    (Layout::Prc, HardwareKey::B02, KeyLayer::Option, "\u{FB4}"),
    (
        Layout::Prc,
        HardwareKey::B02,
        KeyLayer::OptionShift,
        "\u{FB5}",
    ),
    (Layout::Prc, HardwareKey::B03, KeyLayer::Base, "\u{F40}"),
    (Layout::Prc, HardwareKey::B03, KeyLayer::Shift, "\u{F69}"),
    (Layout::Prc, HardwareKey::B03, KeyLayer::Option, "\u{F90}"),
    (
        Layout::Prc,
        HardwareKey::B03,
        KeyLayer::OptionShift,
        "\u{FB9}",
    ),
    (Layout::Prc, HardwareKey::B04, KeyLayer::Base, "\u{F41}"),
    (Layout::Prc, HardwareKey::B04, KeyLayer::Shift, "\u{F87}"),
    (Layout::Prc, HardwareKey::B04, KeyLayer::Option, "\u{F91}"),
    (
        Layout::Prc,
        HardwareKey::B04,
        KeyLayer::OptionShift,
        "\u{F36}",
    ),
    (Layout::Prc, HardwareKey::B05, KeyLayer::Base, "\u{F54}"),
    (Layout::Prc, HardwareKey::B05, KeyLayer::Shift, "\u{F86}"),
    (Layout::Prc, HardwareKey::B05, KeyLayer::Option, "\u{FA4}"),
    (
        Layout::Prc,
        HardwareKey::B05,
        KeyLayer::OptionShift,
        "\u{F82}",
    ),
    (Layout::Prc, HardwareKey::B06, KeyLayer::Base, "\u{F53}"),
    (Layout::Prc, HardwareKey::B06, KeyLayer::Shift, "\u{F4E}"),
    (Layout::Prc, HardwareKey::B06, KeyLayer::Option, "\u{FA3}"),
    (
        Layout::Prc,
        HardwareKey::B06,
        KeyLayer::OptionShift,
        "\u{F9E}",
    ),
    (Layout::Prc, HardwareKey::B07, KeyLayer::Option, "\u{F85}"),
    (
        Layout::Prc,
        HardwareKey::B07,
        KeyLayer::OptionShift,
        "\u{F52}",
    ),
    (Layout::Prc, HardwareKey::B08, KeyLayer::Base, "\u{F50}"),
    (Layout::Prc, HardwareKey::B08, KeyLayer::Shift, "\u{F4B}"),
    (Layout::Prc, HardwareKey::B08, KeyLayer::Option, "\u{FA0}"),
    (
        Layout::Prc,
        HardwareKey::B08,
        KeyLayer::OptionShift,
        "\u{F9B}",
    ),
    (Layout::Prc, HardwareKey::B09, KeyLayer::Base, "\u{F47}"),
    (Layout::Prc, HardwareKey::B09, KeyLayer::Shift, "\u{F3A}"),
    (Layout::Prc, HardwareKey::B09, KeyLayer::Option, "\u{F97}"),
    (
        Layout::Prc,
        HardwareKey::B09,
        KeyLayer::OptionShift,
        "\u{F8B}",
    ),
    (Layout::Prc, HardwareKey::B10, KeyLayer::Base, "\u{F49}"),
    (Layout::Prc, HardwareKey::B10, KeyLayer::Shift, "\u{F3B}"),
    (Layout::Prc, HardwareKey::B10, KeyLayer::Option, "\u{F99}"),
    (
        Layout::Prc,
        HardwareKey::B10,
        KeyLayer::OptionShift,
        "\u{F8A}",
    ),
];

/// Character for this scheme, key and layer, or `None` when that key is blank.
pub fn direct_lookup(
    scheme: InputScheme,
    key: HardwareKey,
    layer: KeyLayer,
) -> Option<&'static str> {
    let layer = layer_for(scheme, layer);
    if scheme == InputScheme::TibetanPrcAscii {
        if let Some(digit) = prc_ascii_digit(key, layer) {
            return Some(digit);
        }
    }
    let layout = layout_of(scheme)?;
    MAP.iter()
        .find(|row| row.0 == layout && row.1 == key && row.2 == layer)
        .map(|row| row.3)
}

fn from_pairs(code: i32, pairs: &[(i32, HardwareKey)]) -> Option<HardwareKey> {
    pairs.iter().find(|p| p.0 == code).map(|p| p.1)
}

/// macOS virtual keyCode (ANSI positions) to a hardware key.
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
    fn qwerty_and_otani_share_base_q() {
        assert_eq!(
            direct_lookup(InputScheme::TibetanOtani, HardwareKey::D01, KeyLayer::Base),
            Some("\u{0F68}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanQwerty, HardwareKey::D01, KeyLayer::Base),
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
            ),
            Some("\u{0F01}")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanQwerty,
                HardwareKey::C01,
                KeyLayer::OptionShift
            ),
            Some("\u{0F03}")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanOtani,
                HardwareKey::D01,
                KeyLayer::OptionShift
            ),
            None
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanOtani,
                HardwareKey::C01,
                KeyLayer::OptionShift
            ),
            None
        );
    }

    #[test]
    fn caps_is_latin() {
        assert_eq!(
            direct_lookup(InputScheme::TibetanOtani, HardwareKey::D01, KeyLayer::Caps),
            Some("q")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanQwerty,
                HardwareKey::D01,
                KeyLayer::CapsShift
            ),
            Some("Q")
        );
    }

    #[test]
    fn dzongkha_shift_is_subjoined_and_space_is_tsheg() {
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::D01, KeyLayer::Base),
            Some("\u{0F40}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::D01, KeyLayer::Shift),
            Some("\u{0F90}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::A03, KeyLayer::Base),
            Some("\u{0F0B}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::D01, KeyLayer::Caps),
            Some("\u{0F40}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::E00, KeyLayer::Base),
            Some("\u{00A7}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::E00, KeyLayer::Shift),
            Some("\u{00B1}")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::Dzongkha,
                HardwareKey::E00,
                KeyLayer::OptionShift
            ),
            Some("\u{00A7}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::E04, KeyLayer::Shift),
            None
        );
        assert_eq!(
            direct_lookup(
                InputScheme::Dzongkha,
                HardwareKey::E09,
                KeyLayer::OptionShift
            ),
            Some("[")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::Dzongkha,
                HardwareKey::D05,
                KeyLayer::OptionShift
            ),
            Some("\u{0F8B}\u{0F99}")
        );
        assert_eq!(
            direct_lookup(InputScheme::Dzongkha, HardwareKey::C05, KeyLayer::Option),
            None
        );
    }

    #[test]
    fn prc_q_is_ca_and_m_is_the_prefix_key() {
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::D01, KeyLayer::Base),
            Some("\u{0F45}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::D01, KeyLayer::Option),
            Some("\u{0F95}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::B07, KeyLayer::Base),
            None
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::B07, KeyLayer::Option),
            Some("\u{0F85}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::D01, KeyLayer::Caps),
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
            ),
            Some("1")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanPrcAscii,
                HardwareKey::E10,
                KeyLayer::Base
            ),
            Some("0")
        );
        assert_eq!(
            direct_lookup(
                InputScheme::TibetanPrcAscii,
                HardwareKey::E01,
                KeyLayer::Shift
            ),
            Some("\u{0F21}")
        );
        assert_eq!(
            direct_lookup(InputScheme::TibetanPrc, HardwareKey::E01, KeyLayer::Base),
            Some("\u{0F21}")
        );
    }
}
