# Experiment: Path A free IAST lexicon (issue #45)

Research only. **Does not** write or replace `data/sanskrit/iast-lexicon.tsv`.

Path A is the **provisional preferred** DFSG-compatible design, subject to Hellwig
licence confirmation. Details: `docs/reference/sanskrit-free-lexicon-spike.md`,
`SOURCES.md`.

## Build

Needs a local checkout of Hellwig’s `dcs/data/conllu` tree (full dump for
production-shaped runs; a sparse subset only for smoke tests).

```bash
python3 prototype_from_conllu.py /path/to/OliverHellwig/sanskrit/dcs/data/conllu ./out
```

Outputs `out/free-iast-path-a.tsv` and `out/MANIFEST.json` (per-file SHA-256 of
every CoNLL-U input, normalisation rules, licence status
`awaiting_upstream_clarification`).

Re-run twice on the same tree: TSV bytes and manifest checksums (aside from
`generated_utc`) must match.

## Independence from NC data

The script never opens Cologne MW/BHS files or `data/sanskrit/`. It never reads
`dictionary.csv`. Optional Mangalam / Lugli supplements are documented in
`SOURCES.md` but not imported by this script.
