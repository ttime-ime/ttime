# Changelog

## Unreleased

- The web playground is retired: the `ttime-wasm` crate, `scripts/build-web.sh` and the
  WebAssembly CI job are removed.

## 0.1.0-rc.13

- Linux releases publish split Debian packages (`ibus-ttime`, `fcitx5-ttime`, `ttime-tools`,
  `ttime-common`, `ttime-themes-art`, `ttime-data-sanskrit`) through the apt repository only; the
  `.deb` files are no longer release downloads. apt installs the artwork and the non-commercial
  Sanskrit word list as recommended packages, and the new packages replace the hand-built ones of
  rc.12 and earlier. The IBus and Fcitx5 packages can now be installed side by side. The Fedora
  packages recommend the Sanskrit list too.
- The artwork is licensed CC BY 4.0, stated in the app, the macOS installer's licence screen and
  `NOTICE`.
- Windows picks the interface language from the display languages, not from the locale used to
  format dates and numbers: an English Windows with French formats now stays in English.
- A few key hints in the Stacker and Symbols panels were still English in every language; they
  now come from the catalogue.
- A Tibetan-script layout test language, `x-pseudo-bo` (not a translation), and a guide for
  translators and reviewers, `docs/reference/translating.md`. The French is marked as a draft.
- Symbol labels, notes and category names are translated: the Symbols panel is French in French,
  and search finds the French words as well as the English ones. The English text stays in
  `symbols.tsv`; the French is a draft pending review by a Tibetologist.
- The Dictionary tab's page (`dictionary.html`) reads its text from the catalogue too, so it is
  French in French. Each platform hands the page its strings through the new
  `ttime_i18n_page_script`. The page keeps its English wording otherwise.
- French interface: `crates/ttime-core/data/i18n/fr.po` translates every interface string, and
  macOS, Linux and Windows show it when the system language is French (macOS now reads its
  language list; the others already read the locale). Other languages show English. A test
  requires a shipped translation to cover every key with the same placeholders. The translation
  has not yet been reviewed by a second French speaker.
- Settings has a Language list on macOS, Linux and Windows ("System default", English, Français);
  the choice is the new shared `language` setting and applies the next time T-Time starts. On
  Linux it is also `ttime-settings --set language=fr`.
- The macOS T-Time Tools Converter window and Services error message read their text from the
  shared catalogue. The window's description now matches the Linux one (it mentions the Left Shift
  tap). The Shortcuts actions keep their own wording for now.
- Interface text now lives in one English catalogue, `crates/ttime-core/data/i18n/en.po`, read
  through the new `ttime_core::i18n` module and the C functions `ttime_i18n_get`,
  `ttime_i18n_set_language` and `ttime_i18n_language`. The macOS interface (Settings, About,
  update dialogs, menus, toolbar, Symbols and Stacker panels, Dictionary status lines) reads every
  word from it; nothing visible changes. `scripts/check-i18n.sh` keeps code and catalogue in step
  and runs in CI. This is the foundation for translations (issue #49); see
  `docs/reference/localisation.md` for the format and what is still to move (Linux, Windows,
  T-Time Tools, messages from the core).
- The Linux programs read their interface text from the same catalogue (`linux/common/i18n.c`:
  `ttime_tr`, `ttime_trf`): the Symbols, Stacker and Dictionary panels, the toolbar, the Converter,
  Settings with its About column, and the IBus input menu. Where Linux and macOS say the same
  thing they share one key; the few Linux-only texts have `.linux` keys. Nothing visible changes.
- The Windows programs read their interface text from the same catalogue too
  (`windows/common/I18n.h`: `TT`, `ttime_i18n::Tr`, `ttime_i18n::Trf`): Settings and About, the
  updater's messages, the Symbols, Stacker and Dictionary panels and the Converter. Windows-only
  texts have `.windows` keys. One wording is now shared with macOS (the dictionary note in
  Settings says "in the Dictionary tab").
- Text the core builds is in the catalogue too: the Stacker's hints and errors, the notes beside a
  converted stack (EWTS diagnostics, which keep an English `message` and gain a `key`, `args` and
  `localised()`) and the name of the reader's own dictionary. A built-in test language, `x-pseudo`,
  accents and lengthens every catalogue text so unmigrated strings and clipped layouts show up
  (`docs/reference/localisation.md`).

## 0.1.0-rc.12

- Fedora and Arch packages (issue #51): releases now carry `ibus-ttime` and `fcitx5-ttime` RPMs
  (x86_64 and aarch64, plus a `.src.rpm` and the non-commercial Sanskrit word list as a separate
  opt-in RPM) and Arch `.pkg.tar.zst` packages (x86_64), all listed in `SHA256SUMS`. CI builds them
  in Fedora and Arch containers, installs the RPMs and runs the headless smoke test against them.
  There is a new IBus spec, `packaging/fedora/ibus-ttime.spec`. Arch builds without LTO, which
  broke linking the bundled SQLite. The RPM specs build only the static library of `ttime-ffi`.
- Signed dnf and pacman repositories next to the apt one on GitHub Pages, filled from each release
  with the apt key (`scripts/build-rpm-repo.sh`, `scripts/build-pacman-repo.sh`,
  `.github/workflows/rpm-pacman-repo.yml`); the landing page has the install steps. CI builds both
  with a throwaway key and installs from them with signature checks on, then runs the smoke tests.

## 0.1.0-rc.11


- A fifth look, **killme**, on macOS, Windows and Linux: Brutalist in every respect
  (colours, shapes, type, layout, light and dark) with its own toolbar logo, About
  picture, Stacker picture and Symbols banner, and its own installer choice and
  menu-bar icon on macOS. The `style` setting accepts `killme` (index 4). The
  artwork is regenerated from `visual_design/` by `scripts/export-killme-assets.sh`.
  killme is now the default, and it is the only look offered: the other four are
  unplugged until further notice (no installer choice, no Look picker in Settings
  on any platform, and `style` refuses their names, so a saved `brutal` reads as
  killme). Their code and artwork are kept; `ENABLED_STYLES` in
  `crates/ttime-core/src/policy/settings.rs` plugs them back in.
  The supplied logo still carries its template words ("APP NAME"), which show in the
  toolbar and About column.

- macOS Dictionary settings: a gear button beside the search box lists the
  dictionaries that have the current word (and any you have arranged), with a
  checkbox to turn each on or off and drag handles or arrows to reorder them. The
  choice is stored in the app's preferences and applies to every later lookup.
  The logic is in `ttime-core` (`dictionary_entry::Prefs`, `arrange`;
  `ttime_dictionary_prefs_set`; the composed entry gains `available`); the shared
  page shows the button only when the host asks for it (`settings=1`), so Windows
  and Linux hosts keep their current page until they store the choice too.
  Your own dictionary ("Your dictionary") is in the list too, so it can be turned
  off or moved.
- macOS Dictionary search box takes Tibetan: its keys go through the composer of the
  document you were typing in (EWTS or a direct layout, same Tibetan/Latin mode), the
  run in progress shows as plain text, and the toolbar stays while the box has the
  keyboard. The Tibetan no longer sits too high in the box.
- macOS: switching to another input source closes the Dictionary, Stacker and
  Symbols panels and hides the toolbar.
- macOS installer: the logo is smaller with a margin (the installer's web view
  shows no images in its pages, so it stays a background); the conclusion page no
  longer suggests logging out, since the install registers the input source itself.
- Linux converter (issue #12): a Convert button (`A་`) on the floating toolbar
  replaces the selection in place when the app reports a live selection
  (IBus, Fcitx5), and otherwise opens the Converter window (Fcitx5 never edits from
  its cached text). `ttime-settings --convert` and `ttime-ui --convert` convert
  UTF-8 stdin to stdout, with `--to-tibetan` / `--to-wylie`; bad options or invalid
  UTF-8 exit non-zero. Covered by `scripts/test-host-traces.sh`.
- Windows converter (issue #12): Auto direction lives in `ttime-core`
  (`ttime_convert_directed`). Convert the selection in place from the toolbar or
  reconversion in Word-class apps; if TSF cannot rewrite, paste the converted
  text (no Ctrl+C); empty selection opens `TTime.exe --convert`. Stdin CLI
  assumes UTF-8.
- Direct-layout tables live as TSV under `crates/ttime-core/data/layouts/` (one
  file per scheme). They are built into the core and read on first use. The core
  can also load a custom layout in the same format (`LayoutTable` /
  `Composer::set_custom_layout`, unsigned); no setting or shell uses this yet, and
  the `user:<path>` spelling is reserved. Spot-check fixtures are in
  `crates/ttime-core/tests/fixtures/layouts/`.
- The Dictionary no longer has a keyboard shortcut (Ctrl+Shift+F is gone on Mac,
  Windows and Linux). Open it from the toolbar, or by double-tapping right Shift
  when the Dictionary was the panel you used last.
- Linux Dictionary: focusing the search field no longer crashes the IBus engine
  (WebKitGTK IM disabled). EWTS / Tibetan composition still works in that box:
  T-Time composes the keys itself and writes into the field over JavaScript.
- Dictionary search box keeps the Tibetan headword after a lookup (it used to
  switch to the API’s EWTS key).
- Keyboard menu on Mac, Linux, and Windows, with EWTS still the default:
  - **Tibetan – QWERTY** and **Tibetan – Otani** (the macOS layouts). Caps Lock
    types ordinary Latin. Tables transcribed from Unicode CLDR, not from Apple's
    keyboard files.
  - **Dzongkha** (Bhutan, October 2009). Caps Lock stays on Dzongkha. A typed Mac
    chart corrected a few keys: the key left of 1 is § (Shift types ±),
    Option+Shift+T is ྋྙ, Option+Shift+9 and 0 are `[` and `]`, and G and H with
    Option are blank.
  - **Tibetan – PRC**, and **Tibetan – PRC (ASCII numbers)** for the variant whose
    number row types ordinary digits. Press M, then a letter, for the subjoined form.
  These follow the physical key and the modifier layer, so they type the same on
  AZERTY as on QWERTY.
- The Stacker no longer has a keyboard shortcut. Option+Shift on the key left of 1
  (Alt+Shift+` on Windows and Linux) now reaches the keyboard table, which is
  where Dzongkha puts §. Open the Stacker from the toolbar, or by double-tapping
  right Shift when the Stacker was the panel you used last.
- One settings list in the shared core: names, allowed values and defaults for
  start mode, output form, toolbar, style, accents, Sanskrit suggestions, the
  debug log and the keyboard. Mac, Windows and Linux take their defaults,
  spellings (such as `brutalist` for `brutal`) and allowed values from that
  list. The C library exposes the list as
  `ttime_settings_*`; the ABI version stays 1. Existing settings files load as
  before. The Linux file
  gains a `version` key the first time it is saved; keys the program does not
  know are left in place.
- A left-Shift tap switches Dzongkha and both PRC layouts to ordinary Latin
  letters, with the same held-letter accents and Sanskrit suggestions as EWTS.
  Tap again to return to Tibetan. On Tibetan – QWERTY and Tibetan – Otani, Caps
  Lock was already Latin; holding a letter there now opens the accents, and the
  Sanskrit list appears as you type.
- C ABI: `TTIME_ABI_VERSION` / `ttime_abi_version()`; Linux `libttime_ffi.so`
  exports only `ttime_*` (linker version script); CI checks symbols against
  `ttime.h` (`scripts/check-ffi-symbols.sh`).
- Releases publish a clean source tarball (`ttime-<version>.tar.gz` via
  `scripts/make-source-tarball.sh`) and list it in `SHA256SUMS`.
  `packaging/debian/watch` points uscan at that asset.
- Double-tapping right Shift now opens or closes the navigator tab you used last
  (Symbols, Stacker or Dictionary; Symbols until you have used another) on macOS,
  Windows, and Linux (IBus and fcitx5), instead of always Symbols.
- Linux: floating UI no longer depends on IBus types. Panels and the toolbar talk to a
  shared `TTimeHost` (`linux/common/host.h`); `composer_host` / `lexicon_host` and
  keynorm live in `linux/common/` so frontends can share them. Fcitx5
  (`linux/fcitx5/`, `scripts/build-linux-fcitx5.sh` / `install-linux-fcitx5.sh`) now
  covers the same typing surface as IBus (EWTS preedit/commit, left-Shift Tibetan/Latin,
  accent / Sanskrit candidates, floating **toolbar / Symbols / Stacker / Dictionary**,
  same prefs file and **`ttime-settings`**). Fcitx5 runs the chrome in an out-of-process
  **`ttime-ui`** helper (NDJSON over `$XDG_RUNTIME_DIR/ttime/ui.sock`; GTK4 `GMainLoop`)
  so the addon has no GTK/GLib loop and a panel crash cannot kill fcitx5. Keys are
  forwarded while a panel is open; queued Symbols/Stacker text is sent when the panel
  hides and committed once the document IC has focus. The helper binds its socket
  before GTK init so the engine can connect during startup; it takes a lock so only one
  runs, removes its socket on every exit (including SIGTERM and a failed GTK start), and
  idles out 30 s after a disconnect or if nothing ever connects. Queued panel text is
  dropped if a different field gets focus first. Focus-out only debounces the
  toolbar (not on in-field `reset`); leaving T-Time hides all chrome.
  Installs per user (needs `FCITX_ADDON_DIRS`) or via `fcitx5-ttime` `.deb` / apt (conflicts
  with `ibus-ttime` on `/usr/share/ttime`). Arch: `scripts/package-linux-fcitx5-arch.sh`.
  Not a full IBus clone yet (no input-method menu hooks; live Fcitx5 session still
  untested). A digit still ends a Sanskrit word, as in IBus.
- macOS: Settings > About has an **Uninstall T-Time…** button. The app carries
  `uninstall.sh` in its Resources and runs it after a password prompt, only for the
  installed copy under `/Library/Input Methods`. `sudo sh macos/installer/uninstall.sh`
- Linux packages: the Debian QA workflow now installs, removes and purges both `.deb`s,
  runs `lintian` against a short list of recorded tags (`packaging/debian/lintian-known.txt`)
  and starts the IBus engine and the Fcitx5 addon headless as a smoke test, on Debian stable
  and unstable, amd64 and arm64. Binaries are stripped of `.comment`/`.note`, built with
  stack protector, fortify and relro/now, and the `.so` files are mode 644
  (`scripts/deb-finish-root.sh`).
- Distribution builds (issue #54): `ttime-core` has a `bundled-sqlite` feature (on by
  default, as in the releases); `--no-default-features --features user-lexicon` links the
  system SQLite instead, and accepts `rusqlite` 0.29 to 0.40 (what Debian stable and
  unstable ship). See `docs/audits/debian-crates.md`.
- CI: the Fcitx5 job builds in a Debian stable container (it needs Fcitx5 5.1.12 or
  newer); `cargo fmt`, `clippy -D warnings` and `swift-format` fixes.
- Temporary: the installer and menu-bar/Settings icons are the killme logo; the earlier
  pictures are kept as `*-bubblegum.*` and come back with the other looks.


## 0.1.0-rc.8 to rc.10

- Windows Settings: sizes now follow the display scale (the window was laid out in raw
  pixels while its fonts scaled, so it was cramped at 125-150%), and rebuild when the scale
  changes. Pictures are shrunk with an averaging filter and blended in premultiplied
  alpha, so they no longer alias or show dark edges (this also improves the panel
  banners). Every look paints the settings column in its own paper, checkboxes are drawn
  to match the look in light and dark, the window follows Windows switching between light
  and dark, and the About links are clickable. Untested on a Windows machine.
- Linux Preferences now match macOS Settings: two columns with the settings on the left
  (Output form, start mode, look, Sanskrit, accents, Dictionary note, toolbar, key log)
  and an About column on the right in the current look: wordmark, illustration, the
  GreenTea and Vessel headlines, version and platform, links, licence, uninstall
  directions and acknowledgements. GreenTea and Vessel also colour the settings column;
  narrower than 760 px the About column opens from an “About T-Time…” button. The
  pictures are in `linux/settings/assets/`. The panel colours moved to
  `linux/ui/panel_palette.c`, shared by the panels and Preferences. Built and checked on
  Ubuntu 26.04 (GNOME, Wayland, arm64).
- A fourth style, **Vessel** (cream and red, "Beyond the self."), on macOS, Windows and
  Linux: cream paper, near-black ink, one red (#A62E2F), the system face, and a dark
  palette. It shares GreenTea's flat layout and has its own logo (the vessel tile and
  wordmark), toolbar, About column (the marble hall), Stacker (statue construction) and
  Symbols (crowd, 3:1) pictures, Dictionary styles, converter palette, and an installer
  choice with its own menu-bar icon (`icon-vessel.tiff`). Assets are generated from
  `visual_design/logos/logo-vessel.svg` by `scripts/export-vessel-assets.sh`. The Windows
  and Linux parts are unbuilt and untested here, like the GreenTea ports; check them
  before release.
- macOS: a third style, **GreenTea** (white and green), chosen in Settings. It is a
  polished corporate product: white surfaces, soft-mint tiles, one institutional green
  sampled from the T-TIME™ logo (#006341) for selection, the system face throughout, and
  a separate dark palette. It has its own toolbar (the teacup tile and wordmark, a
  green segmented mode switch), panel header and tab control, Stacker and Symbols
  pictures, and Dictionary styles for T-Time's own
  pages and the website view. The converter in T-Time Tools follows it too.
  - The Stacker ("Life, elevated.") and Symbols ("Express yourself.") pictures carry
    their slogans in the artwork.
  - The logo assets are generated from `visual_design/logos/logo-consumer.svg` by
    `scripts/export-greentea-assets.sh`.
  - The macOS installer offers GreenTea as a third look (its menu-bar icon,
    `icon-greentea.tiff`, is installed with it; changing the look later in Settings does
    not change the menu-bar icon, for any look).
  - GreenTea is also on Windows and Linux: Settings choice, toolbar, panel palette and
    metrics, the logo in the panel header, the Stacker and Symbols pictures, and the
    Dictionary page (on Windows, the website view too). These ports were written without
    a Windows or Linux machine and have only been through CI's format checks; check them
    on each platform before release.
- New Bubblegum Symbols illustration. The Symbols pictures of all three looks are now
  3:1 and are shown whole, scaled to the panel width and never cropped (Brutalist and
  GreenTea used to be cropped to a fixed height). The Brutalist Stacker and Symbols
  pictures are shrunk to about the size of the GreenTea ones.
- About now has an illustration for every look and shows the version, the project
  website (https://ttime-ime.github.io/site/), the source link and how to uninstall, on
  macOS, Windows and Linux Settings. The explanatory notes under each setting are gone,
  except the Dictionary's, which now says Steinert's dictionary is read through its API
  and that the website view shows his website.
- macOS Settings is two columns: the settings on the left, which scroll on their own,
  and an About column on the right (version, platform, source, licences and
  acknowledgements). In GreenTea the About
  column carries the T-TIME wordmark, an illustration and the product's marketing copy;
  Bubblegum and Brutalist show their logo and the facts. The window is resizable
  (940 × 760 at first, remembered afterwards); narrower than 760 points the About
  column moves to an "About T-Time…" window of its own.
- The navigator's width follows the window on macOS and Windows too, as on Linux: drag
  the grip (macOS) or an edge (Windows) and Symbols adds or drops columns, its banner
  scales (never more than 40% of the height), and the Stacker re-flows. The width is
  remembered, like the height.
  - macOS: the Stacker's picture and composition share the width half and half; its
    letter rows are phonetic (Velar, Palatal, …), so they keep their shape, and the
    window is never narrower than they are (the default width).
  - Windows: the Stacker's letters wrap to the width; Symbols scrolls (mouse wheel, and
    the arrow keys keep the selection in view) instead of cutting off the rows that do
    not fit; the window has a minimum and maximum size.
- macOS Dictionary: opening the tab no longer crashes. The page's URL was built from the
  bundle's relative resource URL, lost its `file://` scheme with the style query, and
  WKWebView raised an exception.
- Linux navigator: dragging the corner grip now follows the pointer. The drag was
  measured in the grip's own coordinates, and the grip moves with the corner, so the
  window grew only about half as far as the pointer and stuttered. Symbols, Stacker and
  the pictures already reflow to the new width.
- Dictionary links open only web pages (`http`/`https`) on every platform: the Mac
  opened any URL the page sent, and Linux and Windows opened only Steinert's site, so
  links in your own notes did nothing there.
- Linux Preferences window is back: GTK4 `ttime-settings` (IBus `<setup>`, desktop entry,
  and an input-menu Preferences item that launches it). The IME menu keeps only
  Preferences and Show Toolbar; start mode, style, precomposed, accents, Sanskrit and
  debug live in the window again. `ttime-settings --get / --set / --list` (and the same
  flags on the engine) edit `~/.config/t-time/ibus.ini`.
- Linux toolbar: even vertical margins; lock glyph centred in its button.
- Linux Stacker: illustration sits left of the stack result (macOS-style), not above it.
- Linux Symbols: banner matches the table width and is left-aligned (no small centred art).
- Linux navigator: drag empty chrome to move; corner grip resizes width and height;
  size remembered in prefs.
- Linux Preferences style / Show Toolbar apply live: the engine watches `ibus.ini`.
- Personal dictionary lexicon (all three OSes): add your own headword entries and notes on
  Steinert dictionary sections. Entries live in a local SQLite file and never leave the
  device. The Dictionary UI is the shared `assets/dictionary/dictionary.html` page
  (WebView2 / WKWebView / WebKitGTK) with an in-place markdown editor (+ on not-found,
  “Your dictionary” first among sections, indented note bubbles). Website mode on macOS
  and Windows still embeds Steinert’s site and does not show personal entries.
  - Store: macOS `~/Library/Application Support/T-Time/user-lexicon.sqlite`; Windows
    `%LOCALAPPDATA%\T-Time\user-lexicon.sqlite`; Linux `~/.local/share/ttime/user-lexicon.sqlite`.
  - Core: `ttime_user_*` / `ttime_dictionary_compose_json` in `ttime-ffi` (feature
    `user-lexicon` on `ttime-core`; off for wasm).
  - Linux Dictionary now needs WebKitGTK 6 (`libwebkitgtk-6.0-dev` to build).
- Symbols, Stacker and Dictionary are tabs of one window instead of separate windows, on
  macOS, Windows and Linux. Switching tabs changes only what is inside; the window keeps its place
  and one size for every tab, and the content scrolls when it is taller than the window.
  - macOS: resize it with the grip; the Stacker's last height carries over.
  - Windows: Symbols and Stacker moved out of the text service into `TTime.exe`, as
    child windows of the Dictionary's window, so the three are one window; the text
    service sends it the keys typed while it is open and inserts what comes back.
  - Linux: the window has one header (the tabs and ×); Tab moves to the next tab, as on
    macOS, so Symbols' categories are now on Page Down.
- The Dictionary draws entries itself from Christian Steinert's dictionary API instead of
  embedding his website, on macOS and Windows, and is new on Linux (Ctrl+Shift+F or the
  toolbar). It finds the whole word around the caret (not just the syllable before it),
  drops case particles when needed (`rgyal po'i` → `rgyal po`), shows Tibetan in our font
  with every Tibetan passage a link, and takes Wylie in its own field. Reading the entry is
  shared in `ttime-core`, so all three show the same dictionaries in the same order: the
  first eight, then the rest on request, scans as links to the site. Every entry credits
  the dictionary and links to it there. Lookups send the word only when the tab is opened
  or a word is searched, with a `T-Time/<version>` User-Agent, and answers are kept in
  memory only. On macOS and Windows, Settings > Dictionary brings back the website.
  - Windows: the text service sends the text on both sides of the caret, so the dictionary
    host and text service must come from the same version (the installer keeps them so);
    the entry page ships as `assets\dictionary.html`.
  - Linux: the engine now needs libsoup 3.
- Unicode → EWTS (`ttime-cli --reverse`) spells syllables as dictionaries do: `gnas`,
  `'das`, `ba'i`, `bya'o`, `la'ang`, `g.yang` instead of `gans`, `'ads`, `b'i`, `by.'o`,
  `la'ng`, `g.ya.ng`. Sanskrit too: `bud+dha`, `shAkya`, `ban+de`, `karma` instead of
  `bud+d+ha`, `shA.ky`, `bn+de`, `krma`. The old spellings converted back correctly but
  matched no dictionary; about 4% of syllables in classical text change.
- Windows panels and toolbar look like macOS again (fixes after the style harmonisation):
  - The MSI now installs the panel art, the Nunito and Noto Serif Tibetan fonts and their
    licences; before, only the toolbar logos shipped, so the panels fell back to default
    fonts and had no banners. The MSI build fails if they are missing from the payload.
  - Font fallbacks work: GDI substitutes silently for a missing face, so each maker now
    checks that the face exists (Nunito → Segoe UI; Didot → Georgia; Noto Serif Tibetan →
    Microsoft Himalaya → …). The toolbar uses the same fonts as the panels.
  - Tabs, tiles and chips get their full 1px border (it used to show only at the corners).
  - Panels use the style's own corner radius (24 / 18) and Symbols draws the same panel
    border as the Stacker; the Dictionary re-rounds when resized.
  - The Dictionary page gets Nunito embedded in its CSS (Bubblegum), instead of Segoe UI.
  - Bubblegum Symbols and Stacker art also ship as PNG (Windows 10 cannot decode WebP), and
    the art reloads when you switch style.
  - Repainting is faster: rounded-cell shapes are computed once and reused.
- Windows Symbols, Stacker, and Dictionary share one navigator (macOS-style): the same
  tab header, width, and remembered position (`NavigatorX` / `NavigatorY`). Toolbar
  buttons and shortcuts still open each tab; switching tabs (or Tab in Symbols/Stacker)
  closes the others. Dictionary remains out-of-process (WebView2). Panels use the
  Bubblegum / Brutalist colour tokens and fonts from macOS, Symbols banner art, rounded
  corners, and can be dragged by the header (or empty paper).
- Windows Dictionary panel: out-of-process WebView2 host (`TTime.exe --dictionary`)
  embeds Christian Steinert’s site; toolbar button and Ctrl+Shift+F look up the
  selection or last syllable (same term rules as macOS via `ttime-ffi`). Needs the
  WebView2 Evergreen Runtime; ships `WebView2Loader.dll` with the MSI.
- Windows floating toolbar matches macOS more closely: out-of-process branded bar
  (Bubblegum / Brutalist), logo, Tibetan/Latin with mode highlight, lock button,
  Symbols, Stacker, and Dictionary. Draggable with remembered position.
  Settings stays off the bar. `TTime.exe --toolbar` hosts it so show/hide on IME
  switch is a PostMessage to a warm process.
- `windows/register.ps1` removes the pre-release placeholder T-Time CLSID from the
  machine and the input menu, so an old second "T-Time" entry no longer appears
  beside the current one.
- Windows updates itself, as macOS does. The MSI registers a scheduled task (T-Time\Update,
  as SYSTEM, ten minutes after startup and every 6 hours) that installs a newer release
  silently when "Install updates in the background" is on (the default). It installs only
  an MSI whose SHA-256 matches GitHub's digest and that is Authenticode-signed with the
  T-Time certificate, so a release is picked up once its MSIs are signed. Settings has an
  Updates section with that choice, "Include release candidates", and Check Now.
- The `.deb` declares the glibc its engine needs (`libc6 (>= 2.39)` when built on
  Ubuntu 24.04), read from the built binary, so apt refuses an older system
  instead of installing an engine that cannot start.
- One version for everything: `[workspace.package]` in `Cargo.toml`. A release writes
  the tag there before building (`scripts/set-version.sh`), so the engine, macOS
  bundles, Windows MSI/MSIX/`TTime.exe`, `.deb`, Arch package and IBus component all
  carry it. Windows release candidates are now distinct versions (`1.2.0-rc.3` is
  `1.2.0.3`, the release `1.2.0.1000`); they used to all be `0.1.0`. The packaged
  Debian changelog gets an entry for the version. `packaging/VERSION` and
  `scripts/linux-version.sh` are replaced by `scripts/version.sh`;
  `scripts/check-version.sh` (in CI) fails if the version is copied anywhere else.
- Linux settings are in the IBus input menu: Show Toolbar, Start In ▸ Tibetan / Latin,
  Precomposed Letters, Accents on Long Press and Sanskrit Suggestions. A change applies
  at once. The separate preferences app (`ttime-settings`, its desktop entry and the
  IBus setup entry) and the toolbar's Settings button are gone; installing removes an
  old `ttime-settings`. `ibus-engine-ttime --get / --set / --list` replaces its
  command line.
- Linux fixes after review:
  - The release workflow now runs the apt-repository workflow itself. A release
    created with `GITHUB_TOKEN` never fires "release published", so the repository
    would not have updated.
  - Packages take their version from the tag. A release candidate is `0.1.0~rc.8-1` in
    Debian and `0.1.0rc.8` in Arch, so each candidate upgrades the one before and
    `0.1.0` upgrades them all.
  - Accents and Sanskrit suggestions are turned off in applications that cannot delete
    text before the caret (most terminals). In those applications the replacement used
    to land beside the original.
  - Settings are read when a field gains focus, no longer on every key.
  - The engine starts without a display, with no toolbar or palettes, instead of
    aborting.
  - Symbols or Stacker text reaches only the field the palette was opened from.
  - Clicking a suggestion past the first page picks the right one.
  - The toolbar can be dragged on X11.
  - The "debug keys" setting logs key events.
  - The new Linux files pass clang-format.
- Releases include the Windows MSIs for x64 and ARM64 and a `SHA256SUMS` over every
  asset. `scripts/sign-windows-release.mjs` (ported from marinaMoji) then
  Authenticode-signs the MSIs in place with Certum SimplySign, updates `SHA256SUMS`, and
  verifies the result against GitHub's digests.
- Windows on ARM64 and 32-bit applications: the text service is built for x86, x64 and
  ARM64, with an ARM64X forwarder (`TTimeTSF64X.dll`) so that both native ARM64 apps and
  x64 apps under emulation load the right DLL on ARM64 PCs, as Mozc and marinaMoji do.
  There is an ARM64 MSI, built and smoke-tested on a native ARM64 CI runner, and both
  MSIs register the 32-bit DLL for 32-bit apps. The C runtime is linked in statically,
  so no Visual C++ Redistributable is needed. Not yet tried on an ARM64 PC.
- Windows MSI: WiX is pinned to 5.0.2 as a repo-local .NET tool, and the build no longer
  accepts the WiX v7 Open Source Maintenance Fee EULA on the user's behalf.
- Windows: the text service's CLSID, profile and display-attribute GUIDs and the MSI's
  UpgradeCode and component GUIDs are now random; they were hand-made placeholders. A
  machine with an older test build should unregister it (or uninstall its MSI) before
  installing the new one.
- Windows fixes after review: the key log no longer records typed characters; the
  Sanskrit word list (about 30 MB per application) is read only from the DLL's folder and
  only once Latin mode is used, and the DLL stays loaded while it is read; the accent
  check comes from the core (`ttime_accent_has_variants`); popups follow the caret in
  applications that draw their own (via TSF); suggestion and accent popups are per
  thread; settings are no longer read from the registry on every key, and a keyboard
  layout is loaded once per process; an MSI of the same version replaces the installed
  one; a build installs nothing; the MSIX test certificate needs no password on disk;
  the Updates section is gone from Windows Settings until there is an updater.
- Windows install/register enables **T-Time only** for the current user
  (`InstallLayoutOrTip` with our tip id). MSI, `register.ps1`, and Settings
  **Register input method…** no longer require adding Tibetan (PRC) by hand —
  which also avoided pulling in Microsoft’s other Tibetan IMEs.
- Windows accent strip: long-press a Latin letter with Accents enabled to show
  IAST variants (same composer palette as macOS); arrows / Tab / number keys /
  click pick a variant; releasing the held key with a highlight selected commits it.
- Windows Stacker panel: build a Tibetan stack from the letter grid or by typing
  EWTS (same `ttime_stacker_*` engine as macOS). Open from the toolbar **Stacker**
  button or Alt+Shift+` ; mutually exclusive with Symbols; Enter / Insert commits
  the built stack into the focused document.
- Windows Symbols panel: floating glyph grid (catalogue from `ttime-core`), opened
  from the toolbar **Symbols** button or a right-Shift double tap; arrows / Tab /
  Enter / click insert into the focused document after committing any pending syllable.
- Windows MSIX packaging: `scripts/build-windows-msix.ps1` builds a sideloadable
  `T-Time-<version>.msix` (companion app + TIP DLL, test-signed). After install,
  **Register input method…** in the app runs elevated `regsvr32` once (TSF needs
  HKLM). MSI remains the one-shot elevated install path.
- Windows Latin layout: map keys from the physical scan code through the chosen
  layout (Dvorak/Colemak/…). Using TSF’s virtual key alone stayed on QWERTY letter
  identities even when Settings selected Dvorak.
- Windows companion app `TTime.exe`: a normal Start Menu program (icon + version
  info) for preferences; `--get`/`--set` CLI still works. Builds install a
  per-user Start Menu shortcut; the MSI installs “T-Time” for all users. This is
  the executable intended for later Store / MSIX packaging tests.
- Windows mode toolbar: a small floating strip (Tibetan / Latin / Settings) while
  T-Time is active when `ShowToolbar` is on; Settings opens `TTime.exe`.
  `register.ps1` prefers the newest local DLL and links the Start Menu app.
- Windows Sanskrit suggestions: loads `iast-lexicon.tsv` next to the DLL (bundled in
  the MSI), attaches it when Settings has Sanskrit on, and shows a plain candidate
  list (arrows / Tab / click), same composer path as macOS.
- Windows settings and MSI: shared `HKCU\Software\T-Time` prefs (macOS parity plus
  Latin keyboard layout), TSF reads start mode / layout / precomposed / accents /
  debug log, and `scripts/build-windows-msi.ps1` builds an unsigned WiX MSI that
  installs to Program Files and registers the TIP. CI uploads the MSI artifact.
- Windows TSF: left Shift tap works (Shift is eaten so TSF sees press and release);
  EWTS keys follow the user's Latin layout via `ToUnicodeEx`.
- Linux apt repo: suite **unstable** on GitHub Pages (`gh-pages`), rebuilt from
  release `.deb`s by `scripts/build-apt-repo.sh` / `apt-repo.yml` (signed with
  secret `APT_GPG_PRIVATE_KEY`).
- Linux CI/release: IBus engine and `.deb` build on native **x86_64**
  (`ubuntu-24.04`) and **arm64** (`ubuntu-24.04-arm`); release tags publish both
  `ibus-ttime_*_amd64.deb` and `*_arm64.deb`.
- Linux packaging hygiene: `packaging/VERSION` drives component / Arch / `.deb`
  versions; Policy-shaped `packaging/debian/` (`copyright` with code vs CC
  BY-NC-SA lexicon split, `changelog`, `control`, `rules`, `README.Debian`);
  Arch `license=` notes the NC lexicon. Build with
  `scripts/package-linux-arch.sh` / `scripts/package-linux-deb.sh` via
  `scripts/install-linux-prefix.sh` (`PREFIX` / `DESTDIR`).
- Linux Sanskrit suggestions: loads `iast-lexicon.tsv` (user install:
  `~/.local/share/ttime/`; packages: `/usr/share/ttime/`), attaches when
  Preferences has Sanskrit on (default), and shows candidates through the
  native IBus lookup table in Latin mode (arrows / Tab / click). Accept
  replaces the typed buffer via `delete_surrounding_text`, same composer path
  as macOS/Windows. Pref `sanskrit` in Preferences / `ttime-settings`.
- Linux accents: long-press a Latin letter for IAST variants (same
  `ttime_composer_*` palette as macOS/Windows), drawn with the native IBus
  candidate panel so placement follows the caret on Wayland; arrows / Tab /
  number keys / click; release commits the highlight. Pref `accents`
  (default on) in Preferences / `ttime-settings`.
- Linux mode toolbar: floating GTK4 strip (Tibetan / Latin / Symbols / Stacker /
  Settings) while T-Time is focused when `show_toolbar` is on (Preferences or
  `ttime-settings --set show_toolbar=…`). Focus behaviour follows marinaMoji
  (non-focusable buttons, X11 DOCK hints; on GNOME Wayland the engine prefers
  the X11/XWayland GDK backend so the strip does not steal keys).
- Linux Stacker: custom GTK4 panel over `ttime_stacker_*` (Alt+Shift+` or the
  toolbar button, same as Windows/macOS); consonant / vowel / mark grids, EWTS
  type-ahead, Enter / Insert queues text for focus-return commit; mutually
  exclusive with Symbols.
- Linux Symbols: custom GTK4 grid over `ttime_symbols_model_*` (right-Shift double tap);
  arrows / Tab / Enter / click; Esc closes. Keys are handled in the panel; insert is
  queued and committed when the document regains focus (GNOME/Wayland-safe).
- Linux preferences: GTK4 `ttime-settings` edits start mode and precomposed output in
  `~/.config/t-time/ibus.ini` (shared with the engine); IBus `<setup>` and a desktop
  entry launch it; `--get` / `--set` / `--list` work from the CLI. The engine reloads
  those prefs when a field gains focus.
- Linux IBus engine: `linux/ibus/` builds `ibus-engine-ttime` over `ttime-ffi`, with
  underlined provisional EWTS, commit, Backspace/Escape, the left-Shift Tibetan/Latin
  tap and lock, Symbols, Stacker, accents, and Sanskrit suggestions. One mode lock
  serves every window and is saved in `~/.config/t-time/ibus.ini`. Install with
  `scripts/install-linux-ibus.sh` or the Arch/Debian packages; CI builds the engine
  (`scripts/build-linux-ibus.sh`). Fcitx5 is not included yet.
- Windows text service (TSF), composer only: `windows/tsf/` builds `TTimeTSF.dll` over
  `ttime-ffi`, with underlined provisional EWTS, commit on Space and Return,
  Backspace/Escape, and the left-Shift Tibetan/Latin tap and lock. Register with
  `windows/register.ps1` or the MSI; CI builds the DLL and MSI. Symbols and Stacker
  panels are present. It is registered under Tibetan (PRC), and the mode last chosen (or locked)
  carries over to other applications, through `HKCU\Software\T-Time`.
- The rule for the mode a field starts in (the lock, else the mode last chosen, else the
  start setting) is now in `ttime-core`'s mode lock, shared by macOS and Windows;
  macOS behaves as before.
- macOS: Stacker and Symbols clicks insert into the document even when macOS has
  switched the input method to T-Time's own window; a syllable being typed is committed
  first. The buttons still work from the keyboard and VoiceOver.
- Windows and Linux scaffolds (`windows/`, `linux/`) plus a shared C harness
  (`ffi-smoke/`) that links `ttime-ffi` and types one EWTS syllable. CI builds and runs
  it on Ubuntu and Windows.
- The typing behaviour (composer, long-press accents, Sanskrit suggestions, the Shift-tap
  mode lock and its timing, Stacker and Symbols window state, dictionary term rules) now
  lives in `ttime-core` and reaches the shells through the C interface (`ttime.h`), so
  Windows and Linux versions can share it. The macOS Swift sources are thin wrappers;
  nothing is drawn differently. The key-policy tests run in Rust and again through the
  Swift wrappers.
- The Sanskrit word list is parsed once, in the background, and shared by every window;
  switching apps no longer waits for it.
- Sanskrit word list: five garbled entries (stray half-width Hangul from the corpus data,
  such as `kﾱp`) are removed, and the build script now leaves such lemmas out.
- Symbols: paluta (U+0F85) no longer gets a dotted circle; it is punctuation, not a mark.
- Stacker: switching between precomposed and decomposed output rebuilds the current stack.

## 0.1.0-rc.7

- Fix the release build: the menu-bar icon is a real file again (rc.6's link outside the
  app was rejected by notarization, so rc.6 was never published). The installer puts in the
  mono icon when Brutalist is chosen; changing the style in Settings later does not change it.

## 0.1.0-rc.6


### macOS

- The dictionary page is no longer loaded when T-Time starts: nothing is sent to the
  dictionary's website until you open the Dictionary tab.
- Symbols and Stacker: a long label (the digits) shrinks to fit its cell instead of being
  cut off; the Stacker opens at most 780 pt tall (your own size is remembered, and is now
  saved once when you let go of the resize grip, not on every mouse move).
- **T-Time Tools** companion app (`/Applications/T-Time Tools.app`, same installer
  as the IME): convert between Tibetan and Wylie (EWTS) via the Services menu
  (Auto-convert, Wylie → Tibetan, Tibetan → Wylie) or a converter window with
  Copy. Auto chooses direction from the script. Assign a Services keyboard
  shortcut in System Settings. It is an optional choice in the installer. App
  Intent code is included, but Shortcuts will not list it until a later metadata pass. The IME menu has **Open
  Converter…**, which seeds the window from the selection when the host can
  report it. Batch convert APIs are on the C ABI (`ttime_convert`,
  `ttime_unicode_to_ewts`).
- Symbols, Stacker and Dictionary are now one navigator: the same window width, height and
  position, and the same header (the T-Time title in Brutalist, the three tabs, and the close
  button) on every tab, so switching tabs changes only what is inside and nothing moves under
  the pointer. They are always one column; drag the corner grip to change the height (the
  width is fixed, and the height is never less than the Stacker needs). The two-column layouts
  are no longer used. The Brutalist Stacker has a new picture (`stacker-art-brutal.webp`,
  from `visual_design/reference/stacking-brutal.png`).
- The toolbar's Tibetan and Latin buttons always work. The lock now only stops Shift taps from
  switching; choosing a mode on the toolbar while locked changes it, and the lock holds the mode
  you chose across fields and apps until you unlock.
- Two looks, Bubblegum (pink, the default) and Brutalist (black and white, set in Didot
  with tracked capitals and hairlines). Both follow the system's light and dark mode.
  The installer asks which one; Settings switches between them at any time, and the toolbar,
  Symbols and Stacker redraw at once. The Brutalist toolbar is a slim bar with its own
  logos for light and dark, and the panels use the concrete-wall picture.
- The menu-bar input-source icon follows the look: the colour tile for Bubblegum, a solid
  white pot on a black tile (no outline, so it reads on a light or a dark menu bar) for
  Brutalist, chosen at install time.
- Dictionary tab (third tab beside Symbols and Stacker, a toolbar button, ཚིག, and the shortcut
  Control+Shift+F): shows
  Christian Steinert's online Tibetan-English dictionary (dictionary.christian-steinert.de) in
  a web view. It looks up the selected text, or the syllable before the caret; with neither,
  it opens the dictionary's own page. It needs an internet connection, and opening it sends
  the term to that site; nothing from the dictionary is bundled. Click into the page and it
  takes the keyboard (scrolling, menus, dragging, the search box, Cmd+V); while it has the
  keyboard T-Time passes keys through, so typing there is plain Latin, not EWTS. Esc always
  closes it, and the keyboard goes back to the document's application.
- Brutalist tabs are smaller (16 pt) so three tabs fit beside the title.
- Accent palette in Latin mode: hold a, i, u, r, l, m, h, n, t, d or s (capitals too)
  and a strip of IAST variants opens above the letter (`a` gives `ā`, `s` gives `ś ṣ`).
  Pick with a number key, cycle with Tab then Return or Space, move with the arrow keys,
  or click; letting go of the held key with a variant highlighted picks it. Any other key,
  or Escape, keeps the plain letter. Holding a letter no longer repeats it. On by default;
  switch it off in Settings.
- The Sanskrit suggestion list can be clicked.
- Sanskrit suggestions no longer underline the word being typed. Letters now go straight
  into the document and choosing a suggestion (Tab, click or an accent pick) replaces the
  typed letters, after checking they are still just before the caret; if the caret moved,
  nothing is replaced. Previously the word was marked text, which many applications
  underline and which cannot be turned off from an input method.
- The key log (opt-in) now also records, per key, how long T-Time took and where the time
  went, plus whether suggestions were on and how many were offered. It never records the
  characters typed.
- T-Time now remembers the Tibetan/Latin mode when you switch windows, instead of
  returning to the start mode. A lock still overrides it, and the "starts in" setting
  applies only until the first choice.
- The key log now records whether a keypress is a held-key repeat.
