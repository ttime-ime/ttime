# Linux compatibility matrix and test plan

**Status:** Live, 30 November 2026. Empty cells are still untested; do not read
blanks as passes. Fill each with a date and a result (pass / partial / fail /
n/a) and a note or link to the evidence.

## 1. Framework × session

| | GNOME Wayland | GNOME X11 | KDE Wayland | KDE X11 | XFCE (X11) | Cinnamon (X11) | LXQt | Sway / Hyprland |
|---|---|---|---|---|---|---|---|---|
| IBus engine | 2026-11-30 partial (Ubuntu 26.04 VM; see apps below) | | | | | | | experimental |
| Fcitx5 addon | | | official target | | | | | |

## 2. Application × protocol

Test the same script in each: type `bkra`, Space, Backspace, Escape, mode toggle,
accent long-press (Latin mode), Sanskrit suggestion, Stacker insert, Symbols
insert, Dictionary word-at-caret, `Ctrl+S` passes through.

| Application | Toolkit / protocol | IBus | Fcitx5 | Notes to watch |
|---|---|---|---|---|
| gedit / GNOME Text Editor | GTK 3 / GTK 4 | 2026-11-30 partial | | surrounding text provided. Ubuntu 26.04 GNOME Wayland VM: otherwise perfect; **Fail:** sending selection to Dictionary |
| Kate / KWrite | Qt 5 / Qt 6 | 2026-11-30 pass | | Fcitx5 needs Qt module on non-KWin. Ubuntu 26.04 GNOME Wayland VM: full script OK |
| Firefox | GTK, Wayland native | 2026-11-30 pass | | text-input v3. Ubuntu 26.04 GNOME Wayland VM: full script OK after Dictionary compose-into-#q; search box no longer flips to EWTS key after lookup |
| Chromium / Chrome | Ozone Wayland, X11 | 2026-11-30 pass | | text-input version flag; `--gtk-version=4`. Ubuntu 26.04 GNOME Wayland VM: full script OK |
| Electron app (VS Code) | Chromium | 2026-11-30 pass | | same as Chromium. Ubuntu 26.04 GNOME Wayland VM: full script OK in Cursor, including selected text → Dictionary |
| LibreOffice Writer | VCL (GTK / Qt / gen) | 2026-11-30 partial | | surrounding text; underline attribute. Ubuntu 26.04 GNOME Wayland VM: otherwise perfect; **Fail:** sending selection to Dictionary |
| Terminals (GNOME Terminal, Konsole, Alacritty, kitty) | GTK / Qt / winit | 2026-11-30 partial | | preedit placement; some terminals ignore IM. Ubuntu 26.04 GNOME Wayland VM: EWTS typing works but feels wonky. **Expected n/a:** no diacritic long-press, no Sanskrit helper — terminals rarely expose surrounding-text replace (`can_replace`), so those features stay off by design (`composer_host.c`). nano: same |
| Text editors (Emacs, Vim in terminal, gvim) | various | | | Emacs has its own IM. nano: see Terminals |
| Flatpak app (any of the above) | sandbox | 2026-11-30 fail (WPS 365) | | IM portal / socket access. Ubuntu 26.04 GNOME Wayland VM, `cn.wps.wps_365`: **Fail** — Tibetan preedit invisible until focus/mode change; Symbols insert only appears on mode change; diacritics absent; Sanskrit accept doubles the stem (`bod` + Bodhisattva → `bodbodhisatva`, no surrounding-text replace). Likely WPS + Flatpak weak IM / no `can_replace`, not a T-Time-only bug |
| XWayland application | X11 over Wayland | 2026-11-30 partial | | positioning of chrome. Ubuntu 26.04 GNOME Wayland VM, `GDK_BACKEND=x11 gedit`: same as Wayland gedit — otherwise perfect; **Fail:** selection → Dictionary |

Toolkit coverage: GTK 3, GTK 4, Qt 5, Qt 6. Wayland native and XWayland are
tested separately.

## 3. Distribution × arch

| Distribution | amd64 | arm64 | Packages tested |
|---|---|---|---|
| Debian stable (current) | | | `.deb` |
| Debian unstable | | | `.deb` |
| Ubuntu LTS (and current) | 2026-11-30 partial (26.04 GNOME Wayland; IBus — see app rows) | | `.deb` (CI runs on 24.04) |
| Fedora current | | | build from source; RPM later |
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
