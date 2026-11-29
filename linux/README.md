# Linux IBus engine

T-Time input method for IBus (GNOME and other IBus desktops). It links
`ttime-ffi` and supports EWTS composition (underlined preedit, commit on
Space/Return, Backspace/Escape, Tibetan/Latin via left-Shift tap), a floating
**toolbar** in the macOS bubblegum style (pink bar, logo with the paw below it,
Tibetan/Latin pill, lock, Symbols, Stacker, Dictionary), custom GTK4 **Symbols** /
**Stacker** palettes, and Latin
**accents** plus **Sanskrit suggestions** via the native IBus candidate panel
(so they follow the caret on Wayland), and a **Dictionary** panel with entries from
Christian Steinert’s Tibetan–English dictionary (needs network).
**Fcitx5 is not included** in this MVP.

| Path | Role |
|---|---|
| `linux/ibus/` | IBus engine (`ibus-engine-ttime`) |
| `linux/ui/` | Floating toolbar, and the navigator window whose tabs are Symbols, Stacker and Dictionary (GTK4) |
| `linux/common/` | Shared prefs (`~/.config/t-time/ibus.ini`) |
| `scripts/build-linux-ibus.sh` | Build `ttime-ffi` + engine |
| `scripts/install-linux-ibus.sh` | Install into `~/.local` for the current user |

Engine name: `ttime` (bus name `org.freedesktop.IBus.TTime`). EWTS uses Latin
letters as keysyms (`b`, `k`, `r`, `a`, …). The component uses
`<layout>default</layout>` so it keeps whatever XKB layout you switched from
(QWERTY, Dvorak, …)—same idea as Mozc/Rime. Switch to T-Time from the layout
you want to type those letters on.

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
| Show floating toolbar | Mode, lock, Symbols, Stacker, Dictionary while T-Time is focused |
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
| Right Shift double tap | Opens / closes the Symbols palette |
| Alt+Shift+` | Opens / closes the Stacker palette |
| Ctrl+Shift+F | Opens / closes the Dictionary on the word at the caret (or the selection) |
| Toolbar buttons | Tibetan / Latin, lock, Symbols, Stacker, Dictionary (if Show Toolbar is on) |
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

Try gedit or LibreOffice. The Dictionary finds the word at the caret from IBus’s
surrounding text, which GTK and LibreOffice give; in an application that doesn’t,
type the word in Wylie in the panel. Steinert entries come from his API (libsoup);
personal entries and notes are in `~/.local/share/ttime/user-lexicon.sqlite` and are
drawn by the shared HTML page in WebKitGTK (`linux/ui/dictionary_panel.c`).

Accents and Sanskrit suggestions use IBus’s built-in candidate panel (the same
popup Mozc and pinyin use), which GNOME positions from relative caret
coordinates that custom engine windows never see on Wayland.

On GNOME Wayland the engine prefers the X11 (XWayland) GDK backend for the
floating toolbar / Symbols / Stacker—same idea as marinaMoji—so those can stay
above apps without grabbing keyboard focus. You can override with
`GDK_BACKEND=wayland` if needed.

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
style=bubblegum     ; or brutal, greentea or vessel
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

## Desktop notes

- Primary target: **GNOME + IBus**.
- Other sessions that use IBus should work for composer-only typing.
- Fcitx5 users need a later addon; this tree does not provide one yet.
