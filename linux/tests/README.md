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
(evdev + 8) of the US key, as Fcitx5 reports it; IBus's keycode convention is
what issue #33 checks on a real session, and these traces cannot settle it.

What this does not cover: the IBus and Fcitx5 front ends themselves (their
`process_key_event` / `keyEvent` code), which is issue #59.
