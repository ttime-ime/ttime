# Linux compatibility matrix and test plan

**Status:** Template, 30 November 2026. **No cell below has been tested.** Cells
are empty on purpose; do not read blanks as passes. Fill each with a date and a
result (pass / partial / fail / n/a) and a link to the evidence.

## 1. Framework × session

| | GNOME Wayland | GNOME X11 | KDE Wayland | KDE X11 | XFCE (X11) | Cinnamon (X11) | LXQt | Sway / Hyprland |
|---|---|---|---|---|---|---|---|---|
| IBus engine | official target | | | | | | | experimental |
| Fcitx5 addon | | | official target | | | | | |

## 2. Application × protocol

Test the same script in each: type `bkra`, Space, Backspace, Escape, mode toggle,
accent long-press (Latin mode), Sanskrit suggestion, Stacker insert, Symbols
insert, Dictionary word-at-caret, `Ctrl+S` passes through.

| Application | Toolkit / protocol | IBus | Fcitx5 | Notes to watch |
|---|---|---|---|---|
| gedit / GNOME Text Editor | GTK 3 / GTK 4 | | | surrounding text provided |
| Kate / KWrite | Qt 5 / Qt 6 | | | Fcitx5 needs Qt module on non-KWin |
| Firefox | GTK, Wayland native | | | text-input v3 |
| Chromium / Chrome | Ozone Wayland, X11 | | | text-input version flag; `--gtk-version=4` |
| Electron app (VS Code) | Chromium | | | same as Chromium |
| LibreOffice Writer | VCL (GTK / Qt / gen) | | | surrounding text; underline attribute |
| Terminals (GNOME Terminal, Konsole, Alacritty, kitty) | GTK / Qt / winit | | | preedit placement; some terminals ignore IM |
| Text editors (Emacs, Vim in terminal, gvim) | various | | | Emacs has its own IM |
| Flatpak app (any of the above) | sandbox | | | IM portal / socket access |
| XWayland application | X11 over Wayland | | | positioning of chrome |

Toolkit coverage: GTK 3, GTK 4, Qt 5, Qt 6. Wayland native and XWayland are
tested separately.

## 3. Distribution × arch

| Distribution | amd64 | arm64 | Packages tested |
|---|---|---|---|
| Debian stable (current) | | | `.deb` |
| Debian unstable | | | `.deb` |
| Ubuntu LTS (and current) | | | `.deb` (CI runs on 24.04) |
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
