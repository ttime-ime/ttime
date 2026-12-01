# Mangalam corpus licensing audit (issue #45)

Date: 2026-11-30. Research only. No Mangalam data is shipped in T-Time.

## Question

Does the Zenodo **CC BY 4.0** label on the Mangalam Corpus of Buddhist Sanskrit
Literature clear redistribution of a **lemma-only extract** for a DFSG-free
input-method word list, given that many underlying transcriptions come from
GRETIL (CC BY-NC-SA) and other restricted sources?

## What the public record says

| Claim | Where |
|---|---|
| Record licence **CC BY 4.0** | Zenodo `10.5281/zenodo.15739330` (and sibling versions) |
| Thanks to GRETIL et al. for permission to include automatically processed editions | Zenodo description acknowledgments |
| Contact | Ligeia Lugli, Mangalam Research Center (Berkeley), per the Zenodo record. The address `ligeia.lugli@kcl.ac.uk` **bounced** on 2026-11-30 (550 5.4.1, recipient rejected), so she has presumably left King's College London. Institutional contact listed at `mangalamresearch.org/contact/`: `inquiries@mangalamresearch.org`. No current personal address verified. |
| Per-text `permission` column in metadata CSV | `LugliGalasakQuinones2024_SanskritCorpusMetadata.csv` (same Zenodo family) |

Observed SHA-256 of the lemmatized Buddhist zip used in the spike:
`51c16b126bac751e5dec156eec20c5e385def42cdc2051edf474bf44d6e7bd6d`.

## Per-text permission breakdown (Buddhist-ish metadata rows, n≈471)

From the metadata `permission` field (not the Zenodo record licence alone):

| Permission string (summarised) | Count |
|---|---:|
| Permission for derivatives from M. Mehner on behalf of GRETIL | 287 |
| (empty) | 93 |
| “permission to be asked” | 42 |
| CC BY-SA 4.0 | 22 |
| Open Access | 14 |
| Other named derivative permissions (Gaeng, Tseng, Kramer, …) | ≤4 each |
| Explicit “Creative Common BY 4.0” in the permission field | 1 |

Across the full metadata table (Buddhist + reference, n=933), **589** rows cite
Mehner/GRETIL derivative permission; **48** still say permission must be asked.

## Why this is ambiguous

1. **Package licence ≠ cleared upstream for every byte.** CC BY 4.0 on Zenodo
   describes Mangalam’s release of *their* corpus packaging. It does not, by
   itself, prove that third parties may re-release lemma inventories derived
   from GRETIL-based rows under BY alone.
2. **GRETIL’s public terms are NC.** A private “permission for derivatives”
   granted to Mangalam may or may not extend to downstream lemma extracts used
   in a freely redistributable Debian package. The grant text is not published
   in the Zenodo files we inspected.
3. **“Permission to be asked” and empty fields** mean a non-trivial subset is
   not even claimed as cleared for Mangalam’s own derivatives.
4. **Lemma annotations vs full text.** Our intended use is a frequency-bearing
   **headword list**, not redistribution of running text. That is a narrower
   ask — and exactly what must be confirmed.

## Conclusion of the audit

**Documentation is insufficient to ship Mangalam-derived lemmas into Debian
`main`.** Ask the maintainers directly (draft below). Until then:

- Path A (Hellwig CoNLL-U attested lemmas) remains the free core candidate.
- Mangalam stays a **promising supplement**, not an approved dependency.
- Do not copy Mangalam lemmas into production data packages.

## Draft questions for Ligeia Lugli / Mangalam

To: `inquiries@mangalamresearch.org`, for Ligeia Lugli (the earlier `ligeia.lugli@kcl.ac.uk` bounced on 2026-11-30; replace with a verified personal address if one is found)

Subject: Licence clarification — lemma-only extract from Mangalam Buddhist Sanskrit Corpus

> We are evaluating a DFSG-free IAST word list for the T-Time input method
> (Debian `main` candidate). Your Zenodo corpus is labelled CC BY 4.0 and would
> be an excellent Buddhist vocabulary supplement to Oliver Hellwig’s DCS.
>
> Your metadata records “permission for derivatives from M. Mehner on behalf of
> GRETIL” for most texts, while GRETIL’s public licence is CC BY-NC-SA. Some
> rows still say “permission to be asked.”
>
> 1. May a third party redistribute a **lemma-only list** (distinct lemma
>    strings, optionally with corpus frequencies), **without** the running
>    text, under **CC BY 4.0**, for all texts marked with Mehner/GRETIL
>    derivative permission?
> 2. Does that permission cover **commercial redistribution** (required for
>    Debian `main`), or only non-commercial academic reuse?
> 3. How should we treat rows marked “permission to be asked” or with an empty
>    permission field — exclude them from any extract?
> 4. Preferred attribution / citation for such a lemma extract?
>
> We would not redistribute GRETIL plaintext. Thank you for any clarification.

## Status

**Unresolved — awaiting Mangalam reply.** Tracked on issue #45.
