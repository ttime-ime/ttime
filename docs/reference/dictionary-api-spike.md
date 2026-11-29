# Dictionary API spike: native entries from Steinert's dictionary

Date: 2026-11-29. Scripts in `experiments/dictionary-api-spike/`.

## Question

The dictionary tab embeds Christian Steinert's website in a web view. Could T-Time
instead fetch entries from the site's backend and draw them itself, possibly with a
local word list for offline use? We can't bundle Steinert's data: his README says
the dictionary texts belong to their authors.

## The API

The site is a single-page app; its HTML holds no entries. Its backend has a
documented JSON API (`https://dictionary.christian-steinert.de/backend/openapi.yaml`):

| Call | Use for T-Time |
|---|---|
| `GET /term/bo/{wylie}` | the entry: a map of dictionary name → plain-text definition |
| `GET /terms/bo/{prefix}` | headwords starting with a syllable (auto-complete, "did you mean") |
| `POST /check-terms/bo` | which of many terms exist, in one call (find the longest word at the caret) |
| `GET /fulltext/bo/{query}` | English or Tibetan search inside definitions |

Keys are Wylie, syllables separated by spaces, with no trailing tsheg. Unicode keys
return nothing, so T-Time must convert to Wylie itself. CORS is open
(`access-control-allow-origin: *`), responses are `no-store`, and there is no
published rate limit or terms of use.

## Method

- **Running text:** 1,500 syllables from the middle of each of two public-domain
  Derge volumes (Esukhia): a sutra volume (mdo sde ka) and a Madhyamaka volume of
  the Tengyur. Every 1–4 syllable sequence inside a phrase was checked with
  `check-terms`.
- **Word list:** botok-data's `uncompound_lexicon.tsv` (1,606 forms, an approved source).
- **Keys:** Unicode → EWTS with our own reverse converter (`ttime-cli --reverse`).
  Misses were re-checked with a corrected spelling (see below) and with case
  particles removed.
- **Lookups:** 40 full `/term` requests and 20 prefix searches on terms known to
  exist, timed from Paris.
- **Drawing:** `render.swift` draws an entry with AppKit and the bundled Noto Serif
  Tibetan, converting the headword and `{wylie}` passages with `ttime_convert`.

## Results

**Coverage is very high once our keys are right.**

| Syllable tokens | Sutra (Kangyur) | Madhyamaka (Tengyur) |
|---|---|---|
| Found with our current keys | 94.7% | 94.6% |
| Missed because of our converter's spelling | 3.9% | 4.9% |
| Found after removing a case particle (`rje'i` → `rje`) | 0.5% | 0.5% |
| Not found at all | 0.9% | 0.1% |
| Inside a 2–4 syllable headword (greedy longest match) | 70.9% | 76.0% |
| **After fixing the converter:** found | **98.5%** | **99.5%** |
| After fixing the converter: inside a 2–4 syllable headword | 77.6% | 79.0% |

The word list: 97.8% found with our old keys, 98.8% with the fixed converter; what
is left are words no dictionary there has (`thab mo`, `nyi shu gcig`).
The only real misses were syllables that exist only inside longer words
(`mya` in `mya ngan`, `bram` in `bram ze`).

**Our reverse converter writes non-standard EWTS for common syllables.** These
spellings round-trip (they convert back to the same Unicode), so earlier tests
didn't catch them, but no dictionary uses them:

| Unicode | We write | Standard |
|---|---|---|
| གནས | `gans` | `gnas` |
| འདས | `'ads` | `'das` |
| བའི, པའི | `b'i`, `p'i` | `ba'i`, `pa'i` |
| ལའང, བའམ | `la'ng`, `b'am` | `la'ang`, `ba'am` |
| གཡང, གཡེངས | `g.ya.ng`, `g.ye.ng.s` | `g.yang`, `g.yengs` |
| དབད | `dabd` | `dbad` |

Three rules in `pick_root`/`spell_syllable` (`crates/ttime-core/src/ewts/reverse.rs`)
cause these: a vowel on a following a-chung makes the a-chung the root; any suffix
followed by `s`/`d` is taken as a suffix pair (only g, ng, b, m take `s`, and only
n, r, l take `d`); and the dotted style puts a dot between every stack, not just
after the prefix. This is a bug on its own account, not only for the dictionary.

**Fixed (same day).** Across the 2,281 distinct syllables of the two volumes, 147
now come out differently, covering 21,886 of 505,195 syllable tokens (4.3%); every
one still converts back to the same Unicode, and the rows above all come out as
in the Standard column.

**Sanskrit, fixed too.** Three more rules: a subjoined aspirate is one letter
(བུདྡྷ `bud+dha`, was `bud+d+ha`); a stack after the root is a syllable with its own
a (ཤཱཀྱ `shAkya`, was `shA.ky`); and a letter before a Sanskrit stack is not a Tibetan
prefix (བནྡེ `ban+de`, was `bn+de`; ཀརྨ `karma`, was `krma`). Tested on a dhāraṇī
volume of the Kangyur (3,432 distinct syllables): 421 change across both fixes, and
everything that round-tripped before still does. The two that don't are ཨོཾ spelled
out letter by letter, which `oM` turns into ༀ; that was so before. On the Sanskrit
syllables that changed, dictionary hits rose from 88 to 507 of 1,244 tokens, counting
`+` stripped as the dictionary writes it (`pad+ma` → `padma`, `bud+dha` → `buddha`);
most of the rest are pieces of words that span several syllables.

**Fast and small.** A full entry: median 87 ms, slowest 264 ms, median 1.7 KB, largest
18 KB. Prefix search: median 116 ms. Entries come from 11 dictionaries at the median,
up to 32; 48 different dictionaries appeared in 40 lookups.

**Drawing it natively works, with some cleanup.** Definitions are plain text with
light markup: `{wylie}` passages (in 163 of the definitions seen), `<term>`/`<person>`
labels, `\n-----\n` between senses, literal `\n`, and rare `[sound:…]`. All of it
maps cleanly to styled text. Problems seen:

- Wylie written without braces (Jim Valby's "chos sku", Dan Martin's "lug rdzi")
  can't be told apart from English, so it stays in Latin.
- Scanned dictionaries (Jäschke, Chandra Das, Mahāvyutpatti scan) return only a
  page reference such as `400?`; they need the site's page images, so the panel
  should link out or hide them.
- An entry from 30 dictionaries is long. It needs an order (English glosses first,
  Tibetan-Tibetan and Sanskrit after) and collapsing, as the site does.
- Tibetan inline in English text raises the line height; it needs a slightly
  smaller Tibetan size or a fixed line height.

## What this does not show

- **Classical text only.** Two volumes, 3,000 syllables. Modern prose would miss more.
- **A word at the caret is not the same as a word in a text.** The coverage figures
  count words anywhere in a phrase; the panel needs the word that contains the
  caret, chosen from the longest match, which this didn't test.
- **No permission.** The API is public and documented, but nothing says it may be
  used by other applications. Ask Christian Steinert before shipping.
- **Rights of the text.** Showing entries in our own window, with each dictionary
  credited, is close to what the web view does today, but it is a different use.
  Caching entries on the user's machine is another step. Both belong in the question
  to Steinert.

## Conclusion

A native panel over Steinert's API is feasible and would be better than the web
view: fast, Tibetan rendered in our font, and the term at the caret can become the
longest real word rather than one syllable. It needs, in order:

1. ~~**Fix the reverse converter**~~ (done, Tibetan and Sanskrit). Lookups should
   drop `+` from the key, since the dictionary writes `padma` and `buddha`.
2. **Ask Steinert** whether an input method may call the API, with a named
   User-Agent and a request rate he's comfortable with, and whether a local cache is OK.
3. **Lookup rules in ttime-core:** longest match around the caret with `check-terms`,
   then a fallback without case particles (`'i`, `'o`, `'is`, `r`, `'ang`, `'am`).
4. **A native panel on the Mac** (drawing as in `render.swift`): dictionary order,
   collapsed long entries, scans as links, tapping a `{wylie}` passage to look it up,
   and a link to the full page on the site. Then Windows and Linux.
5. **Offline:** a local headword list from approved sources (botok-data's small
   lists, Wiktionary in its own file) so the panel can still say whether a word exists
   and offer the site when online.
