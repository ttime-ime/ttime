# Assets: provenance and licence

Every tracked image, icon, font and artwork source has one row in
[`asset-provenance.tsv`](asset-provenance.tsv) (issue #53). `scripts/check-assets.sh` fails
CI when a tracked asset has no row, a row has no file, a row lacks an author or a licence,
or a `copy_of` claim is not a byte-for-byte copy. It covers everything outside
`experiments/`, which is not part of a release (`scripts/make-source-tarball.sh` leaves it
out) and is not catalogued here.

The artwork is licensed **CC BY 4.0** (maintainer's decision, 2 December 2026); the code stays
MIT or Apache-2.0, and the fonts keep their own licence (OFL-1.1). The maintainer is the sole
author of the artwork.

## What the table says

105 rows: 85 shipped artwork files (40 illustrations, 34 logos, 5 menu-bar icons, 4 app icons,
2 installer pictures), 4 source files in [`design/`](../../design/README.md) (killme only), and
16 third-party fonts. macOS, Windows and Linux carry byte-for-byte copies of the same art;
`copy_of` names the first.

- **Author and method:** Daniel Morgan, together with ChatGPT. The maintainer's statement
  (30 November 2026, restated 2 December 2026) is that all of the art was made this way,
  so every artwork row says the same.
- **Dates:** November 2026 for everything except the **killme** style, which is from
  December 2026 (git added it on 2 December; its sources were created on 29 November and
  last changed on 2 December). killme is a placeholder style.
- **Sources:** only the killme sources are in `design/`. The sources of the other styles
  are in the maintainer's `visual_design` repository, not published (`source_in_repo` says
  "no"); `derived_from` still names them. For the export-script outputs the script header says
  so; for the illustrations and the Brutal logos the source was identified by comparing pixels.
- **Reproduction:** the export scripts were run on 2 December 2026 against `design/`, in a
  scratch copy of the repository. 28 outputs came out **byte-identical** to the committed
  files; 8 PDFs render the same or within 1/255 (PDF bytes differ in timestamps);
  **two differ**: `toolbar-logo-greentea.pdf` and `-dark.pdf` come out 200 px high where the
  committed ones are 189 (at the same width), because they predate a change to
  `logo-consumer.svg` on 30 November. They were not replaced.
- **Fonts:** Noto Serif Tibetan and Nunito, SIL OFL 1.1, unmodified (`NOTICE`). Debian
  packages both; depend on them rather than bundling (`debian/copyright` TODOs).

## What is not known (the gaps)

1. **No source known for 8 shipped files:**
   - the three About pictures of the Vessel style (`about-vessel.*`): `visual_design/app` has
     no `settings-vessel.png`;
   - three earlier Brutal pictures (`brutal-art.webp`, `stacker-art-brutal.webp` and its
     Windows copy), which match none of the pictures in `design/app`;
   - the original pink app icons (`AppIcon-bubblegum.icns`, `ttime-bubblegum.ico`), which no
     script here makes.
2. **The two GreenTea toolbar PDFs** cannot be regenerated exactly (above).
3. **The terms of the tool when each image was made**, and whether machine-generated output
   carries copyright at all: `docs/audits/debian-readiness.md` section 3 has the OpenAI terms
   read on 30 November 2026 and the open questions (including that the preferred form for
   modification of a generated image may be the prompt and the edits, not only the file).
   The prompts are not recorded anywhere in this repository.
4. **Debian packaging.** CC BY 4.0 is free, so `ttime-themes-art` is in the free build
   too (only `ttime-data-sanskrit` is left out of it). The copyright stanza quotes the full
   licence text. The open copyrightability question (3) does not change the licence choice:
   CC BY simply has nothing to bite on if there is no copyright.

Settled on 2 December 2026: the maintainer confirmed that the killme files are from
December; that everything in `visual_design/reference/` is their own work (it is not
published and is not part of this project); and that the sources of all the art are in
`visual_design`.

## Columns

`path`, `kind` (illustration, logo, menu-bar-icon, app-icon, installer-art, source, font),
`style` (bubblegum, brutal, greentea, vessel, killme), `author`, `method`, `created`,
`git_added` (when the file entered this repository), `licence`, `derived_from`, `reproduced`
(what happened when the script was rerun), `copy_of`, `source_in_repo`, `notes`.
