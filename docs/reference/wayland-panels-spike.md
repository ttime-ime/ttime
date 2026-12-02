# Wayland panels spike (#38)

Date: 2026-12-02 (Europe/Paris). Prototype in
`experiments/wayland-panels/`. Part of epic #21.

## Question

Can Symbols, Stacker and Dictionary (and by implication the mode toolbar)
run as **native Wayland** surfaces instead of the current XWayland path
(`maybe_prefer_x11_on_wayland` in `linux/ttime-ui/main.c` and
`linux/ibus/src/main.c`)? The issue asks for ordinary toplevels, popup
surfaces for small lists, and layer-shell where the compositor has it.

## Method

A throwaway GTK 4 app forces `GDK_BACKEND=wayland` and opens stand-in
panels while logging `GtkWindow` `is-active` changes. When the host window
loses activity while a panel is visible, the log prints `WOULD_HIDE` — the
same condition that schedules `mode_toolbar_on_focus_out` in production.

```sh
cd experiments/wayland-panels
make
./wayland-panels --auto --log results-gnome.log
```

Styles exercised: ordinary toplevel, undecorated “utility-ish” toplevel,
`GtkPopover` list, transient toplevel, layer-shell (build-optional).

## Matrix

| Surface | GNOME / Mutter | KDE / KWin | Sway |
|---|---|---|---|
| Ordinary `xdg_toplevel` | **fail for docked chrome** — steals focus (`WOULD_HIDE`); becomes a normal window (no always-on-top) | pending | pending |
| Utility-ish toplevel (undecorated) | **same fail** — still steals focus | pending | pending |
| Transient toplevel (`transient_for` host) | **same fail** — still steals focus from host | pending | pending |
| `GtkPopover` small list | **pass on host activity** — host stayed `is-active`; not a separate toplevel | pending | pending |
| `wlr-layer-shell` | **n/a** — Mutter does not implement it; prototype not built with `gtk4-layer-shell` | pending | pending |

### GNOME evidence (this host)

- Session: Ubuntu GNOME Wayland (`XDG_SESSION_TYPE=wayland`,
  `WAYLAND_DISPLAY=wayland-0`, `DISPLAY=:0` still set for XWayland apps).
- Compositor: **GNOME Shell 50.1**. GTK **4.22.4**. Backend confirmed
  `BACKEND wayland`.
- Log: `experiments/wayland-panels/results-gnome.log` (auto run,
  2026-12-02 Europe/Paris).
- Every separate `GtkWindow` panel: host `is_active` went 1→0 and
  `WOULD_HIDE` fired; panel became active.
- Popover: no host `is_active` drop between show and close.
- Layer-shell: skipped at build time; would not help on Mutter even if
  linked.

Stacking against a third-party app was not separately scripted: Mutter
treats these as ordinary (or transient) toplevels, so “always on top”
is not available the way X11 override-redirect + `_NET_WM_STATE_ABOVE`
is in `mode_toolbar.c`.

## Recommendation

**Keep XWayland as the shipping chrome path** on Wayland sessions that
still expose `DISPLAY`. Do not flip `maybe_prefer_x11_on_wayland` off.

Native Wayland is not rejected forever; it needs a deliberate product
change, not a drop-in backend swap:

1. **Large panels (Symbols / Stacker / Dictionary):** only viable as
   ordinary user-placed toplevels if we accept losing always-on-top and
   redesign hide-on-focus-out so companion focus does not collapse the
   toolbar (or we lean fully on queued IM commit when the document IC
   returns — already partly true for Fcitx5). That is a UX/architecture
   change, not a one-line Wayland fix.
2. **Small lists (accents, Sanskrit):** stay on the **native IBus/Fcitx5
   candidate UI**. A `GtkPopover` avoids stealing activity from its parent
   window, but the parent would be companion chrome, not the document;
   it does not replace IM popups for in-field suggestions.
3. **Layer-shell:** Sway/Hyprland follow-up only. Not a GNOME foundation;
   do not add `gtk4-layer-shell` to the product until those compositors
   are in official scope and tested.
4. **Always-on-top:** not worth keeping as a hard requirement for a
   native-Wayland design. XWayland may keep it as a compatibility nicety.

KDE and Sway cells stay **pending**. Re-run:

```sh
cd experiments/wayland-panels && make && ./wayland-panels --auto --log results-<compositor>.log
```

On Sway, install `gtk4-layer-shell` (distro package) and rebuild to fill
the layer-shell row.

This GNOME pass plus the recommendation is enough to guide epic #21;
leave #38 open until KDE/Sway are filled, or close it as “GNOME done +
recommendation” if the backlog prefers a follow-up issue for the other
compositors.

## Draft comment for github.com/ttime-ime/ttime/issues/38

> GNOME-first pass for this spike (2026-12-02, Ubuntu GNOME Wayland,
> Shell 50.1): prototype in `experiments/wayland-panels/`, write-up in
> `docs/reference/wayland-panels-spike.md`.
>
> Native Wayland `GtkWindow` panels (plain, undecorated, and transient)
> all steal focus from the host; that matches the production
> focus-out → hide debounce → loop that forced
> `maybe_prefer_x11_on_wayland`. `GtkPopover` keeps the host active but
> is not a substitute for document-attached IM candidates. Layer-shell
> is n/a on Mutter.
>
> **Recommendation:** keep XWayland for shipping chrome; treat native
> Wayland large panels as a future UX change (drop always-on-top /
> rethink hide-on-focus-out); keep small lists on the framework candidate
> UI; layer-shell only if Sway/Hyprland become official. KDE and Sway
> matrix cells still pending — same `--auto` binary.
