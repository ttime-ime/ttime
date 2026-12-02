# Linux input methods: architecture and display protocols

**Status:** Planning, 30 November 2026. Describes what exists, what is unverified,
and what is proposed. Proposed items are marked **Proposed**.

## 1. What exists (verified in the tree)

- One C ABI (`ttime-ffi`) behind two frontends. `linux/common/composer_host.c`
  turns an XKB keysym plus modifier bits (`keynorm.h`) into `KeyInput` and an
  `Outcome`; both IBus (`linux/ibus/src/engine.c`) and Fcitx5
  (`linux/fcitx5/src/ttime_engine.cpp`) call it. The linguistic logic is not
  duplicated.
- IBus: preedit with underline, commit on Space/Return, accent and Sanskrit
  candidates in IBus's candidate panel, surrounding text for the Dictionary
  (capability-gated, `IBUS_CAP_SURROUNDING_TEXT`).
- Fcitx5: the same, with GTK chrome in an out-of-process helper `ttime-ui`
  (Unix socket, NDJSON) so a panel crash cannot take down fcitx5.
- Floating toolbar, Symbols, Stacker, Dictionary in GTK 4; on GNOME Wayland the
  engine forces the X11 (XWayland) GDK backend so windows can stay above
  applications and not take focus (`linux/ttime-ui/main.c`).

## 2. Per-framework design questions

| Concern | IBus | Fcitx5 | Notes |
|---|---|---|---|
| Key events | `process_key_event(keyval, keycode, state)` | `keyEvent` with `Key` and `rawKey` | Both provide keycode: enough for a physical-key seam (#16) |
| Preedit | `update_preedit_text` | `inputPanel().setClientPreedit` | Same `Outcome.preedit` |
| Candidates | native lookup table | native candidate list | Used for accents and Sanskrit; keep native |
| Commit | `commit_text` | `commitString` | Wayland drops commits to unfocused contexts: Symbols/Stacker inserts are queued until focus returns (already implemented for Fcitx5) |
| Surrounding text | `get_surrounding_text` | `surroundingText()` | Optional; apps without it fall back to typing the word in the panel |
| Focus | `focus_in/out` | `activate/deactivate` | Mode memory is shared across contexts in one engine process |
| Layout | component `<layout>default</layout>` | `inputmethod/ttime.conf` | Keeps the user's XKB layout so EWTS letters are typed on it |
| Settings | INI file watched by the engine | same file | One schema |
| Multiple contexts | one engine process | one addon, per-IC state | Check mode lock behaviour across ICs under test |
| Companion UI | in-process GTK (shares the GLib loop) | `ttime-ui` helper | Two models; see ADR 0006 |

**Layout handling.** Today the engine inherits whatever Latin layout was active.
A positional Tibetan scheme needs the opposite: ignore the Latin layout and read
the physical key. IBus can request a specific XKB layout in the component file;
Fcitx5 can name a layout in the input method config; both must be checked. This
is the Linux half of issue #16.

## 3. Avoiding duplicate logic (Proposed)

Keep the rule that a framework file may only (a) translate events into
`KeyInput`, (b) apply an `Outcome`, (c) place chrome. Add a core-level
conformance suite, `tests/hostcontract`, that feeds scripted event traces
through `composer_host` and asserts identical `Outcome` streams, run in CI
without a display. The existing `ffi-smoke` is the seed.

## 4. Display protocols

| Topic | X11 | Native Wayland | XWayland |
|---|---|---|---|
| Floating windows above apps | Possible | Not generally possible; layer-shell only on wlroots-style compositors | Works; current approach on GNOME |
| Cursor-relative positioning | Absolute coordinates | Compositor decides; input-method popup surface exists in protocol but not for arbitrary windows | Coordinates are in X space; wrong on mixed-DPI setups (H) |
| Global shortcuts | Grab keys | No grabs; shortcuts must go through the IME key path (works only while T-Time is focused) or compositor config | As X11 for X clients |
| Focus | App-controlled | Compositor-controlled | Mixed |
| Clipboard | Open | Restricted to focused clients | Mixed |
| Text insertion from panels | Could synthesize keys (**do not**) | Only via the IM `commit_string` | same |

**Rule (Proposed, ADR 0006):** panel insertion goes through the input-method
commit path only. No synthetic keystrokes, no `xdotool`, no X-only positioning
as the foundation. XWayland for floating chrome is acknowledged as a **temporary
compat layer** with an explicit exit plan.

**Known compositor facts (V, see ecosystem survey):** GNOME/Mutter is
text-input v3 only; KWin supports v1, v2, v3; IBus 1.5.32 supports the Wayland
input-method v2 protocol (Sway, Hyprland, COSMIC); Chromium and Electron on
Wayland are the usual breakage.

**Native-Wayland UI options (H, spikes):**

1. Render Symbols/Stacker/Dictionary as an ordinary toplevel window the user
   places (no always-on-top), opened from a menu item or a shortcut handled by
   the engine. Needs no special protocol. Loses "stays above app".
2. Use the candidate/popup surface from the IM protocol for small lists only
   (accents, suggestions) and keep the large panels as toplevels.
3. Use `wlr-layer-shell` where available (Sway, Hyprland); not on GNOME.
4. A KDE and a GNOME shell extension for toolbar placement: high maintenance;
   not recommended before a user need appears.

**Spike #38 (GNOME first, 2026-12-02):** prototype
`experiments/wayland-panels/`; matrix and recommendation in
[wayland-panels-spike.md](reference/wayland-panels-spike.md). On Mutter,
separate `GtkWindow` panels steal focus (`WOULD_HIDE`); keep XWayland for
shipping chrome until a deliberate UX change. KDE/Sway cells still pending.

## 5. Companion interface (Proposed)

Split the product into:

- **Engine** (IBus engine or Fcitx5 addon): typing, preedit, candidates, mode.
  Small, no GTK.
- **Companion** (`ttime-ui`): Stacker, Symbols, Dictionary, Toolbar, Settings.
  Out-of-process, already the Fcitx5 model; extend to IBus.

The channel is today a Unix socket with NDJSON. D-Bus (session bus,
`org.ttime.Companion`) is the alternative; its advantages are activation,
introspection, and Flatpak portals. Its costs are a bus dependency and policy
files. Recommendation: keep the socket until Flatpak or portals demand D-Bus;
define the message schema in one file so either transport can carry it.
Technology for the companion: **GTK 4** (already in use, native on GNOME,
works on KDE) versus **Qt 6** (native on KDE, heavier to package, a second UI
stack). Recommendation: stay on GTK 4. Re-evaluate only if KDE users report
integration problems. MarinaMoji: see its own repo; the same `TTimeHost`
abstraction and the `ttime-ui` helper pattern could be shared if a common
library is extracted. This was not investigated (no access in this audit).

## 6. Desktops and support tiers (Proposed)

| Tier | Meaning | Candidates |
|---|---|---|
| Official | CI tests, maintainers fix regressions | GNOME on Wayland with IBus; KDE Plasma on Wayland with Fcitx5 |
| Community | Documented, best effort | GNOME on X11 with IBus; KDE X11; Cinnamon and XFCE (IBus, X11); LXQt (Fcitx5) |
| Experimental | Starts working; known gaps | Sway/Hyprland (IBus input-method-v2), COSMIC |

Tiers are proposals; they depend on who tests. See the matrix.

## 7. Accessibility

GTK 4 gives AT-SPI by default for standard widgets. Custom-drawn glyph grids need
explicit roles and keyboard navigation. A review against orca and keyboard-only
use is part of epic 4. Screen-reader announcement of Tibetan text depends on the
reader's language support (H).

## 8. Open questions

- Does Fcitx5 on GNOME Wayland (non-KWin) need extra environment variables for
  GTK and Qt applications in our target distributions?
- Does the XWayland chrome misplace itself on fractional scaling?
- Can the Flatpak sandbox reach the `ttime-ui` socket and IBus/Fcitx5 portals?
- Which XKB layout does IBus apply when the engine requests `default` after a
  layout switch?
