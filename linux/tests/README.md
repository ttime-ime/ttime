# Host key traces

Scripted key sequences run through `composer_host` (`linux/common/composer_host.c`),
the layer that IBus and Fcitx5 both call. The test asserts the `insert`, `marked`
and `replacing` text and the `handled` flag for each key, so a change in how a
framework's key event is translated, or in the core, shows up without a display
or a running daemon.

```sh
scripts/test-host-traces.sh     # needs glib-2.0 and gio-2.0 (pkg-config)
TRACE_VERBOSE=1 build/host-trace-test linux/tests/traces/ewts.trace   # print every outcome
```

- `traces/*.trace` must pass.
- `negative/*.trace` must **fail**: they hold a deliberately wrong expectation, so
  the script also proves that a wrong translation is caught.

The format is in the header comment of `host_trace_test.c`. It is a line format
rather than JSON because the runner is plain C. A key sends the X keycode
(evdev + 8) of the US key, as Fcitx5 reports it. IBus sends the evdev code, and
`linux/ibus/src/engine.c` adds the 8; that conversion is covered by the headless
smoke test below, not by these traces.

# Headless IBus and Fcitx5 smoke tests

`scripts/smoke-ibus.sh` and `scripts/smoke-fcitx5.sh` start Xvfb, a private D-Bus
session and the real `ibus-daemon` or `fcitx5` with the built T-Time engine or
addon, then drive it with a scripted client (`smoke/ibus_client.py`,
`smoke/fcitx5_client.py`, both `python3-gi`). The client plays an application:
it creates an input context, sends keys the way ibus-gtk and Fcitx5's D-Bus
frontend do, and checks the commit and preedit text. Each script runs EWTS,
QWERTY (Q commits ཨ) and Dzongkha (Q commits ཀ).

```sh
scripts/build-linux-ibus.sh   && scripts/smoke-ibus.sh
scripts/build-linux-fcitx5.sh && scripts/smoke-fcitx5.sh
```

Packages: `ibus python3-gi gir1.2-ibus-1.0 xvfb xauth dbus-x11` for IBus;
`fcitx5 python3-gi xvfb xauth dbus-x11` for Fcitx5. In CI both run as
non-blocking steps until they have been stable for a while; flakiness is the main
risk.

What worked, for the next person:

- IBus: `ibus-daemon --daemonize --replace --single --cache none`. Without
  `--single` the daemon tries to start `ibus-dconf` and gives up in a minimal
  container, and `IBus.Bus()` reports not connected. Register the engine with
  `IBUS_COMPONENT_PATH` and start it with `bus.set_global_engine("ttime")`;
  `InputContext.set_engine` alone left no global engine.
- Fcitx5: start `fcitx5` in the background (not `-D`, which stays in the
  foreground), with `FCITX_ADDON_DIRS` and `XDG_DATA_DIRS` pointing at a
  throwaway prefix, and a `profile` that makes `ttime` the only input method.
  The client uses the D-Bus frontend at `/org/freedesktop/portal/inputmethod`.
- Neither covers Wayland, the toolbar or panels, or a real application's
  surrounding-text behaviour; those stay manual (#33, #35, #39).
