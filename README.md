# T-Time

A Tibetan input engine: EWTS ↔ Unicode conversion and incremental composition in a
platform-independent Rust core, with native IMEs to follow (macOS, then Windows,
then Linux). See `docs/` for the plan, the EWTS specification and decision records.

macOS has a working InputMethodKit shell (`macos/`). Windows has a TSF text service
with toolbar, Symbols, Stacker, and Dictionary (`windows/tsf/`, Settings app, and WiX
MSI via `scripts/build-windows-msi.ps1`; see `windows/README.md`). Linux has a full IBus frontend (mode toolbar, Symbols, Stacker,
long-press accents, settings; `linux/ibus/`, `linux/ui/`, `scripts/build-linux-ibus.sh`) and a
Fcitx5 addon with composition, candidates, Preferences, and floating UI via an
out-of-process `ttime-ui` helper (`linux/fcitx5/`, `linux/ttime-ui/`,
`scripts/build-linux-fcitx5.sh`; `.deb` via `scripts/package-linux-fcitx5-deb.sh`).
See `linux/README.md` and `packaging/README.md`. The
shared C ABI is also exercised by `ffi-smoke/` (`scripts/build-ffi-smoke.sh` /
`.ps1`).

## Licence

Code is licensed under either of

- Apache License, Version 2.0 (`LICENSE-APACHE`)
- MIT license (`LICENSE-MIT`)

at your option. Third-party attributions are in `NOTICE`.

The illustrations and logos (`macos/Resources`, `design/` and the other `assets`
folders) were made for T-Time by Daniel Morgan together with ChatGPT. They are **not**
covered by the grant above: they are licensed under
[Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/)
(CC BY 4.0). Who made what, and how, is in `docs/reference/asset-provenance.tsv`.

Contributions are accepted under the same dual licence unless stated otherwise.
