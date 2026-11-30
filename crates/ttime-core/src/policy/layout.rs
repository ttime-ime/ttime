//! Positional Tibetan layouts (Apple Tibetan – QWERTY and Tibetan – Otani).
//!
//! The character tables are transcribed from Unicode CLDR 43
//! `keyboards/osx/bo-t-k0-osx.xml` (TibetanOtaniUS) and
//! `bo-t-k0-osx-qwerty.xml` (Tibetan-QWERTY), which record the macOS layouts.
//! CLDR is Unicode License. These are not Apple's keyboard files.
//!
//! Keys are named by ISO position (E00 is the key left of 1 on a US keyboard),
//! so the same physical key works on AZERTY or Dvorak. Caps Lock is the Latin
//! layer both Apple layouts use.

/// Which Tibetan typing system the composer is using.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum InputScheme {
    Ewts = 0,
    TibetanQwerty = 1,
    TibetanOtani = 2,
}

impl InputScheme {
    pub fn from_i32(v: i32) -> Self {
        match v {
            1 => Self::TibetanQwerty,
            2 => Self::TibetanOtani,
            _ => Self::Ewts,
        }
    }

    pub fn is_direct(self) -> bool {
        !matches!(self, Self::Ewts)
    }

    pub fn parse(name: &str) -> Option<Self> {
        match name {
            "ewts" => Some(Self::Ewts),
            "qwerty" | "tibetan-qwerty" => Some(Self::TibetanQwerty),
            "otani" | "tibetan-otani" => Some(Self::TibetanOtani),
            _ => None,
        }
    }

    pub fn name(self) -> &'static str {
        match self {
            Self::Ewts => "ewts",
            Self::TibetanQwerty => "qwerty",
            Self::TibetanOtani => "otani",
        }
    }
}

/// A typing key by where it sits, not by the letter printed on it.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum HardwareKey {
    E00 = 0, E01, E02, E03, E04, E05, E06, E07, E08, E09, E10, E11, E12,
    D01, D02, D03, D04, D05, D06, D07, D08, D09, D10, D11, D12, D13,
    C01, C02, C03, C04, C05, C06, C07, C08, C09, C10, C11,
    B01, B02, B03, B04, B05, B06, B07, B08, B09, B10,
    A03,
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

#[derive(Clone, Copy)]
enum Layout { Otani, Qwerty }

fn layout_of(scheme: InputScheme) -> Option<Layout> {
    match scheme {
        InputScheme::TibetanOtani => Some(Layout::Otani),
        InputScheme::TibetanQwerty => Some(Layout::Qwerty),
        InputScheme::Ewts => None,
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
    (Layout::Otani, HardwareKey::E01, KeyLayer::OptionShift, "\u{F2A}"),
    (Layout::Otani, HardwareKey::E02, KeyLayer::OptionShift, "\u{F2B}"),
    (Layout::Otani, HardwareKey::E03, KeyLayer::OptionShift, "\u{F2C}"),
    (Layout::Otani, HardwareKey::E04, KeyLayer::OptionShift, "\u{F2D}"),
    (Layout::Otani, HardwareKey::E05, KeyLayer::OptionShift, "\u{F2E}"),
    (Layout::Otani, HardwareKey::E06, KeyLayer::OptionShift, "\u{F2F}"),
    (Layout::Otani, HardwareKey::E07, KeyLayer::OptionShift, "\u{F30}"),
    (Layout::Otani, HardwareKey::E08, KeyLayer::OptionShift, "\u{F31}"),
    (Layout::Otani, HardwareKey::E09, KeyLayer::OptionShift, "\u{F32}"),
    (Layout::Otani, HardwareKey::E10, KeyLayer::OptionShift, "\u{F33}"),
    (Layout::Otani, HardwareKey::E12, KeyLayer::OptionShift, "\u{F08}"),
    (Layout::Otani, HardwareKey::D05, KeyLayer::OptionShift, "\u{F4B}"),
    (Layout::Otani, HardwareKey::D11, KeyLayer::OptionShift, "\u{F3F}"),
    (Layout::Otani, HardwareKey::D12, KeyLayer::OptionShift, "\u{F3E}"),
    (Layout::Otani, HardwareKey::C02, KeyLayer::OptionShift, "\u{F65}"),
    (Layout::Otani, HardwareKey::C08, KeyLayer::OptionShift, "\u{F69}"),
    (Layout::Otani, HardwareKey::B07, KeyLayer::OptionShift, "\u{F83}"),
    (Layout::Otani, HardwareKey::B10, KeyLayer::OptionShift, "\u{F10}"),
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
    (Layout::Qwerty, HardwareKey::E08, KeyLayer::Option, "\u{F14}"),
    (Layout::Qwerty, HardwareKey::E11, KeyLayer::Option, "\u{F35}"),
    (Layout::Qwerty, HardwareKey::D01, KeyLayer::Option, "\u{F85}"),
    (Layout::Qwerty, HardwareKey::D03, KeyLayer::Option, "\u{F7B}"),
    (Layout::Qwerty, HardwareKey::D05, KeyLayer::Option, "\u{F4A}"),
    (Layout::Qwerty, HardwareKey::D08, KeyLayer::Option, "\u{F80}"),
    (Layout::Qwerty, HardwareKey::D09, KeyLayer::Option, "\u{F7D}"),
    (Layout::Qwerty, HardwareKey::D11, KeyLayer::Option, "\u{F3A}"),
    (Layout::Qwerty, HardwareKey::D12, KeyLayer::Option, "\u{F3B}"),
    (Layout::Qwerty, HardwareKey::D13, KeyLayer::Option, "\u{F39}"),
    (Layout::Qwerty, HardwareKey::C01, KeyLayer::Option, "\u{F02}"),
    (Layout::Qwerty, HardwareKey::C03, KeyLayer::Option, "\u{F4C}"),
    (Layout::Qwerty, HardwareKey::C06, KeyLayer::Option, "\u{F7F}"),
    (Layout::Qwerty, HardwareKey::C11, KeyLayer::Option, "\u{A0}"),
    (Layout::Qwerty, HardwareKey::B06, KeyLayer::Option, "\u{F4E}"),
    (Layout::Qwerty, HardwareKey::B07, KeyLayer::Option, "\u{F7E}"),
    (Layout::Qwerty, HardwareKey::B10, KeyLayer::Option, "\u{F0E}"),
    (Layout::Qwerty, HardwareKey::A03, KeyLayer::Option, "\u{F0C}"),
    (Layout::Qwerty, HardwareKey::E01, KeyLayer::OptionShift, "\u{F2A}"),
    (Layout::Qwerty, HardwareKey::E02, KeyLayer::OptionShift, "\u{F2B}"),
    (Layout::Qwerty, HardwareKey::E03, KeyLayer::OptionShift, "\u{F2C}"),
    (Layout::Qwerty, HardwareKey::E04, KeyLayer::OptionShift, "\u{F2D}"),
    (Layout::Qwerty, HardwareKey::E05, KeyLayer::OptionShift, "\u{F2E}"),
    (Layout::Qwerty, HardwareKey::E06, KeyLayer::OptionShift, "\u{F2F}"),
    (Layout::Qwerty, HardwareKey::E07, KeyLayer::OptionShift, "\u{F30}"),
    (Layout::Qwerty, HardwareKey::E08, KeyLayer::OptionShift, "\u{F31}"),
    (Layout::Qwerty, HardwareKey::E09, KeyLayer::OptionShift, "\u{F32}"),
    (Layout::Qwerty, HardwareKey::E10, KeyLayer::OptionShift, "\u{F33}"),
    (Layout::Qwerty, HardwareKey::E12, KeyLayer::OptionShift, "\u{F08}"),
    (Layout::Qwerty, HardwareKey::D01, KeyLayer::OptionShift, "\u{F01}"),
    (Layout::Qwerty, HardwareKey::D05, KeyLayer::OptionShift, "\u{F4B}"),
    (Layout::Qwerty, HardwareKey::D11, KeyLayer::OptionShift, "\u{F3F}"),
    (Layout::Qwerty, HardwareKey::D12, KeyLayer::OptionShift, "\u{F3E}"),
    (Layout::Qwerty, HardwareKey::C01, KeyLayer::OptionShift, "\u{F03}"),
    (Layout::Qwerty, HardwareKey::C02, KeyLayer::OptionShift, "\u{F65}"),
    (Layout::Qwerty, HardwareKey::C08, KeyLayer::OptionShift, "\u{F69}"),
    (Layout::Qwerty, HardwareKey::B07, KeyLayer::OptionShift, "\u{F83}"),
    (Layout::Qwerty, HardwareKey::B10, KeyLayer::OptionShift, "\u{F10}"),
];


/// Character for this scheme, key and layer, or `None` when that key is blank.
pub fn direct_lookup(scheme: InputScheme, key: HardwareKey, layer: KeyLayer) -> Option<&'static str> {
    let layout = layout_of(scheme)?;
    MAP.iter().find(|row| match (row.0, layout) {
        (Layout::Otani, Layout::Otani) | (Layout::Qwerty, Layout::Qwerty) => row.1 == key && row.2 == layer,
        _ => false,
    }).map(|row| row.3)
}

fn from_pairs(code: i32, pairs: &[(i32, HardwareKey)]) -> Option<HardwareKey> {
    pairs.iter().find(|p| p.0 == code).map(|p| p.1)
}

/// macOS virtual keyCode (ANSI positions) to a hardware key.
pub fn from_mac_keycode(code: i32) -> Option<HardwareKey> {
    use HardwareKey::*;
    from_pairs(code, &[
        (50, E00), (18, E01), (19, E02), (20, E03), (21, E04), (23, E05), (22, E06),
        (26, E07), (28, E08), (25, E09), (29, E10), (27, E11), (24, E12),
        (12, D01), (13, D02), (14, D03), (15, D04), (17, D05), (16, D06), (32, D07),
        (34, D08), (31, D09), (35, D10), (33, D11), (30, D12), (42, D13),
        (0, C01), (1, C02), (2, C03), (3, C04), (5, C05), (4, C06), (38, C07),
        (40, C08), (37, C09), (41, C10), (39, C11),
        (6, B01), (7, B02), (8, B03), (9, B04), (11, B05), (45, B06), (46, B07),
        (43, B08), (47, B09), (44, B10),
        (49, A03),
    ])
}

/// X keycode (Linux evdev code + 8, what IBus and Fcitx5 report) to a hardware key.
pub fn from_x_keycode(code: i32) -> Option<HardwareKey> {
    use HardwareKey::*;
    from_pairs(code, &[
        (49, E00), (10, E01), (11, E02), (12, E03), (13, E04), (14, E05), (15, E06),
        (16, E07), (17, E08), (18, E09), (19, E10), (20, E11), (21, E12),
        (24, D01), (25, D02), (26, D03), (27, D04), (28, D05), (29, D06), (30, D07),
        (31, D08), (32, D09), (33, D10), (34, D11), (35, D12), (51, D13),
        (38, C01), (39, C02), (40, C03), (41, C04), (42, C05), (43, C06), (44, C07),
        (45, C08), (46, C09), (47, C10), (48, C11),
        (52, B01), (53, B02), (54, B03), (55, B04), (56, B05), (57, B06), (58, B07),
        (59, B08), (60, B09), (61, B10),
        (65, A03),
    ])
}

/// AT set-1 scan code (Windows lParam bits 16–23, without the extended bit).
pub fn from_at_scan(code: i32) -> Option<HardwareKey> {
    use HardwareKey::*;
    from_pairs(code, &[
        (0x29, E00), (0x02, E01), (0x03, E02), (0x04, E03), (0x05, E04), (0x06, E05),
        (0x07, E06), (0x08, E07), (0x09, E08), (0x0A, E09), (0x0B, E10), (0x0C, E11), (0x0D, E12),
        (0x10, D01), (0x11, D02), (0x12, D03), (0x13, D04), (0x14, D05), (0x15, D06), (0x16, D07),
        (0x17, D08), (0x18, D09), (0x19, D10), (0x1A, D11), (0x1B, D12), (0x2B, D13),
        (0x1E, C01), (0x1F, C02), (0x20, C03), (0x21, C04), (0x22, C05), (0x23, C06), (0x24, C07),
        (0x25, C08), (0x26, C09), (0x27, C10), (0x28, C11),
        (0x2C, B01), (0x2D, B02), (0x2E, B03), (0x2F, B04), (0x30, B05), (0x31, B06), (0x32, B07),
        (0x33, B08), (0x34, B09), (0x35, B10),
        (0x39, A03),
    ])
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn qwerty_and_otani_share_base_q() {
        assert_eq!(direct_lookup(InputScheme::TibetanOtani, HardwareKey::D01, KeyLayer::Base), Some("\u{0F68}"));
        assert_eq!(direct_lookup(InputScheme::TibetanQwerty, HardwareKey::D01, KeyLayer::Base), Some("\u{0F68}"));
    }

    #[test]
    fn qwerty_option_shift_has_head_marks_otani_does_not() {
        assert_eq!(direct_lookup(InputScheme::TibetanQwerty, HardwareKey::D01, KeyLayer::OptionShift), Some("\u{0F01}"));
        assert_eq!(direct_lookup(InputScheme::TibetanQwerty, HardwareKey::C01, KeyLayer::OptionShift), Some("\u{0F03}"));
        assert_eq!(direct_lookup(InputScheme::TibetanOtani, HardwareKey::D01, KeyLayer::OptionShift), None);
        assert_eq!(direct_lookup(InputScheme::TibetanOtani, HardwareKey::C01, KeyLayer::OptionShift), None);
    }

    #[test]
    fn caps_is_latin() {
        assert_eq!(direct_lookup(InputScheme::TibetanOtani, HardwareKey::D01, KeyLayer::Caps), Some("q"));
        assert_eq!(direct_lookup(InputScheme::TibetanQwerty, HardwareKey::D01, KeyLayer::CapsShift), Some("Q"));
    }
}
