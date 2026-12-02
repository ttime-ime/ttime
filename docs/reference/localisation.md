# Interface text and localisation

All interface text that T-Time itself draws lives in one catalogue,
[`crates/ttime-core/data/i18n/en.po`](../../crates/ttime-core/data/i18n/en.po). Code asks for a
string by key; no sentence is written in a Swift, C or C++ source file. A translation is one more
file of the same shape. The English file is the reference and is always complete.

This is the foundation for issue #49. This pass builds the mechanism and moves the macOS
interface onto it. Linux and Windows follow (see "Not yet migrated").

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
  primary subtag. A translation is registered by adding it to `CATALOGUES` in `i18n.rs`. A
  `#, fuzzy` entry is ignored outside English. An empty `msgstr` falls back to English.
- **C ABI.** `ttime_i18n_get(key)`, `ttime_i18n_set_language(tag)`, `ttime_i18n_language()`
  (declared in `ttime.h`; strings are released with `ttime_string_free`). Additive, so the ABI
  version is unchanged.
- **macOS.** `L("key")` and `L("key", ["name": value])` in `macos/Sources/Localisation.swift`.

## Adding or changing text

1. Add the entry to `en.po` (keep the file grouped and sorted by key; add a `#.` note when the
   context is not obvious, for example "Accessibility description of the illustration").
2. Use `L("the.key")` in code.
3. Run `scripts/check-i18n.sh`. It fails when code uses a key that is not in `en.po`, and when a
   key in `en.po` is not used. CI runs it in the lint job. `L("prefix." + x)` counts as using
   every key that starts with `prefix.`.

## Stays native on purpose

Text owned by the operating system or a packager is not in the catalogue:

- the installer's pages and the macOS input source name (`InfoPlist.strings`);
- Fcitx5 and IBus metadata (`.conf`, `.xml`, `.desktop`, AppStream);
- Windows MSI text (WiX) and the TSF profile description;
- the AppleScript sentence shown after an uninstall is in the catalogue, but the surrounding
  AppleScript is code.

These need their own per-platform translation files when a language is added.

## Not yet migrated

- **Linux** (IBus and Fcitx5 panels, C) and **Windows** (toolbar and settings, C++): they should call
  `ttime_i18n_get` the same way; only CI compiles them, so they are left for a pass with a build
  and a screenshot to check.
- **T-Time Tools** (`macos/tools`, the Converter window and its App Intents): separate binary with
  its own compile list. App Intents titles use `LocalizedStringResource`, which wants a string
  table of its own; decide that with the Linux and Windows work.
- **Messages that originate in the core** (the Stacker's error and note texts, symbol and
  stacker category names, the dictionary's local messages). They should become keys read with
  `tr()` inside the core.
- **`assets/dictionary/dictionary.html`**, the shared dictionary page.
- Right-to-left layout, number and date formatting, and a language picker in Settings are not
  designed yet. Until there is a second catalogue the language is English.
