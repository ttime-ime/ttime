# Wayland panels spike (#38)

Throwaway GTK 4 app. It forces `GDK_BACKEND=wayland` and opens stand-in
Symbols/Stacker-style surfaces so we can see focus and stacking without
changing production `ttime-ui`.

Results and recommendation: `docs/reference/wayland-panels-spike.md`.

## Build

```sh
make
# Optional on Sway/Hyprland only:
#   sudo apt install libgtk4-layer-shell-dev   # or distro equivalent
#   make clean && make
```

## Run

Manual (click the buttons; watch stdout):

```sh
./wayland-panels
```

Automated cycle (logs each style, then quits):

```sh
./wayland-panels --auto --log results-gnome.log
```

## Styles

| Button | What it is |
|---|---|
| Ordinary toplevel | Plain `GtkWindow` + `present` |
| Utility-ish toplevel | Undecorated toplevel (GTK4 has no X11-style type hint) |
| Popover list | `GtkPopover` on the host (small-list stand-in) |
| Transient window | Toplevel with `transient_for` the host |
| Layer-shell | Only if built with `gtk4-layer-shell`; n/a on GNOME/Mutter |

`FOCUS` / `WOULD_HIDE` lines mirror the production risk: host loses
`is-active` while a panel is visible → `mode_toolbar_on_focus_out` would
schedule a hide.
