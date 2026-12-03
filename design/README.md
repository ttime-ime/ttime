# design/: sources of the artwork

Editable sources for the **killme** style (a placeholder style), copied from the maintainer's
`visual_design` repository on 2 December 2026. `scripts/export-killme-assets.sh` and
`scripts/export-killme-icons.sh` read them from here.

- `logos/logo-killme.svg`
- `app/settings-killme.png`, `app/stacker-killme.png`, `app/symbols-killme.png`: the
  full-size pictures that the Preferences (About), Stacker and Symbols panels show,
  downsized and re-encoded for the apps.

Made by Daniel Morgan together with ChatGPT in December 2026; licensed CC BY 4.0
(see `docs/reference/asset-provenance.tsv`).

## What is not here

The sources of the other styles (Bubblegum, Brutal, GreenTea, Vessel) stay in the
maintainer's `visual_design` repository for now; the export scripts for those default to
`../visual_design/...`. The provenance table says so in `source_in_repo`, and the shipped
images themselves are catalogued and licensed like the rest.
