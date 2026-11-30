#!/usr/bin/env python3
"""Drives the T-Time Fcitx5 addon through a real fcitx5, headless.

Uses Fcitx5's D-Bus frontend as an application would: creates an input context,
sends key events (keyval, X keycode, state) and records CommitString and
UpdateFormattedPreedit. Run it through scripts/smoke-fcitx5.sh.
"""

import os
import sys
import time

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

SERVICE = "org.fcitx.Fcitx5"
IM_PATH = "/org/freedesktop/portal/inputmethod"
IM_IFACE = "org.fcitx.Fcitx.InputMethod1"
IC_IFACE = "org.fcitx.Fcitx.InputContext1"

# X keycodes (evdev + 8), which is what Fcitx5 reports and expects.
XCODE = {"k": 45, "a": 38, "q": 24, "space": 65}
KEYVAL = {"k": 0x6B, "a": 0x61, "q": 0x71, "space": 0x20}

failures = 0


def pump(ms=200):
    ctx = GLib.MainContext.default()
    end = time.time() + ms / 1000.0
    while time.time() < end:
        while ctx.pending():
            ctx.iteration(False)
        time.sleep(0.01)


def expect(label, got, want):
    global failures
    ok = got == want
    print(
        ("ok   " if ok else "FAIL ") + f"{label}: got {got!r}" + ("" if ok else f", want {want!r}")
    )
    if not ok:
        failures += 1


class Client:
    def __init__(self):
        self.commits = []
        self.preedit = ""
        conn = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        im = Gio.DBusProxy.new_sync(
            conn, Gio.DBusProxyFlags.NONE, None, SERVICE, IM_PATH, IM_IFACE, None
        )
        res = im.call_sync(
            "CreateInputContext",
            GLib.Variant("(a(ss))", ([("program", "ttime-smoke")],)),
            Gio.DBusCallFlags.NONE,
            5000,
            None,
        )
        path = res.get_child_value(0).get_string()
        self.ic = Gio.DBusProxy.new_sync(
            conn, Gio.DBusProxyFlags.NONE, None, SERVICE, path, IC_IFACE, None
        )
        self.ic.connect("g-signal", self._on_signal)
        # Preedit text (1<<1), formatted preedit (1<<4): what a client that draws
        # its own preedit asks for.
        self.call("SetCapability", GLib.Variant("(t)", ((1 << 1) | (1 << 4),)))
        self.call("FocusIn")
        pump(500)

    def call(self, name, args=None):
        return self.ic.call_sync(name, args, Gio.DBusCallFlags.NONE, 5000, None)

    def _on_signal(self, _proxy, _sender, signal, params):
        if signal == "CommitString":
            self.commits.append(params.get_child_value(0).get_string())
        elif signal == "UpdateFormattedPreedit":
            parts = params.get_child_value(0)
            self.preedit = "".join(
                parts.get_child_value(i).get_child_value(0).get_string()
                for i in range(parts.n_children())
            )

    def key(self, name, state=0):
        res = self.call(
            "ProcessKeyEvent",
            GLib.Variant("(uuubu)", (KEYVAL[name], XCODE[name], state, False, 0)),
        )
        pump()
        return res.get_child_value(0).get_boolean()

    def take_commits(self):
        out = "".join(self.commits)
        self.commits.clear()
        return out


def main():
    scheme = os.environ.get("TTIME_SMOKE_SCHEME", "ewts")
    c = Client()
    if scheme == "ewts":
        c.key("k")
        expect("preedit after k", c.preedit, "ཀ")
        c.key("a")
        c.key("space")
        expect("commit at space", c.take_commits(), "ཀ་")
    else:
        c.key("q")
        got = c.take_commits()
        print(f"{scheme}: Q with X keycode {XCODE['q']} committed {got!r}")
        if os.environ.get("TTIME_SMOKE_EXPECT_Q"):
            expect("Q commits the table's Q cell", got, os.environ["TTIME_SMOKE_EXPECT_Q"])
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
