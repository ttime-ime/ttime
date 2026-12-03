# 0007: Free core, optional data and art packages

**Status:** Accepted with amendments, 2 December 2026 (proposed 30 November
2026). The structure (decisions 1 to 3 and 5 to 6, and the Sanskrit packaging
boundary) is accepted. Decision 4 (artwork licence) was left open then.
**Decided later on 2 December 2026:** the artwork is licensed CC BY 4.0 (option (a)
of decision 4; `docs/reference/assets.md`). The text below is as it was written.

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
   choose yet. The maintainer is the sole author of all art and will remain so,
   so one licence for the whole art tree is possible (a free licence such as
   CC BY or CC BY-SA); choose it when the art settles, because it must hold for
   everything later added. Until then, issue #53 keeps the inventory, and CI
   checks that every asset appears in it. Whatever is chosen, record author, method, tool and terms for each
   asset.
5. **Data directories** each carry a README and `copyright` stanza stating
   source, licence and what was changed.
6. **No new runtime dependency on a service** without an opt-in setting and a
   privacy note.

### Packaging boundary for NC / non-free Sanskrit data (issue #45)

For eventual Debian `main` inclusion, “optional” means all of the following — not
only that the installed app can tolerate a missing file:

1. **The free source package must not contain** the NC lexicon
   (`data/sanskrit/iast-lexicon.tsv` or any rebuild from Cologne MW/BHS under
   CC BY-NC-SA).
2. **The free build must not require or download** NC data (no build-Depends
   fetch, no vendored NC tarball in `debian/`, no network step that pulls GRETIL
   or Cologne NC sources).
3. **T-Time must be fully functional without it** (IAST suggestions off or
   empty; all other input features work).
4. **Any optional NC lexicon is a separate distribution** (outside `main`, e.g.
   upstream-only or `non-free`), under its own licensing conditions and
   `copyright` stanza.
5. **Tests shipped in the Debian source package must not depend on NC fixtures**,
   including GRETIL evaluation texts (CC BY-NC-SA). Free-package CI may use only
   DFSG-free fixtures (e.g. synthetic IAST strings, or Hellwig CoNLL-U under a
   confirmed BY licence). Research evals that use GRETIL stay outside the Debian
   source tree (local/`experiments/` not installed; or documented as
   maintainer-only).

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
Cologne dictionary terms (issue #3); Mangalam lemma-extract licensing
(`docs/reference/mangalam-licensing-audit.md`); who maintains the data packages.
