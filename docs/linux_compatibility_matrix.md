# Linux compatibility matrix and test plan

**Status:** Live, 2 December 2026 (America/New_York). Empty cells are still untested; do not read
blanks as passes. Fill each with a date and a result (pass / partial / fail /
n/a) and a note or link to the evidence.

## 1. Framework × session

| | GNOME Wayland | GNOME X11 | KDE Wayland | KDE X11 | XFCE / Cinnamon / LXQt (X11) | Sway / Hyprland |
|---|---|---|---|---|---|---|
| IBus engine | 2026-11-30 partial (Ubuntu 26.04 VM); 2026-12-02 partial (Debian 13 arm64 GNOME Wayland — accents/Sanskrit spot-check **pass**; LibreOffice Convert selection still a known limit) | 2026-12-01 partial (Debian 13 arm64 GNOME on Xorg, built from source; see apps below) | n/a (not targeted; Fcitx5 is the KDE path) | n/a (not targeted) | not tested by design | experimental |
| Fcitx5 addon | 2026-12-02 pass (Debian 13 arm64 GNOME Wayland; user-local ttime.so + ttime-ui; tester: Daniel — full spot-check reported working; no per-app breakdown) | 2026-12-01 partial (Debian 13 arm64 GNOME on Xorg; see apps below) | 2026-12-01 partial (Fedora 45 arm64; see apps below) | 2026-12-02 partial (Debian 13 arm64 Plasma X11 / plasmax11; LO/Konsole accents + Flatpak Convert **pass** after fixes; Firefox/Chromium/Cursor diacritics + Convert still known limits) | not tested by design | experimental |

### Test scope

Distributions × desktops × compositors is too many combinations to test, and
they are not independent. What changes T-Time's behaviour is:

- the **compositor or window manager** (Mutter, KWin, an X11 window manager):
  which text-input protocol version applications see, and how the `ttime-ui`
  windows behave (focus, dock hints, XWayland);
- the **toolkit** (GTK 3/4, Qt 5/6, Chromium, Firefox): surrounding text,
  preedit and replacement.

The distribution mostly changes library versions and packaging, and a desktop
environment matters only through its compositor. So the plan is:

1. Run the full script (section 2) once per framework and session type in two
   applications, one GTK and one Qt or Chromium. Use the short smoke script
   (type `bkra`, Space, Stacker insert, Dictionary) in the others.
2. Test X11 under Mutter and KWin only. XFCE, Cinnamon and LXQt are plain X11
   with a different window manager; they are listed as not tested by design
   and are expected to follow the X11 results.
3. Test one Debian stable amd64 install of the `.deb` with the smoke script.
   That checks packaging and library versions, not the desktop. Done 2026-12-02 in CI (§3).
4. Sway and Hyprland stay experimental.

Anything outside this scope is a community report, not a release gate.

## 2. Application × protocol

Test the same script in each: type `bkra`, Space, Backspace, Escape, mode toggle,
accent long-press (Latin mode), Sanskrit suggestion, Stacker insert, Symbols
insert, Dictionary word-at-caret, `Ctrl+S` passes through.

| Application | Toolkit / protocol | IBus | Fcitx5 | Notes to watch |
|---|---|---|---|---|
| gedit / GNOME Text Editor | GTK 3 / GTK 4 | 2026-11-30 partial (Wayland); 2026-12-01 pass (X11); 2026-12-02 pass (Debian Wayland Convert) | 2026-12-01 pass (X11); 2026-12-02 pass (Debian GNOME Wayland) | surrounding text provided. Ubuntu 26.04 GNOME Wayland VM: otherwise perfect; **Fail:** sending selection to Dictionary. (For Flatpak gedit on Fcitx5, see Flatpak row). Debian 13 arm64 GNOME on Xorg (2026-12-01 Europe/Paris, GNOME Text Editor 48.3 / GTK 4.18.6, native X11): reported fully working, including accents and Sanskrit suggestions (tester: Daniel; no per-step breakdown recorded). **Dictionary selection → panel:** pass on this X11 path (2026-12-01 Europe/Paris). Versions: GNOME Text Editor 48.3, GtkSourceView 5.16.0. Debian 13 arm64 GNOME on Xorg (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-01 Europe/Paris, tester: Daniel), GNOME Text Editor 48.3: reported **pass** (perfect). Debian 13 arm64 GNOME Wayland (IBus, 2026-12-02 America/New_York, tester: Daniel): Convert and the rest reported fine in gedit / Text Editor (selection → Convert works here). Debian 13 arm64 GNOME Wayland (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-02 America/New_York, tester: Daniel): session reported **pass** (everything working; covered by the §1 Fcitx5 GNOME Wayland cell) |
| Kate / KWrite | Qt 5 / Qt 6 | 2026-11-30 pass (Wayland); 2026-12-01 pass (X11, after engine fix) | 2026-12-01 pass (KDE Wayland); 2026-12-01 partial (GNOME X11) | Fcitx5 needs Qt module on non-KWin/XCB. Ubuntu 26.04 GNOME Wayland VM: full script OK. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): native Wayland KWrite passed full script; X11 Kate (`QT_QPA_PLATFORM=xcb QT_IM_MODULE=fcitx kate`) also passed (see XWayland row for env requirement). Debian 13 arm64 GNOME on Xorg (IBus, 2026-12-01 Europe/Paris, Kate / KF6 Qt6, `QT_IM_MODULE=ibus`): typing worked, but **accent long-press failed** before a fix. Qt on X11 reports a held key as press / release / press / release, so the engine never saw a "key already down" repeat. Fixed by holding a plain key's release back 25 ms and dropping it if the same key is pressed again (`linux/ibus/src/engine.c`). After the fix accents and Sanskrit suggestions pass. Kate sends no surrounding text until asked; the engine now asks on focus-in. Debian 13 arm64 GNOME on Xorg (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-01 Europe/Paris, tester: Daniel), Kate 25.04.3: reported perfect except **no diacritics** (accents). Sanskrit/other behaviour was not separately called out |
| Firefox | GTK, Wayland native / X11 | 2026-11-30 pass (Wayland); 2026-12-01 pass (X11) | 2026-12-01 partial (KDE Wayland); 2026-12-01 pass (GNOME X11); 2026-12-02 partial (Plasma X11) | text-input v3. Ubuntu 26.04 GNOME Wayland VM: full script OK after Dictionary compose-into-#q; search box no longer flips to EWTS key after lookup. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): **Known limits:** selected-word Dictionary pickup still fails; Sanskrit autosuggest still appends at the start of the Google search box only (later words OK). Debian 13 arm64 GNOME on Xorg (IBus, 2026-12-01 Europe/Paris, Firefox 153.8.0esr X11): reported perfect (tester: Daniel; no per-step breakdown recorded). Debian 13 arm64 GNOME on Xorg (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-01 Europe/Paris, tester: Daniel), Firefox 153.8.0esr: reported **pass** (perfect). Debian 13 arm64 Plasma X11 (Fcitx5, 2026-12-02 America/New_York, tester: Daniel): **no diacritics**; **Convert can’t find selection** (empty Converter) — **known limit** (selection range / surrounding text on this path; empty→window is correct) |
| Chromium / Chrome | Ozone Wayland, X11 | 2026-11-30 pass (Wayland); 2026-12-01 partial (X11; EWTS / Symbols / Stacker / Dictionary work; accents and Sanskrit are a known limit) | 2026-12-01 pass (KDE Wayland); 2026-12-01 partial (GNOME X11); 2026-12-02 partial (Plasma X11) | text-input version flag; `--gtk-version=4`. Ubuntu 26.04 GNOME Wayland VM: full script OK. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): passed full script. Debian 13 arm64 GNOME on Xorg (IBus, 2026-12-01 Europe/Paris), **Chromium 156.0.8078.114** (`chromium` Debian package, default X11 / Ozone, **no** `--gtk-version=4` or other IM flags), tester: Daniel: EWTS typing, Symbols insert (after the engine defers a queued panel insert by 40 ms; before that, Chromium showed nothing), Stacker insert, and Dictionary all work. **Known limit:** accents (long press) and the Sanskrit helper do not work. An engine log showed the context that received the keys advertised IBus capabilities `0x9` (no `IBUS_CAP_SURROUNDING_TEXT`) and `set_surrounding_text` never arrived, so replacement is unavailable (the same gate as terminals; not caused by the 2026-12-01 engine change, since the capability bit alone was already missing). Chromium also switches focus between two input contexts for a few milliseconds around each focus-in, which is why an immediate panel commit was lost. Not tried: `--gtk-version=4` under X11 as a workaround for accents and Sanskrit. Debian 13 arm64 GNOME on Xorg (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-01 Europe/Paris, tester: Daniel), Chromium 156.0.8078.114: **no diacritics, no Sanskrit autosuggest** (same shape as IBus on this host). Debian 13 arm64 Plasma X11 (Fcitx5, 2026-12-02 America/New_York, tester: Daniel): **no diacritics**; **Convert can’t find selection** — **known limit** (no surrounding-text replace / selection range; same Chromium shape) |
| Electron app (VS Code / Cursor) | Chromium | 2026-11-30 pass (Wayland); 2026-12-01 partial (X11, Cursor) | 2026-12-01 partial (GNOME X11, Cursor); 2026-12-02 partial (Plasma X11, Cursor) | same as Chromium. Ubuntu 26.04 GNOME Wayland VM: full script OK in Cursor, including selected text → Dictionary. Debian 13 arm64 GNOME on Xorg (IBus, 2026-12-01 Europe/Paris), **Cursor 3.32.24** (`35373c21b6adbc9abeeaff77fdc78e2c008ba8a0`, arm64, default launch, no special Electron/IM flags): same limits as Chromium on this path (accents and Sanskrit unavailable; EWTS / panel behaviour matches Chromium). Debian 13 arm64 GNOME on Xorg (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-01 Europe/Paris, tester: Daniel), Cursor 3.32.24: **no diacritics, no Sanskrit autosuggest** (same as Chromium on this path). Debian 13 arm64 Plasma X11 (Fcitx5, 2026-12-02 America/New_York, tester: Daniel), Cursor: **no diacritics**; **Convert can’t find selection** — **known limit** (Chromium/Electron shape) |
| LibreOffice Writer | VCL (GTK / Qt / gen) | 2026-11-30 partial (Wayland); 2026-12-01 pass (X11); 2026-12-02 partial (Debian Wayland Convert) | 2026-12-01 pass (KDE Wayland / GNOME X11); 2026-12-02 pass (Plasma X11 accents, after fix) | surrounding text; underline attribute. Ubuntu 26.04 GNOME Wayland VM: otherwise perfect; **Fail:** sending selection to Dictionary. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris, KF6/Qt6 VCL): passed full script. Debian 13 arm64 GNOME on Xorg (IBus, 2026-12-01 Europe/Paris), **LibreOffice Writer 26.8.3.1**: reported perfect after a stacking fix. Double-tap Right Shift first opened the Symbols / Stacker / Dictionary panel **behind** LibreOffice (Mutter focus-stealing prevention: the engine shows it from a key event with no user timestamp). Fixed in `linux/ui/navigator.c` by presenting with a fresh server time, requesting `_NET_WM_STATE_ABOVE` and raising the window (X11 only). **Dictionary selection → panel:** pass. Symbols insert still works after the 40 ms panel-insert deferral (regression check with Kate 25.04.3 and GNOME Text Editor 48.3). Debian 13 arm64 GNOME Wayland (IBus, LibreOffice Writer **26.8.3.1**, gtk3 VCL, 2026-12-02 America/New_York, tester: Daniel): **Known limit — Convert does not pick up the selected text** (opens an empty Converter window). Same root cause as the Ubuntu Wayland Dictionary selection miss: on Wayland, surrounding text often has no selection range (`cursor == anchor`), so in-place Convert cannot see the highlight (see also [ibus#2760](https://github.com/ibus/ibus/issues/2760)). **Empty → Converter window is the correct fallback** (`convert_selection_in_place`: no clipboard/primary invent for Convert; Dictionary may still use `wl-paste --primary`). Not a small T-Time bug — needs better selection from the client / Wayland text-input path. X11 on this host remains pass for Convert / Dictionary selection. Debian 13 arm64 Plasma X11 (Fcitx5, 2026-12-02 America/New_York, tester: Daniel): diacritics failed until the Fcitx5 25 ms key-release hold (IBus parity); **re-test pass** after `fcitx5 -r` |
| Terminals (GNOME Terminal, Konsole, Alacritty, kitty) | GTK / Qt / winit | 2026-11-30 partial (Wayland); 2026-12-01 partial (GNOME Terminal, X11) | 2026-12-01 pass (KDE Wayland); 2026-12-01 partial (GNOME Terminal + nano, X11); 2026-12-02 pass (Konsole accents, Plasma X11, after fix) | preedit placement; some terminals ignore IM. Ubuntu 26.04 GNOME Wayland VM: EWTS typing works but feels wonky. **Expected n/a (IBus):** no diacritic long-press, no Sanskrit helper — terminals rarely expose surrounding-text replace (`can_replace`), so those features stay off by design (`composer_host.c`). nano: same. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris, Konsole & `nano`): passed within terminal limits, plus diacritics and Sanskrit autosuggest. Debian 13 arm64 GNOME on Xorg (IBus, 2026-12-01 Europe/Paris, GNOME Terminal / VTE via ibus-gtk3): EWTS typing works; **known limit:** accents and the Sanskrit helper are off. ibus-gtk3 advertises `IBUS_CAP_SURROUNDING_TEXT` on X11, but VTE never sends surrounding text and ignores delete-surrounding, so the helper used to append the whole word after the typed stem (`ananānanda`). The engine now enables replacement only after the client actually sends `set_surrounding_text`, so these features stay off in VTE (same outcome as Wayland terminals) and no text doubles. Debian 13 arm64 GNOME on Xorg (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-01 Europe/Paris, tester: Daniel), GNOME Terminal + nano: EWTS and the rest work; **no diacritics, no Sanskrit autosuggest**. Debian 13 arm64 Plasma X11 (Fcitx5, 2026-12-02 America/New_York, tester: Daniel), Konsole: Sanskrit autosuggest OK; diacritics failed until the 25 ms release hold; **re-test pass** after `fcitx5 -r` |
| Text editors (Emacs, Vim in terminal, gvim) | various | | | Emacs has its own IM. nano: see Terminals |
| Flatpak app (any of the above) | sandbox | 2026-11-30 fail (WPS 365, Wayland); 2026-12-01 pass (gedit, X11) | 2026-12-01 pass (gedit, KDE Wayland); 2026-12-01 pass (gedit, GNOME X11); 2026-12-02 pass (gedit Convert, Plasma X11, after fix) | IM portal / socket access. Ubuntu 26.04 GNOME Wayland VM, `cn.wps.wps_365`: **Fail** — Tibetan preedit invisible until focus/mode change; Symbols insert only appears on mode change; diacritics absent; Sanskrit accept doubles the stem (`bod` + Bodhisattva → `bodbodhisatva`, no surrounding-text replace). Likely WPS + Flatpak weak IM / no `can_replace`, not a T-Time-only bug. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): Flatpak `org.gnome.gedit` passed full script. Debian 13 arm64 GNOME on Xorg (IBus, 2026-12-01 Europe/Paris, Flatpak **org.gnome.gedit 51.1** / `aarch64/stable`, Flathub): reported pass (tester: Daniel; no per-step breakdown recorded). Only gedit was tried on this path; WPS 365 and other Flatpak apps were not re-tested on X11. Debian 13 arm64 GNOME on Xorg (Fcitx5 5.1.12, user-local ttime.so + ttime-ui, 2026-12-01 Europe/Paris, tester: Daniel), Flatpak org.gnome.gedit 51.1: reported **pass** (perfect; needed `--talk-name` to the Fcitx portal). Debian 13 arm64 Plasma X11 (Fcitx5, 2026-12-02 America/New_York, tester: Daniel), Flatpak gedit: Convert first **ate** the selection (in-place delete+commit drop under Flatpak/X11); mitigation seeds the Converter for sandboxed/`dbus` clients instead — **re-test pass** after `fcitx5 -r` |
| XWayland application | X11 over Wayland | 2026-11-30 partial | 2026-12-01 pass (Kate, with `QT_IM_MODULE=fcitx`) | positioning of chrome. Ubuntu 26.04 GNOME Wayland VM, `GDK_BACKEND=x11 gedit`: same as Wayland gedit — otherwise perfect; **Fail:** selection → Dictionary. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): `QT_QPA_PLATFORM=xcb QT_IM_MODULE=fcitx kate` passed. Without `QT_IM_MODULE=fcitx` (or `QT_IM_MODULES="wayland;fcitx;ibus"`), XCB Kate bypasses Wayland `text-input` and receives no IM/toolbar — expected Qt6/KDE environment routing, not a T-Time addon bug |

Not yet tested on this Debian 13 arm64 VM: Emacs / Vim / gvim; Flatpak apps other than gedit. (The Debian amd64 `.deb` is covered by CI, §3.)

**Fcitx5 Plasma X11 fixes (2026-12-02 America/New_York):** LibreOffice / Konsole diacritics (25 ms release hold) and Flatpak gedit Convert (Converter seed for sandboxed/`dbus` clients) — **re-test pass** (tester: Daniel). Remaining known limits on that session: Firefox / Chromium / Cursor diacritics and Convert selection.

**Re-test needed on Wayland:** the 2026-11-30 Ubuntu 26.04 Wayland IBus cells predate the 2026-12-01 engine changes (accents and Sanskrit replacement now require the client to send surrounding text; plain key releases are held back 25 ms). Debian 13 arm64 GNOME Wayland (IBus, 2026-12-02 America/New_York, tester: Daniel): **accents and Sanskrit spot-check pass** (Latin long-press + Sanskrit suggestions). gedit Convert OK; LibreOffice Convert selection still fails (documented above). Debian 13 arm64 GNOME Wayland (**Fcitx5**, same day): session **pass** (see §1).

Toolkit coverage: GTK 3, GTK 4, Qt 5, Qt 6. Wayland native and XWayland are
tested separately. Cross-app font note (Fedora 45, 2026-12-01 Europe/Paris):
under Fedora's default `Jomolhari` Tibetan fallback, `བོ` sits noticeably high
on the line across applications (T-Time's Dictionary `#q` pins bundled `Noto
Serif Tibetan` for its own UI only; system fontconfig was not modified).

## 2a. Application versions and Chromium / Electron flags

Collected on the Debian 13 arm64 GNOME on Xorg host (`~/code/ttime`) that ran
the 2026-12-01 IBus and Fcitx5 X11 sessions; package versions re-checked
2026-12-02 America/New_York. Framework versions on that host: **IBus 1.5.32**,
**Fcitx5 5.1.12**, **Qt 6.8.2**.

| Application | Debian 13 arm64 (this host) | Fedora 45 arm64 (KDE Wayland, 2026-12-01) | Ubuntu 26.04 (GNOME Wayland VM, 2026-11-30) |
|---|---|---|---|
| GNOME Text Editor | **48.3** (GTK **4.18.6**, GtkSourceView **5.16.0**) | not recorded | not recorded |
| Kate / KWrite | **25.04.3** (KF6 / Qt **6.8.2**) | not recorded (KWrite + XCB Kate tested) | not recorded |
| Firefox | **153.8.0esr** (`firefox-esr`) | not recorded | not recorded |
| Chromium | **156.0.8078.114** (`chromium` Debian package) | not recorded | not recorded |
| Cursor (Electron) | **3.32.24** (`35373c21b6adbc9abeeaff77fdc78e2c008ba8a0`, arm64) | not tested on that session | not recorded (Cursor used; build id not written down) |
| LibreOffice Writer | **26.8.3.1** | not recorded (KF6/Qt6 VCL path) | not recorded |
| GNOME Terminal | **3.56.2** (VTE **0.80.1**) | n/a (Konsole + `nano` used; versions not recorded) | not recorded |
| nano | **8.4** | not recorded | not recorded |
| Flatpak org.gnome.gedit | **51.1** (`aarch64/stable`, Flathub) | Flatpak gedit tested; version not recorded | n/a (WPS 365 Flatpak tried instead) |

**Chromium / Electron launch flags (as actually run)**

| App | How it was launched | Flags / env |
|---|---|---|
| Chromium (Debian X11, IBus and Fcitx5) | Desktop / `/usr/bin/chromium` (`Exec=/usr/bin/chromium %U`) | **Default** X11 / Ozone. **No** `--gtk-version=4`, **no** `--ozone-platform=…`, **no** other IM-related argv. Accents and Sanskrit stay unavailable on this path (no surrounding text). `--gtk-version=4` under X11 was **not tried**. |
| Cursor (Debian X11, IBus and Fcitx5) | Desktop / `/usr/share/cursor/cursor` (default `.desktop` `Exec`) | **Default** launch. **No** special Electron argv and **no** IM-related env overrides for the app. Same accent / Sanskrit limits as Chromium on this host. |
| Kate (Debian X11, IBus) | `kate` with session `QT_IM_MODULE=ibus` | No extra argv. |
| Kate XWayland (Fedora 45 KDE Wayland, Fcitx5) | `QT_QPA_PLATFORM=xcb QT_IM_MODULE=fcitx kate` | Required for XCB Kate under Plasma Wayland; native Wayland KWrite used the session default (no extra flags). |
| Flatpak gedit (Debian X11, Fcitx5) | `flatpak run` with portal talk-names | `--talk-name=org.freedesktop.portal.Fcitx` (and usually `org.fcitx.Fcitx5`). |

Ubuntu 26.04 Wayland Chromium / Cursor were also run with stock desktop launches (no special flags recorded). Exact package versions from that VM were not written down at the time.

## 2b. Direct schemes × Latin layout (spot check)

Not an application matrix cell: this checks issue #16 (physical key + modifiers)
on one IBus host. Empty = not tried.

| Scheme | Latin XKB | Host | Result |
|---|---|---|---|
| Dzongkha | US Dvorak | Debian 13 arm64 GNOME Xorg, IBus, 2026-12-01 America/New_York | **pass** — physical first row; Shift tap; §/±; Ctrl passthrough; AltGr option / option-shift after `lv3:ralt_switch` |
| Tibetan – PRC | US Dvorak | same | **pass** — base-row sweep; M-prefix latch (M then `,` → `ྠ`) |
| Tibetan – PRC (ASCII numbers) | | | not tested live |
| Tibetan – Otani | US Dvorak | same | **pass** — base E/D/C/B rows; shift samples (number row, T/P, bottom row `ཞཛྷཆཚབྷ༏`); minor double-taps only. Caps→Latin not tried |
| Tibetan – QWERTY | | | not tested live (table shares much with Otani; optional) |
| EWTS | US Dvorak | same | **pass** — types by Dvorak letter labels (expected) |

## 3. Distribution × arch

| Distribution | amd64 | arm64 | Packages tested |
|---|---|---|---|
| Debian stable (current) | 2026-12-02 pass (CI, `debian:stable` container, run 46888622064: `ibus-ttime` and `fcitx5-ttime` `.deb` files built, lintian clean against the known list, install / remove / purge, and the headless IBus and Fcitx5 smoke tests with EWTS, QWERTY and Dzongkha). The smoke tests drive the engines that went into the `.deb`, not the installed package; the install step covers the package. No desktop session |  2026-12-01 partial (Debian 13 **arm64**, GNOME on Xorg; user-local source install OK; **`ibus-ttime_0.1.0-1_arm64.deb`** built with `scripts/package-linux-deb.sh`, headless IBus smoke OK against the packaged engine, and **`sudo apt install ./build/linux/ibus-ttime_0.1.0-1_arm64.deb`** succeeded — `dpkg` shows `ii ibus-ttime 0.1.0-1 arm64`, engine at `/usr/libexec/ibus-engine-ttime`, no `~/.local` shadow, `ibus list-engine` shows `ttime`, 2026-12-01 Europe/Paris. the Debian **amd64** `.deb` and smoke run is in the amd64 column) | `.deb` |
| Debian unstable | | | `.deb` |
| Ubuntu LTS (and current) | 2026-11-30 partial (26.04 GNOME Wayland; IBus — see app rows) | | `.deb` (CI runs on 24.04) |
| Fedora current | | 2026-12-01 partial (Fedora 45 KDE Wayland; Fcitx5 — see app rows) | build from source; RPM later |
| Arch / CachyOS | | | PKGBUILD |
| Flatpak runtime | | | companion only |

## 4. Automation

| Layer | Tool | Runs in CI? |
|---|---|---|
| Core | `cargo test --workspace` | Yes |
| FFI | `ffi-smoke` | Yes |
| Host contract (scripted key traces) | new, headless | Proposed |
| IBus engine against a headless ibus-daemon with a scripted client | `ibus-daemon`, a test client | Proposed (spike) |
| Fcitx5 | `fcitx5` with a dummy frontend | Proposed (spike) |
| GUI behaviour in applications | manual checklist, then Xvfb/virtual Wayland compositor where possible | No |
| Package install/remove/upgrade | `autopkgtest`, `piuparts` | Proposed |
| Lint | `lintian` | Proposed |

Manual testing remains the only way to check preedit rendering in real
applications. The checklists in `linux/README.md` are the starting scripts.

## 5. Support-tier rule

A configuration moves from experimental to community when two people have
tested it in two applications with dated evidence; to official when CI or a
maintainer can reproduce it on demand.

Primary targets (the two combinations the tests above were run on):

- IBus on GNOME Wayland (Ubuntu 26.04)
- Fcitx5 on KDE Wayland (Fedora 45)

**Minimum Fcitx5 version:** **5.1.12** (oldest verified; Debian 13 arm64 GNOME
on Xorg, 2026-12-01 Europe/Paris). Packaging Depends / Arch / Fedora Requires
and `find_package(Fcitx5Core 5.1.12)` match this floor. Older Fcitx5 is
unsupported / untested.

IBus on GNOME Xorg (Debian 13 arm64, 2026-12-01 Europe/Paris) has also been run by one tester; it is experimental until a second person confirms it.

Fcitx5 on GNOME Xorg (Debian 13 arm64, 2026-12-01 Europe/Paris) was run by the same tester after masking GNOME's IBus user service; it is experimental until a second person confirms it.

Fcitx5 on GNOME Wayland (Debian 13 arm64, 2026-12-02 America/New_York) was run by the same tester (user-local addon; IBus GNOME service masked); it is experimental until a second person confirms it.

Fcitx5 on Plasma X11 (Debian 13 arm64, 2026-12-02 America/New_York) is **partial**: LibreOffice/Konsole accents and Flatpak gedit Convert **pass** after the same-day engine fixes; Chromium/Firefox/Cursor diacritics + Convert selection remain known limits.

Each has been run by one tester, so under this rule they remain experimental
until a second person confirms them. Everything else is untested or planned
as in section 1.
