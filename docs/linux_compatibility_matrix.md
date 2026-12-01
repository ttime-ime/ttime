# Linux compatibility matrix and test plan

**Status:** Live, 1 December 2026. Empty cells are still untested; do not read
blanks as passes. Fill each with a date and a result (pass / partial / fail /
n/a) and a note or link to the evidence.

## 1. Framework × session

| | GNOME Wayland | GNOME X11 | KDE Wayland | KDE X11 | XFCE / Cinnamon / LXQt (X11) | Sway / Hyprland |
|---|---|---|---|---|---|---|
| IBus engine | 2026-11-30 partial (Ubuntu 26.04 VM; see apps below) | planned (Ubuntu "on Xorg" session) | n/a (not targeted; Fcitx5 is the KDE path) | n/a (not targeted) | not tested by design | experimental |
| Fcitx5 addon | planned (Ubuntu 26.04 VM) | planned (Ubuntu "on Xorg" session) | 2026-12-01 partial (Fedora 45 arm64; see apps below) | planned, if a Plasma X11 session is available | not tested by design | experimental |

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
   That checks packaging and library versions, not the desktop.
4. Sway and Hyprland stay experimental.

Anything outside this scope is a community report, not a release gate.

## 2. Application × protocol

Test the same script in each: type `bkra`, Space, Backspace, Escape, mode toggle,
accent long-press (Latin mode), Sanskrit suggestion, Stacker insert, Symbols
insert, Dictionary word-at-caret, `Ctrl+S` passes through.

| Application | Toolkit / protocol | IBus | Fcitx5 | Notes to watch |
|---|---|---|---|---|
| gedit / GNOME Text Editor | GTK 3 / GTK 4 | 2026-11-30 partial | | surrounding text provided. Ubuntu 26.04 GNOME Wayland VM: otherwise perfect; **Fail:** sending selection to Dictionary. (For Flatpak gedit on Fcitx5, see Flatpak row) |
| Kate / KWrite | Qt 5 / Qt 6 | 2026-11-30 pass | 2026-12-01 pass | Fcitx5 needs Qt module on non-KWin/XCB. Ubuntu 26.04 GNOME Wayland VM: full script OK. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): native Wayland KWrite passed full script; X11 Kate (`QT_QPA_PLATFORM=xcb QT_IM_MODULE=fcitx kate`) also passed (see XWayland row for env requirement) |
| Firefox | GTK, Wayland native | 2026-11-30 pass | 2026-12-01 partial | text-input v3. Ubuntu 26.04 GNOME Wayland VM: full script OK after Dictionary compose-into-#q; search box no longer flips to EWTS key after lookup. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): **Known limits:** selected-word Dictionary pickup still fails; Sanskrit autosuggest still appends at the start of the Google search box only (later words OK) |
| Chromium / Chrome | Ozone Wayland, X11 | 2026-11-30 pass | 2026-12-01 pass | text-input version flag; `--gtk-version=4`. Ubuntu 26.04 GNOME Wayland VM: full script OK. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): passed full script |
| Electron app (VS Code) | Chromium | 2026-11-30 pass | | same as Chromium. Ubuntu 26.04 GNOME Wayland VM: full script OK in Cursor, including selected text → Dictionary |
| LibreOffice Writer | VCL (GTK / Qt / gen) | 2026-11-30 partial | 2026-12-01 pass | surrounding text; underline attribute. Ubuntu 26.04 GNOME Wayland VM: otherwise perfect; **Fail:** sending selection to Dictionary. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris, KF6/Qt6 VCL): passed full script |
| Terminals (GNOME Terminal, Konsole, Alacritty, kitty) | GTK / Qt / winit | 2026-11-30 partial | 2026-12-01 pass | preedit placement; some terminals ignore IM. Ubuntu 26.04 GNOME Wayland VM: EWTS typing works but feels wonky. **Expected n/a (IBus):** no diacritic long-press, no Sanskrit helper — terminals rarely expose surrounding-text replace (`can_replace`), so those features stay off by design (`composer_host.c`). nano: same. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris, Konsole & `nano`): passed within terminal limits, plus diacritics and Sanskrit autosuggest |
| Text editors (Emacs, Vim in terminal, gvim) | various | | | Emacs has its own IM. nano: see Terminals |
| Flatpak app (any of the above) | sandbox | 2026-11-30 fail (WPS 365) | 2026-12-01 pass (gedit) | IM portal / socket access. Ubuntu 26.04 GNOME Wayland VM, `cn.wps.wps_365`: **Fail** — Tibetan preedit invisible until focus/mode change; Symbols insert only appears on mode change; diacritics absent; Sanskrit accept doubles the stem (`bod` + Bodhisattva → `bodbodhisatva`, no surrounding-text replace). Likely WPS + Flatpak weak IM / no `can_replace`, not a T-Time-only bug. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): Flatpak `org.gnome.gedit` passed full script |
| XWayland application | X11 over Wayland | 2026-11-30 partial | 2026-12-01 pass (Kate, with `QT_IM_MODULE=fcitx`) | positioning of chrome. Ubuntu 26.04 GNOME Wayland VM, `GDK_BACKEND=x11 gedit`: same as Wayland gedit — otherwise perfect; **Fail:** selection → Dictionary. Fedora 45 KDE Wayland (Fcitx5, 2026-12-01 Europe/Paris): `QT_QPA_PLATFORM=xcb QT_IM_MODULE=fcitx kate` passed. Without `QT_IM_MODULE=fcitx` (or `QT_IM_MODULES="wayland;fcitx;ibus"`), XCB Kate bypasses Wayland `text-input` and receives no IM/toolbar — expected Qt6/KDE environment routing, not a T-Time addon bug |

Toolkit coverage: GTK 3, GTK 4, Qt 5, Qt 6. Wayland native and XWayland are
tested separately. Cross-app font note (Fedora 45, 2026-12-01 Europe/Paris):
under Fedora's default `Jomolhari` Tibetan fallback, `བོ` sits noticeably high
on the line across applications (T-Time's Dictionary `#q` pins bundled `Noto
Serif Tibetan` for its own UI only; system fontconfig was not modified).

## 3. Distribution × arch

| Distribution | amd64 | arm64 | Packages tested |
|---|---|---|---|
| Debian stable (current) | | | `.deb` |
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

Each has been run by one tester, so under this rule they remain experimental
until a second person confirms them. Everything else is untested or planned
as in section 1.
