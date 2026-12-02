# macOS input method

A thin InputMethodKit shell over the T-Time engine, plus a companion app
**T-Time Tools** for converting selected text. Typing policy (composer, accents,
Sanskrit suggestions, mode lock, shift-tap timing, stacker and symbols state,
dictionary term rules) and batch conversion live in `ttime-core` and reach Swift
through the C ABI in `crates/ttime-ffi/include/ttime.h`, so Windows and Linux
shells can share the same behaviour. The Swift sources named below are thin
wrappers; drawing stays in AppKit.

- `Sources/Composer.swift`: thin wrapper over `ttime_composer` (key policy in Rust).
- `Sources/InputController.swift`: maps `NSEvent` to `Composer` and writes marked and committed text to the client application.
- `Sources/Toolbar.swift`: the floating, branded toolbar (mode, lock, Symbols and Stacker buttons). AppKit only, so it is built but not unit-tested; it was checked by rendering it.
- `Sources/Navigator.swift`, `Sources/PanelChrome.swift`: Symbols, Stacker and Dictionary are tabs of one floating window, the Navigator. It owns the window, its background, the resize grip, where it sits and its one shared size (the grip changes width and height, for every tab, within limits: never narrower than the Stacker's phonetic letter rows); switching tabs swaps the content in place. Symbols adds or drops columns with the width; the Stacker's picture and composition share it half and half. Each tab (`SymbolsPanel`, `StackerPanel`, `DictionaryPanel`) builds its content once, with the same header (title, tab bar, close button), and adapts to the window's height (its table or letters scroll). The window takes the keyboard only on the Dictionary tab (its search field); on the others the document keeps it and keys come through the input method. Always one column.
- `Sources/Theme.swift`: the visual styles (Bubblegum pink; Brutalist black and white; GreenTea white and corporate green; Vessel cream and red; killme, Brutalist with its own art. Only killme is plugged in for now: it is the default and neither Settings nor the installer offers the others), all following light and dark mode. Changing the style or the system appearance rebuilds the toolbar, the panels and the Settings window.
- `Sources/SettingsWindow.swift`, `Sources/AboutColumn.swift`: the two-column Settings window. The About column's facts (`AboutFacts`) are shared; each style supplies only its presentation (`AboutPresentation`: wordmark, illustration, headline and copy, colours).
- `Sources/DictionaryModel.swift`, `Sources/DictionaryLocal.swift`, `Sources/DictionaryPanel.swift`: the Dictionary tab and toolbar button. By default a local HTML page (`Resources/dictionary/`, shared with Windows/Linux) draws Steinert’s API results plus your personal lexicon (SQLite under Application Support). Control+Shift+F opens and closes it. The gear button next to the search box opens the dictionary list: tick which dictionaries to show and drag (or use the arrows) to order them; the choice is kept in preferences (`Prefs.dictionaryChoice`) and applied by the core (`ttime_dictionary_prefs_set`). Settings > Dictionary embeds Steinert’s website instead (no personal-lexicon UI in that mode). Word rules and compose live in `ttime-core` (`ttime_dictionary_*`, `ttime_user_*`).
- `Sources/StackerModel.swift`: the stacker's state and rules (chosen letters, typing, the engine's answer), in `ttime-core` (`ttime_stacker_*`); tested.
- `Sources/StackerPanel.swift`: the pink stacker window with the illustration (`Resources/stacker-art.webp`, made for T-Time, not under the code licence). Checked by rendering, not run in a live input method.
- `Sources/SymbolsModel.swift`, `Sources/SymbolsPanel.swift`: the symbols window (same catalogue and search as the web palette); the model is in `ttime-core` (`ttime_symbols_model_*`) and tested, the panel checked by rendering.
- `Sources/TibetanFont.swift`: registers the bundled Noto Serif Tibetan (`Resources/NotoSerifTibetan.ttf`, SIL OFL 1.1, text in `Resources/OFL-NotoSerifTibetan.txt`; a format conversion of the web playground's copy) for T-Time's own windows. macOS's built-in Tibetan fonts do not stack Sanskrit combinations such as retroflex letters under other letters. Text inserted into a document is drawn in the document's font, so for Sanskrit stacks choose a font such as Noto Serif Tibetan or Jomolhari there.
- `Tests/main.swift`: the key-policy cases again, through the Swift wrappers and the C ABI, plus the macOS-only parts (Shift bit decoding, updater); run by the build script. The policy's own tests are `cargo test -p ttime-core`.

Install (end users): open the `.pkg` from a release, follow the installer (no logout
needed: the postinstall registers and enables T-Time in your session), then choose T-Time from the input menu
(or add it under System Settings > Keyboard > Input Sources if it is not listed). The
same package installs **T-Time Tools** in Applications (Services menu converter,
Shortcuts intents, and a paste/copy window). To remove both: Settings > About > **Uninstall T-Time…**, or
`sudo sh macos/installer/uninstall.sh`. Building the installer:
`scripts/build-pkg.sh` after `scripts/build-macos.sh` (see `docs/RELEASING.md`).

Build (nothing is installed):

```sh
scripts/build-macos.sh        # tests, then build/macos/T-Time.app and
                              # build/macos/T-Time Tools.app (ad-hoc signed)
```

**T-Time Tools** (`macos/tools/`): a normal app, not an input method. Select text
in another application and choose **T-Time: Auto-convert** (or the directional
items) from the Services menu / right-click Services; assign a shortcut under
System Settings > Keyboard > Keyboard Shortcuts > Services. A Shortcut can also
run that Service. (App Intent code is present for a later Shortcuts polish step;
full Shortcuts discovery needs Xcode metadata we do not emit from `swiftc` yet.)
When a host cannot replace a selection, open the converter window (Applications,
or **Open Converter…** in the T-Time input-method menu) and copy the result. Auto
picks Tibetan→Wylie when the selection contains Tibetan script, otherwise
Wylie→Tibetan.

Behaviour: typed ASCII is EWTS and shows as marked text; space commits
(with a tsheg); Return commits and then passes through as a new line; Backspace edits the marked run (and passes through when there is none);
Escape cancels; arrows, Tab and shortcuts commit what is pending and pass through.

**Sanskrit suggestions.** In Latin mode, type a Sanskrit word without accents. From three
letters on, a list of up to five accented words appears under it (for example `pratitya` offers
`pratītyasamutpāda` first). Tab accepts the highlighted one, Up and Down move through the list,
Escape or Space keep exactly what you typed; you can also click a suggestion; nothing is replaced unless you choose it. The word is typed straight into the document (no marked text, so no underline); choosing a suggestion replaces the letters before the caret, after checking that they are the typed word (if you moved the caret in between, nothing is replaced). A capital
first letter is kept. The word list is `data/sanskrit/iast-lexicon.tsv` (Monier-Williams and
Edgerton headwords ranked by Digital Corpus of Sanskrit counts; licences (CC BY-NC-SA 3.0 for the dictionary headwords) in
`data/sanskrit/README.md`), measured in `docs/reference/sanskrit-spike.md`. Turn it off in Settings.

**Accent palette.** In Latin mode, hold a letter (a, i, u, r, l, m, h, n, t, d, s; capitals too)
until it repeats and a strip of its IAST variants opens above it (`a` gives `ā`, `s` gives `ś ṣ`,
`n` gives `ṅ ñ ṇ`). Press the number under a variant, or cycle with Tab (it wraps) or the arrow keys and
then press Return or Space, or click one. Letting go of the held key while a variant is highlighted picks it (the key's
state is polled, since an input method gets no key-release event). The plain letter has already been typed, so any other key, or Escape,
keeps it. There is no key-release event in an input method, so the strip stays open after the key
is let go (as the system's own does). With the Sanskrit suggestions on, the variant replaces the
last letter of the word being typed; with them off, a variant letter waits as marked text until
the next key. Holding a letter no longer repeats it. Turn it off in Settings. Logic:
`ttime-core` (`policy/accent.rs`, `policy/composer.rs`; tested), `Sources/AccentPanel.swift` (not
run in a live input method yet; the log of 2026-11-27 showed that held-key repeats do reach T-Time).

**Shift taps.** Tap left Shift to flip Tibetan and Latin; the mode is remembered when
you move to another field or app (until you flip it again). Double-tap it (within 500 ms) to lock the mode you were
in; the lock survives focus changes and restarts, single taps are ignored while
it is on, and another double tap always clears it. The toolbar's Tibetan and Latin buttons
still work while locked, and the lock then holds the mode you chose. A single tap of right Shift
does nothing; a double tap opens or closes the navigator tab you used last. A tap
means no other key or modifier in between and a press under 350 ms, so Shift
for a capital never toggles. There is no on-screen indicator of the mode yet.
Logic: `Sources/ShiftTap.swift`, `Sources/ModeLock.swift` (both tested).

**Toolbar.** A bubblegum-pink bar shows while T-Time is the active input
source: the logo (its cat paw hangs below the bar), the Tibetan/Latin mode (click either side) and a lock (click,
or double-tap left Shift). The Symbols and Stacker buttons open those windows. Drag it anywhere; it remembers where. "Hide Toolbar" is in the
input-method menu. It stays pink in dark mode, because the colours are the brand. The logo is
exported from `visual_design/logos/toolbar_logo.svg` by
`scripts/export-toolbar-logo.sh`.

**Stacker.** Build one Sanskrit stack letter by letter: click letters (top to
bottom) or type their EWTS (Space or `+` adds the letter, Backspace removes one),
choose a vowel and marks, and the window shows the stack, the *shortest* EWTS
for it (`rgya` for `r+g+ya`) and what the engine reports. Return or Insert puts
the stack in the document and starts the next one; Esc closes. Open it with the
toolbar button, or by double-tapping right Shift when the Stacker was the panel
you used last. While it is open, letters
go to the stacker, not the document. The engine (`build_stack` in `ttime-core`,
through `ttime_build_stack_json`) builds every stack, so the window cannot
disagree with typing.

**Symbols.** Punctuation, head marks, brackets, numbers, syllables, Sanskrit
letters and marks in one searchable table. Open it with the toolbar button (or by
double-tapping right Shift while it is the tab you used last). Type to search (name, EWTS, code point or the
character), click a category, arrows move, Return or a click inserts, Esc clears
the search and then closes. Tab switches between the symbols and the stacker.
The window opens with the cookie-icing illustration (`Resources/symbols-art.webp`, shown whole beside the table; made for T-Time, not under the code licence). The catalogue is a draft: labels have not been reviewed by a Tibetologist.

**Status.** The key policy is tested (in `ttime-core`, and again through the Swift wrappers). The bundle builds and passes `plutil`.
*Not yet verified:* registering and enabling the input source in System
Settings, typing in real applications, and the `tsInputModeScriptKey` value.
There is no universal (x86_64) build, no Developer ID signing, no
notarization and no installer.

**Menu-bar icon follows the installer's style choice.** `Resources/icon.tiff` is a real file (the colour icon). The installer's postinstall overwrites it with `icon-mono.tiff` when Brutalist is chosen, `icon-greentea.tiff` when GreenTea is, or `icon-vessel.tiff` when Vessel is, or `icon-killme.tiff` when killme is. Changing the style in Settings later does not change it. (An earlier link to `/Users/Shared` was rejected by notarization.)
