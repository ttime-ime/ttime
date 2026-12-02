//! C ABI over `ttime-core` for native input-method shells. All behaviour
//! lives in the core; this crate only converts between C and Rust types.
//! See `include/ttime.h` for the contract.

use std::ffi::{c_char, c_int, CStr, CString};
use std::slice;
use std::sync::{Arc, Mutex, OnceLock};
use ttime_core::policy::{
    dictionary_entry_json, dictionary_entry_url, dictionary_lookup_json, dictionary_pick,
    dictionary_term, dictionary_url, setting_canonical, setting_index, setting_value_at,
    AccentPalette, Composer, HardwareKey, InputScheme, KeyInput, KeyLayer, ModeLock, Outcome,
    SanskritLexicon, SettingKind, ShiftSide, ShiftTap, ShiftTapKind, StackerModel, SymbolsModel,
    UserLexicon, DICTIONARY_SITE, SETTINGS, SETTINGS_VERSION,
};
use ttime_core::{
    contains_tibetan_script, convert, convert_directed, unicode_to_ewts, ConvertDirection, Options,
    Session,
};

fn lexicon_slot() -> &'static Mutex<Option<UserLexicon>> {
    static SLOT: OnceLock<Mutex<Option<UserLexicon>>> = OnceLock::new();
    SLOT.get_or_init(|| Mutex::new(None))
}

/// Opaque to C.
#[allow(non_camel_case_types)]
pub struct ttime_session(Session);

fn to_c(s: String) -> *mut c_char {
    // Interior NULs cannot occur in engine output; strip any to stay total.
    CString::new(s.replace('\0', ""))
        .map(CString::into_raw)
        .unwrap_or(std::ptr::null_mut())
}

/// Must match `TTIME_ABI_VERSION` in `include/ttime.h`.
pub const TTIME_ABI_VERSION: u32 = 1;

#[no_mangle]
pub extern "C" fn ttime_version() -> *mut c_char {
    to_c(ttime_core::VERSION.to_string())
}

#[no_mangle]
pub extern "C" fn ttime_abi_version() -> u32 {
    TTIME_ABI_VERSION
}

// --- Interface text -------------------------------------------------------------

/// The text for `key` in the current language: the language's catalogue, else English,
/// else the key itself. Release with `ttime_string_free`.
///
/// # Safety
/// `key` must be null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_i18n_get(key: *const c_char) -> *mut c_char {
    to_c(ttime_core::i18n::tr(&cstr(key)))
}

/// Chooses the language for `ttime_i18n_get` (`en`, or the tag of a shipped catalogue).
/// Returns false and keeps the current language when there is none for the tag.
///
/// # Safety
/// `tag` must be null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_i18n_set_language(tag: *const c_char) -> bool {
    ttime_core::i18n::set_language(&cstr(tag))
}

/// The current interface language. Release with `ttime_string_free`.
#[no_mangle]
pub extern "C" fn ttime_i18n_language() -> *mut c_char {
    to_c(ttime_core::i18n::language())
}

/// A JavaScript statement `window.TTIME_STRINGS={...};` holding the texts of every key that starts
/// with `prefix` in the current language, for a web page the host shows (the shared dictionary
/// page); run it before the page's own script. Release with `ttime_string_free`.
///
/// # Safety
/// `prefix` must be null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_i18n_page_script(prefix: *const c_char) -> *mut c_char {
    to_c(ttime_core::i18n::page_script(&cstr(prefix)))
}

/// The name of a listed language written in that language ("Français" for "fr"), or null when the
/// tag is not listed. The pointer stays valid for the life of the process; do not free it.
///
/// # Safety
/// `tag` must be null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_i18n_language_name(tag: *const c_char) -> *const c_char {
    ttime_core::i18n::language_name(&cstr(tag))
        .map(static_c)
        .unwrap_or(std::ptr::null())
}

fn static_c(s: &str) -> *const c_char {
    // The settings table is a handful of fixed words. Keep one C string for each
    // so a caller can hold the pointer, and so asking twice does not allocate again.
    static CACHE: OnceLock<Mutex<std::collections::HashMap<String, CString>>> = OnceLock::new();
    let cache = CACHE.get_or_init(|| Mutex::new(std::collections::HashMap::new()));
    let mut cache = cache.lock().unwrap_or_else(|e| e.into_inner());
    if let Some(c) = cache.get(s) {
        return c.as_ptr();
    }
    let c = CString::new(s).unwrap_or_else(|_| CString::new("").unwrap());
    let p = c.as_ptr();
    cache.insert(s.to_string(), c);
    p
}

#[no_mangle]
pub extern "C" fn ttime_settings_version() -> c_int {
    SETTINGS_VERSION
}

#[no_mangle]
pub extern "C" fn ttime_settings_count() -> c_int {
    SETTINGS.len() as c_int
}

#[no_mangle]
pub extern "C" fn ttime_settings_name(index: c_int) -> *const c_char {
    if index < 0 {
        return std::ptr::null();
    }
    SETTINGS
        .get(index as usize)
        .map(|s| static_c(s.name))
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub extern "C" fn ttime_settings_kind(index: c_int) -> c_int {
    if index < 0 {
        return -1;
    }
    match SETTINGS.get(index as usize).map(|s| s.kind) {
        Some(SettingKind::Bool) => 0,
        Some(SettingKind::Choice) => 1,
        None => -1,
    }
}

/// # Safety
/// `name` must be null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_settings_default(name: *const c_char) -> *const c_char {
    if name.is_null() {
        return std::ptr::null();
    }
    let name = CStr::from_ptr(name).to_string_lossy();
    ttime_core::policy::find_setting(&name)
        .map(|s| static_c(s.default))
        .unwrap_or(std::ptr::null())
}

/// # Safety
/// `name` and `value` must be null or NUL-terminated strings. When `cap` is at
/// least 2, `buf` must point at `cap` writable bytes.
#[no_mangle]
pub unsafe extern "C" fn ttime_settings_canonical(
    name: *const c_char,
    value: *const c_char,
    buf: *mut c_char,
    cap: c_int,
) -> c_int {
    if name.is_null() || value.is_null() || buf.is_null() || cap < 2 {
        return 0;
    }
    let name = CStr::from_ptr(name).to_string_lossy();
    let value = CStr::from_ptr(value).to_string_lossy();
    let Some(canon) = setting_canonical(&name, &value) else {
        return 0;
    };
    let bytes = canon.as_bytes();
    if bytes.len() + 1 > cap as usize {
        return 0;
    }
    std::ptr::copy_nonoverlapping(bytes.as_ptr(), buf as *mut u8, bytes.len());
    *buf.add(bytes.len()) = 0;
    1
}

/// # Safety
/// `name` and `canonical` must be null or NUL-terminated strings.
#[no_mangle]
pub unsafe extern "C" fn ttime_settings_index(
    name: *const c_char,
    canonical: *const c_char,
) -> c_int {
    if name.is_null() || canonical.is_null() {
        return -1;
    }
    let name = CStr::from_ptr(name).to_string_lossy();
    let canonical = CStr::from_ptr(canonical).to_string_lossy();
    setting_index(&name, &canonical).unwrap_or(-1)
}

/// # Safety
/// `name` must be null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_settings_value(name: *const c_char, index: c_int) -> *const c_char {
    if name.is_null() || index < 0 {
        return std::ptr::null();
    }
    let name = CStr::from_ptr(name).to_string_lossy();
    setting_value_at(&name, index)
        .map(static_c)
        .unwrap_or(std::ptr::null())
}

#[no_mangle]
pub extern "C" fn ttime_session_new(precomposed: bool) -> *mut ttime_session {
    Box::into_raw(Box::new(ttime_session(Session::new(precomposed))))
}

/// # Safety
/// `s` must be null or a pointer from `ttime_session_new`, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_free(s: *mut ttime_session) {
    if !s.is_null() {
        drop(Box::from_raw(s));
    }
}

/// # Safety
/// `s` must be null or a live session; `utf8` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_insert(s: *mut ttime_session, utf8: *const c_char) {
    if s.is_null() || utf8.is_null() {
        return;
    }
    // Invalid UTF-8 is replaced rather than rejected.
    let text = CStr::from_ptr(utf8).to_string_lossy();
    (*s).0.insert_text(&text);
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_backspace(s: *mut ttime_session) -> bool {
    !s.is_null() && (*s).0.backspace()
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_cancel(s: *mut ttime_session) {
    if !s.is_null() {
        (*s).0.cancel();
    }
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_provisional(s: *const ttime_session) -> *mut c_char {
    to_c(if s.is_null() {
        String::new()
    } else {
        (*s).0.provisional()
    })
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_raw(s: *const ttime_session) -> *mut c_char {
    to_c(if s.is_null() {
        String::new()
    } else {
        (*s).0.raw().to_string()
    })
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_has_provisional(s: *const ttime_session) -> bool {
    !s.is_null() && !(*s).0.raw().is_empty()
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_take_committed(s: *mut ttime_session) -> *mut c_char {
    to_c(if s.is_null() {
        String::new()
    } else {
        (*s).0.take_committed()
    })
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_finish(s: *mut ttime_session) -> *mut c_char {
    if s.is_null() {
        return to_c(String::new());
    }
    (*s).0.finish();
    to_c((*s).0.take_committed())
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_set_latin(s: *mut ttime_session, on: bool) {
    if !s.is_null() {
        (*s).0.set_latin(on);
    }
}

/// # Safety
/// `s` must be null or a live session.
#[no_mangle]
pub unsafe extern "C" fn ttime_session_is_latin(s: *const ttime_session) -> bool {
    !s.is_null() && (*s).0.latin()
}

/// # Safety
/// Each argument must be null (treated as empty) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_build_stack_json(
    layers: *const c_char,
    vowel: *const c_char,
    marks: *const c_char,
    precomposed: bool,
) -> *mut c_char {
    let text = |p: *const c_char| {
        if p.is_null() {
            String::new()
        } else {
            CStr::from_ptr(p).to_string_lossy().into_owned()
        }
    };
    to_c(ttime_core::build_stack_json(
        &text(layers),
        &text(vowel),
        &text(marks),
        ttime_core::Options {
            precomposed,
            diplomatic: false,
        },
    ))
}

/// # Safety
/// `query` must be null (all entries) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_json(query: *const c_char) -> *mut c_char {
    let q = if query.is_null() {
        String::new()
    } else {
        CStr::from_ptr(query).to_string_lossy().into_owned()
    };
    to_c(ttime_core::symbols::search_json(&q))
}

#[no_mangle]
pub extern "C" fn ttime_symbol_categories_json() -> *mut c_char {
    to_c(ttime_core::symbols::categories_json())
}

#[no_mangle]
pub extern "C" fn ttime_stack_alphabet_json() -> *mut c_char {
    to_c(ttime_core::stack_alphabet_json())
}

/// # Safety
/// `utf8` must be null (treated as empty) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_convert(utf8: *const c_char, precomposed: bool) -> *mut c_char {
    let input = if utf8.is_null() {
        String::new()
    } else {
        CStr::from_ptr(utf8).to_string_lossy().into_owned()
    };
    to_c(
        convert(
            &input,
            Options {
                precomposed,
                diplomatic: false,
            },
        )
        .text,
    )
}

/// # Safety
/// `utf8` must be null (treated as empty) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_unicode_to_ewts(utf8: *const c_char) -> *mut c_char {
    let input = if utf8.is_null() {
        String::new()
    } else {
        CStr::from_ptr(utf8).to_string_lossy().into_owned()
    };
    to_c(unicode_to_ewts(&input).text)
}

/// # Safety
/// `utf8` must be null (treated as empty) or a NUL-terminated string.
/// `used_out` may be null.
#[no_mangle]
pub unsafe extern "C" fn ttime_convert_directed(
    utf8: *const c_char,
    precomposed: bool,
    direction: c_int,
    used_out: *mut c_int,
) -> *mut c_char {
    let input = if utf8.is_null() {
        String::new()
    } else {
        CStr::from_ptr(utf8).to_string_lossy().into_owned()
    };
    let dir = ConvertDirection::from_i32(direction).unwrap_or(ConvertDirection::Auto);
    let result = convert_directed(
        &input,
        dir,
        Options {
            precomposed,
            diplomatic: false,
        },
    );
    if !used_out.is_null() {
        *used_out = result.used as c_int;
    }
    to_c(result.text)
}

/// # Safety
/// `utf8` must be null (treated as empty) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_contains_tibetan_script(utf8: *const c_char) -> bool {
    if utf8.is_null() {
        return false;
    }
    let input = CStr::from_ptr(utf8).to_string_lossy();
    contains_tibetan_script(&input)
}

// --- IME policy shared by every shell ---------------------------------------

/// Reads a C string, or "" for null. Invalid UTF-8 is replaced rather than rejected.
///
/// # Safety
/// `p` must be null or a NUL-terminated string.
unsafe fn cstr(p: *const c_char) -> String {
    if p.is_null() {
        String::new()
    } else {
        CStr::from_ptr(p).to_string_lossy().into_owned()
    }
}

/// Like [`cstr`], but keeps null distinct from "".
///
/// # Safety
/// `p` must be null or a NUL-terminated string.
unsafe fn cstr_opt(p: *const c_char) -> Option<String> {
    (!p.is_null()).then(|| cstr(p))
}

fn tri(v: Option<bool>) -> c_int {
    match v {
        None => -1,
        Some(false) => 0,
        Some(true) => 1,
    }
}

fn side_from(side: c_int) -> ShiftSide {
    if side == 0 {
        ShiftSide::Left
    } else {
        ShiftSide::Right
    }
}

/// # Safety
/// `text` must be null or a NUL-terminated string.
unsafe fn key_from(kind: c_int, text: *const c_char) -> KeyInput {
    match kind {
        0 => KeyInput::Text(cstr(text)),
        1 => KeyInput::Backspace,
        2 => KeyInput::Escape,
        3 => KeyInput::Enter,
        4 => KeyInput::Tab,
        5 => KeyInput::Up,
        6 => KeyInput::Down,
        7 => KeyInput::Left,
        8 => KeyInput::Right,
        _ => KeyInput::Other,
    }
}

/// What the host should do after a key, as plain C data (no JSON on the typing path).
/// The strings are owned by the caller; release them with `ttime_outcome_free`.
#[repr(C)]
pub struct ttime_outcome {
    pub insert: *mut c_char,
    pub marked: *mut c_char,
    pub replacing: *mut c_char,
    pub handled: bool,
}

impl From<Outcome> for ttime_outcome {
    fn from(o: Outcome) -> Self {
        Self {
            insert: to_c(o.insert),
            marked: to_c(o.marked),
            replacing: to_c(o.replacing),
            handled: o.handled,
        }
    }
}

/// # Safety
/// `o` must be null or point to an outcome returned by this library whose strings
/// have not been freed. The strings are freed and set to null, so a second call is harmless.
#[no_mangle]
pub unsafe extern "C" fn ttime_outcome_free(o: *mut ttime_outcome) {
    if o.is_null() {
        return;
    }
    for p in [&mut (*o).insert, &mut (*o).marked, &mut (*o).replacing] {
        ttime_string_free(*p);
        *p = std::ptr::null_mut();
    }
}

// --- Sanskrit word list -----------------------------------------------------

/// A parsed Sanskrit word list, shared by every composer that is given it.
#[allow(non_camel_case_types)]
pub struct ttime_lexicon(Arc<SanskritLexicon>);

/// # Safety
/// `bytes` must be null or point to `len` readable bytes.
#[no_mangle]
pub unsafe extern "C" fn ttime_lexicon_new(bytes: *const u8, len: usize) -> *mut ttime_lexicon {
    let data = if bytes.is_null() {
        &[][..]
    } else {
        slice::from_raw_parts(bytes, len)
    };
    Box::into_raw(Box::new(ttime_lexicon(Arc::new(
        SanskritLexicon::from_bytes(data),
    ))))
}

/// # Safety
/// `l` must be null or a pointer from `ttime_lexicon_new`, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_lexicon_free(l: *mut ttime_lexicon) {
    if !l.is_null() {
        drop(Box::from_raw(l));
    }
}

/// # Safety
/// `l` must be null or a live lexicon.
#[no_mangle]
pub unsafe extern "C" fn ttime_lexicon_len(l: *const ttime_lexicon) -> usize {
    if l.is_null() {
        0
    } else {
        (*l).0.len()
    }
}

/// # Safety
/// `letter` must be null (no variants) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_accent_has_variants(letter: *const c_char) -> bool {
    AccentPalette::has_variants(&cstr(letter))
}

// --- Composer ---------------------------------------------------------------

/// Opaque to C.
#[allow(non_camel_case_types)]
pub struct ttime_composer(Composer);

#[no_mangle]
pub extern "C" fn ttime_composer_new(precomposed: bool) -> *mut ttime_composer {
    Box::into_raw(Box::new(ttime_composer(Composer::new(precomposed))))
}

/// # Safety
/// `c` must be null or a live composer from `ttime_composer_new`.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_set_scheme(c: *mut ttime_composer, scheme: c_int) {
    if let Some(c) = c.as_mut() {
        c.0.set_scheme(InputScheme::from_i32(scheme));
    }
}

/// # Safety
/// `c` must be null or a live composer from `ttime_composer_new`.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_scheme(c: *const ttime_composer) -> c_int {
    c.as_ref().map(|c| c.0.scheme() as c_int).unwrap_or(0)
}

#[no_mangle]
pub extern "C" fn ttime_hardware_key_from_mac(key_code: c_int) -> c_int {
    ttime_core::from_mac_keycode(key_code)
        .map(|k| k as c_int)
        .unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn ttime_hardware_key_from_x(keycode: c_int) -> c_int {
    ttime_core::from_x_keycode(keycode)
        .map(|k| k as c_int)
        .unwrap_or(-1)
}

#[no_mangle]
pub extern "C" fn ttime_hardware_key_from_at_scan(scan: c_int) -> c_int {
    ttime_core::from_at_scan(scan)
        .map(|k| k as c_int)
        .unwrap_or(-1)
}

/// # Safety
/// `c` must be null or a live composer from `ttime_composer_new`.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_handle_physical(
    c: *mut ttime_composer,
    hardware_key: c_int,
    layer: c_int,
    is_repeat: bool,
) -> ttime_outcome {
    let Some(c) = c.as_mut() else {
        return Outcome::default().into();
    };
    let Some(key) = u8::try_from(hardware_key)
        .ok()
        .and_then(HardwareKey::from_u8)
    else {
        return Outcome {
            insert: c.0.commit_all(),
            handled: false,
            ..Outcome::default()
        }
        .into();
    };
    c.0.handle(
        KeyInput::Hardware {
            key,
            layer: KeyLayer::from_i32(layer),
        },
        is_repeat,
    )
    .into()
}

/// # Safety
/// `c` must be null or a pointer from `ttime_composer_new`, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_free(c: *mut ttime_composer) {
    if !c.is_null() {
        drop(Box::from_raw(c));
    }
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_set_precomposed(c: *mut ttime_composer, on: bool) {
    if !c.is_null() {
        (*c).0.set_precomposed(on);
    }
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_set_accents(c: *mut ttime_composer, on: bool) {
    if !c.is_null() {
        (*c).0.set_accents(on);
    }
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_accents(c: *const ttime_composer) -> bool {
    !c.is_null() && (*c).0.accents()
}

/// # Safety
/// `c` must be null or a live composer; `lex` null or a live lexicon. The composer
/// keeps its own reference, so `lex` may be freed afterwards.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_set_lexicon(
    c: *mut ttime_composer,
    lex: *const ttime_lexicon,
) {
    if c.is_null() {
        return;
    }
    let shared = if lex.is_null() {
        None
    } else {
        Some(Arc::clone(&(*lex).0))
    };
    (*c).0.set_lexicon(shared);
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_has_suggester(c: *const ttime_composer) -> bool {
    !c.is_null() && (*c).0.has_suggester()
}

/// # Safety
/// `c` must be null or a live composer; `text` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_handle(
    c: *mut ttime_composer,
    key_kind: c_int,
    text: *const c_char,
    is_repeat: bool,
) -> ttime_outcome {
    if c.is_null() {
        return Outcome::default().into();
    }
    (*c).0.handle(key_from(key_kind, text), is_repeat).into()
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_choose_suggestion(
    c: *mut ttime_composer,
    index: c_int,
) -> ttime_outcome {
    if c.is_null() || index < 0 {
        return Outcome::default().into();
    }
    (*c).0.choose_suggestion(index as usize).into()
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_choose_accent(
    c: *mut ttime_composer,
    index: c_int,
) -> ttime_outcome {
    if c.is_null() || index < 0 {
        return Outcome::default().into();
    }
    (*c).0.choose_accent(index as usize).into()
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_choose_highlighted_accent(
    c: *mut ttime_composer,
) -> ttime_outcome {
    if c.is_null() {
        return Outcome::default().into();
    }
    (*c).0.choose_highlighted_accent().into()
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_set_latin(
    c: *mut ttime_composer,
    on: bool,
) -> ttime_outcome {
    if c.is_null() {
        return Outcome::default().into();
    }
    (*c).0.set_latin(on).into()
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_is_latin(c: *const ttime_composer) -> bool {
    !c.is_null() && (*c).0.is_latin()
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_commit_all(c: *mut ttime_composer) -> *mut c_char {
    to_c(if c.is_null() {
        String::new()
    } else {
        (*c).0.commit_all()
    })
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_reset(c: *mut ttime_composer) {
    if !c.is_null() {
        (*c).0.reset();
    }
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_suggestion_json(c: *const ttime_composer) -> *mut c_char {
    if c.is_null() {
        return std::ptr::null_mut();
    }
    (*c).0.suggestion_json().map_or(std::ptr::null_mut(), to_c)
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_accent_json(c: *const ttime_composer) -> *mut c_char {
    if c.is_null() {
        return std::ptr::null_mut();
    }
    (*c).0.accent_json().map_or(std::ptr::null_mut(), to_c)
}

/// # Safety
/// `c` must be null or a live composer.
#[no_mangle]
pub unsafe extern "C" fn ttime_composer_suggestion_buffer(c: *const ttime_composer) -> *mut c_char {
    to_c(if c.is_null() {
        String::new()
    } else {
        (*c).0.suggestion_buffer().to_string()
    })
}

// --- Mode lock --------------------------------------------------------------

/// Opaque to C.
#[allow(non_camel_case_types)]
pub struct ttime_mode_lock(ModeLock);

#[no_mangle]
pub extern "C" fn ttime_mode_lock_new() -> *mut ttime_mode_lock {
    Box::into_raw(Box::new(ttime_mode_lock(ModeLock::default())))
}

/// # Safety
/// `m` must be null or a pointer from `ttime_mode_lock_new`, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_free(m: *mut ttime_mode_lock) {
    if !m.is_null() {
        drop(Box::from_raw(m));
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_set(m: *mut ttime_mode_lock, locked: c_int) {
    if !m.is_null() {
        (*m).0.locked_latin = match locked {
            -1 => None,
            0 => Some(false),
            _ => Some(true),
        };
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_get(m: *const ttime_mode_lock) -> c_int {
    if m.is_null() {
        -1
    } else {
        tri((*m).0.locked_latin)
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_set_last(m: *mut ttime_mode_lock, last: c_int) {
    if !m.is_null() {
        (*m).0.last_latin = match last {
            -1 => None,
            0 => Some(false),
            _ => Some(true),
        };
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_get_last(m: *const ttime_mode_lock) -> c_int {
    if m.is_null() {
        -1
    } else {
        tri((*m).0.last_latin)
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_set_start_latin(m: *mut ttime_mode_lock, latin: bool) {
    if !m.is_null() {
        (*m).0.start_latin = latin;
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_left_tap(
    m: *mut ttime_mode_lock,
    kind: c_int,
    is_latin: bool,
) -> c_int {
    if m.is_null() {
        return -1;
    }
    let k = if kind == 2 {
        ShiftTapKind::Double
    } else {
        ShiftTapKind::Single
    };
    tri((*m).0.left_tap(k, is_latin))
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_choose(m: *mut ttime_mode_lock, latin: bool) -> bool {
    if m.is_null() {
        latin
    } else {
        (*m).0.choose(latin)
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_toggle_lock(m: *mut ttime_mode_lock, is_latin: bool) {
    if !m.is_null() {
        (*m).0.toggle_lock(is_latin);
    }
}

/// # Safety
/// `m` must be null or a live mode lock.
#[no_mangle]
pub unsafe extern "C" fn ttime_mode_lock_mode_on_focus(m: *const ttime_mode_lock) -> bool {
    !m.is_null() && (*m).0.mode_on_focus()
}

// --- Shift tap --------------------------------------------------------------

/// Opaque to C.
#[allow(non_camel_case_types)]
pub struct ttime_shift_tap(ShiftTap);

#[no_mangle]
pub extern "C" fn ttime_shift_tap_new() -> *mut ttime_shift_tap {
    Box::into_raw(Box::new(ttime_shift_tap(ShiftTap::default())))
}

/// # Safety
/// `t` must be null or a pointer from `ttime_shift_tap_new`, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_shift_tap_free(t: *mut ttime_shift_tap) {
    if !t.is_null() {
        drop(Box::from_raw(t));
    }
}

/// # Safety
/// `t` must be null or a live shift tap.
#[no_mangle]
pub unsafe extern "C" fn ttime_shift_tap_key_down(t: *mut ttime_shift_tap) {
    if !t.is_null() {
        (*t).0.key_down();
    }
}

/// # Safety
/// `t` must be null or a live shift tap.
#[no_mangle]
pub unsafe extern "C" fn ttime_shift_tap_reset(t: *mut ttime_shift_tap) {
    if !t.is_null() {
        (*t).0.reset();
    }
}

/// # Safety
/// `t` must be null or a live shift tap.
#[no_mangle]
pub unsafe extern "C" fn ttime_shift_tap_press(
    t: *mut ttime_shift_tap,
    side: c_int,
    time: f64,
    chord: bool,
    other_held: bool,
) {
    if !t.is_null() {
        (*t).0.press(side_from(side), time, chord, other_held);
    }
}

/// # Safety
/// `t` must be null or a live shift tap.
#[no_mangle]
pub unsafe extern "C" fn ttime_shift_tap_release(
    t: *mut ttime_shift_tap,
    side: c_int,
    time: f64,
    chord: bool,
) -> c_int {
    if t.is_null() {
        return 0;
    }
    match (*t).0.release(side_from(side), time, chord) {
        None => 0,
        Some(e) if e.kind == ShiftTapKind::Single => 1,
        Some(_) => 2,
    }
}

/// # Safety
/// `t` must be null or a live shift tap.
#[no_mangle]
pub unsafe extern "C" fn ttime_shift_tap_held(t: *const ttime_shift_tap, side: c_int) -> bool {
    if t.is_null() {
        return false;
    }
    match side_from(side) {
        ShiftSide::Left => (*t).0.left_held(),
        ShiftSide::Right => (*t).0.right_held(),
    }
}

// --- Stacker ----------------------------------------------------------------

/// Opaque to C.
#[allow(non_camel_case_types)]
pub struct ttime_stacker(StackerModel);

#[no_mangle]
pub extern "C" fn ttime_stacker_new(precomposed: bool) -> *mut ttime_stacker {
    Box::into_raw(Box::new(ttime_stacker(StackerModel::new(precomposed))))
}

/// # Safety
/// `s` must be null or a pointer from `ttime_stacker_new`, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_free(s: *mut ttime_stacker) {
    if !s.is_null() {
        drop(Box::from_raw(s));
    }
}

/// # Safety
/// `s` must be null or a live stacker.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_set_precomposed(s: *mut ttime_stacker, on: bool) {
    if !s.is_null() {
        (*s).0.set_precomposed(on);
    }
}

/// # Safety
/// `s` must be null or a live stacker; `key` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_add_layer(
    s: *mut ttime_stacker,
    key: *const c_char,
) -> bool {
    !s.is_null() && (*s).0.add_layer(&cstr(key))
}

/// # Safety
/// `s` must be null or a live stacker.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_remove_layer(s: *mut ttime_stacker, index: c_int) {
    if !s.is_null() && index >= 0 {
        (*s).0.remove_layer(index as usize);
    }
}

/// # Safety
/// `s` must be null or a live stacker; `vowel` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_set_vowel(s: *mut ttime_stacker, vowel: *const c_char) {
    if !s.is_null() {
        (*s).0.set_vowel(&cstr(vowel));
    }
}

/// # Safety
/// `s` must be null or a live stacker; `mark` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_toggle_mark(s: *mut ttime_stacker, mark: *const c_char) {
    if !s.is_null() {
        (*s).0.toggle_mark(&cstr(mark));
    }
}

/// # Safety
/// `s` must be null or a live stacker; `letters` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_use_preset(s: *mut ttime_stacker, letters: *const c_char) {
    if s.is_null() {
        return;
    }
    let owned = cstr(letters);
    let keys: Vec<&str> = owned.split_whitespace().collect();
    (*s).0.use_preset(&keys);
}

/// # Safety
/// `s` must be null or a live stacker.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_clear(s: *mut ttime_stacker) {
    if !s.is_null() {
        (*s).0.clear();
    }
}

/// # Safety
/// `s` must be null or a live stacker; `hint` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_set_hint(s: *mut ttime_stacker, hint: *const c_char) {
    if !s.is_null() {
        (*s).0.set_hint(&cstr(hint));
    }
}

/// # Safety
/// `s` must be null or a live stacker; `text` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_type(s: *mut ttime_stacker, text: *const c_char) {
    if !s.is_null() {
        (*s).0.type_text(&cstr(text));
    }
}

/// # Safety
/// `s` must be null or a live stacker.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_confirm_typed(s: *mut ttime_stacker) -> bool {
    !s.is_null() && (*s).0.confirm_typed()
}

/// # Safety
/// `s` must be null or a live stacker.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_backspace(s: *mut ttime_stacker) -> bool {
    !s.is_null() && (*s).0.backspace()
}

/// # Safety
/// `s` must be null or a live stacker.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_consume(s: *mut ttime_stacker) -> *mut c_char {
    to_c(if s.is_null() {
        String::new()
    } else {
        (*s).0.consume().map(|b| b.text).unwrap_or_default()
    })
}

/// # Safety
/// `s` must be null or a live stacker; `key` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_matches(
    s: *const ttime_stacker,
    key: *const c_char,
) -> bool {
    !s.is_null() && (*s).0.matches(&cstr(key))
}

/// # Safety
/// `s` must be null or a live stacker.
#[no_mangle]
pub unsafe extern "C" fn ttime_stacker_state_json(s: *const ttime_stacker) -> *mut c_char {
    to_c(if s.is_null() {
        "{}".into()
    } else {
        (*s).0.state_json()
    })
}

// --- Symbols window -----------------------------------------------------------

/// Opaque to C.
#[allow(non_camel_case_types)]
pub struct ttime_symbols_model(SymbolsModel);

#[no_mangle]
pub extern "C" fn ttime_symbols_model_new() -> *mut ttime_symbols_model {
    Box::into_raw(Box::new(ttime_symbols_model(SymbolsModel::new())))
}

/// # Safety
/// `m` must be null or a pointer from `ttime_symbols_model_new`, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_free(m: *mut ttime_symbols_model) {
    if !m.is_null() {
        drop(Box::from_raw(m));
    }
}

/// # Safety
/// `m` must be null or a live symbols model; `text` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_type(
    m: *mut ttime_symbols_model,
    text: *const c_char,
) {
    if !m.is_null() {
        (*m).0.type_text(&cstr(text));
    }
}

/// # Safety
/// `m` must be null or a live symbols model.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_backspace(m: *mut ttime_symbols_model) -> bool {
    !m.is_null() && (*m).0.backspace()
}

/// # Safety
/// `m` must be null or a live symbols model.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_clear_query(m: *mut ttime_symbols_model) {
    if !m.is_null() {
        (*m).0.clear_query();
    }
}

/// # Safety
/// `m` must be null or a live symbols model; `category` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_set_category(
    m: *mut ttime_symbols_model,
    category: *const c_char,
) {
    if m.is_null() {
        return;
    }
    let c = cstr_opt(category).filter(|c| !c.is_empty());
    (*m).0.set_category(c.as_deref());
}

/// # Safety
/// `m` must be null or a live symbols model.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_next_category(m: *mut ttime_symbols_model) {
    if !m.is_null() {
        (*m).0.next_category();
    }
}

/// # Safety
/// `m` must be null or a live symbols model.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_move(m: *mut ttime_symbols_model, delta: c_int) {
    if !m.is_null() {
        (*m).0.move_by(delta as isize);
    }
}

/// # Safety
/// `m` must be null or a live symbols model.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_select(m: *mut ttime_symbols_model, index: c_int) {
    if !m.is_null() && index >= 0 {
        (*m).0.select(index as usize);
    }
}

/// # Safety
/// `m` must be null or a live symbols model; `hint` null or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_set_hint(
    m: *mut ttime_symbols_model,
    hint: *const c_char,
) {
    if !m.is_null() {
        (*m).0.set_hint(&cstr(hint));
    }
}

/// # Safety
/// `m` must be null or a live symbols model.
#[no_mangle]
pub unsafe extern "C" fn ttime_symbols_model_state_json(
    m: *const ttime_symbols_model,
) -> *mut c_char {
    to_c(if m.is_null() {
        "{}".into()
    } else {
        (*m).0.state_json()
    })
}

// --- Dictionary ---------------------------------------------------------------

/// # Safety
/// Each argument must be null (none) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_term(
    selection: *const c_char,
    before: *const c_char,
) -> *mut c_char {
    let sel = cstr_opt(selection);
    let before = cstr_opt(before);
    to_c(dictionary_term(sel.as_deref(), before.as_deref()))
}

/// # Safety
/// `term` must be null (treated as empty) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_url(term: *const c_char) -> *mut c_char {
    to_c(dictionary_url(&cstr(term)).unwrap_or_default())
}

#[no_mangle]
pub extern "C" fn ttime_dictionary_site() -> *mut c_char {
    to_c(DICTIONARY_SITE.to_string())
}

/// # Safety
/// Each argument must be null (none) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_lookup_json(
    selection: *const c_char,
    before: *const c_char,
    after: *const c_char,
) -> *mut c_char {
    let sel = cstr_opt(selection);
    let before = cstr_opt(before);
    let after = cstr_opt(after);
    to_c(dictionary_lookup_json(
        sel.as_deref(),
        before.as_deref(),
        after.as_deref(),
    ))
}

/// # Safety
/// `answer` must be null (no answer) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_pick(answer: *const c_char) -> c_int {
    cstr_opt(answer)
        .and_then(|a| dictionary_pick(&a))
        .and_then(|i| c_int::try_from(i).ok())
        .unwrap_or(-1)
}

/// # Safety
/// `api_json` must be null (treated as empty) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_entry_json(api_json: *const c_char) -> *mut c_char {
    to_c(dictionary_entry_json(&cstr(api_json)).unwrap_or_default())
}

/// # Safety
/// `key` must be null (treated as empty) or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_entry_url(key: *const c_char) -> *mut c_char {
    to_c(dictionary_entry_url(&cstr(key)).unwrap_or_default())
}

/// # Safety
/// `path` must be a NUL-terminated filesystem path. Returns 0 on success, -1 on error.
#[no_mangle]
pub unsafe extern "C" fn ttime_user_lexicon_open(path: *const c_char) -> c_int {
    if path.is_null() {
        return -1;
    }
    match UserLexicon::open(cstr(path)) {
        Ok(lex) => {
            *lexicon_slot().lock().unwrap_or_else(|e| e.into_inner()) = Some(lex);
            0
        }
        Err(_) => -1,
    }
}

#[no_mangle]
pub extern "C" fn ttime_user_lexicon_close() {
    *lexicon_slot().lock().unwrap_or_else(|e| e.into_inner()) = None;
}

/// # Safety
/// `json` null or NUL-terminated: `{"order":["Name",...],"off":["Name",...]}`, the
/// dictionaries to show and their order. Applies to every entry composed afterwards.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_prefs_set(json: *const c_char) {
    ttime_core::policy::dictionary_set_prefs(&cstr(json));
}

/// # Safety
/// Arguments null or NUL-terminated. `api_json` null/empty means no Steinert body.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_compose_json(
    api_json: *const c_char,
    key: *const c_char,
    term: *const c_char,
) -> *mut c_char {
    let api = cstr_opt(api_json);
    let key = cstr(key);
    let term = cstr(term);
    let guard = lexicon_slot().lock().unwrap_or_else(|e| e.into_inner());
    let json = match guard.as_ref() {
        Some(lex) => lex.compose_json(api.as_deref(), &key, &term),
        None => {
            // No DB open: still shape Steinert-only JSON via empty lexicon semantics.
            UserLexicon::open_in_memory()
                .map(|lex| lex.compose_json(api.as_deref(), &key, &term))
                .unwrap_or_else(|_| {
                    r#"{"shownAtFirst":8,"sections":[],"canAddUserEntry":true,"canAddNote":false,"available":[]}"#
                        .to_string()
                })
        }
    };
    to_c(json)
}

/// # Safety
/// Arguments null or NUL-terminated.
#[no_mangle]
pub unsafe extern "C" fn ttime_dictionary_has_content(
    api_json: *const c_char,
    key: *const c_char,
) -> c_int {
    let api = cstr_opt(api_json);
    let key = cstr(key);
    let guard = lexicon_slot().lock().unwrap_or_else(|e| e.into_inner());
    let yes = match guard.as_ref() {
        Some(lex) => lex.has_content(api.as_deref(), &key),
        None => api
            .as_deref()
            .and_then(ttime_core::policy::dictionary_entry)
            .map(|s| !s.is_empty())
            .unwrap_or(false),
    };
    if yes {
        1
    } else {
        0
    }
}

/// # Safety
/// Arguments null or NUL-terminated. Returns 0 on success, -1 on error.
#[no_mangle]
pub unsafe extern "C" fn ttime_user_entry_set(
    key: *const c_char,
    term: *const c_char,
    markdown: *const c_char,
) -> c_int {
    let guard = lexicon_slot().lock().unwrap_or_else(|e| e.into_inner());
    match guard.as_ref() {
        Some(lex) => match lex.set_entry(&cstr(key), &cstr(term), &cstr(markdown)) {
            Ok(()) => 0,
            Err(_) => -1,
        },
        None => -1,
    }
}

/// # Safety
/// `key` null or NUL-terminated. Returns 0 on success, -1 if closed.
#[no_mangle]
pub unsafe extern "C" fn ttime_user_entry_delete(key: *const c_char) -> c_int {
    let guard = lexicon_slot().lock().unwrap_or_else(|e| e.into_inner());
    match guard.as_ref() {
        Some(lex) => match lex.delete_entry(&cstr(key)) {
            Ok(()) => 0,
            Err(_) => -1,
        },
        None => -1,
    }
}

/// # Safety
/// Arguments null or NUL-terminated. Returns 0 on success, -1 on error.
#[no_mangle]
pub unsafe extern "C" fn ttime_user_note_set(
    key: *const c_char,
    dictionary_id: *const c_char,
    markdown: *const c_char,
) -> c_int {
    let guard = lexicon_slot().lock().unwrap_or_else(|e| e.into_inner());
    match guard.as_ref() {
        Some(lex) => match lex.set_note(&cstr(key), &cstr(dictionary_id), &cstr(markdown)) {
            Ok(()) => 0,
            Err(_) => -1,
        },
        None => -1,
    }
}

/// # Safety
/// Arguments null or NUL-terminated. Returns 0 on success, -1 if closed.
#[no_mangle]
pub unsafe extern "C" fn ttime_user_note_delete(
    key: *const c_char,
    dictionary_id: *const c_char,
) -> c_int {
    let guard = lexicon_slot().lock().unwrap_or_else(|e| e.into_inner());
    match guard.as_ref() {
        Some(lex) => match lex.delete_note(&cstr(key), &cstr(dictionary_id)) {
            Ok(()) => 0,
            Err(_) => -1,
        },
        None => -1,
    }
}

#[no_mangle]
pub extern "C" fn ttime_user_lexicon_export_json() -> *mut c_char {
    let guard = lexicon_slot().lock().unwrap_or_else(|e| e.into_inner());
    to_c(match guard.as_ref() {
        Some(lex) => lex.export_json().unwrap_or_else(|_| "{}".into()),
        None => "{}".into(),
    })
}

/// # Safety
/// `s` must be null or a string returned by this library, not yet freed.
#[no_mangle]
pub unsafe extern "C" fn ttime_string_free(s: *mut c_char) {
    if !s.is_null() {
        drop(CString::from_raw(s));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    unsafe fn take(p: *mut c_char) -> String {
        let s = CStr::from_ptr(p).to_str().unwrap().to_string();
        ttime_string_free(p);
        s
    }

    #[test]
    fn types_commits_and_finishes_through_the_c_api() {
        unsafe {
            let s = ttime_session_new(false);
            let ka = CString::new("ka kh").unwrap();
            ttime_session_insert(s, ka.as_ptr());
            assert_eq!(take(ttime_session_take_committed(s)), "ཀ་");
            assert_eq!(take(ttime_session_take_committed(s)), "");
            assert!(ttime_session_has_provisional(s));
            assert_eq!(take(ttime_session_provisional(s)), "ཁ");
            assert_eq!(take(ttime_session_raw(s)), "kh");
            assert!(ttime_session_backspace(s));
            assert_eq!(take(ttime_session_finish(s)), "ཀ");
            assert!(!ttime_session_has_provisional(s));
            assert!(!ttime_session_backspace(s));
            ttime_session_free(s);
        }
    }

    #[test]
    fn null_arguments_are_harmless() {
        unsafe {
            ttime_session_insert(std::ptr::null_mut(), std::ptr::null());
            assert!(!ttime_session_backspace(std::ptr::null_mut()));
            assert_eq!(take(ttime_session_provisional(std::ptr::null())), "");
            assert_eq!(take(ttime_session_finish(std::ptr::null_mut())), "");
            ttime_session_free(std::ptr::null_mut());
            ttime_string_free(std::ptr::null_mut());
        }
    }

    #[test]
    fn invalid_utf8_does_not_crash() {
        unsafe {
            let s = ttime_session_new(false);
            let bad = CString::new(vec![b'k', 0xFF, b'a']).unwrap();
            ttime_session_insert(s, bad.as_ptr());
            let _ = take(ttime_session_finish(s));
            ttime_session_free(s);
        }
    }

    #[test]
    fn latin_mode_passes_text_through_and_flushes_pending_tibetan() {
        unsafe {
            let s = ttime_session_new(false);
            assert!(!ttime_session_is_latin(s));
            let ka = CString::new("ka").unwrap();
            ttime_session_insert(s, ka.as_ptr());
            ttime_session_set_latin(s, true);
            assert!(ttime_session_is_latin(s));
            assert!(!ttime_session_has_provisional(s));
            assert_eq!(take(ttime_session_take_committed(s)), "ཀ");
            let kha = CString::new("kha ").unwrap();
            ttime_session_insert(s, kha.as_ptr());
            assert_eq!(take(ttime_session_take_committed(s)), "kha ");
            ttime_session_set_latin(s, false);
            assert!(!ttime_session_is_latin(s));
            ttime_session_set_latin(std::ptr::null_mut(), true);
            assert!(!ttime_session_is_latin(std::ptr::null()));
            ttime_session_free(s);
        }
    }

    #[test]
    fn builds_a_stack_through_the_c_api() {
        unsafe {
            let layers = CString::new("r g y").unwrap();
            let empty = CString::new("").unwrap();
            let j = take(ttime_build_stack_json(
                layers.as_ptr(),
                empty.as_ptr(),
                empty.as_ptr(),
                false,
            ));
            assert!(j.contains("\"shortest\":\"rgya\""), "{j}");
            let bad = take(ttime_build_stack_json(
                std::ptr::null(),
                std::ptr::null(),
                std::ptr::null(),
                false,
            ));
            assert!(bad.starts_with("{\"ok\":false"), "{bad}");
            assert!(take(ttime_stack_alphabet_json()).starts_with("{\"consonants\""));
        }
    }

    #[test]
    fn symbols_through_the_c_api() {
        unsafe {
            let all = take(ttime_symbols_json(std::ptr::null()));
            assert!(all.starts_with("[{\"id\":"), "{all}");
            let q = CString::new("shad").unwrap();
            assert!(take(ttime_symbols_json(q.as_ptr())).contains("\"id\":\"shad\""));
            assert!(take(ttime_symbol_categories_json()).starts_with("[\""));
        }
    }

    #[test]
    fn convert_directed_auto_through_the_c_api() {
        unsafe {
            let ewts = CString::new("bkra").unwrap();
            let mut used: c_int = -1;
            let tib = take(ttime_convert_directed(ewts.as_ptr(), false, 0, &mut used));
            assert_eq!(used, 1);
            assert!(!tib.is_empty());
            assert!(ttime_contains_tibetan_script(
                CString::new(tib.as_str()).unwrap().as_ptr()
            ));
            let tib_c = CString::new(tib).unwrap();
            used = -1;
            let back = take(ttime_convert_directed(tib_c.as_ptr(), false, 0, &mut used));
            assert_eq!(used, 2);
            assert!(back.contains("bkra"), "{back}");
        }
    }

    #[test]
    fn version_matches_core() {
        unsafe { assert_eq!(take(ttime_version()), ttime_core::VERSION) }
    }

    #[test]
    fn abi_version_is_stable() {
        assert_eq!(ttime_abi_version(), TTIME_ABI_VERSION);
        assert_eq!(TTIME_ABI_VERSION, 1);
    }

    #[test]
    fn batch_convert_and_reverse_through_the_c_api() {
        unsafe {
            let ewts = CString::new("bkra shis").unwrap();
            let tib = take(ttime_convert(ewts.as_ptr(), false));
            assert_eq!(tib, "བཀྲ་ཤིས");
            let back = CString::new(tib.clone()).unwrap();
            assert_eq!(take(ttime_unicode_to_ewts(back.as_ptr())), "bkra shis");
            assert_eq!(take(ttime_convert(std::ptr::null(), false)), "");
            assert_eq!(take(ttime_unicode_to_ewts(std::ptr::null())), "");
        }
    }

    unsafe fn take_outcome(mut o: ttime_outcome) -> (String, String, String, bool) {
        let s = |p: *mut c_char| CStr::from_ptr(p).to_str().unwrap().to_string();
        let r = (s(o.insert), s(o.marked), s(o.replacing), o.handled);
        ttime_outcome_free(&mut o);
        assert!(o.insert.is_null() && o.marked.is_null() && o.replacing.is_null());
        ttime_outcome_free(&mut o);
        r
    }

    #[test]
    fn composer_through_the_c_api() {
        unsafe {
            let c = ttime_composer_new(false);
            for ch in ["b", "k", "r", "a"] {
                let k = CString::new(ch).unwrap();
                let (_, marked, _, handled) =
                    take_outcome(ttime_composer_handle(c, 0, k.as_ptr(), false));
                assert!(handled);
                assert!(!marked.is_empty());
            }
            let sp = CString::new(" ").unwrap();
            let o = take_outcome(ttime_composer_handle(c, 0, sp.as_ptr(), false));
            assert_eq!(o, ("བཀྲ་".into(), "".into(), "".into(), true));
            assert!(ttime_composer_suggestion_json(c).is_null());
            assert!(ttime_composer_accent_json(c).is_null());
            let o = take_outcome(ttime_composer_set_latin(c, true));
            assert!(o.3 && ttime_composer_is_latin(c));
            ttime_composer_free(c);
        }
    }

    #[test]
    fn one_lexicon_shared_by_composers() {
        unsafe {
            let tsv = "prajñā\t100\tb\nprajña\t10\t-\n";
            let lex = ttime_lexicon_new(tsv.as_ptr(), tsv.len());
            assert_eq!(ttime_lexicon_len(lex), 2);
            let a = ttime_composer_new(false);
            let b = ttime_composer_new(false);
            ttime_composer_set_lexicon(a, lex);
            ttime_composer_set_lexicon(b, lex);
            ttime_lexicon_free(lex);
            assert!(ttime_composer_has_suggester(a) && ttime_composer_has_suggester(b));
            let _ = take_outcome(ttime_composer_set_latin(a, true));
            for ch in ["p", "r", "a"] {
                let k = CString::new(ch).unwrap();
                let _ = take_outcome(ttime_composer_handle(a, 0, k.as_ptr(), false));
            }
            let j = take(ttime_composer_suggestion_json(a));
            assert!(j.contains("prajñā"), "{j}");
            let tab = take_outcome(ttime_composer_handle(a, 4, std::ptr::null(), false));
            assert_eq!(tab, ("prajñā".into(), "".into(), "pra".into(), true));
            ttime_composer_set_lexicon(b, std::ptr::null());
            assert!(!ttime_composer_has_suggester(b));
            ttime_composer_free(a);
            ttime_composer_free(b);
        }
    }

    #[test]
    fn policy_null_arguments_are_harmless() {
        unsafe {
            let n = std::ptr::null_mut();
            assert_eq!(
                take_outcome(ttime_composer_handle(n, 0, std::ptr::null(), false)),
                ("".into(), "".into(), "".into(), false)
            );
            ttime_composer_set_lexicon(n, std::ptr::null());
            assert_eq!(take(ttime_composer_commit_all(n)), "");
            ttime_composer_free(n);
            ttime_lexicon_free(std::ptr::null_mut());
            assert_eq!(ttime_lexicon_len(ttime_lexicon_new(std::ptr::null(), 0)), 0);
            ttime_outcome_free(std::ptr::null_mut());
            assert_eq!(ttime_mode_lock_get(std::ptr::null()), -1);
            assert_eq!(
                ttime_shift_tap_release(std::ptr::null_mut(), 0, 0.0, false),
                0
            );
            assert!(!ttime_stacker_add_layer(
                std::ptr::null_mut(),
                std::ptr::null()
            ));
            assert_eq!(take(ttime_stacker_state_json(std::ptr::null())), "{}");
            assert_eq!(take(ttime_symbols_model_state_json(std::ptr::null())), "{}");
            assert_eq!(
                take(ttime_dictionary_term(std::ptr::null(), std::ptr::null())),
                ""
            );
            assert_eq!(take(ttime_dictionary_url(std::ptr::null())), "");
        }
    }

    #[test]
    fn mode_lock_and_shift_tap_through_the_c_api() {
        unsafe {
            let m = ttime_mode_lock_new();
            assert_eq!(ttime_mode_lock_left_tap(m, 1, false), 1, "single flips");
            assert_eq!(
                ttime_mode_lock_left_tap(m, 2, true),
                0,
                "double locks Tibetan"
            );
            assert_eq!(ttime_mode_lock_get(m), 0);
            assert!(!ttime_mode_lock_mode_on_focus(m));
            ttime_mode_lock_set(m, 1);
            assert!(ttime_mode_lock_mode_on_focus(m));
            ttime_mode_lock_toggle_lock(m, true);
            assert_eq!(ttime_mode_lock_get(m), -1);
            assert_eq!(
                ttime_mode_lock_get_last(m),
                0,
                "the double tap's mode is remembered"
            );
            ttime_mode_lock_set_last(m, -1);
            ttime_mode_lock_set_start_latin(m, true);
            assert!(ttime_mode_lock_mode_on_focus(m));
            ttime_mode_lock_set_last(m, 0);
            assert!(!ttime_mode_lock_mode_on_focus(m));
            ttime_mode_lock_free(m);

            let t = ttime_shift_tap_new();
            ttime_shift_tap_press(t, 0, 0.0, false, false);
            assert!(ttime_shift_tap_held(t, 0) && !ttime_shift_tap_held(t, 1));
            assert_eq!(ttime_shift_tap_release(t, 0, 0.1, false), 1);
            ttime_shift_tap_press(t, 0, 0.3, false, false);
            assert_eq!(ttime_shift_tap_release(t, 0, 0.4, false), 2);
            ttime_shift_tap_free(t);
        }
    }

    #[test]
    fn stacker_symbols_and_dictionary_through_the_c_api() {
        unsafe {
            let s = ttime_stacker_new(false);
            for k in ["r", "g", "y"] {
                let k = CString::new(k).unwrap();
                assert!(ttime_stacker_add_layer(s, k.as_ptr()));
            }
            let j = take(ttime_stacker_state_json(s));
            assert!(j.contains("\"shortest\":\"rgya\""), "{j}");
            assert_eq!(take(ttime_stacker_consume(s)), "རྒྱ");
            ttime_stacker_free(s);

            let m = ttime_symbols_model_new();
            let q = CString::new("shad").unwrap();
            ttime_symbols_model_type(m, q.as_ptr());
            assert!(take(ttime_symbols_model_state_json(m)).contains("\"id\":\"shad\""));
            let empty = CString::new("").unwrap();
            ttime_symbols_model_set_category(m, empty.as_ptr());
            assert!(take(ttime_symbols_model_state_json(m)).contains("\"category\":null"));
            ttime_symbols_model_free(m);

            let before = CString::new("བོད་སྐད་").unwrap();
            assert_eq!(
                take(ttime_dictionary_term(std::ptr::null(), before.as_ptr())),
                "སྐད"
            );
            let blank = CString::new("  ").unwrap();
            assert_eq!(take(ttime_dictionary_url(blank.as_ptr())), "");
            assert!(take(ttime_dictionary_site()).starts_with("https://"));
            let before = CString::new("བྱང་ཆུབ་").unwrap();
            let after = CString::new("སེམས་དཔའ").unwrap();
            let q = take(ttime_dictionary_lookup_json(
                std::ptr::null(),
                before.as_ptr(),
                after.as_ptr(),
            ));
            assert!(q.starts_with(r#"{"candidates":[{"term":"བྱང་ཆུབ་སེམས་དཔའ","key":"byang chub sems dpa'","stem":false}"#), "{q}");
            assert!(
                q.contains(r#""checkBody":"{\"0\":\"byang chub sems dpa'\""#),
                "{q}"
            );
            let answer = CString::new(r#"["2","1"]"#).unwrap();
            assert_eq!(ttime_dictionary_pick(answer.as_ptr()), 1);
            assert_eq!(ttime_dictionary_pick(std::ptr::null()), -1);
            let key = CString::new("chos").unwrap();
            assert!(take(ttime_dictionary_entry_url(key.as_ptr())).ends_with("/term/bo/chos"));
            let api = CString::new(r#"{"Berzin":"{chos}"}"#).unwrap();
            assert!(take(ttime_dictionary_entry_json(api.as_ptr())).contains(r#""tibetan":"ཆོས""#));
            let bad = CString::new("oops").unwrap();
            assert_eq!(take(ttime_dictionary_entry_json(bad.as_ptr())), "");

            let dir = std::env::temp_dir().join(format!("ttime-lex-{}", std::process::id()));
            let _ = std::fs::create_dir_all(&dir);
            let db = dir.join("user-lexicon.sqlite");
            let path = CString::new(db.to_str().unwrap()).unwrap();
            assert_eq!(ttime_user_lexicon_open(path.as_ptr()), 0);
            let key = CString::new("chos").unwrap();
            let term = CString::new("ཆོས").unwrap();
            let md = CString::new("my gloss").unwrap();
            assert_eq!(
                ttime_user_entry_set(key.as_ptr(), term.as_ptr(), md.as_ptr()),
                0
            );
            let composed = take(ttime_dictionary_compose_json(
                std::ptr::null(),
                key.as_ptr(),
                term.as_ptr(),
            ));
            assert!(composed.contains(r#""kind":"user""#), "{composed}");
            assert_eq!(
                ttime_dictionary_has_content(std::ptr::null(), key.as_ptr()),
                1
            );
            let dict = CString::new("Berzin").unwrap();
            let note = CString::new("see p. 3").unwrap();
            let api = CString::new(r#"{"Berzin":"dharma"}"#).unwrap();
            assert_eq!(
                ttime_user_note_set(key.as_ptr(), dict.as_ptr(), note.as_ptr()),
                0
            );
            let composed = take(ttime_dictionary_compose_json(
                api.as_ptr(),
                key.as_ptr(),
                term.as_ptr(),
            ));
            assert!(composed.contains("see p. 3"), "{composed}");
            assert!(take(ttime_user_lexicon_export_json()).contains("my gloss"));
            assert_eq!(ttime_user_entry_delete(key.as_ptr()), 0);
            assert_eq!(ttime_user_note_delete(key.as_ptr(), dict.as_ptr()), 0);
            ttime_user_lexicon_close();
            let _ = std::fs::remove_dir_all(&dir);

            for (letter, want) in [("a", true), ("S", true), ("k", false), ("ab", false)] {
                let l = CString::new(letter).unwrap();
                assert_eq!(ttime_accent_has_variants(l.as_ptr()), want, "{letter}");
            }
            assert!(!ttime_accent_has_variants(std::ptr::null()));
        }
    }

    /// Every function `ttime.h` declares is exported here, and nothing is exported
    /// that the header leaves out: the Windows and Linux shells compile against it.
    #[test]
    fn header_matches_exports() {
        use std::collections::BTreeSet;
        let names = |src: &str, marker: &str| -> BTreeSet<String> {
            src.match_indices(marker)
                .map(|(i, _)| {
                    let rest = &src[i + marker.len()..];
                    rest[..rest.find('(').unwrap()].trim().to_string()
                })
                .collect()
        };
        let rust = include_str!("lib.rs");
        let mut exported = names(rust, "extern \"C\" fn ");
        exported.retain(|n| n.starts_with("ttime_"));
        let header = include_str!("../include/ttime.h");
        let declared: BTreeSet<String> = header
            .match_indices("ttime_")
            .filter_map(|(i, _)| {
                let rest = &header[i..];
                let end = rest.find(|c: char| !(c.is_ascii_alphanumeric() || c == '_'))?;
                rest[end..]
                    .starts_with('(')
                    .then(|| rest[..end].to_string())
            })
            .collect();
        let missing: Vec<_> = declared.difference(&exported).collect();
        let undeclared: Vec<_> = exported.difference(&declared).collect();
        assert!(
            missing.is_empty() && undeclared.is_empty(),
            "declared in ttime.h but not exported: {missing:?}; exported but not in ttime.h: {undeclared:?}"
        );
    }
}
