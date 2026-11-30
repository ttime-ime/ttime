#!/usr/bin/env python3
"""Path A: attested DCS CoNLL-U lemmas + Buddhist counts (issue #45).

Provisional preferred DFSG path. Independent of Monier-Williams / Edgerton and of
data/sanskrit/iast-lexicon.tsv. Does not read dictionary.csv.

Determinism: CoNLL-U files are visited in sorted path order; output rows are sorted
by (-count_all, -count_buddhist, word). Same inputs → same TSV bytes.

usage:
  prototype_from_conllu.py <conllu-root> <out-dir>
  prototype_from_conllu.py /path/to/dcs/data/conllu ./out

Writes:
  out-dir/free-iast-path-a.tsv
  out-dir/MANIFEST.json   (counts, rules, input file list + per-file sha256)
"""

from __future__ import annotations

import collections
import hashlib
import json
import os
import sys
import time
import unicodedata
from pathlib import Path

# Folders used for count_buddhist (same set as scripts/build-sanskrit-lexicon.py).
BUDDHIST_TEXTS = (
    "Abhidharmakośa",
    "Abhidharmakośabhāṣya",
    "Avadānaśataka",
    "Bodhicaryāvatāra",
    "Buddhacarita",
    "Lalitavistara",
    "Laṅkāvatārasūtra",
    "Saddharmapuṇḍarīkasūtra",
    "Śikṣāsamuccaya",
)

# High-frequency short lemmas excluded by a bare ≥3-letter rule (~10% of tokens).
SHORT_KEEP = ("a", "api", "ca", "eva", "hi", "iti", "ka", "na", "sa", "tu", "vā")

PIPELINE_ID = "path-a-conllu-attested-v1"
NORMALIZATION = {
    "unicode": "NFC",
    "lemma_column": 3,
    "skip_multiword_range_ids": True,
    "skip_upos": ["PUNCT", "_"],
    "skip_empty_lemma": True,
    "skip_halfwidth_mojibake_ff00_ffef": True,
    "min_base_letters": 3,
    "short_allowlist": list(SHORT_KEEP),
    "base_letters": "NFD then drop combining marks; length of remainder",
}


def letters(w: str) -> str:
    return "".join(
        c for c in unicodedata.normalize("NFD", w) if not unicodedata.combining(c)
    )


def keep(w: str) -> bool:
    return len(letters(w)) >= 3 or w in SHORT_KEEP


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def iter_conllu_paths(conllu_root: Path) -> list[Path]:
    files_root = conllu_root / "files"
    if not files_root.is_dir():
        raise SystemExit(f"missing {files_root} (expected Hellwig dcs/data/conllu layout)")
    paths = [p for p in files_root.glob("*/*.conllu") if p.is_file()]
    return sorted(paths, key=lambda p: str(p).encode("utf-8"))


def read_counts(paths: list[Path]) -> tuple[collections.Counter, collections.Counter]:
    all_c: collections.Counter = collections.Counter()
    bud_c: collections.Counter = collections.Counter()
    buddhist = set(BUDDHIST_TEXTS)
    for path in paths:
        text = path.parent.name
        with path.open(encoding="utf-8") as fh:
            for line in fh:
                if not line[:1].isdigit():
                    continue
                cols = line.rstrip("\n").split("\t")
                if len(cols) < 10 or "-" in cols[0] or cols[3] in ("PUNCT", "_"):
                    continue
                lemma = cols[2]
                if lemma in ("_", "") or any("\uff00" <= ch <= "\uffef" for ch in lemma):
                    continue
                lemma = unicodedata.normalize("NFC", lemma)
                all_c[lemma] += 1
                if text in buddhist:
                    bud_c[lemma] += 1
    return all_c, bud_c


def main() -> None:
    if len(sys.argv) != 3:
        print(__doc__.strip(), file=sys.stderr)
        sys.exit(2)
    conllu_root = Path(sys.argv[1]).resolve()
    out_dir = Path(sys.argv[2]).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    readme = conllu_root / "readme.md"
    if not readme.is_file():
        # Hellwig tree sometimes uses README casing variants
        for alt in ("README.md", "Readme.md"):
            if (conllu_root / alt).is_file():
                readme = conllu_root / alt
                break

    paths = iter_conllu_paths(conllu_root)
    all_c, bud_c = read_counts(paths)
    rows = sorted(
        ((w, all_c[w], bud_c[w]) for w in all_c if keep(w)),
        key=lambda r: (-r[1], -r[2], r[0]),
    )

    tsv_path = out_dir / "free-iast-path-a.tsv"
    with tsv_path.open("w", encoding="utf-8", newline="\n") as f:
        f.write("word\tcount_all\tcount_buddhist\n")
        for w, a, b in rows:
            f.write(f"{w}\t{a}\t{b}\n")

    file_entries = [
        {
            "path": str(p.relative_to(conllu_root)),
            "sha256": sha256_file(p),
            "bytes": p.stat().st_size,
        }
        for p in paths
    ]
    manifest = {
        "pipeline_id": PIPELINE_ID,
        "generated_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "conllu_root": str(conllu_root),
        "readme_sha256": sha256_file(readme) if readme.is_file() else None,
        "license_expected": {
            "github_conllu_readme": "CC BY 4.0",
            "dcs_website_impressum": "CC BY 3.0",
            "status": "awaiting_upstream_clarification",
            "attribution": "Hellwig, Oliver. Digital Corpus of Sanskrit (DCS), 2010–.",
        },
        "excludes": [
            "dictionary.csv (meanings and unresolved MW-derived headword provenance)",
            "kosha lemma_frequency.tsv (CC BY-SA packaging; recount from CoNLL-U instead)",
            "data/sanskrit/iast-lexicon.tsv (CC BY-NC-SA 3.0 production lexicon)",
            "Monier-Williams / Edgerton Cologne sources",
        ],
        "normalization": NORMALIZATION,
        "buddhist_texts_for_count_buddhist": list(BUDDHIST_TEXTS),
        "input_conllu_files": len(paths),
        "input_files": file_entries,
        "output": {
            "tsv": tsv_path.name,
            "tsv_sha256": sha256_file(tsv_path),
            "lemmas": len(rows),
            "tokens_all": int(sum(all_c.values())),
            "tokens_buddhist": int(sum(bud_c.values())),
        },
    }
    man_path = out_dir / "MANIFEST.json"
    man_path.write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    print(f"{len(rows):,} lemmas → {tsv_path}")
    print(f"manifest → {man_path} ({len(paths)} input files)")


if __name__ == "__main__":
    main()
