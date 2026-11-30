# Tibetan and Dzongkha input ecosystem (survey)

**Date:** 30 November 2026. **Method:** web searches only; no software was
installed or run. **V** = verified from a page that was read in the search
results; **H** = hypothesis or recollection to confirm. Absence of a result is not
absence of the software: many Tibetan and Bhutanese projects are documented in
Tibetan, Dzongkha or Chinese, or not at all online. Search was in English.

| Project | Platforms | What it provides | Status / licence | Reuse and collaboration |
|---|---|---|---|---|
| **XKB `cn(tib)`** | X11/Wayland (xkeyboard-config) | Positional Tibetan layout, header says based on the CNS Tibetan keyboard as in Windows Vista (V) | Part of xkeyboard-config; licence H (MIT-style) | Reference for a direct layout; behaviour can be checked, not copied without licence check |
| **XKB `bt`** (Dzongkha) | same | Dzongkha layout; MR to update to the 2009 standard (V); file header credits DDA and a 2004 map by Chris Fynn (V); history of naming dispute `dz`/`bt` (V) | xkeyboard-config; licence H | Strongest candidate source for the Dzongkha table. Upstream collaboration: xkeyboard-config |
| **m17n `bo-ewts.mim`** (and `bo-wylie.mim`, H) | IBus (ibus-m17n), Fcitx5 (fcitx5-m17n, H) | EWTS keyboard; bug reports on `ld` and `r-i` sequences; one fixed in m17n-db 1.8.0 (V); a 2020 report of another wrong output (V) | LGPL 2.1+ (from NOTICE); maintained slowly | Behavioural reference already used; the user-visible alternative to T-Time on Linux. Differential test oracle |
| **Keyman for Linux** (IBus; fcitx5-keyman, H) | Linux, Windows, macOS, mobile | Many keyboards. `sil_dzongkha` v1.2 (2024-09), MIT, based on the 2009 official layout (V); `tibetan_ewts` v2.4 (2019), MIT (V); `basic_kbdtiprd` (Windows PRC layout), MIT (V) | Keyman states Wayland support from 17.0 (V); KDE support weaker (V); Debian packages it (V) | MIT-licensed layouts are a licence-clean source for direct layouts. Collaboration with SIL keyboard authors is possible. Not contacted |
| **IBus Typing Booster** | IBus | Multilingual predictive typing with hunspell and m17n | H | Check whether Tibetan or Dzongkha dictionaries exist: not verified |
| **Emacs `tibetan.el`** | Emacs | Quail Wylie input method (V) | GPL | Historical reference only |
| **SCIM/UIM Tibetan EWTS, Tise** | old | EWTS input mentioned on THL pages (V) | Legacy | Historical |
| **THL Tibetan Input Tools for Linux** | pages | Practical guidance, now old (V) | Pages dated | Context only |
| **botok** (OpenPecha) | Python | Word segmentation, lemma, POS; Apache-2.0 per PyPI (V) | Active, 1.1.x (V) | Candidate source of segmentation data and a model for what "word" means; Python, so not a runtime dependency |
| **botok-data** | data | Lexicon with mixed licences (from project memory; V earlier) | See `NOTICE` | Already approved with conditions |
| **BoCorpus (OpenPecha)** | data | Large Tibetan corpus tagged CC0 (from earlier survey) | | Counts only, as already decided |
| **Monlam dictionaries / IT tools** | web, apps | Dictionaries; Monlam publishes Apache-2.0 headword lists (from earlier survey) | Database rights unclear | Open question already recorded |
| **Dzongkha: `hunspell-dz`** | Debian package | Dzongkha syllable list for spell-checking (V from Debian listing) | In Debian | A real, packaged resource; check its licence and provenance |
| **Dzongkha: `fonts-dzongkha`** | Debian package | Dzongkha font (V) | In Debian | Font dependency candidate |
| **Fonts: `fonts-tibetan-machine`** | Debian | Tibetan Machine Uni (V) | In Debian | Fallback font in packages |
| **Pema Geyleg, "X Input Method for Dzongkha Script"** | paper, tech.gov.bt | Account of creating the XKB Dzongkha layout (V) | | Authoritative narrative; read before implementing |
| **Bhutan DDC / DIT resources** | — | The 2009 national standard layout (V as referenced by Keyman) | Standard text not retrieved | Needed for specification. Unknown whether a free spec text exists |
| **Apple Tibetan QWERTY, Otani** | macOS | System layouts | Proprietary | Do not copy files; behavioural reference only (decision 0004) |
| **Windows Tibetan (PRC) layout** | Windows | System layout | Proprietary | Behavioural reference |
| **Sambhota, TCC, Monlam Bod-yig** | Windows, legacy | See decision 0004 | Various | Decision 0004 |
| **Tibetan spell-checkers** | — | None found in search | Unknown | Search again in Tibetan, Chinese and on GitHub; ask the Tibetologist and Bhutanese contacts (not done) |
| **Dzongkha or Tibetan engines for IBus or Fcitx5 other than m17n and Keyman** | — | None found (H, from absence) | Unknown | Treat as unknown |

## Wayland facts that constrain every engine (V, from search results)

- Mutter (GNOME) implements text-input v3 only; KWin implements v1, v2 and v3
  (per a protocol table in the search results); Chromium and Electron are the
  frequent failure.
- IBus 1.5.32 added the Wayland input-method v2 protocol (used by Sway,
  Hyprland, COSMIC). IBus 1.5.35 added XKB latch/shift state on Wayland.
- Fcitx5's wiki warns of differences with KWin in text-input v3 and recommends
  v1 under KWin; non-KWin Qt apps need `QT_IM_MODULE=fcitx`.
- Plasma bug reports (January 2026) show IBus Wayland shortcuts misbehaving.

Details and the matrix are in `linux_compatibility_matrix.md`.

## What this means for T-Time

1. On Linux, T-Time's differentiators are not layouts (XKB and Keyman already
   cover Tibetan and Dzongkha positional input) but EWTS quality, syllable-level
   editing, the stacker, symbols, dictionary and Sanskrit tools.
2. A direct layout in T-Time duplicates XKB and Keyman. It is justified only if
   the editing behaviours (decision 0004 addendum) matter to users. That is a
   question for consultation, not a settled requirement.
3. The Dzongkha 2009 layout has three independent open or free descriptions
   (XKB `bt`, Keyman `sil_dzongkha` MIT, the DIT paper). Writing a table from the
   observed layout is realistic; **specification and licence must still be
   verified** (issue on Dzongkha spike).

## Collaboration opportunities (none initiated)

xkeyboard-config (layout maintenance), Keyman/SIL keyboard authors, m17n-db
(EWTS fixes), OpenPecha (corpus and segmentation), Debian i18n and input-method
packagers, the Bhutan Department of IT and Dzongkha Development Commission.
No one has been contacted.
