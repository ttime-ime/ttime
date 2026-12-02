# Linux GTK panels: accessibility audit (issue #36)

**Date:** 2 December 2026. **Method:** reading the code in `linux/ui/` and `linux/settings/`.
**Not done:** nobody has run Orca, a keyboard-only session, or AT-SPI inspection (`accerciser`,
`gtk4-demo`'s inspector) against the panels. Every item below is what the code implies; items
marked *verify* need a real session before they are filed as defects. No fixes are made here.

## How the panels work, and why it matters

The Symbols, Stacker, Dictionary and Converter windows are GTK4 windows owned by the input
method, not by the application being typed into. They must not take focus from that
application, so almost every control is made unfocusable on purpose:

- `navigator.c` makes the window focusable, then captures every key at the window (capture
  phase) and routes it to the current page (`nav_key` in `symbols_panel.c`, `stacker_panel.c`);
  tabs, the close button and all grid cells have `can_focus`/`focusable` off.
- The toolbar (`mode_toolbar.c`) uses `never_focus()` on every button and on the pill.

So **keyboard use is by a private key scheme** (arrows, Enter, Backspace, type-ahead, Esc), not by
Tab and Space. That is reasonable for an input method, but it means GTK's own accessibility
support (focus tracking, Tab order, "focused item changed" events) does nothing for these
windows, and the private scheme has to be made visible to assistive technology by hand. Today
it is not.

## Defects, by area

Severity: **High** blocks a screen-reader or keyboard-only user from a feature; **Medium** makes
it harder; **Low** polish.

### Symbols and Stacker (`symbols_panel.c`, `stacker_panel.c`)

| # | Severity | Finding | Where |
|---|---|---|---|
| S1 | High | The selected cell is shown only by a CSS class (`on`). No accessible state (`GTK_ACCESSIBLE_STATE_SELECTED`) and no focus ever lands on a cell, so a screen reader hears nothing as the arrows move. Needs either a real focusable list/grid (`GtkGridView`) or an announcement of the current cell, e.g. through an `aria-live`-style live region (`GTK_ACCESSIBLE_ROLE_STATUS` label updated on each move). | `symbols_panel.c` `nav_key`, `rebuild_grid` |
| S2 | High | Cell buttons are labelled with the glyph itself (or "·" when empty). The descriptive name is only a tooltip. A speech engine may say nothing for a combining mark or Tibetan letter. Set the accessible label to the Unicode name (`GTK_ACCESSIBLE_PROPERTY_LABEL`) and keep the glyph as the visible label. *Verify whether Orca falls back to the tooltip in GTK 4.* | `symbols_panel.c:219-229` |
| S3 | Medium | Stacker's example buttons (`ak->example`, vowels, marks) have the same problem: glyph label, key name only as tooltip. | `stacker_panel.c:217-253` |
| S4 | Medium | The category title ("Category: all") and the hint label change as the user pages, with no live-region role, so changes are not announced. | `symbols_panel.c:300-312` |
| S5 | Medium | The Stacker preview (`g.preview`, `g.preview_meta`) is the result of what was typed; it changes on every key and is not announced. | `stacker_panel.c:475-488` |
| S6 | Low | Insert and Clear buttons are unfocusable; they are reachable only through Enter/Backspace, which is not stated in an accessible description. | `stacker_panel.c:496-504` |

### Toolbar (`mode_toolbar.c`)

| # | Severity | Finding | Where |
|---|---|---|---|
| T1 | High | Buttons are built from a custom-drawn widget (`TTimeGlyphFace`, snapshot drawing) as the button child. It exposes no text, and only a tooltip names the button; apart from the logo and the "Input mode" pill, nothing sets an accessible label. *Verify what Orca announces.* | `make_button`, `glyph_face_*` |
| T2 | High | The Tibetan/Latin mode is shown by drawing. The pill has a label ("Input mode") but not its value, and mode changes are not announced. The lock button has no label and no pressed/checked state. Expose the state (`GTK_ACCESSIBLE_STATE_CHECKED` or `PRESSED`) and announce changes. | `mode_toolbar.c:1182-1200` |
| T3 | Low | The toolbar is never focusable, so a keyboard-only user can change mode only through the IM key bindings. State that in the documentation. | `never_focus` |

### Navigator window (`navigator.c`)

| # | Severity | Finding | Where |
|---|---|---|---|
| N1 | Medium | Tabs are toggle buttons with `focusable` off. The current tab is not announced when it changes (Dictionary, Symbols, Stacker). | `navigator.c:396-410` |
| N2 | Low | The close button's label is "×" (a screen reader says "multiplication sign"); its tooltip says "Close (Esc)". Set the accessible label to "Close". | `navigator.c:413-419` |
| N3 | Low | The resize grip is a drawing area. Mark it decorative or give it a role and label. | `navigator.c:210, 443` |
| N4 | *Verify* | Window titles: not checked whether the windows have titles that a screen reader announces on appearing (they are shown and hidden by the IM, not opened by the user). | |

### Dictionary (`dictionary_panel.c`)

| # | Severity | Finding | Where |
|---|---|---|---|
| D1 | High | The panel is a `WebKitWebView` with focus switched off, and the search box is a field in the page (`#q`) that the host fills with composed keys. A screen reader cannot reach the field or the results: the web view never takes focus, and the page's own accessibility tree is exposed only when it does. *Verify with Orca.* The structure (a real `GtkEntry` plus a results list) would fix this, and it overlaps issue #37 (replace or isolate WebKitGTK). | `dictionary_panel.c:799-830` |
| D2 | Medium | The IM is switched off inside the page on purpose (it would call back into T-Time and crash), so assistive technology that injects text cannot use the page's input method either. | `webkit_web_view_set_input_method_context(g.web, NULL)` |

### Converter window (`convert_window.c`)

The only window made of ordinary focusable widgets.

| # | Severity | Finding | Where |
|---|---|---|---|
| C1 | Medium | "Input" and "Result" are plain labels not tied to their text views (`GTK_ACCESSIBLE_RELATION_LABELLED_BY`), and the direction drop-down has no label, so a screen reader announces unnamed text areas. | `convert_window.c:329-380` |
| C2 | Low | Escape closes the window and Enter converts; both are stated visually only. | `on_win_key_pressed`, `on_input_key_pressed` |

### Preferences (`linux/settings/main.c`)

The best of the set: checkboxes take their label from their child, the scroll areas and the About
picture have accessible labels (`main.c:151, 464, 594`).

| # | Severity | Finding | Where |
|---|---|---|---|
| P1 | Medium | Drop-downs (`gtk_drop_down_new_from_strings`) sit beside a separate label widget with no `LABELLED_BY` relation (scheme, output, start mode, look), so their purpose is not announced. | `main.c:610-640` |
| P2 | *Verify* | Focus order and keyboard operation of the About column and the collapse/expand button (`about_button`). | `main.c:675-702` |

## Tibetan text and Orca

The speech engines normally installed with Orca (eSpeak NG, Speech Dispatcher modules) have
no Tibetan voice and may spell or skip Tibetan codepoints. So accessible names should not
depend on the glyph being pronounced: give each control an English accessible name (the Unicode
name or a plain description) and, where it helps, the glyph in the description. *Verify with a
real Orca session which of Tibetan letters, combining marks and the dotted circle are spoken.*

## What would be needed to close this issue

1. A session with Orca (GNOME and KDE) on the panels, and a keyboard-only pass, to confirm or drop
   each *verify* and High item above.
2. One issue per confirmed defect, labelled `accessibility` (the label does not exist yet).
3. A design decision for the unfocusable panels (S1, T2, D1): focusable list widgets inside the
   navigator window, or live-region announcements from the existing key handler. The second
   keeps the current focus model and is the smaller change.
