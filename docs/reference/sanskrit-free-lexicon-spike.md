# Spike: a freely licensed IAST word list (issue #45)

Date: 2026-11-30 (updated same day). Research only. **The production file
`data/sanskrit/iast-lexicon.tsv` was not changed.**

**Licensing decision: awaiting upstream clarification.** Emails to Oliver
Hellwig and the Cologne maintainers have been sent; issue #45 stays open until
an explicit go-ahead to replace production data.

## Question

Can T-Time replace the current Monier-Williams / Edgerton–based IAST list
(CC BY-NC-SA 3.0; Debian blocker) with a list built only from Digital Corpus of
Sanskrit (DCS) material that is free enough for Debian `main`—and would that
list still be useful for Sanskrit input?

## Short answer

1. **Path A is the provisional preferred DFSG design:** attested lemmas from
   Hellwig’s CoNLL-U dump + Buddhist counts + a short-word allow-list.
   Deterministic builder: `experiments/sanskrit-free-lexicon/`. Independent of
   all NC-licensed data.
2. **Coverage of lemmatised DCS text is close** to the current list (held-out
   Buddhist texts ≈90% of tokens). On independent GRETIL plaintext, a full
   Path A proxy alone trails the NC list slightly; **Path A + Mangalam
   (CC BY 4.0) Buddhist lemmas matches or beats NC** on most sūtra/śāstra
   samples (dhāraṇīs remain weak).
3. **Licensing of Path A CoNLL-U lemmas is awaiting Hellwig’s confirmation**
   (GitHub CC BY 4.0 vs website CC BY 3.0; attested lemmas vs MW-derived
   `dictionary.csv`). Do not ship until clarified.
4. **Do not replace the production lexicon** and do not close #45 until
   explicitly authorized.

## Inventories compared

| Inventory | What it is | Size (words with ≥3 base letters) | Licence signal |
|---|---|---:|---|
| **Current** `iast-lexicon.tsv` | MW + BHS headwords + counts from nine Buddhist DCS texts | 206,219 | CC BY-NC-SA 3.0 |
| **DCS** `dictionary.csv` | Hellwig lemma list (`word` + `grammar`; most rows also have English `meanings`) | 164,543 distinct words | GitHub dump: CC BY 4.0; website impressum: CC BY 3.0; **meanings (and likely many headwords) from MW digitisation** |
| **kosha** `lemma_frequency.tsv` | Whole-corpus lemma frequencies (SLP1) + grammar | 83,009 | Hub release CC BY-SA 4.0; `LICENSE-DATA.md` attributes DCS corpus stats as CC BY 3.0 |
| **Buddhist CoNLL-U (9 texts)** | Lemma counts regenerated from Hellwig’s free dump | 8,723 lemmas / 125,535 tokens | CC BY 4.0 (same dump) |

Pinned bytes used for this spike:

| File | SHA-256 | Source |
|---|---|---|
| `dictionary.csv` | `95172e5a626ada6322ec67173657b834b7f2bbe1db71250b8b2551c07feb60cd` | `OliverHellwig/sanskrit` @ `8aeed5a1343d` (2026-08-24), path `dcs/data/conllu/lookup/dictionary.csv` |
| `lemma_frequency.tsv` | `3d54e4dbf4fc90c75fdd10b7ab538ddde548718b703c935cadb4c22e43314d07` | `gasyoun/kosha` release `data-v0.1.0` |
| `dcs_cdsl_xref.tsv` | `208a62862b852077acc67f4aaacc2e581eaf0fe93ac1b8340cd93d6151974a3c` | same kosha release (15,902-row crosswalk; not used as a headword source) |

The “≈78,761 word–grammar records” figure from earlier notes was not matched to a
live file; the closest public Cologne/kosha export is `lemma_frequency.tsv`
(83,277 rows). Hellwig’s `dictionary.csv` is larger (~180k word–grammar rows).

## Union and intersection

On ≥3-letter IAST lemmas:

| Set | Size |
|---|---:|
| `dictionary.csv` only | 164,543 |
| `lemma_frequency` only | 83,009 |
| **Intersection** | **82,465** (99.3% of frequency; 50.1% of dictionary) |
| **Union** | **165,087** |
| Frequency-only extras | 544 (mostly participle / absolutives such as `ajānat`, `akṛtvā`) |
| Buddhist-9 lemmas outside the union | **0** |

**Combining the two inventories does not meaningfully enlarge the dictionary.**
Union is only **+0.33%** over `dictionary.csv` alone, but **+99%** over
frequency alone. For headword coverage, dictionary dominates; frequency’s value
is **ranking**, not vocabulary.

A “combined” lexicon that also folds in Buddhist-9 lemmas is the same 165,087
words: those lemmas are already inside the union.

## Regenerating Buddhist counts without the NC lexicon

Yes. The same nine folders used by `scripts/build-sanskrit-lexicon.py` were
read again from Hellwig’s CoNLL-U dump:

`Abhidharmakośa`, `Abhidharmakośabhāṣya`, `Avadānaśataka`, `Bodhicaryāvatāra`,
`Buddhacarita`, `Lalitavistara`, `Laṅkāvatārasūtra`, `Saddharmapuṇḍarīkasūtra`,
`Śikṣāsamuccaya`.

Result: **0 disagreements** with the non-zero counts already stored in
`iast-lexicon.tsv`. Buddhist frequency can be rebuilt from CC BY CoNLL-U alone;
it does not depend on MW/BHS.

Edgerton / MW `Buddh.` **labels** cannot be rebuilt that way. For ranking, use
Buddhist-corpus attestation instead of the `b` flag.

## Token coverage (DCS-lemmatised text)

Held-out Buddhist DCS texts **not** in the nine-text count set:
`Aṣṭasāhasrikā`, `Divyāvadāna`, `Mūlamadhyamakārikāḥ`
(117,466 tokens, 5,858 lemmas).

| Lexicon | Held-out token coverage | Held-out type coverage |
|---|---:|---:|
| Current MW+BHS | 88.99% | 91.74% |
| `dictionary.csv` headwords | **90.00%** | **99.13%** |
| `lemma_frequency` (all rows) | 89.98% | 98.92% |
| Frequency with count > 0 only (~59k) | 89.72% | 93.75% |
| Union / combined | **90.00%** | **99.13%** |
| Buddhist-9 lemmas alone | 85.25% | 66.76% |

Almost all of the remaining ≈10% gap is **short lemmas** (<3 base letters):
`ca`, `na`, `vā`, `a`, `kṛ`, … account for **10.0%** of held-out tokens. The
current builder drops those; a free pipeline should keep a small allow-list of
high-frequency short forms.

On the original nine texts, current and dictionary/combined are tied at
**89.92%** of tokens (short-lemma filter again).

## Independent texts (GRETIL plaintext)

GRETIL files are **CC BY-NC-SA 4.0** — usable here only as an evaluation
fixture, not as a lexicon source. Exact lemma match undercounts heavily
(inflection, sandhi, English headers). A crude stem/prefix match is fairer for
relative comparison:

| Text | Current stem≈ | Combined DCS stem≈ |
|---|---:|---:|
| Vajracchedikā Prajñāpāramitā | 84.0% | 80.5% |
| Amoghapāśahṛdayasūtra | 82.3% | 78.7% |
| Prajñāpāramitāhṛdaya | 55.2% | 53.8% |
| Vajravidāraṇā dhāraṇī | 61.1% | 59.1% |
| Gaṇapatihṛdayadhāraṇī | 54.4% | 56.7% |

Reading: on ordinary sūtra prose the current list is a little ahead; on
dhāraṇī syllable strings both struggle (nonsense syllables such as `chinda`,
`bhinda`, `aphsū` are not dictionary headwords). DCS `IsMantra` flags were
**absent** in the nine Buddhist CoNLL-U folders (Bloomfield’s Vedic concordance
does not mark Buddhist dhāraṇīs).

## Practical consequences for input

### Frequency-weighted coverage

For running text that DCS can lemmatise, dictionary or attested-frequency lists
match or slightly beat the NC list. The large MW/BHS-only tail (~73k headwords
in current but not in the DCS union) is mostly **unused in these corpora**.

### Buddhist Sanskrit

- Hand sample of 56 technical terms: current **54**, combined DCS **50**.
  Combined misses include `bodhicitta`, `vajrayāna`, `nirmāṇakāya`,
  `sambhogakāya`, `trisvabhāva` (Edgerton / late technical vocabulary).
- Among current `b`-flagged words that already have count > 0 in the nine
  texts: **93%** sit in whole-corpus frequency. The weak raw overlap with the
  full `b` set is the never-attested dictionary tail.

### Compounds

Among Buddhist-9 lemmas with ≥12 base letters (478 types): **all** are in
`dictionary.csv` and in the current list. Frequency alone misses 103 of them.
Compound coverage is a reason to keep dictionary headwords **if** licensing
allows—or to keep corpus-attested long lemmas if it does not.

### Mantras and dhāraṇīs

Neither inventory is a mantra lexicon. Expect weak completion inside dhāraṇī
strings; do not advertise mantra support on DCS lemmas alone.

### Inflected forms vs lemmas

In the nine Buddhist CoNLL-U texts, **surface form ≠ lemma for ≈63% of
tokens**. Suggestions today are lemma/headword oriented (as with MW). A free
list does not change that design; it also does not give a full-form analyser.
Users still type citation forms more often than every finite verb form.

### Candidate ranking

On an expanded Buddhist sample, letters saved before the target enters a
top-five list (fold-key prefixes, same idea as `sanskrit-spike.md`):

| Lexicon | Found | Letters saved |
|---|---:|---:|
| Current (Buddh. flag + counts) | 50 | 57.9% |
| Combined + Buddhist/whole-corpus counts | 47 | 58.5% |
| Attested-only + same counts | 43 | **61.4%** |

Smaller attested lists rank slightly better when the word is present (less
competition) but miss more technical terms.

### False positives and short / rare words

- About **8%** of fold-keys in the combined list are ambiguous (several
  spellings share a diacritic-free key)—similar problem as today.
- ≥3-letter filter removes `ca`/`na`/`vā` and costs ≈10% token coverage;
  prefer “≥3 **or** in a high-frequency short allow-list”.
- ~106k dictionary entries are **not** attested with count > 0 in
  `lemma_frequency`. They inflate false-positive risk for completion and are
  also the slice most likely to be uncritical MW imports. An
  **attested-only** free list (~59k + Buddhist extras) is safer on both counts.

## Provenance and licensing (detail)

### What Hellwig publishes

- **Website impressum** (`sanskrit-linguistics.org`, fetched 2026-11-30): DCS
  licensed **CC BY 3.0**.
- **GitHub** `dcs/data/conllu/readme.md`: dump licensed **CC BY 4.0**.
- Both are Attribution licences (DFSG-friendly). The version mismatch (3.0 vs
  4.0) should be clarified with him.

### What Hellwig’s scholarship says about the dictionary

Hellwig & Biagetti, “The Sanskrit Sembank” (*Language Resources and
Evaluation*, 2025): lexicographic meanings in the DCS “are derived from a
digitized version of Monier-Williams’s Sanskrit dictionary (1899)”. The
ISCLS 2026 WSD paper notes the DCS dictionary “was converted from an early
digitization of the MW, but manually extended ever since.”

So:

- **Glosses** in `dictionary.csv` are largely MW-derived → treat as
  rights-encumbered; never ship them.
- **Headword strings** are not independently proven to be Hellwig’s original
  compilation; many were almost certainly imported with that digitisation and
  then extended during corpus work. Removing glosses is necessary but **not
  sufficient** without clarification.
- **Lemma choices in CoNLL-U annotations** (what actually occurs in texts) are
  Hellwig’s analytical work under the dump’s CC BY notice and are the strongest
  free-headword candidate.

### kosha / Cologne downstream

`LICENSE-DATA.md` on `gasyoun/kosha` says public data-hub releases are
**CC BY-SA 4.0**, while corpus frequency rows are attributed to DCS as
**CC BY 3.0**. ShareAlike on a downstream packaging of BY data can still bind
*that file* as a compiled database. To avoid infecting T-Time’s data package
with SA obligations, **prefer counting lemmas directly from Hellwig’s CoNLL-U**
(or obtain Hellwig’s blessing that the frequency table may be reused under BY
alone).

Cologne MW/BHS headwords remain CC BY-NC-SA 3.0 per their headers (issue #3);
they stay out of any Debian `main` list.

## Proposed pipeline (not implemented)

Reproducible build for a **candidate** free list (research path A = cautious):

1. **Sources**
   - Hellwig `OliverHellwig/sanskrit` commit pinned (e.g. `8aeed5a1343d`).
   - Input: `dcs/data/conllu/files/**/*.conllu` (full dump for whole-corpus
     counts; subset for Buddhist boost).
   - Do **not** read `meanings` from `dictionary.csv` until licensing is clear.
   - Optional interim: kosha `lemma_frequency.tsv` only if Hellwig/kosha confirm
     BY-only reuse; otherwise regenerate.
2. **Normalisation**
   - NFC Unicode.
   - Lemmas from CoNLL-U column 3; skip multiword range IDs, `PUNCT`, empty/`_`
     lemmas, half-width mojibake (`U+FF00`–`U+FFEF`) as in the current script.
   - SLP1→IAST only if ingesting kosha SLP1 keys (same table as
     `build-sanskrit-lexicon.py`).
3. **Filtering**
   - Keep lemma if (base letters ≥ 3) **or** lemma ∈ short allow-list
     `{ca, na, vā, hi, tu, sa, …}` with whole-corpus count ≥ N.
   - **Path A (preferred until Hellwig replies):** attested lemmas only
     (count > 0 in CoNLL-U).
   - **Path B (if Hellwig clears dictionary headwords):** union of attested
     lemmas with `dictionary.csv` `word` column (no glosses).
4. **Scores** (TSV columns)
   - `word`, `count_all`, `count_buddhist`, optional `grammar`.
   - Buddhist folders = the nine texts above (extendable).
5. **Attribution / licence line** (draft, pending answers)

   > IAST suggestion list derived from the Digital Corpus of Sanskrit (Oliver
   > Hellwig). Corpus annotations © Hellwig, used under CC BY 4.0 (GitHub
   > conllu dump). No Monier-Williams or Edgerton definitions are included.
   > [If Path B:] Dictionary headwords used with permission / under …

6. **Checksums** recorded in `data/sanskrit/README.md` on every rebuild.
7. **Ship** as optional `ttime-data-sanskrit` (ADR 0007); do not block the MIT/Apache
   core.

## CC BY upstream vs CC BY-SA downstream

| Approach | Likely licence of *our* list | Notes |
|---|---|---|
| CoNLL-U lemmas + counts only (Hellwig GitHub) | **CC BY 4.0** (or 3.0 if he insists on the website terms) | Cleanest; no ShareAlike |
| Add kosha `lemma_frequency.tsv` as a source file we redistribute | Risk of **CC BY-SA 4.0** | Avoid unless necessary |
| Add cleared `dictionary.csv` headwords (no glosses) | Follow Hellwig’s answer | May still be BY; may be mixed with MW history |

For Debian `main`, BY and BY-SA are both acceptable. For T-Time’s own
flexibility (relicensing data, combining with BY-only resources), **BY without
SA is preferable**.

## Path A pipeline (deterministic, NC-independent)

Implemented in `experiments/sanskrit-free-lexicon/prototype_from_conllu.py`.

- **Inputs:** only `dcs/data/conllu/files/*/*.conllu` (sorted paths).
- **Outputs:** `free-iast-path-a.tsv` (`word`, `count_all`, `count_buddhist`) and
  `MANIFEST.json` (per-file SHA-256 of every CoNLL-U input, normalisation rules,
  licence status `awaiting_upstream_clarification`).
- **Excludes:** `dictionary.csv`, kosha exports, Cologne MW/BHS,
  `data/sanskrit/iast-lexicon.tsv`.
- **Determinism check (2026-11-30):** two runs on the same sparse tree produced
  identical TSV bytes; manifests identical aside from `generated_utc`.
- **Pin / rules:** `experiments/sanskrit-free-lexicon/SOURCES.md`.

Full-corpus Path A requires the complete Hellwig dump (≈271 texts). Eval numbers
below that say “full Path A proxy” use kosha `lemma_frequency` attested lemmas
(~59k) as a stand-in only; production must recount from CoNLL-U.

## Diagnostic inventory: missing Buddhist terminology

Probes are **hand-authored diagnostic lists** (and free Mangalam/Lugli data).
They are **not** a free dataset harvested from the NC lexicon. Where the NC
file is mentioned, it is diagnostic only — do not copy those headwords into a
purportedly free package.

Machine-readable summary: `experiments/sanskrit-free-lexicon/diagnostics.json`.

### Common Buddhist technical terms

Against the full Path A proxy (~59k attested DCS lemmas), a probe of ~80 common
terms misses e.g. `bodhicitta`, `vajrayāna`, `nirmāṇakāya`, `sambhogakāya`,
`catuṣkoṭi`, `trisvabhāva`, `parikalpita`, `madhyamaka`, `yogācāra` (and spelling
variants such as `saṅgha` vs `saṃgha`, `karma` vs `karman`).

Against **Path A proxy ∪ Mangalam lemmas (CC BY)**, the same probe misses only
**`catuṣkoṭi`** and **`trisvabhāva`**.

### Rare dictionary headwords

The NC production list has a long `b`-flagged tail with count 0 (Edgerton / MW
Buddh. labels never seen in the nine Buddhist DCS texts). Path A will not and
must not import that tail. Treat “rare dictionary headword” gaps as out of
scope for a corpus-attested free list unless independently attested (Mangalam)
or curated (below).

### Compounds

Long Buddhist compounds are mostly present when attested in DCS or Mangalam.
Probe misses against Path A alone include e.g. `bodhicittotpāda`,
`vijñaptimātra`, `sukhāvatīvyūha`, `ādibuddha`. Mangalam closes many of these;
remaining gaps are candidates for a tiny curated list, not for NC harvesting.

### Mantra and dhāraṇī vocabulary

Weak everywhere. Probe tokens such as `oṃ`, `hūṃ`, `svāhā`, `namaḥ`, `gate`,
`pāragate` are often absent from Path A. GRETIL dhāraṇī plaintext stem coverage
stays ~50–60% even with Mangalam. Formulaic seed syllables need a dedicated
curated/ritual list if T-Time wants mantra support — DCS `IsMantra` does not
help for these Buddhist folders.

### Short grammatical words

≈10% of held-out DCS tokens are lemmas with fewer than three base letters
(`ca`, `na`, `vā`, `kṛ`, …). Path A’s allow-list covers the highest-frequency
indeclinables; verbal roots like `kṛ` / `as` may still need explicit inclusion.

## Independent text evaluation (GRETIL plaintext, NC fixture only)

Stem/prefix coverage (relative measure; undercounts sandhi). Full Path A proxy
vs +Mangalam vs current NC:

| Text | Path A proxy | + Mangalam | Current NC |
|---|---:|---:|---:|
| Vajracchedikā | 67.5% | **86.1%** | 82.9% |
| Samādhirājasūtra | 72.7% | **86.2%** | 82.5% |
| MMK (Nāgārjuna) | 67.2% | **83.1%** | 78.6% |
| Amoghapāśahṛdaya | 72.4% | **84.6%** | 80.3% |
| Dharmasaṃgraha | 73.3% | **86.0%** | 84.0% |
| Bodhipathapradīpa | 55.8% | **67.1%** | 62.4% |
| Heart Sutra | 50.7% | **59.4%** | 54.6% |
| Vajravidāraṇā dhāraṇī | 52.1% | 61.4% | 57.1% |
| Gaṇapatihṛdayadhāraṇī | 44.4% | 52.2% | 48.8% |

## DFSG-compatible supplements

| Resource | Licence | Finding |
|---|---|---|
| **Mangalam** lemmatized Buddhist corpus (Zenodo 15739330) | Zenodo CC BY 4.0; **upstream unclear** | ~96k lemmas; strongest Buddhist supplement **if** lemma extracts are cleared. Metadata: majority “Mehner/GRETIL derivatives”; dozens “permission to be asked” / empty. **Do not ship until Lugli confirms.** See `mangalam-licensing-audit.md`. |
| **Lugli** Visual Dictionary data (Zenodo 13985112) | CC BY 4.0 | 144 deeply annotated lemmas — seed for ranking/semantics, not coverage |
| Wiktionary Sanskrit (Kaikki) | CC BY-SA 4.0 | Possible but ShareAlike |
| DSBC | Not open | Cannot use |
| GRETIL | CC BY-NC-SA 4.0 | Eval only; **not** in the Debian source package |

## Free vs NC packaging boundary

See ADR 0007. For Debian `main` readiness (definition used by issue #45):

1. Free source package contains **no** NC lexicon.
2. Free build neither requires nor downloads NC data.
3. Application fully usable without NC Sanskrit data.
4. Any NC lexicon is a **separate** distribution under its own terms.
5. Debian-packaged tests use **no** NC fixtures (including GRETIL).

## Independently curated micro-list (feasibility)

**Yes, feasible** as a separate optional package (e.g.
`ttime-data-sanskrit-buddhist-curated`) under CC0 or CC BY 4.0, **authored by the
maintainer** from personal knowledge / public citation forms:

- Keep it small (tens of terms, not thousands).
- Document each entry’s rationale.
- **Never** bulk-copy from `iast-lexicon.tsv` or Edgerton.
- Natural first entries after Path A + Mangalam: `catuṣkoṭi`, `trisvabhāva`,
  plus selected mantra seeds (`oṃ`, `hūṃ`, `svāhā`, …) if product requirements
  call for them.

## Recommendation (resolution while waiting)

1. **Retain Path A** as provisional preferred DFSG lexicon.
2. Treat the NC lexicon per the **packaging boundary** above (ADR 0007): not in
   the free Debian source; separate optional distribution only; no NC test
   fixtures in that source.
3. **Do not** replace production data or close #45 until licensing is confirmed
   and an explicit authorization is given.
4. **Ask Mangalam** (draft in `mangalam-licensing-audit.md`) before any Buddhist
   lemma supplement. If cleared: Path A + Mangalam + tiny curated gaps is the
   strong end-state (general coverage + specialist vocabulary + ranking).
5. Path B (`dictionary.csv` headwords) remains gated on Hellwig’s MW-provenance
   answer (per his reply / outstanding points).
6. Issue #3 remains relevant only if an NC Cologne-derived file continues to
   ship anywhere.

## Outstanding questions (already emailed)

Emails to Hellwig and Cologne are sent. Tracked topics for Hellwig:

1. CC BY 4.0 (GitHub) vs CC BY 3.0 (website) for CoNLL-U, `dictionary.csv`, and
   frequency summaries.
2. Whether headword-only `dictionary.csv` (no glosses) is reusable under BY
   despite MW digitisation history.
3. Whether corpus-attested CoNLL-U lemmas are clearly his CC BY data.
4. BY vs BY-SA expectations for kosha-style frequency exports.
5. Preferred attribution wording.

**Reply received 2026-12-01 (email, Oliver Hellwig).** Short and informal: "just go
ahead, I don't mind how the data is used"; the dictionary "is derived from the Cologne
digitization project, so there should be no issues with them". Effect:

- Clears Path A (CoNLL-U lemmas and counts) in practice, but is permission by email,
  not a licence text. Keep the email with the project records.
- Confirms the Monier-Williams/Cologne origin of `dictionary.csv`. Hellwig cannot waive
  Cologne's CC BY-NC-SA 3.0 terms, so Path B (headwords from `dictionary.csv`) still
  waits for Cologne.
- Does not answer questions 1 (BY 3.0 vs 4.0), 4 (kosha) or 5 (attribution wording).
  Ask again if the exact terms matter; otherwise keep the draft attribution.

## What this spike does not settle

- Final licence string until Hellwig/Cologne reply.
- User preference in real typing sessions.
- Shipping Mangalam-derived lemmas before verifying the GRETIL derivative note.
- Rights in Edgerton (Yale) for the current NC file (issue #3).
