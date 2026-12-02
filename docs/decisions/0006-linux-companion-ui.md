# 0006: Linux engine and companion UI

**Status:** Accepted with amendments, 2 December 2026 (proposed 30 November
2026). Describes the existing Fcitx5 design.

**Amendment to decision 1:** IBus stays in-process, as it is. The split is
adopted only if the spike (issue #34) finds real crashes or lifecycle
problems in the in-process chrome. Decisions 2 to 6 are accepted as written.

## Context

The Fcitx5 addon is free of GTK and delegates floating chrome to `ttime-ui` over
a Unix socket (NDJSON). The IBus engine hosts GTK in-process. On GNOME Wayland the
chrome forces XWayland. Wayland forbids global window placement and synthetic
input. The dictionary panel uses WebKitGTK and libsoup, which are large build and
runtime dependencies.

## Decision (proposed)

1. **Two processes everywhere.** The engine does typing, preedit, candidates and
   mode. A companion process (`ttime-ui`) owns Stacker, Symbols, Dictionary,
   Toolbar and Settings. IBus adopts the same split.
2. **Text enters documents only through the input-method commit path.** No
   synthetic keystrokes, no X-only tricks, as the foundation.
3. **One message schema** for the engine-to-companion channel, defined in a
   single file. Transport stays a Unix socket; D-Bus is adopted only if portals
   or Flatpak require it.
4. **GTK 4** remains the toolkit. A Qt 6 companion is re-evaluated only if KDE
   users report integration failures.
5. **XWayland chrome is a compatibility layer with an exit plan**, not a design
   assumption. Ordinary toplevel windows are the native-Wayland fallback.
6. The Dictionary panel's WebKitGTK dependency is reviewed (see Debian
   readiness): a native widget list, or a package split, may be preferable.

## Alternatives

- Keep IBus in-process: one less process; a GTK crash kills the engine. Kept as
  the current state until the split is justified by testing.
- D-Bus first: more tooling; more policy files.
- Qt 6 companion: better on KDE; a second UI stack; heavier packaging.

## Consequences

- Process lifecycle and crash recovery need tests (engine survives companion
  death, companion reconnects).
- Flatpak can only carry the companion; the engine must live on the host.
- MarinaMoji may share the schema and helper if it adopts the same pattern.

## Open

Is the in-process IBus chrome causing real crashes? Does the helper start
reliably under systemd user sessions and Flatpak? What is the minimum
functionality when the companion is absent?
