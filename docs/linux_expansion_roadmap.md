# T-Time — Linux expansion, native-speaker input and Debian readiness

**Status:** Planning only. Written 30 November 2026. Nothing here changes product
behaviour or commits the project to a date. Every decision below is **Proposed**
until a maintainer accepts it in `docs/decisions/`.

Companion documents:

| Document | Contents |
|---|---|
| [audits/portability.md](audits/portability.md) | What is portable today; dependency map; language choice |
| [audits/debian-readiness.md](audits/debian-readiness.md) | Licence and policy audit; readiness table |
| [reference/tibetan-input-ecosystem.md](reference/tibetan-input-ecosystem.md) | Survey of existing Tibetan and Dzongkha software |
| [linux_input_methods_plan.md](linux_input_methods_plan.md) | IBus, Fcitx5, Wayland, desktops, companion UI |
| [linux_compatibility_matrix.md](linux_compatibility_matrix.md) | Test matrix and support tiers |
| [linux_packaging_and_debian.md](linux_packaging_and_debian.md) | Distribution roadmap, Debian compliance, QA |
| [linguistic_features_feasibility.md](linguistic_features_feasibility.md) | Completion, prediction, orthography, localisation |
| [evaluation/native-speaker-consultation.md](evaluation/native-speaker-consultation.md) | Consultation and usability plan |
| [decisions/0005](decisions/0005-input-scheme-axes.md), [0006](decisions/0006-linux-companion-ui.md), [0007](decisions/0007-debian-friendly-data-split.md) | Proposed ADRs |

## 1. The starting point is not what the brief assumed

The assignment described T-Time as macOS-oriented. The repository says otherwise
(verified against the tree, 30 November 2026):

- The linguistic core is already a Rust crate, `ttime-core`, with a C ABI
  (`ttime-ffi`, header `crates/ttime-ffi/include/ttime.h`). macOS, Windows and
  Linux all call it.
- **Linux already has an IBus engine and a Fcitx5 addon**, a shared GTK 4
  floating UI (toolbar, Symbols, Stacker, Dictionary), a settings app, `.deb` and
  Arch packaging, an unstable apt repository, and CI on x86-64 and arm64
  (`linux/README.md`, `packaging/README.md`, `.github/workflows/ci.yml`).
- Windows has a TSF text service, MSI and MSIX installers.
- The README states live Fcitx5 testing is still pending. IBus is the first target.

So this is not "a port". It is **hardening and widening an existing Linux
implementation**, plus a licensing and packaging question that the repository has
already started to answer (`packaging/README.md` "Toward Debian").

## 2. Findings that shape the plan

1. **Portability is high.** About 9,500 lines of Rust hold EWTS conversion,
   composition, mode lock, shift tap, accents, stacker, symbols, dictionary rules,
   Sanskrit suggestions and the personal lexicon. The macOS Swift files with the
   same names are thin wrappers (see the audit). No rewrite is justified.
2. **The key model is Latin-only.** `KeyInput::Text` carries ASCII. Linux passes
   XKB keysyms (`linux/common/keynorm.h`). A positional Tibetan or Dzongkha layout
   needs a physical key and modifier layer in the core. This is the single most
   important architectural gap and is already filed as issue #16.
3. **Debian `main` has blockers that are cheap to remove now and expensive later**
   (audit): the CC BY-NC-SA 3.0 Sanskrit list, the unlicensed illustrations and
   logos, a live-network dictionary dependency, and a `rusqlite` build that bundles
   SQLite. None blocks a self-hosted `.deb`; all block `main`.
4. **Wayland is a compatibility problem, not a design choice.** The Linux UI
   forces X11/XWayland on GNOME Wayland for floating windows. That works today and
   is the largest long-term risk (see the input-methods plan).
5. **There is no Dzongkha or Tibetan engine for IBus or Fcitx5 that we could
   verify beyond m17n and XKB.** Keyman for Linux is the main alternative. Absence
   in English-language search is not evidence of absence (ecosystem survey).

## 3. Three dimensions (summary of ADR 0005)

Language (Classical, Modern, Dzongkha, …) × input scheme (Wylie, EWTS, direct
layouts, visual composition, user-defined) × writing profile (everyday, academic,
Sanskrit, diplomatic, …). Today only the scheme axis has any code (EWTS), and the
profile axis is partly present as `Options::diplomatic` and Sanskrit suggestions.
ADR 0005 proposes the smallest seam that keeps EWTS byte-for-byte unchanged.
Whether users of conventional layouts can use T-Time's tools without changing
habit is analysed in decision 0004's addendum: the stacker, symbols and dictionary
insert Unicode and work beside any layout; underline, syllable backspace and
shared normalisation need T-Time to see the keys.

## 4. Evaluation of the tentative sequence

The proposed phases are sound in order but two are already largely done, and three
need reshaping.

| Phase | Assessment |
|---|---|
| 0 Research and planning | This document set. Native-speaker consultation is planned, not done. |
| 1 Architectural preparation | **Mostly done** (core, FFI). Remaining: physical-key seam (#16), core input-scheme trait, ownership of the Latin-escape rule in the core, a Linux-testable core contract suite. |
| 2 Minimal Linux IM | **Done for IBus, built for Fcitx5.** Remaining work is verification: live Fcitx5 test (#13 closed; treat as needing re-verification), GNOME Wayland, KDE Wayland. |
| 3 Comprehensive Linux input | Second framework exists. Remaining: compatibility matrix, Chromium/Electron, Flatpak, direct layouts. |
| 4 Full experience | UI ported already in GTK 4. Remaining: accessibility, Wayland-safe positioning, localisation, theme parity. |
| 5 Distribution | `.deb` and Arch exist upstream. Remaining: Policy-shaped source package, RPM, reproducibility, package split. |
| 6 Advanced linguistics | Gated by the 2026-11-02 no-go on generic completion and by native-speaker findings. |
| 7 Institutional | Debian inclusion depends on the data/asset decisions below, not on code. |

**Reordering recommended.**

- Move the **data and asset licence resolution** (ADR 0007) to the front of the
  Linux track. It is the only thing that changes package structure and it costs
  almost nothing before more content accumulates.
- Move **native-speaker consultation** ahead of any direct-layout implementation.
  Which layouts matter (Dzongkha DDC 2009, Apple, Otani, TCC, Sambhota) is a
  hypothesis, not a finding.
- Move **Wayland and application compatibility testing** ahead of new features.
  A second layout on an input method that misbehaves in Chromium is a loss.

**Parallelism.** Four tracks can proceed independently: (a) core seams, (b) Linux
verification and compatibility matrix, (c) licence/asset/packaging hygiene,
(d) consultation planning and recruitment. Layout implementation waits on (a) and
(d); Debian packaging waits on (c).

## 5. Epics and milestones

Epics are issues #17 to #30 (each lists its children as a checklist, #31 to #61); milestones M0 to M7 carry no dates. Existing related issues: #3, #6, #9, #15, #16.

| # | Epic | Milestone (no dates) |
|---|---|---|
| 1 | [#17](https://github.com/ttime-ime/ttime/issues/17) Portable core and input-scheme seam | M1 Architectural preparation |
| 2 | [#18](https://github.com/ttime-ime/ttime/issues/18) Linux IBus integration | M2 Linux verification |
| 3 | [#19](https://github.com/ttime-ime/ttime/issues/19) Linux Fcitx5 integration | M2 Linux verification |
| 4 | [#20](https://github.com/ttime-ime/ttime/issues/20) Linux companion interface | M4 Companion UI and localisation |
| 5 | [#21](https://github.com/ttime-ime/ttime/issues/21) X11 and Wayland compatibility | M2 Linux verification |
| 6 | [#22](https://github.com/ttime-ime/ttime/issues/22) Native Tibetan keyboard support | M3 Layouts |
| 7 | [#23](https://github.com/ttime-ime/ttime/issues/23) Bhutanese and Dzongkha keyboard support | M3 Layouts |
| 8 | [#24](https://github.com/ttime-ime/ttime/issues/24) Linguistic resources and dictionaries | M6 Linguistic assistance |
| 9 | [#25](https://github.com/ttime-ime/ttime/issues/25) Predictive input and orthographic assistance | M6 Linguistic assistance |
| 10 | [#26](https://github.com/ttime-ime/ttime/issues/26) Tibetan and Dzongkha localisation | M4 Companion UI and localisation |
| 11 | [#27](https://github.com/ttime-ime/ttime/issues/27) Linux packaging and distribution | M5 Distribution |
| 12 | [#28](https://github.com/ttime-ime/ttime/issues/28) Debian compliance and inclusion readiness | M5 Distribution / M7 Institutional |
| 13 | [#29](https://github.com/ttime-ime/ttime/issues/29) Automated testing and CI | M2 Linux verification |
| 14 | [#30](https://github.com/ttime-ime/ttime/issues/30) Native-speaker consultation | M0 Research and consultation |

All carry the labels `epic` and `backlog`. Research spikes carry `spike`.

## 6. Decisions needing a maintainer

1. Accept or amend ADR 0005 (scheme axes and the core seam).
2. Accept or amend ADR 0006 (keep the out-of-process GTK helper; companion app).
3. Accept or amend ADR 0007 (split core from non-free data; asset licensing).
4. Whether Debian `main` is a goal at all, or only a clean third-party repository.
5. Whether the web playground (already planned for retirement) is removed before
   any Debian source package, because `wasm-bindgen` pins add vendored crates.

## 7. Cheap precautions during current macOS work

- Record a licence, author and creation method for every image, logo and font in
  one table (the audit lists the gap). Do this when an asset is added.
- Keep new data files in `data/` with a README stating source and licence; never
  put non-free data inside code directories.
- Do not add runtime network calls to defaults. The dictionary already fetches
  from a third-party site; keep it opt-in in packages that target Debian.
- Prefer crates that Debian already packages; avoid new `-sys` crates with
  bundled C libraries.
- Keep generated files (assets built by `scripts/export-*.sh`) reproducible from
  committed sources and say which tool produced them.
- Keep one version source (already true: `Cargo.toml`).
- When touching key handling, route through `keynorm.h` / `KeyInput`, not new
  platform branches.

## 8. Dates and status of evidence

Findings about external projects were checked by web search on 30 November 2026
and are marked **verified** only where a primary source was read. Anything else is
a **hypothesis**. See each document for the distinction.
