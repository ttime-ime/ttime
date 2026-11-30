# 0005: Language, input scheme and writing profile as separate axes

**Status:** Proposed, 30 November 2026. Nothing implemented.

## Context

T-Time has one input scheme (EWTS) and a few profile-like options
(`Options::diplomatic`, Sanskrit suggestions). Decision 0004 and its addendum
anticipate more schemes. The Linux expansion brief names three independent
dimensions. Without a rule, each new feature will be wired to one scheme.

## Decision (proposed)

Model three independent settings in `ttime-core` and expose them through the C
ABI and the shared preferences schema:

1. **Language:** `bo-classical`, `bo-modern`, `dz`, others later. Affects
   orthographic checks, dictionaries, localisation, default fonts. It does not
   choose keys.
2. **Input scheme:** `ewts` (default), later `wylie-plain`, `layout:dzongkha-2009`,
   `layout:…`, `visual`, `user:<file>`. Two kinds, as in 0004: transliteration
   (Latin buffer, commit on space) and direct layout (table from physical key and
   modifier layer to Unicode). Both produce an `Outcome`.
3. **Writing profile:** `everyday`, `academic`, `classical`, `sanskrit`,
   `diplomatic`. Chooses diagnostics, suggestions, and which checks run. Does not
   change committed output except where a scheme documents it.

Rules:

- EWTS with the current settings must produce byte-identical results before and
  after the seam is added. Existing fixtures are the test.
- Visual composition (the Stacker) is available under every scheme and always
  inserts Unicode.
- Settings store the three values separately. A change in one never resets
  another.
- Direct layouts need the physical-key seam (issue #16) and are not implemented
  by translating keys to Wylie.

## Alternatives

- One flat "mode" list (EWTS, Dzongkha, Academic EWTS…). Simple UI; multiplies
  combinations and mixes concerns. Rejected.
- Profiles as separate engines. Duplicates logic. Rejected.

## Consequences

- A core scheme trait and an ABI version bump.
- A settings schema in the core.
- UI: a scheme selector, a profile selector and a language selector, hidden
  unless more than one value is available, so current users see no change.

## Open

Whether language and profile need a user-visible control in the first release;
which profile defaults ship for each scheme; how a user-defined layout declares
its language.
