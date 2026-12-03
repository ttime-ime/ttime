# Interface text and localisation

All interface text that T-Time itself draws lives in one catalogue,
[`crates/ttime-core/data/i18n/en.po`](../../crates/ttime-core/data/i18n/en.po). Code asks for a
string by key; no sentence is written in a Swift, C or C++ source file. A translation is one more
file of the same shape. The English file is the reference and is always complete.

This is the foundation for issue #49. The mechanism came with the macOS interface; the Linux
programs (IBus engine, Fcitx5 helper, Settings, Converter) and the Windows programs (TTime.exe:
Settings, About, updater, panels, Converter, Dictionary status lines) use it too.

## How it works

- **Catalogue.** A gettext `.po` file, compiled into `ttime-core` (`include_str!`). The `msgid` is
  a stable key such as `settings.scheme.label`; the `msgstr` is the text. `#.` comments are notes
  to translators. The reader is `ttime_core::i18n` (small, no dependencies). It accepts plain
  `msgid`/`msgstr` pairs only: no `msgctxt` and no plural forms, which are rejected so a file
  cannot silently depend on features the reader lacks.
- **Keys.** Lower case, dot separated, area first (`settings.`, `about.`, `toolbar.`, `stacker.`,
  `symbols.`, `dictionary.`, `update.`, `menu.`, `tab.`, `panel.`, `style.`, `a11y.`,
  `common.`). A key is never reused for different text; change the key when the meaning changes.
- **Placeholders.** `{name}` in the text, replaced by the caller: `L("about.version",
  ["version": v])`. A translation must keep the same set of placeholders as English (a unit test
  checks every shipped translation). Word order may differ.
- **Lookup.** `tr(key)` returns the text in the current language, then English, then the key
  itself (so a missing key is visible, not blank).
- **Languages.** Tags are normalised (`zh_Hans` becomes `zh-hans`) and matched in full, then by
  primary subtag. A translation is registered by adding it to `CATALOGUES` (and its own name to `LANGUAGES`) in `i18n.rs`. A
  `#, fuzzy` entry is ignored outside English. An empty `msgstr` falls back to English.
- **C ABI.** `ttime_i18n_get(key)`, `ttime_i18n_set_language(tag)`, `ttime_i18n_language()`
  (declared in `ttime.h`; strings are released with `ttime_string_free`). Additive, so the ABI
  version is unchanged.
- **macOS.** `L("key")` and `L("key", ["name": value])` in `macos/Sources/Localisation.swift`.
  The first call takes the first language in the system's list that has a catalogue
  (`Locale.preferredLanguages`); `Localisation.use("en")` forces one (the tests do).
- **Linux.** `ttime_tr("key")` returns text that stays valid for the life of the process, so it
  goes straight into a GTK call; `ttime_trf("key", "name", value, NULL)` replaces placeholders and
  returns a string to `g_free` (`linux/common/i18n.c`). The first call picks the language from
  `LANGUAGE`, `LC_ALL`, `LC_MESSAGES` or `LANG`; with no other catalogue it is English.
- **Windows.** `TT("key")` gives a `const wchar_t *` that stays valid for the life of the process;
  `ttime_i18n::Tr("key")` gives the `std::wstring`, and `ttime_i18n::Trf("key", {{"name", value}})`
  replaces placeholders (`windows/common/I18n.h`). The language is the first of the user's Windows
  display languages that T-Time has (not the locale used for dates and numbers). Only programs that link `ttime-ffi` can use it.
- **Shared first, platform second.** Text that is the same on every platform has one key. Where
  the platforms genuinely differ, the key says so (`about.uninstall.help` for macOS,
  `about.uninstall.help.linux`, `about.uninstall.help.windows`), so a translator sees both and can keep them apart.

## Adding or changing text

1. Add the entry to `en.po` (keep the file grouped and sorted by key; add a `#.` note when the
   context is not obvious, for example "Accessibility description of the illustration").
2. Use `L("the.key")` in code.
3. Run `scripts/check-i18n.sh`. It reads the macOS (`L("…")`), Linux (`ttime_tr("…")`,
   `ttime_trf("…")`) and Windows (`TT("…")`, `ttime_i18n::Tr`/`Trf`) sources. It fails when code uses a key that is not in `en.po`, and when a
   key in `en.po` is not used (a key written as a string literal in a table counts as used). CI runs it in the lint job. `L("prefix." + x)` counts as using
   every key that starts with `prefix.`.

## Text the core produces

Some text is built inside `ttime-core` and handed to the interface finished: the Stacker's
hints and errors, the notes beside a converted stack (EWTS diagnostics) and the name of the
reader's own dictionary. These read the catalogue too (`tr`, `tr_args`), so every platform shows
them in the interface language. A diagnostic keeps an English `message` for logs and tests, built
from the same catalogue entry, plus its `key` and `args`; interfaces show `localised()`.

## Symbol names

The Symbols panel's labels, notes and category names are written once, in English, in
`crates/ttime-core/data/symbols.tsv`. The core adds them to the English catalogue under
`symbols.item.<id>.label`, `symbols.item.<id>.note` (only for entries that have a note) and
`symbols.cat.<category with _ for spaces>`, so a translation is the same `.po` file with those keys
(ids keep their case: `kr-i` and `kr-I` are different). They are covered by the same test as every
other key: a shipped translation must have all of them, so a new symbol cannot ship without its
French. Wylie and Sanskrit names are copied as they are. The core hands the interface the
translated `label`, `note` and `categoryTitle`; `category` stays the stable name to filter by.
Search matches the translated words as well as the English ones. French text for Tibetan terms is
a draft until a Tibetologist has reviewed it (the data file says the same of the English).

## Translations

Shipped: English (`en.po`, the source) and French (`fr.po`). Each platform starts in the
system's language when a catalogue exists for it, otherwise in English. A shipped translation must
cover every key and keep the same placeholders and line breaks (`cargo test` checks both), so no
window is half in one language. To add one: copy `en.po`, translate every `msgstr` (keep `{names}`
as they are, and read the `#.` notes), save it as `data/i18n/<tag>.po`, and add it to `CATALOGUES`
and `LANGUAGES`. French follows macOS and Windows vocabulary where the platforms differ (Réglages
Système, Paramètres) and uses the formal "vous". A person who speaks the language should review it
before release.

## Choosing a language

Settings has a Language list on each platform: "System default", then every language in
`LANGUAGES` under its own name. The choice is the shared `language` setting (`system` or a tag),
kept where each platform keeps its other settings: macOS `Language` in the preferences, Linux
`[ui] language` in `ibus.ini` (also `ttime-settings --set language=fr`), Windows the `Language`
registry value. Each platform reads it first when it picks its language, then falls back to the
system's. A change applies the next time a T-Time program starts (the text on screen was built in
the old language); the Settings window says so. Adding a language to `LANGUAGES` adds it to every
list.

## The dictionary page

`assets/dictionary/dictionary.html` is a web page shown in a WKWebView, WebKitGTK and WebView2, so
it cannot call the platform wrappers. Its text is in the catalogue under `dictionary.ui.*`
(`dictionary.section.user` is shared with the core). Each host asks the core for
`ttime_i18n_page_script("dictionary.")`, a JavaScript statement `window.TTIME_STRINGS={...};` in the
current language, and runs it as a user script at document start (`WKUserScript`,
`webkit_user_script_new`, `AddScriptToExecuteOnDocumentCreated`), so it is set before the page's
own script and is not blocked by the page's Content-Security-Policy. The page reads text with
`t("dictionary.ui.…")`, with `{name}` placeholders in `t(key, {name: value})`; a missing key shows
the key. Singular and plural are separate keys (`more_one`, `more_other`) because the catalogue
has no plural forms. `check-i18n.sh` reads these `t()` calls. The macOS copy under
`macos/Resources/dictionary/` is the same file; the older copy under `windows/panel/assets/` is
migrated in the same way, but still lacks the dictionary-settings feature of the canonical page.

## Trying a language before it exists

`x-pseudo` is a built-in test language: English with accents, a third longer, in brackets, with
`{placeholders}` intact (`⟦Véršíóñ {tag} íš áváíláblé. ······⟧`). Select it with
`ttime_i18n_set_language("x-pseudo")`, or `LANGUAGE=x-pseudo` for the Linux programs. Text that
shows up plain, without brackets, is not in the catalogue yet; text that is clipped or wraps badly
will break the same way in a long translation.

`x-pseudo-bo` is its tall-script partner: each English word becomes a Tibetan syllable with a deep
stack, joined by tsheg. It is layout stress text, not a translation. The translator and review
process is in [translating.md](translating.md).

## Stays native on purpose

Text owned by the operating system or a packager is not in the catalogue:

- the installer's pages and the macOS input source name (`InfoPlist.strings`);
- Fcitx5 and IBus metadata (`.conf`, `.xml`, `.desktop`, AppStream);
- Windows MSI text (WiX) and the TSF profile description;
- the AppleScript sentence shown after an uninstall is in the catalogue, but the surrounding
  AppleScript is code.

These need their own per-platform translation files when a language is added.

## Not yet migrated

- **Windows leftovers:** the toolbar has no text of its own beyond the product name; the text
  service's profile name, the MSI and MSIX text and the scheduled-task description stay native.
  The Windows pass was checked with a MinGW syntax-only compile and the Python checker, not with
  MSVC or a screenshot; CI builds it.
- **Linux leftovers:** the Fcitx5 addon itself shows no text of its own yet.
- **T-Time Tools App Intents** (`macos/tools/Sources/ConvertIntents.swift`): titles, descriptions,
  parameter summaries and Siri phrases must be literals the build can read, so they cannot call
  `L()`. They need a string table of their own (`Localizable.xcstrings`), like the Services menu
  names in `Info.plist`. The Converter window and the Services error message are migrated.
- **Not translated, on purpose:** the Unicode character names in the symbol data, and the
  dictionary's local (user lexicon) error texts and the keyboard-layout table errors, which are
  developer-facing.
- **Windows dictionary page copy:** `windows/panel/assets/dictionary.html` has drifted from the
  canonical page (no dictionary-settings feature). Replacing it needs a Windows test.
- Right-to-left layout and number and date formatting are not designed yet.
