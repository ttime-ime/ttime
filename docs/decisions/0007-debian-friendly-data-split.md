# 0007: Free core, optional data and art packages

**Status:** Proposed, 30 November 2026. Nothing changed in the shipped packages.

## Context

The code is MIT OR Apache-2.0. The Sanskrit list is CC BY-NC-SA 3.0. The
illustrations and logos are not licensed for reuse. The Dictionary tab fetches
from a third-party site. Debian `main` requires a licence that allows
modification and redistribution, including commercial (DFSG 6). The repository
already says the IAST list should not go into `main` (`packaging/README.md`).

## Decision (proposed)

1. **Define a free core:** engine, tools, settings, stacker/symbol data,
   fixtures, documentation. Everything in it is under a DFSG-free licence.
2. **Move non-free or uncertain material into separately packaged, optional
   data:** the Sanskrit list (`ttime-data-sanskrit`), themed artwork
   (`ttime-themes-art`), any future dictionary data.
3. **Core works without them.** Missing Sanskrit data disables suggestions;
   missing art gives a plain theme; missing dictionary data leaves the
   Dictionary tab with the online link only and **no network call by default**.
4. **Artwork:** all images and logos were made by the maintainer, alone or with ChatGPT (maintainer statement, 30 November 2026), so no third-party rights holder needs clearing, and OpenAI's EU terms (updated 16 January 2026) assign its rights in Output to the user, subject to the caveats in the Debian audit; which files used ChatGPT is not yet recorded. The maintainer chooses one of (a) license it under a free
   licence and record provenance for each file; (b) keep it proprietary and
   exclude it from Debian; (c) replace with free-licensed art. This ADR does not
   choose. Whatever is chosen, record author, method, tool and terms for each
   asset.
5. **Data directories** each carry a README and `copyright` stanza stating
   source, licence and what was changed.
6. **No new runtime dependency on a service** without an opt-in setting and a
   privacy note.

## Alternatives

- Ship everything in one package outside Debian: simplest; closes the door on
  Debian and on institutions that require free licences.
- Relicense the Sanskrit list: not possible without the rights holders.
  Rebuild from freely licensed sources (for example DCS lemmas under CC BY 4.0
  alone) is a spike.

## Consequences

- Package structure in `linux_packaging_and_debian.md`.
- Settings must tolerate absent data.
- Release scripts need per-package manifests.

## Open

Which licence for artwork; whether a headword-only list is bound by the
Cologne dictionary terms (issue #3); who maintains the data packages.
