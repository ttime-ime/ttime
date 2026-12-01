# Path A sources and licensing (provisional)

**Status:** Oliver Hellwig replied on 2026-12-01 (email: "just go ahead"; informal permission, not a licence text, and it does not cover Cologne's rights in MW-derived headwords). Still awaiting Cologne for the separate NC production list. Path A is the provisional preferred
DFSG-compatible design. Production `data/sanskrit/iast-lexicon.tsv` is unchanged.

## Primary input (required)

| Item | Value |
|---|---|
| Upstream | `https://github.com/OliverHellwig/sanskrit` |
| Subtree | `dcs/data/conllu/` |
| Spike pin observed | commit `8aeed5a1343d0e48b64eb32af8c00e8c6eb29359` (2026-08-24) |
| GitHub dump licence statement | **CC BY 4.0** (`readme.md` in that subtree) |
| DCS website impressum | **CC BY 3.0** (`sanskrit-linguistics.org`, fetched 2026-11-30) |
| What we read | `files/*/*.conllu` lemma column only |
| What we do **not** read | `lookup/dictionary.csv` (glosses; MW-derived provenance unresolved) |

Attribution (draft, pending Hellwig’s preferred wording):

> Lemma list and corpus frequencies derived from the Digital Corpus of Sanskrit
> (Oliver Hellwig). CoNLL-U annotations used under CC BY (version pending
> clarification). No dictionary definitions are included.

## Explicitly excluded (NC or unresolved)

- Cologne Monier-Williams / Edgerton (`csl-orig`) — headers CC BY-NC-SA 3.0
- T-Time `data/sanskrit/iast-lexicon.tsv` — derived from the above
- kosha `lemma_frequency.tsv` as a redistributed source — hub CC BY-SA 4.0
  (Path A recounts from CoNLL-U to avoid ShareAlike on our package)
- Digital Sanskrit Buddhist Canon (DSBC) — not an open licence; reproduction
  prohibited without permission
- GRETIL plaintext as a lexicon source — CC BY-NC-SA 4.0 (eval fixture only)

## Optional DFSG-compatible supplements (not in Path A core)

Investigated 2026-11-30; **not** wired into the prototype yet.

| Resource | Licence | Role | Caveat |
|---|---|---|---|
| Mangalam Corpus of Buddhist Sanskrit Literature (lemmatized), Zenodo `10.5281/zenodo.15739330` | Zenodo **CC BY 4.0**; upstream **unresolved** | Large Buddhist lemma inventory (~96k lemmas) | Metadata: mostly Mehner/GRETIL derivative permission; many empty / “permission to be asked”. Ask Lugli before shipping — `docs/reference/mangalam-licensing-audit.md` |
| Visual Dictionary and Thesaurus of Buddhist Sanskrit (Data), Zenodo `10.5281/zenodo.13985112` | **CC BY 4.0** | Small curated semantic set (144 lemmas in v5) | Deep annotation of selected lemmas, not a general word list |
| English Wiktionary Sanskrit lemmas (via Kaikki dumps) | **CC BY-SA 4.0** | Possible BY-SA supplement | ShareAlike; coverage of Buddhist technical terms uneven |
| IIT Bombay Sanskrit WordNet | GPL-3.0 / GFDL | Probably unsuitable for a simple word list package | Copyleft complexity; not evaluated in depth |

Checksums observed during the spike (for rebuild verification):

| File | SHA-256 |
|---|---|
| `Lugli_Quinones2024_VisualDictionaryOfBuddhistSanskrit_LexicalData.csv` | `279132e05a419d3e4c493b22e5bd25f2d73c57dbd35b104dfaaa38bf14d51ff5` |
| `LugliAndQuinones2025_BuddhistSanskritCorpus_lemmatized.zip` | `51c16b126bac751e5dec156eec20c5e385def42cdc2051edf474bf44d6e7bd6d` |

## Independently curated T-Time micro-list (feasibility)

Feasible as a separate optional resource (e.g. `ttime-data-sanskrit-buddhist-curated`)
under CC0 or CC BY 4.0 **authored by the maintainer**, containing only terms the
maintainer types from personal knowledge / public-domain citation forms — **not**
copied from the NC lexicon. Natural candidates after Path A + Mangalam still miss
`catuṣkoṭi` and `trisvabhāva` on the diagnostic probe. Keep this list tiny and
documented; do not bulk-import Edgerton.

## Normalization rules (must match the script)

See `NORMALIZATION` in `prototype_from_conllu.py` and the emitted `MANIFEST.json`.
