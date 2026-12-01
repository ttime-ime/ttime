//! Directed whole-string conversion (Auto / EWTS→Unicode / Unicode→EWTS).
//!
//! Matches the macOS T-Time Tools rule: Auto picks Tibetan→Wylie when the
//! text contains any character in the Tibetan block (U+0F00–U+0FFF), otherwise
//! Wylie→Tibetan.

use super::{convert, unicode_to_ewts, Options};

/// Which way to run a whole-string conversion.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum ConvertDirection {
    /// Tibetan script → Wylie when any Tibetan block character is present;
    /// otherwise Wylie/EWTS → Tibetan.
    Auto = 0,
    /// EWTS / Wylie → Tibetan Unicode.
    ToTibetan = 1,
    /// Tibetan Unicode → EWTS / Wylie.
    ToWylie = 2,
}

impl ConvertDirection {
    pub fn from_i32(v: i32) -> Option<Self> {
        match v {
            0 => Some(Self::Auto),
            1 => Some(Self::ToTibetan),
            2 => Some(Self::ToWylie),
            _ => None,
        }
    }

    /// Never returns [`Self::Auto`].
    pub fn resolve(self, text: &str) -> Self {
        match self {
            Self::ToTibetan | Self::ToWylie => self,
            Self::Auto => {
                if contains_tibetan_script(text) {
                    Self::ToWylie
                } else {
                    Self::ToTibetan
                }
            }
        }
    }
}

/// True if `text` contains any character in the Tibetan Unicode block.
pub fn contains_tibetan_script(text: &str) -> bool {
    text.chars().any(|c| matches!(c as u32, 0x0F00..=0x0FFF))
}

/// Result of a directed conversion. `used` is never [`ConvertDirection::Auto`].
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DirectedConversion {
    pub text: String,
    pub used: ConvertDirection,
}

/// Convert `input` in the given direction. `options` apply only to
/// EWTS→Unicode (`ToTibetan`).
pub fn convert_directed(
    input: &str,
    direction: ConvertDirection,
    options: Options,
) -> DirectedConversion {
    let used = direction.resolve(input);
    let text = match used {
        ConvertDirection::ToTibetan => convert(input, options).text,
        ConvertDirection::ToWylie => unicode_to_ewts(input).text,
        ConvertDirection::Auto => unreachable!("resolve never returns Auto"),
    };
    DirectedConversion { text, used }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn auto_picks_to_tibetan_for_pure_ewts() {
        let r = convert_directed("bkra", ConvertDirection::Auto, Options::default());
        assert_eq!(r.used, ConvertDirection::ToTibetan);
        assert_eq!(r.text, "བཀྲ");
    }

    #[test]
    fn auto_picks_to_wylie_when_any_tibetan_present() {
        let r = convert_directed("བ", ConvertDirection::Auto, Options::default());
        assert_eq!(r.used, ConvertDirection::ToWylie);
        assert!(contains_tibetan_script("hello བ"));
        let mixed = convert_directed("hello བ", ConvertDirection::Auto, Options::default());
        assert_eq!(mixed.used, ConvertDirection::ToWylie);
    }

    #[test]
    fn empty_auto_goes_to_tibetan() {
        let r = convert_directed("", ConvertDirection::Auto, Options::default());
        assert_eq!(r.used, ConvertDirection::ToTibetan);
        assert_eq!(r.text, "");
    }

    #[test]
    fn explicit_direction_ignores_script() {
        let r = convert_directed("བ", ConvertDirection::ToTibetan, Options::default());
        assert_eq!(r.used, ConvertDirection::ToTibetan);
        let r = convert_directed("bkra", ConvertDirection::ToWylie, Options::default());
        assert_eq!(r.used, ConvertDirection::ToWylie);
    }
}
