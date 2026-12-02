# Linux engines (IBus + Fcitx5)

T-Time on Linux links `ttime-ffi` through shared hosts in `linux/common/`.
**IBus** (GNOME and other IBus desktops) is the full frontend: EWTS composition
(underlined preedit, commit on Space/Return, Backspace/Escape, Tibetan/Latin via
left-Shift tap), a floating **toolbar**, custom GTK4 **Symbols** / **Stacker** /
**Dictionary** panels, and Latin **accents** plus **Sanskrit suggestions** via the
native IBus candidate panel. **Fcitx5** has the same composition, candidates, floating chrome, and
Preferences app — but the GTK chrome runs in a separate **`ttime-ui` helper**
process (Unix-socket NDJSON), so a panel crash cannot take down fcitx5 and the
addon does not need a GLib main loop. Live Fcitx5 testing on KDE Plasma Wayland
is underway (see `docs/linux_compatibility_matrix.md`).

Floating UI talks to the IME through `TTimeHost` (`linux/common/host.h`), not
through IBus types. IBus hosts the panels in-process; Fcitx5 hosts them in
`ttime-ui`.

| Path | Role |
|---|---|
| `linux/ibus/` | IBus engine (`ibus-engine-ttime`; GTK in-process) |
| `linux/fcitx5/` | Fcitx5 addon (`ttime.so`: composer, candidates, IPC client) |
| `linux/ttime-ui/` | Out-of-process GTK helper for Fcitx5 (toolbar / panels) |
| `linux/ui/` | Floating toolbar and navigator (GTK4; shared via `TTimeHost`) |
| `linux/common/` | Prefs, `composer_host`, `lexicon_host`, `TTimeHost`, keynorm, `ui_ipc` |
| `scripts/build-linux-ibus.sh` | Build `ttime-ffi` + IBus engine |
| `scripts/install-linux-ibus.sh` | Install IBus into `~/.local` |
| `scripts/build-linux-fcitx5.sh` | Build `ttime-ffi` + Fcitx5 addon + `ttime-ui` |
| `scripts/install-linux-fcitx5.sh` | Install Fcitx5 addon + helper into `~/.local` |
| `scripts/install-linux-fcitx5-prefix.sh` | Fcitx5 `PREFIX` / `DESTDIR` layout (packaging) |
| `scripts/package-linux-fcitx5-deb.sh` | Build `fcitx5-ttime_*.deb` |
| `scripts/package-linux-fcitx5-arch.sh` | Build `fcitx5-ttime-*.pkg.tar.zst` |

Engine name: `ttime` (bus name `org.freedesktop.IBus.TTime`). EWTS uses Latin
letters as keysyms (`b`, `k`, `r`, `a`, …). Direct schemes (Dzongkha, PRC, Otani,
Tibetan QWERTY) use **physical** keys. The component uses
`<layout>default</layout>` so it keeps whatever XKB layout you switched from
(QWERTY, Dvorak, …)—same idea as Mozc/Rime. Switch to T-Time from the layout
you want for EWTS letters; for Dzongkha/PRC/Otani the key *positions* matter, not
the Latin labels. On many US keyboards, enable **Right Alt as AltGr**
(`lv3:ralt_switch`) before testing Dzongkha option layers.

## Prerequisites

- Linux with IBus (GNOME on Wayland is the intended first target)
- [Rust](https://rustup.rs/) (stable)
- A C11 compiler (`cc`)
- Development packages, e.g. Debian/Ubuntu:

```sh
sudo apt install build-essential pkg-config libibus-1.0-dev libgtk-4-dev libjson-glib-dev libsoup-3.0-dev libwebkitgtk-6.0-dev
```

Fedora: `ibus-devel gtk4-devel json-glib-devel libsoup3-devel webkitgtk6.0-devel`. Arch: `ibus gtk4 json-glib libsoup3 webkitgtk-6.0`.

## Build

```sh
scripts/build-linux-ibus.sh
```

Output:

- `build/linux/ibus-engine-ttime`
- `build/linux/ttime.xml` (the exec path points at the build tree)

CI builds on native **x86_64** (`ubuntu-24.04`) and **arm64** (`ubuntu-24.04-arm`),
uploads the binaries and a `.deb` for each, and does not start IBus. Release tags
publish both `.deb` files.

## Install (user-local)

```sh
scripts/install-linux-ibus.sh
```

That installs under `~/.local` (`libexec`, `share/ibus/component`,
`share/applications`, `share/ttime`). Kill any running `ibus-engine-ttime` (or
`ibus restart`) so the new binary loads. If `ibus list-engine | grep -i ttime`
shows nothing, point IBus at the user component dir with `IBUS_COMPONENT_PATH`
(it replaces the search path, so include the system folder too, for example
`/usr/share/ibus/component:$HOME/.local/share/ibus/component`), or use a system
package below.

On GNOME (tested on Debian 13, GNOME on Xorg) IBus is a systemd **user service**
(`org.freedesktop.IBus.session.GNOME.service`), so a variable exported in a shell
never reaches it, and IBus also keeps a registry cache (`~/.cache/ibus/bus/registry`)
that predates your install. Set the variable where the session reads it, rebuild the
cache, then log out and in:

```sh
mkdir -p ~/.config/environment.d
echo 'IBUS_COMPONENT_PATH=/usr/share/ibus/component:%h/.local/share/ibus/component' \
  > ~/.config/environment.d/ibus-ttime.conf
IBUS_COMPONENT_PATH=/usr/share/ibus/component:$HOME/.local/share/ibus/component ibus write-cache
```

Without logging out, you can start a daemon yourself with the same variable set
(`ibus-daemon -drx --replace --cache=refresh`). Avoid running `ibus restart` and a
manual `ibus-daemon` together: the service refuses to start when another daemon owns
the session. A system package avoids all of this.

Then add the input source:

1. Settings → Keyboard → **Input Sources** → Add → look for **T-Time** / Tibetan
2. Or: `ibus list-engine | grep -i ttime` then enable it in your desktop’s IME UI

## Packages (system-wide)

System installs put the engine in `/usr/libexec`, the component in
`/usr/share/ibus/component` (where IBus looks by default), and the lexicon in
`/usr/share/ttime/`. Prefer one install method: if you previously used
`~/.local`, remove that engine and component so they do not shadow the package.

The version is `Cargo.toml`'s (a release sets it from the tag). Metadata and licence split (code vs
NC lexicon) live under `packaging/`; see `packaging/README.md`.

**Arch / CachyOS** (`packaging/arch/`):

```sh
scripts/package-linux-arch.sh
sudo pacman -U build/linux/ibus-ttime-*.pkg.tar.zst
```

Releases carry the built `ibus-ttime-*.pkg.tar.zst` and `fcitx5-ttime-*.pkg.tar.zst` (x86_64):
`sudo pacman -U ./ibus-ttime-….pkg.tar.zst`. Install one frontend; they conflict.

**Fedora** (`packaging/fedora/`): releases carry `ibus-ttime-*.rpm` and `fcitx5-ttime-*.rpm`
(x86_64 and aarch64) and a `.src.rpm` for COPR or `mock`: `sudo dnf install ./ibus-ttime-….rpm`.
Install one frontend; they conflict. The non-commercial Sanskrit word list is the separate
`…-data-sanskrit` RPM and is not installed by default.

**Debian / Ubuntu** (Policy-shaped files in `packaging/debian/`):

```sh
scripts/package-linux-deb.sh
sudo apt install ./build/linux/ibus-ttime_*.deb
```

**Apt repo (unstable):** after releases are published (and Pages points at
`gh-pages`), subscribe with:

```sh
curl -fsSL https://ttime-ime.github.io/ttime/gpg.key \
  | sudo gpg --dearmor -o /usr/share/keyrings/ttime-archive-keyring.gpg
echo 'deb [signed-by=/usr/share/keyrings/ttime-archive-keyring.gpg] https://ttime-ime.github.io/ttime unstable main' \
  | sudo tee /etc/apt/sources.list.d/ttime.list
sudo apt update && sudo apt install ibus-ttime
```

Details and the signing-key secret: `packaging/README.md`.

Both package scripts call `scripts/install-linux-prefix.sh` with `PREFIX=/usr`
and `DESTDIR`. These are upstream packages, not an official Debian upload
(lexicon is CC BY-NC-SA 3.0).

## Preferences

Open **Preferences** from the input menu (GNOME top-bar indicator, or the IBus
panel — an engine menu item that launches `ttime-settings`), or run
`ttime-settings` / the “T-Time Preferences” app. The same menu also has
**Show Toolbar**.

| Preference | Effect |
|---|---|
| T-Time starts in | Tibetan or Latin when a field gains focus and no mode is locked |
| Look of toolbar and panels | Bubblegum (pink), Brutalist (black and white), GreenTea (white and green) or Vessel (cream and red), same as macOS |
| Output form | Normalised (default) or precomposed compatibility code points |
| Sanskrit suggestions | IAST completions from the bundled lexicon |
| Accents on long press | In Latin mode, hold a letter for IAST variants (ā, ṛ, …) |
| Show floating toolbar | Mode, lock, Symbols, Stacker, Dictionary, Convert while T-Time is focused |
| Log keys (debug) | Extra key logging |

The window is laid out like macOS Settings: the settings on the left and, on the
right, an **About** column in the current look (wordmark, illustration, and for
GreenTea and Vessel their words; then version, platform, links, licences, uninstall
directions and acknowledgements). Below 760 px wide the column moves into an
“About T-Time…” window. The pictures are in `linux/settings/assets/` (JPEG copies of
the macOS `about-*.webp` and PNG renders of the GreenTea and Vessel wordmark PDFs; the
build and install scripts copy them next to the other artwork).

Changes are saved to `~/.config/t-time/ibus.ini`. Style and Show Toolbar apply as
soon as you change them (the engine watches the file). Typing options take effect
the next time a field gains focus. The shared Symbols / Stacker / Dictionary
window is borderless: drag empty chrome to move it, and the corner grip
(bottom-right) to resize width and height.

From a terminal (same file):

```sh
ttime-settings                    # window
ttime-settings --list
ttime-settings --get start
ttime-settings --set start=latin
ttime-settings --set style=brutal
ttime-settings --set debug_keys=on
```

`ibus-engine-ttime --get / --set / --list` still works the same way. Binaries are
in `~/.local/libexec/` after a user-local install, `/usr/libexec/` from a package.

## Test checklist

| Action | Expected |
|---|---|
| Type `bkra` | Tibetan preedit (underlined) |
| Space | Commits `བཀྲ་` |
| Backspace | Edits the preedit |
| Escape | Cancels the preedit |
| Left Shift tap | Toggles Tibetan / Latin (double tap locks) |
| Right Shift double tap | Opens / closes the tab you used last (Symbols, Stacker or Dictionary); the Dictionary looks up the word at the caret (or the selection) |
| Toolbar buttons | Tibetan / Latin, lock, Symbols, Stacker, Dictionary, Convert `A་` (if Show Toolbar is on) |
| Convert: select Wylie or Tibetan, click `A་` | Replaces the selection in place when the app gives surrounding text; otherwise opens the Converter window |
| Convert: empty selection, click `A་` | Opens the Converter window (does not invent input from the clipboard) |
| `ttime-settings --convert` / `ttime-ui --convert` | UTF-8 stdin → stdout (optional `--to-tibetan` / `--to-wylie`) |
| Input menu: Show Toolbar off / on | Toolbar hides / reappears at once |
| Input menu: Start In ▸ Latin, then focus another field | Starts in Latin (no mode locked) |
| Latin mode: hold a / i / u / r / … | IBus accent candidates; arrows / Tab / 1–9; release commits |
| Latin mode: type a Sanskrit stem (e.g. `dhar`) | IBus suggestion list; arrows / Tab / click accept |
| Symbols: arrows / Page Down / Enter / click | Move, change category, insert |
| Stacker: click letters / type EWTS / Enter | Build a stack and insert |
| Dictionary: type Wylie / Return / click Tibetan | Look up a word |
| Dictionary: + / Add note / click your entry | Personal lexicon (SQLite under `~/.local/share/ttime/`) |
| Symbols, Stacker or Dictionary: Tab, or click a tab | The next tab, in the same window |
| Symbols, Stacker or Dictionary: Esc or × | Close |
| Switch to another window | Starts in the mode last chosen, or the locked mode |
| Ctrl+S, Alt+F, … | Reach the application |
| Latin mode | ASCII passes through |

In-place conversion depends on the app reporting its selection through surrounding text.
Apps that report none, or only a caret (no selection range), always open the Converter
window; so does a click while T-Time still has pending (uncommitted) text, or on Fcitx5
when the text is only the cached copy. In those cases the selection, when T-Time could
read it, is placed in the window as input; copy the result back. Convert never seeds
from the clipboard or primary selection on purpose (unlike Dictionary’s optional
`wl-paste --primary` fallback): an empty selection must open a blank Converter.

**Known limit (IBus, GNOME Wayland):** LibreOffice Writer often does not expose the
highlight as a surrounding-text selection range, so Convert opens empty even when
text is selected (Debian 13 arm64, Writer 26.8.3.1, 2026-12-02 America/New_York).
gedit / GNOME Text Editor on the same session can still feed Convert. On X11,
LibreOffice selection → Convert works. Paste into the Converter or convert on X11
when you need that path.

Try gedit or LibreOffice (X11) for in-place Convert. The Dictionary finds the word
at the caret from IBus’s surrounding text when the app gives it; in an application
that doesn’t (Firefox on Wayland often doesn’t; LibreOffice on Wayland may miss the
selection), type into the panel search box. Steinert entries come from his API
(libsoup); personal entries and notes are in
`~/.local/share/ttime/user-lexicon.sqlite` and are drawn by the shared HTML page in
WebKitGTK (`linux/ui/dictionary_panel.c`). That WebView has its input method turned
off on purpose (otherwise focusing the search field would call back into T-Time and
crash). Typing still goes through T-Time: EWTS composition writes Tibetan into `#q`
via JavaScript, same as typing into a document.

Accents and Sanskrit suggestions use IBus’s built-in candidate panel (the same
popup Mozc and pinyin use), which GNOME positions from relative caret
coordinates that custom engine windows never see on Wayland.

On Wayland (GNOME, KDE, etc.) when XWayland (`DISPLAY`) is available, the engine
prefers the X11 (XWayland) GDK backend for the floating toolbar / Symbols /
Stacker—same idea as marinaMoji—so those can stay above apps without grabbing
keyboard focus, falling back to Wayland if X11 cannot connect.

## Mode memory and prefs file

One engine process serves every window, and the mode lock is shared by all of them,
so a lock or the mode last chosen carries over, as on macOS. State and preferences
live in `~/.config/t-time/ibus.ini`:

```ini
[mode]
lock=-1          ; -1 none, 0 Tibetan, 1 Latin (runtime)
last=0
start=0          ; 0 Tibetan, 1 Latin (input menu: Start In)

[output]
precomposed=false

[ui]
show_toolbar=true
style=bubblegum     ; or brutal, greentea, vessel or killme
toolbar_x=0         ; written when you drag the bar (screen pixels)
toolbar_y=0

[input]
accents=true
sanskrit=true

[debug]
keys=false
```

Sanskrit suggestions load `iast-lexicon.tsv` from next to the engine binary, or from
`~/.local/share/ttime/` after `scripts/install-linux-ibus.sh`. The list is parsed once
in a background thread when the engine starts (about 3.5 MB on disk).

The start-mode rule is the core's `ttime_mode_lock_mode_on_focus`.

## FFI smoke (no IME)

```sh
scripts/build-ffi-smoke.sh
./build/ffi-smoke
```

## Fcitx5

For KDE Plasma and other Fcitx5 sessions. Same EWTS rules, Shift mode, floating
toolbar, Symbols / Stacker / Dictionary, and prefs file (`~/.config/t-time/ibus.ini`)
as IBus. Accents and Sanskrit suggestions use fcitx5’s candidate panel (arrows /
Tab / click; the accent strip also numbers its variants 1–9).

The addon (`ttime.so`) stays free of GTK: it talks NDJSON over
`$XDG_RUNTIME_DIR/ttime/ui.sock` to **`ttime-ui`**, which owns the GLib/GTK loop
(needs a private `XDG_RUNTIME_DIR`; there is no `/tmp` fallback). The addon
starts the helper on first use (override the binary with `TTIME_UI_PATH`).
Leaving T-Time (SwitchInputMethod) sends `hide_all`; ordinary focus-out only
debounces the toolbar so clicking a panel does not tear chrome down. While a
panel is open the helper reports `panel_visible` and the engine forwards keys
to it (Tab / arrows / Enter / Dictionary typing). If the helper exits with a panel
open, the engine releases the keyboard at once. Symbols/Stacker inserts are held
until the document field has focus again and settles briefly (~80 ms, past Qt6's
`zwp_text_input_v2` enter/reset sync callback, which otherwise discards immediate
commits on focus-in).
The Show Toolbar setting is read when a field gains focus, so a change in Settings
applies from the next focus-in.

### Prerequisites

Requires **Fcitx5 ≥ 5.1.12** (oldest version verified in testing; Debian 13
ships 5.1.12). Package Depends and CMake enforce the same floor.

- Fcitx5 with development packages, e.g. Debian/Ubuntu:

```sh
sudo apt install build-essential cmake pkg-config libfcitx5core-dev \
  libglib2.0-dev libjson-glib-dev libgtk-4-dev libsoup-3.0-dev \
  libwebkitgtk-6.0-dev libx11-dev
```

Arch: `fcitx5`, `json-glib`, `gtk4`, `libsoup3`, `webkitgtk-6.0`, and base-devel.
Also need Rust as for the IBus build. GTK / WebKit packages are for **`ttime-ui`**
only; the addon itself links glib, json-glib, and fcitx5.

### Build and install (from source)

```sh
scripts/build-linux-fcitx5.sh
scripts/install-linux-fcitx5.sh
```

That puts `ttime.so` in `~/.local/lib/fcitx5`, `ttime-ui` and `ttime-settings` in
`~/.local/libexec/`, and the conf / desktop files under `~/.local/share/`. Restart
with `fcitx5 -r`, then add **T-Time** in fcitx5-configtool (or your desktop’s
input settings).

The per-user install needs the user lib dir in Fcitx5's addon search path: set, in the
session environment before Fcitx5 starts, `FCITX_ADDON_DIRS=$HOME/.local/lib/fcitx5:/usr/lib/fcitx5` (adjust the
system path for multiarch, e.g. `/usr/lib/x86_64-linux-gnu/fcitx5`). Or install
system-wide with `sudo scripts/install-linux-fcitx5.sh --system`
(or `DESTDIR=… PREFIX=/usr scripts/install-linux-fcitx5-prefix.sh` for packaging).

### Install from a `.deb` / apt

Release builds publish `fcitx5-ttime_…_{amd64,arm64}.deb` (and mirror them to the
unstable apt repo — see `packaging/README.md`):

```sh
sudo apt install ./fcitx5-ttime_*.deb
# or, after adding the apt source:
sudo apt install fcitx5-ttime
fcitx5 -r
```

Then add **T-Time** in fcitx5-configtool. Preferences: `ttime-settings` (same
app and ini as IBus). This package conflicts with `ibus-ttime` (both ship
`/usr/share/ttime`); install one system package and, if you need the other
frontend, build it under `~/.local`.

Arch: `scripts/package-linux-fcitx5-arch.sh` (built in CI and attached to releases). Fedora: see above.

### Test checklist

| Action | Expected |
|---|---|
| Type `bkra` | Tibetan preedit (underlined) |
| Space | Commits `བཀྲ་` |
| Backspace / Escape | Edit / cancel preedit |
| Left Shift tap | Tibetan ↔ Latin |
| Double tap | Mode lock persists across fields |
| Ctrl+S etc. | Reach the application |
| Latin mode | ASCII pass-through |
| Latin mode: hold `a` / `i` / … | Horizontal accent candidates; arrows / Tab / 1–9 / click |
| Latin mode: type a Sanskrit stem (e.g. `dhar`) | Vertical suggestion list; arrows / Tab / click |
| Right Shift double tap | Last-used navigator tab (via `ttime-ui`) |
| Symbols: arrows / Page Down / Enter / click | Move, change category, insert |
| Stacker: click letters / type EWTS / Enter | Build a stack and insert |
| Toolbar buttons | Tibetan / Latin, lock, Symbols, Stacker, Dictionary, Convert `A་` |
| Convert: selection + `A་` | In-place replace when surrounding text allows; else Converter window |
| Convert: empty selection + `A་` | Converter window (no clipboard invent) |
| `ttime-ui --convert` | UTF-8 stdin → stdout (optional `--to-tibetan` / `--to-wylie`) |
| Click a panel, then the document | Panels stay; toolbar does not vanish |
| Switch away from T-Time | Chrome hides |

## Desktop notes

- Primary GNOME target: **IBus** (GTK in-process, shares the IBus GLib loop).
- **GNOME on Xorg (IBus, Debian 13 arm64, 2026-12-01 Europe/Paris):** GNOME Text
  Editor, Kate (Qt6), Firefox and LibreOffice Writer work, including accents and
  Sanskrit suggestions. Behaviour specific to X11, with the code that handles it:
  - **Panel stacking** (`linux/ui/navigator.c`): the engine shows Symbols / Stacker /
    Dictionary from a key event, which carries no user timestamp, so Mutter's
    focus-stealing prevention opened the panel *behind* the focused application
    (seen over LibreOffice). On X11 the panel is now presented with a fresh server
    time, marked `_NET_WM_STATE_ABOVE` and raised.
  - **Held keys in Qt apps** (`linux/ibus/src/engine.c`): Qt on X11 reports a held
    key as release / press / release / press, so the long press that opens the
    accent strip was never seen (Kate). A plain key's release is held back 25 ms and
    dropped if the same key is pressed again.
  - **Terminals (known limit):** accents and the Sanskrit helper are off in GNOME
    Terminal. ibus-gtk3 advertises surrounding-text support on X11, but VTE never
    sends the text or deletes it, so replacing the typed stem failed and the whole
    word was appended after it (`ananānanda`). The engine now asks each client for
    its surrounding text on focus-in and turns accents and Sanskrit replacement on
    only after the client sends it; EWTS typing is unaffected.
  - **Chromium (known limit):** accents and Sanskrit are off for the same reason: its
    context never offers surrounding text. Symbols and Stacker inserts are committed
    40 ms after the field regains focus (kept for up to 600 ms if focus flips first),
    because Chromium ignores a commit sent in the middle of its focus switching.
    Debian tests used stock `/usr/bin/chromium` and Cursor’s default `.desktop`
    Exec (no `--gtk-version=4` or other IM argv); see
    `docs/linux_compatibility_matrix.md` §2a for versions and flags.
- **Direct layouts and Latin keyboard (IBus, Debian 13 arm64 GNOME on Xorg,
  2026-12-01 America/New_York):** With the system layout set to **US Dvorak**,
  positional schemes still follow **physical** keys (ISO positions), not the
  Dvorak letter labels — same seam as issue #16.
  - **Dzongkha:** first letter row `ཀཁགངིེོུཅཆཇཉ`; Left Shift tap toggles Latin;
    Space → tsheg; key left of `1` → `§` / Shift `±`; Ctrl shortcuts reach the app.
  - **AltGr on US/ANSI boards:** stock US Dvorak maps Right Alt as ordinary Alt
    (menus), not AltGr. For Dzongkha option / option-shift layers, enable Right Alt
    as AltGr, e.g.
    `gsettings set org.gnome.desktop.input-sources xkb-options "['lv3:ralt_switch']"`.
    After that, option and option-shift rows matched the table (blank cells produce
    nothing).
  - **Tibetan – PRC:** full base-row sweep matched; pressing **M** then a letter
    latches the subjoined form (seen live when M then `,` produced `ྠ` instead of
    `ཐ`).
  - **Tibetan – Otani:** base E/D/C/B rows and shift samples matched (Caps→Latin not
    tried). Tibetan – QWERTY and PRC-ASCII were not re-checked live.
  - EWTS still types by the letters your Latin layout produces (Dvorak Wylie).
- **GNOME on Xorg (Fcitx5, Debian 13 arm64, 2026-12-01 Europe/Paris):** GNOME starts
  IBus via `org.freedesktop.IBus.session.GNOME.service`, so `im-config -n fcitx5` alone
  is not enough. For a temporary test session: put `GTK_IM_MODULE` / `QT_IM_MODULE` /
  `XMODIFIERS` / `FCITX_ADDON_DIRS` in `~/.config/environment.d/`, mask that IBus user
  service, autostart `fcitx5 -d`, set Fcitx5 **Share input state** to All, and use
  Control+Space (GNOME has no Fcitx tray icon without an AppIndicator extension).
  Flatpak apps need `--talk-name=org.freedesktop.portal.Fcitx` (and usually
  `org.fcitx.Fcitx5`). Reported: Text Editor, Firefox and Flatpak gedit pass; Kate
  lacks diacritics; Chromium, Cursor and GNOME Terminal+nano lack diacritics and
  Sanskrit autosuggest. Unmask the IBus service and remove the Fcitx env file to
  switch back.
- **GNOME on Wayland (Fcitx5, Debian 13 arm64, 2026-12-02 America/New_York):** same
  setup (environment.d + masked IBus GNOME service + `fcitx5 -d` autostart;
  user-local `ttime.so`). Tester reported the session **pass** (everything working;
  no per-app breakdown).
- **Plasma X11 (Fcitx5, Debian 13 arm64, 2026-12-02 America/New_York):** partial.
  Firefox / Chromium / Cursor: no diacritics and Convert can’t see the selection
  (**known limit**, empty Converter is correct). LibreOffice / Konsole diacritics
  and Flatpak gedit Convert **pass** after the Fcitx5 25 ms key-release hold
  (IBus parity) and seeding the Converter for sandboxed/`dbus` clients instead of
  in-place delete+commit.
- **Fcitx5**: full typing UI for KDE and other fcitx5 sessions; floating chrome
  runs in `ttime-ui`. On Wayland (GNOME, KDE, etc.) when XWayland (`DISPLAY`) is
  available, the helper prefers the X11/XWayland GDK backend (falling back to
  Wayland if X11 cannot connect, and forcing `GTK_IM_MODULE=gtk-im-context-simple`
  so it cannot recurse into an IME). On Wayland sessions, `dictionary_panel.c`
  tries `wl-paste --primary --no-newline` (when installed) before GTK4's
  `GdkClipboard` fallback when an app provides no surrounding-text selection.
  **Known limits (Fedora 45 KDE Wayland, 2026-12-01 Europe/Paris):** in Firefox,
  selected-word Dictionary pickup still does not trigger automatically, and
  Sanskrit autosuggest still appends rather than replacing at the very start of
  the Google search box (later words in the field replace normally).
- **X11 / XWayland apps under KDE Plasma Wayland**: KDE Plasma deliberately leaves
  `QT_IM_MODULE` and `XMODIFIERS` unset so native Wayland apps talk through KWin's
  Wayland `text-input` protocol. Forcing a Qt app onto X11 (e.g.
  `QT_QPA_PLATFORM=xcb kate`) without `QT_IM_MODULE=fcitx` bypasses Wayland
  `text-input` and falls back to Qt's built-in `compose` plugin (no Fcitx5 / no
  T-Time — an environment/Qt routing limit, not a T-Time addon bug). Run native
  Wayland, launch that app with `QT_IM_MODULE=fcitx` (verified working with
  `QT_QPA_PLATFORM=xcb QT_IM_MODULE=fcitx kate`; requires `fcitx5-qt6`), or set
  `QT_IM_MODULES="wayland;fcitx;ibus"` (Qt 6.7+) and `XMODIFIERS=@im=fcitx` for
  XWayland/XIM apps without overriding native Wayland `text-input`.
- **Tibetan baseline / font fallback on Linux**: Some distributions (including
  Fedora) ship `Jomolhari` as the default fontconfig fallback for Tibetan. In
  `Jomolhari`, short-bodied syllables with upper vowels such as `བོ` sit well above
  the Latin baseline (`+27%` of an em), making them appear high on the line across
  applications. T-Time's Dictionary search box (`#q`) pins bundled `Noto Serif
  Tibetan` for Tibetan code points (`U+0F00–0FFF`) for its own UI only; other apps
  follow system fontconfig unless a user adds a fontconfig rule preferring
  `Noto Serif Tibetan` over `Jomolhari` in `~/.config/fontconfig/conf.d/`.
