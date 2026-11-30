# Sanskrit spike: IAST candidates from Monier-Williams

Date: 2026-11-18. Offline experiment, script in `experiments/sanskrit-spike/spike.py`.
Nothing is built in the product. Roman IAST only; conversion to Tibetan script is out
of scope (EWTS already covers it).

## Question

Could T-Time offer IAST candidates while the user types Sanskrit in Latin mode: typed
without diacritics (`pratitya`), accepted with Tab, moved with the arrow keys, never
substituted unless chosen? Is the Monier-Williams headword list enough to build it on?

## Method

- **Data:** the Cologne Digital Sanskrit Lexicon's Monier-Williams source,
  `csl-orig/v02/mw/mw.txt` (SLP1, about 50 MB), fetched for the experiment and not kept
  in the repository. Headwords are the `<k1>` field.
- **Conversion:** SLP1 to IAST with our own table, NFC. 30 headwords with characters
  outside the table were skipped.
- **Lookup key:** the IAST word with every combining mark removed (`ā` to `a`, `ś` and
  `ṣ` to `s`, `ṃ` to `m`, `ñ` to `n`), lowercase.
- **Sample:** 56 Buddhist terms chosen by hand (a bias: they are the words one thinks of).
- **Measure:** letters typed, without diacritics, before the word is in a list of five;
  a selection costs no extra letter here.

## Results

- 194,058 distinct IAST headwords, 178,421 distinct keys. **7.0% of keys (12,564) have
  more than one spelling**, e.g. `siva`: śiva, śivā, siva; `prajna`: prajña, prajñā,
  prājña, prājñā. So the list must offer the choice; it cannot guess.
- Headword length: median 9 letters, 90th percentile 14, longest 57.
- **49 of 56 sample terms are headwords as spelled**, including `pratītyasamutpāda`,
  `āryāṣṭāṅgamārga`, `tathāgata`, `śūnyatā`. Missing: `bodhicitta`, `vajrayāna`,
  `vipaśyanā`, `tathatā`, `ālayavijñāna`, `catuṣkoṭi`, `trisvabhāva` (mostly later
  Buddhist technical terms; MW is a general dictionary of 1899).
- 1,951 headwords carry a Buddh. label in some entry. Only 17 of the 49 found sample
  terms do (`dharma`, `nirvāṇa`, `śūnyatā` among those without), so the label is a weak
  Buddhist signal.

| Ranking | Letters saved on the 49 found terms |
|---|---|
| Alphabetical | 28% |
| Shorter first | 32% |
| Buddh.-labelled first, then shorter | 42% |

## Second run: adding Edgerton's Buddhist Hybrid Sanskrit Dictionary

Added `csl-orig/v02/bhs/bhs.txt` (7.6 MB, same Cologne repository, same SLP1 format),
fetched 2026-11-18. Every Edgerton headword counts as Buddhist for the ranking.

- 17,777 BHS headwords, **11,236 of them not in Monier-Williams**. Combined: 205,294
  distinct IAST words, 188,079 keys, 7.3% of keys ambiguous (13,738).
- **Coverage rises from 49 to 54 of the 56 sample terms.** Now found: `bodhicitta`,
  `vajrayāna`, `vipaśyanā`, `tathatā`, `ālayavijñāna`. Still missing: `catuṣkoṭi`
  (only `catuṣkoṭikā`) and `trisvabhāva`.
- **Typing saved did not improve.** On the 54 found terms: alphabetical 28%, shorter first
  31%, Buddhist first 39%. On the same 49 terms as before: 26%, 30%, 38% (was 28%, 32%,
  42%). The Buddhist pool grew ten-fold (1,951 to 18,770 headwords), so there is more
  competition inside the top five. More vocabulary helps coverage, not ranking.
- Only 43 of the 54 found terms are Buddhist-labelled; `nirvāṇa`, `duḥkha`, `anātman`,
  `bhikṣu`, `mantra`, `āryāṣṭāṅgamārga` are not Edgerton headwords.
- The repository's licence is CC BY-SA 4.0, but the dictionaries' own headers say CC BY-NC-SA 3.0 (found 2026-11-19; see `data/sanskrit/README.md`).

## Third run: usage counts from the Digital Corpus of Sanskrit

Fetched 2026-11-18 from `github.com/OliverHellwig/sanskrit`, `dcs/data/conllu/`: nine
Buddhist texts (84 files, 17 MB; Abhidharmakośa and bhāṣya, Avadānaśataka,
Bodhicaryāvatāra, Buddhacarita, Lalitavistara, Laṅkāvatārasūtra, Saddharmapuṇḍarīka,
Śikṣāsamuccaya) and `lookup/dictionary.csv` (not used further). The repository's readme
states the data is **CC BY 4.0**; cite Hellwig, *Digital Corpus of Sanskrit*. The other 260
texts (about 5.3 million of 5.46 million words) were not fetched, so these are counts for
Buddhist texts only, not corpus-wide.

- 125,552 words, 8,793 distinct lemmas. 87% of the lemmas are headwords in Monier-Williams
  or Edgerton, covering 96% of running words. Adding the other lemmas to the pool adds
  1,164 words (206,458 in all) but still does not find `catuṣkoṭi` or `trisvabhāva`.
- 46 of the 56 sample terms occur as lemmas; the 10 that do not: `āryāṣṭāṅgamārga`,
  `bodhicitta`, `vajrayāna`, `tantra`, `prātimokṣa`, `nirmāṇakāya`, `sambhogakāya`,
  `catuṣkoṭi`, `trisvabhāva`, `arhat`. Rare ones: `madhyamaka` 1, `abhidharma` 1,
  `sukhāvatī` 1.
- **Ranking by these counts saves 55 to 56% of letters** on the 54 found terms (38% with
  the labelled ranking; Buddhist-label as a tie-break adds about 1 point). On the same
  49 terms: 56%, against 42% (Monier-Williams alone) and 38% (with Edgerton).

Caution: the test terms were chosen by me and counted in the same nine texts, so the
figure is optimistic; and these texts are Mahāyāna sūtras, a poem and a ślokas manual,
not the commentarial or Madhyamaka prose scholars write about. The honest reading is
"counts rank far better than any dictionary label", not "56%". Held-out text would be
the next test.

## Held-out test (`heldout.py`)

Each text in turn is held out (the three Abhidharma files together). Counts and extra
lemmas come only from the other texts; every word of the held-out text is then "typed"
(target: its lemma, as the dictionary spells it) and the letters needed to get it into
a five-item list are counted. This replaces my hand-picked terms with real running text.

| Held-out text | Words | Letters saved: alphabetical / shorter / Buddhist label / counts from the rest |
|---|---|---|
| Saddharmapuṇḍarīka | 31,910 | 20.2 / 24.9 / 28.5 / **56.8** |
| Lalitavistara | 25,310 | 19.3 / 24.5 / 27.1 / **52.6** |
| Avadānaśataka | 19,890 | 17.3 / 23.0 / 27.4 / **52.2** |
| Buddhacarita | 19,067 | 16.5 / 23.5 / 23.1 / **43.2** |
| Bodhicaryāvatāra | 13,775 | 16.5 / 24.1 / 22.6 / **46.1** |
| Laṅkāvatārasūtra | 13,599 | 18.6 / 23.5 / 28.9 / **48.6** |
| Abhidharma (3 files) | 1,209 | 15.2 / 23.1 / 27.3 / **49.8** |
| Śikṣāsamuccaya | 792 | 19.9 / 25.8 / 27.9 / **53.1** |
| All, weighted by words | 125,552 | 18.5 / 24.1 / 26.7 / **51.3** |

- Counts from other texts save **43 to 57%** on text they have not seen, against 27% for
  the Buddhist label and 24% for shorter-first. The earlier 56% survives, at 51%.
- Only 1.2% of running words are outside the pool (dictionaries plus the other texts'
  lemmas), and 92% of them occur in the training texts. The vocabulary is not the limit.
- The weakest results are the two verse works (Buddhacarita 43%, Bodhicaryāvatāra 46%).
- Counting only words of five letters or more (72,947 of the 125,552; `MINLEN=5`, where a
  list matters most) changes little: counts 51.7%, Buddhist label 27.8%, shorter-first 24.7%.
- Caveats: the texts are only these nine; the test types lemmas while users type inflected
  forms; and nothing here tests whether a scholar wants a list for every word.

## Accuracy of the accented form (`accuracy.py`)

Same held-out design (counts from the other texts). Each word of the held-out text is
"typed" in full without diacritics; the question is whether the correct accented form is
first (top 1) or in the five offered (top 5). A word outside the pool counts as a miss.

| Words | Count | Alphabetical top-1 / top-5 | Buddhist label | Counts |
|---|---|---|---|---|
| All running words | 125,552 | 82.9 / 98.7 | 84.2 / 98.3 | **95.8 / 98.8** |
| Correct form has diacritics | 57,834 | 63.5 / 97.7 | 70.5 / 97.0 | **92.8 / 97.9** |
| Key matches several spellings | 68,435 | 70.9 / 99.7 | 73.3 / 99.1 | **94.5 / 99.9** |
| Both (accented and ambiguous) | 32,148 | 38.0 / 99.5 | 50.5 / 98.2 | **90.6 / 99.9** |

- With counts, the right accented spelling is first for 96% of running words and in the
  top five for 99%; for the hard case (accented and ambiguous) 91% first, 99.9% in five.
- Without counts the dictionaries still put it in the top five 98 to 99% of the time, but
  first only 38% of the time in the hard case. The counts decide the order, not the
  coverage.
- Ambiguity is common in running text: 55% of words share their accent-free key with
  another spelling, because frequent words (`dharma`, `bhava`, and similar) do.
- Limits: dictionary forms again (inflected forms are not tested); the nine texts; no
  typo tolerance (a misspelling inside the word matches nothing); the 1.2% outside the pool
  are misses.

## What this does not show

- No real usage frequency exists in this data; the rankings are proxies. A frequency
  source (the Digital Corpus of Sanskrit, if its terms allow) or a curated Buddhist word
  list would rank better. Unverified: its redistribution terms.
- The sample is mine, optimistic, and small. Real typing would also hit inflected forms,
  which headwords do not contain (a later morphology layer).
- Compounds are only listed in part; a user typing a compound missing from MW gets no help.
- Diacritic dead keys and the candidate window are not designed here.

## Licence and provenance

Monier-Williams and Edgerton digital editions: the repository says CC BY-SA 4.0, but the
dictionaries' own headers say CC BY-NC-SA 3.0 (corrected 2026-11-19). Share-alike applies to
a derived word list: keep it in its own data file with its own licence and attribution,
as for Wiktionary. Provenance to record: Cologne Digital Sanskrit Lexicon, file path
above, retrieval date 2026-11-18.

## Conclusion

Monier-Williams plus Edgerton is a usable base (205,000 words, 54 of 56 sample terms),
but ranked without usage data it saves roughly a third of letters on a favourable sample,
and more vocabulary does not fix that. Usage counts from the Digital Corpus of Sanskrit
(CC BY 4.0) lift the same measure to the mid-fifties, with the optimism noted above. Worth building only with a Buddhist ranking layer, and worth asking
the Tibetologists first. Next steps if wanted: confirm the licences against the repository files, test on held-out
passages (fit counts on seven texts, test on two), consider fetching the rest of the
corpus for general counts, and ask the Tibetologists which texts matter.

**Follow-up (2026-11-30):** a Debian-oriented free-list spike (DCS-only inventories,
union/intersection, licensing questions for Hellwig) is in
`docs/reference/sanskrit-free-lexicon-spike.md` (issue #45). Production
`data/sanskrit/iast-lexicon.tsv` was not changed.
