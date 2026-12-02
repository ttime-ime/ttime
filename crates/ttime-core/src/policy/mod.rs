//! IME policy shared by every platform shell: key handling, accents, Sanskrit
//! suggestions, mode lock, shift-tap timing, stacker and symbols state, and
//! dictionary term rules. Drawing and OS event wiring stay in each shell.

mod accent;
mod composer;
#[cfg(test)]
mod composer_tests;
mod dictionary;
mod dictionary_entry;
mod key;
mod layout;
mod mode_lock;
mod sanskrit;
mod settings;
mod shift_tap;
mod stacker;
mod symbols_model;
#[cfg(feature = "user-lexicon")]
mod user_lexicon;

pub use accent::AccentPalette;
pub use composer::Composer;
pub use dictionary::{
    candidates as dictionary_candidates, check_body as dictionary_check_body,
    check_url as dictionary_check_url, entry_url as dictionary_entry_url,
    key_for as dictionary_key, lookup_json as dictionary_lookup_json, pick as dictionary_pick,
    term as dictionary_term, url_for as dictionary_url, user_agent as dictionary_user_agent,
    Candidate as DictionaryCandidate, API as DICTIONARY_API, SITE as DICTIONARY_SITE,
};
pub use dictionary_entry::{
    arrange as dictionary_arrange, prefs as dictionary_prefs, set_prefs as dictionary_set_prefs,
    Prefs as DictionaryPrefs,
    read as dictionary_entry, read_json as dictionary_entry_json, Kind as DictionaryKind,
    Section as DictionarySection, Segment as DictionarySegment,
    SHOWN_AT_FIRST as DICTIONARY_SHOWN_AT_FIRST,
};
pub use key::{KeyInput, Outcome};
pub use layout::{
    direct_lookup, from_at_scan, from_mac_keycode, from_x_keycode, HardwareKey, InputScheme,
    KeyLayer, LayoutTable, LayoutTableError,
};
pub use mode_lock::ModeLock;
pub use sanskrit::{SanskritLexicon, SanskritSuggester};
pub use settings::{
    canonical as setting_canonical, find as find_setting, index as setting_index,
    value_at as setting_value_at, Setting, SettingKind, SETTINGS, VERSION as SETTINGS_VERSION,
};
pub use shift_tap::{ShiftSide, ShiftTap, ShiftTapEvent, ShiftTapKind};
pub use stacker::{BuiltStack, StackLetter, StackResult, StackerModel};
pub use symbols_model::{SymbolEntry, SymbolsModel};
#[cfg(feature = "user-lexicon")]
pub use user_lexicon::{UserEntry, UserLexicon, UserNote};
