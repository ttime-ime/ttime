# Translating T-Time

How an interface translation is made, reviewed and shipped. The mechanism (keys, fallback, how each
platform reads the text) is in [localisation.md](localisation.md).

## Who translates

People who read the language, not machine translation. This matters most for Tibetan and Dzongkha:
interface terms there are choices a community has to recognise, and they are to be worked out through
the consultations (issues #60 and #61), not generated.

**Current exception:** `fr.po` was drafted by an AI assistant to prove the mechanism with a second
catalogue. It has not been reviewed. It is marked as a draft in its header, and it should be reviewed,
or removed from `CATALOGUES`, before a release.

## What the translator gets

- `crates/ttime-core/data/i18n/en.po`: every interface string, with `#.` notes where the context is
  not obvious.
- `crates/ttime-core/data/symbols.tsv`: the English symbol labels, notes and category names. Their
  keys are `symbols.item.<id>.label`, `symbols.item.<id>.note` and `symbols.cat.<name>`; copy those
  entries from `fr.po` as the list of keys to fill.

A PO editor such as Poedit works, or any text editor. Translate `msgstr` only.

## Rules

- Keep every `{name}` placeholder. Its position may move.
- Keep the line breaks (`\n`) and the Markdown marks where a note asks for it.
- There are no plural forms. Where a count matters there are separate keys (`more_one`,
  `more_other`); `more_one` is used for exactly 1.
- Wylie, EWTS and Sanskrit names stay as they are unless the language has an established form.
- A shipped catalogue covers **every** key; `cargo test` fails otherwise. An unfinished translation
  stays out of `CATALOGUES`.
- Say which platform vocabulary you followed where the systems differ (for example the name of the
  system settings application).

## Review and shipping

1. **Draft.** The translator opens a pull request with `<tag>.po`, not yet listed in `CATALOGUES`.
2. **Language review.** A second reader of the language checks the whole file.
3. **Subject review.** For Tibetan terms (symbol names, stacker row headings, diagnostics), someone
   who knows the subject checks them.
4. **Screen check.** Run the interface in the language and look for clipped, wrapped or untranslated
   text: Settings, the toolbar, the Symbols, Stacker and Dictionary panels, and the converter.
5. **Ship.** Add the file to `CATALOGUES` and its own name to `LANGUAGES` in `i18n.rs`, name the
   reviewers in the file's header comment, and add a changelog line.

When English text changes, the key stays. Mark the translated entry `#, fuzzy` (it then shows
English) or update it in the same change; a new key needs its translation before the tests pass.

## Checking the layout before there is a translation

Two built-in test languages, chosen with `LANGUAGE=<tag>` on Linux or
`ttime_i18n_set_language`:

- `x-pseudo`: accented English, a third longer, in brackets. Finds text that is not in the catalogue
  and places where longer words clip.
- `x-pseudo-bo`: each English word replaced by a Tibetan syllable with a deep stack. It means
  nothing. Finds line heights that clip stacks and lines that do not wrap at the tsheg.
