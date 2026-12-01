# Draft: issue updates for the narrowed Linux test scope

Not posted. Review, then post with `gh issue edit` / `gh issue comment` /
`gh issue create`. Issue numbers: #33, #35, #39 exist; the follow-up is new.

## New issue: Extended Linux coverage (X11 sessions, Fcitx5 on GNOME, remaining apps)

Labels: `spike`, `backlog`, `linux`, `testing`. Part of epic #21.

**Objective.** Fill the cells that #33, #35 and #39 deferred, following the test
scope in `docs/linux_compatibility_matrix.md` section 1.

**Cells**
- IBus on GNOME X11 (Ubuntu "on Xorg" session).
- Fcitx5 on GNOME Wayland and GNOME X11 (Ubuntu 26.04).
- Fcitx5 on KDE X11, if a Plasma X11 session is available (otherwise Kubuntu or
  Debian KDE; check Fedora 45 first).
- One Debian stable amd64 install of the `.deb`, smoke script only.
- Application rows still blank: Fcitx5 for gedit and the Electron app; the text
  editors row (Emacs, Vim, gvim).
- Record application versions and the exact Chromium/Electron flags used.
- Re-test Dictionary selection in gedit and LibreOffice on IBus/GNOME Wayland
  after 782d31b and cd6a5ed; open an issue for each failure that remains.

**Out of scope (not tested by design):** XFCE, Cinnamon, LXQt, Sway, Hyprland.

**Acceptance criteria**
- Each listed cell has a dated result in the matrix.
- Every failure has a linked issue.

## #33 (IBus on GNOME): narrow and close

Edit the Objective to: "Run the checklist on **GNOME Wayland (Ubuntu 26.04)** and
record dated results." Deferred to the follow-up: GNOME X11, Debian stable,
other sessions.

Closing comment:

> Done for the narrowed scope: IBus on GNOME Wayland, Ubuntu 26.04, 2026-11-30.
> Results are in `docs/linux_compatibility_matrix.md` (IBus row and app rows).
> GNOME X11, the Debian check and the remaining cells moved to <follow-up>.
> Failures noted there (Dictionary selection in gedit and LibreOffice, WPS 365
> Flatpak) are tracked in <follow-up>, where they will be re-tested.

## #35 (Fcitx5 on KDE and GNOME): narrow and close

Edit the Objective to: "Run the Fcitx5 checklist on **KDE Plasma Wayland (Fedora
45)** and record dated results." Deferred: GNOME Wayland/X11, KDE X11, Debian and
Arch.

Closing comment:

> Done for the narrowed scope: Fcitx5 on KDE Plasma Wayland, Fedora 45 arm64,
> 2026-12-01 (matrix and `linux/README.md`). Environment variables for Qt apps on
> XWayland are documented. Remaining sessions moved to <follow-up>. The minimum
> Fcitx5 version is still open; <answer or move to follow-up>.

## #39 (applications): narrow and close

Edit the Objective to: "Fill the application half of the matrix for the two
tested sessions." Deferred: Fcitx5 for gedit and Electron, text editors row,
version and flag details.

Closing comment:

> Done for the tested sessions (IBus/GNOME Wayland, Fcitx5/KDE Wayland): GTK
> 3/4, Qt 5/6, Firefox, Chromium, LibreOffice, terminals, Flatpak and XWayland
> rows are filled and workarounds are in `linux/README.md`. The blank cells and
> version/flag details moved to <follow-up>.
