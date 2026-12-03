# Linguistic features: feasibility and gates

**Status:** Planning, 30 November 2026. Extends sections 7 and 8 of
`ttime_scholarly_functionality_roadmap.md`; does not replace them. Constraints
inherited: advisory only, explainable, reversible, offline, no destructive
correction (roadmap §2.2), and the 2026-11-02 decision that generic statistical
syllable completion is **not worth building now** (`docs/reference/lexicon-spike.md`).

## 1. Principle

Deterministic and explainable before statistical. Nothing here uses a model
larger than a count table. Nothing leaves the machine.

## 2. Feature table

| Feature | Feasibility | Approach | Gate |
|---|---|---|---|
| Dictionary word completion | Medium | Prefix trie over headwords; candidates in the native list; never auto-insert | Native-speaker evidence that it helps; licence-clean headwords |
| Multisyllabic word prediction | Medium–hard | Needs segmentation. Dictionary-based longest-match only | Same; after completion |
| Frequency ranking | Easy once data exists | Counts shipped, not corpora (decision 2026-11-02) | Counts from CC0/CC BY sources only |
| Context-sensitive prediction | Hard | n-gram table; earlier spike: 43–49% letter savings, large tables, no help for rare terms | **Out unless consultation reverses the no-go** |
| Personal dictionaries | Easy | Exists as SQLite `user_lexicon`; extend with completion | Roadmap P2 |
| User text expansions | Easy | Key → string in the same store | None |
| Intelligent consonant stacking | Medium | Already deterministic in `ewts/stack.rs` for EWTS; "optional" assistance for direct layouts needs a stack grammar | After direct layouts |
| Orthographic suggestions | Medium | Syllable grammar (prefix, root, suffix, post-suffix) checker, advisory | Classical only at first |
| Unicode sequence validation | Easy–medium | Check for invalid mark order, dangling subjoined letters; ADR 0001 normalisation | Ready for a spike |
| Punctuation assistance | Easy | tsheg, shad, nyis shad, space rules; never rewrite | Native-speaker input on style |
| Bidirectional Wylie/EWTS | Done | `ewts/reverse.rs` | Fidelity limits documented |
| Monolingual dictionaries (Tibetan, Dzongkha) | Hard (rights) | Sources unknown; see resources | Licence |
| Domain vocabulary packs | Medium | Packs as separate data packages | Pack format and licence per pack |
| Tibetan/Dzongkha interface localisation | Medium | gettext on Linux; native speakers for text | Consultation |

## 3. Hard problems

- **Segmentation.** Tibetan words are not space-delimited. botok (Apache-2.0,
  Python) shows what is achievable and what lexicon is needed; it is not a
  runtime dependency. A longest-match dictionary segmenter in Rust is a
  bounded spike.
- **Classical versus modern.** Spelling, particles and affixed particles differ
  (classical sandhi-like forms of the genitive and terminative). A single rule
  set will mis-flag one register. Make profile (ADR 0005) choose the checker.
- **Tibetan versus Dzongkha.** Dzongkha has its own orthographic conventions
  and its own dictionary and spell-check resources (a Debian `hunspell-dz`
  exists). Do not apply Tibetan rules to Dzongkha. Treat as a separate
  language profile.
- **Sanskrit and unusual stacks.** The EWTS engine already has a
  standard-stack inventory; stacks outside it are legitimate in transcription.
  An orthographic checker must treat them as information, not errors.
- **Historical spellings.** Old orthography (da drag, archaic suffixes) must be
  left alone. All suggestions are opt-in and never applied to text already
  committed.
- **Offline and privacy.** All data local; a package may ship packs; no
  telemetry; the personal lexicon stays in the user's directory.

## 4. Resources (status)

| Resource | Use | Licence status |
|---|---|---|
| botok-data | headwords, frequencies | approved with conditions (memory: skip `mgd.txt`, `tsikchen.txt`; credit for `Tibetan.DICT`) |
| OpenPecha BoCorpus | counts | tagged CC0; ship counts not texts |
| Wiktionary | glosses | share-alike; separate file |
| Steinert dictionary | online lookup | no bundle; network |
| Monlam lexicon lists | headwords | Apache-2.0 repo licence; database right open |
| hunspell-dz | Dzongkha syllable validity | in Debian; licence to confirm |
| Cologne Sanskrit lexicon, DCS | Sanskrit | NC for MW/BHS; open question to Cologne (issue #3) |

### Idea: proper nouns from the Grognard database

Not requested or scheduled; formerly issue #9. Names of people, places and texts
are hard to type and rarely in general dictionaries. Possible uses: opt-in
suggestions while typing (never a silent replacement), name lookup in the
Dictionary tab, and seeding personal or project dictionaries.

To find out first: what the database is (URL, maintainer, coverage, scripts),
its licence and version (licence gate in `tibetan_ewts_ime_plan.md`), and
whether there is a downloadable dump or only an online API.

## 5. Order

1. Unicode sequence validation (small, safe, helps all schemes).
2. Personal dictionary completion and text expansion (no corpus).
3. Segmenter spike (longest match) and a dictionary-prefix candidate spike,
   run behind consultation findings.
4. Orthographic advisory checks, classical profile first.
5. Everything statistical: only if the evidence changes.

## 6. Evidence needed first

Do native speakers want completion at all? At what point in their typing does
prediction help or interfere? Do Dzongkha typists use word-level input? The
consultation plan (`evaluation/native-speaker-consultation.md`) asks; these are
hypotheses until answered.
