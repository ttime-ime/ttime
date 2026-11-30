#!/usr/bin/env python3
"""Drives the T-Time IBus engine through a real ibus-daemon, headless.

Plays the part of an application: creates an input context, selects the engine,
sends key events the way ibus-gtk does (keyval, evdev keycode, state) and records
what comes back (commit-text and update-preedit-text). Run it through
scripts/smoke-ibus.sh, which starts Xvfb, a private D-Bus and ibus-daemon.

Exit status is non-zero if an expectation fails.
"""

import os
import sys
import time

import gi

gi.require_version("IBus", "1.0")
from gi.repository import GLib, IBus  # noqa: E402

SHIFT = IBus.ModifierType.SHIFT_MASK
RELEASE = IBus.ModifierType.RELEASE_MASK

# evdev key codes (what IBus clients send: the X keycode minus 8)
EVDEV = {"k": 37, "a": 30, "q": 16, "space": 57}
KEYVAL = {"k": 0x6B, "a": 0x61, "q": 0x71, "space": 0x20}

failures = 0


def pump(ms=150):
    """Run the main loop briefly so signals from the daemon arrive."""
    ctx = GLib.MainContext.default()
    end = time.time() + ms / 1000.0
    while time.time() < end:
        while ctx.pending():
            ctx.iteration(False)
        time.sleep(0.01)


class Client:
    def __init__(self, bus, name):
        self.commits = []
        self.preedit = ""
        self.ic = bus.create_input_context(name)
        self.ic.set_capabilities(IBus.Capabilite.PREEDIT_TEXT | IBus.Capabilite.FOCUS)
        self.ic.connect("commit-text", lambda _ic, t: self.commits.append(t.get_text()))
        self.ic.connect("update-preedit-text", self._on_preedit)
        self.ic.connect("hide-preedit-text", lambda _ic: setattr(self, "preedit", ""))

    def _on_preedit(self, _ic, text, _cursor, visible):
        self.preedit = text.get_text() if visible else ""

    def select_engine(self, bus, name):
        # Like the desktop's engine switcher: the daemon starts the engine process.
        ok = bus.set_global_engine(name)
        print("set_global_engine:", ok)
        pump(1500)
        self.ic.focus_in()
        pump(500)

    def key(self, name, state=0, keycode=None):
        kc = EVDEV[name] if keycode is None else keycode
        handled = self.ic.process_key_event(KEYVAL[name], kc, state)
        pump()
        return handled

    def take_commits(self):
        out = "".join(self.commits)
        self.commits.clear()
        return out


def expect(label, got, want):
    global failures
    ok = got == want
    print(
        ("ok   " if ok else "FAIL ") + f"{label}: got {got!r}" + ("" if ok else f", want {want!r}")
    )
    if not ok:
        failures += 1


def main():
    bus = IBus.Bus()
    if not bus.is_connected():
        print("FAIL cannot reach ibus-daemon")
        return 1
    engines = [e.get_name() for e in bus.list_engines()]
    print("engines:", engines)
    if "ttime" not in engines:
        print("FAIL the ttime engine is not registered (IBUS_COMPONENT_PATH?)")
        return 1

    scheme = os.environ.get("TTIME_SMOKE_SCHEME", "ewts")
    c = Client(bus, "smoke")
    c.select_engine(bus, "ttime")
    print("global engine:", bus.get_global_engine().get_name() if bus.get_global_engine() else None)

    if scheme == "ewts":
        # "ka" then space: the syllable is shown as preedit, committed at space.
        c.key("k")
        expect("preedit after k", c.preedit, "ཀ")
        c.key("a")
        c.key("space")
        expect("commit at space", c.take_commits(), "ཀ་")
    else:
        # A direct layout reads the physical key. IBus clients (ibus-gtk) send the
        # evdev code, the X keycode minus 8; the engine must add the 8 back.
        c.key("q")
        got = c.take_commits()
        print(f"{scheme}: Q with evdev keycode {EVDEV['q']} committed {got!r}")
        want = os.environ.get("TTIME_SMOKE_EXPECT_Q")
        if want:
            expect("Q commits the table's Q cell", got, want)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
