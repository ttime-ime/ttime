# Portability audit

**Date:** 30 November 2026. **Method:** read the tree; counted lines; checked which
Swift files call the C ABI. No code was run for this audit.

## 1. Dependency map

```
                       ┌───────────────────────────────────────────┐
                       │ ttime-core (Rust, ~9.5k lines incl. tests)│
                       │  ewts/        EWTS ⇄ Unicode, stacks      │
                       │  composition/ Session, Latin mode, dead   │
                       │  policy/      Composer, ModeLock, ShiftTap│
                       │               Accent, Stacker, Symbols,   │
                       │               Dictionary rules, Sanskrit, │
                       │               user_lexicon (SQLite)       │
                       └───────────────┬───────────────────────────┘
                                       │ only external dep: rusqlite (bundled SQLite)
                       ┌───────────────┴───────────────┐
                       │ ttime-ffi  C ABI (~1.6k lines)│  include/ttime.h
                       └──┬───────────┬───────────┬────┘
        Swift wrappers ───┘           │           └─── C wrappers
   (macos/Sources/Composer,           │          (linux/common/composer_host.c,
    ModeLock, ShiftTap, …)            │           lexicon_host.c, prefs.c)
                                      │
   ┌──────────────────────┐  ┌────────┴─────────┐  ┌────────────────────────────┐
   │ macOS shell (Swift)  │  │ Windows (C++/TSF)│  │ Linux                      │
   │ InputMethodKit       │  │ ITfTextInputProc.│  │  ibus/  engine.c (IBus)    │
   │ AppKit/SwiftUI/      │  │ GDI/Win32 panels │  │  fcitx5/ ttime_engine.cpp  │
   │ CoreText panels      │  │ WiX / MSIX       │  │  ui/    GTK4 toolbar+panels│
   │ updater (Updater.swift) │  │                  │  │  ttime-ui  helper (Fcitx5) │
   └──────────────────────┘  └──────────────────┘  │  settings  GTK4 app        │
                                                   └────────────────────────────┘
   ttime-wasm → playground (being retired; do not extend)
```

## 2. Component table

| Area | Where | Portable? | Notes |
|---|---|---|---|
| EWTS parsing and conversion | `ttime-core/src/ewts/` | Yes, in the core | No OS or GUI deps. Stack inventory is our own, cross-checked with pyewts/m17n behaviourally. |
| Reverse (Unicode to EWTS) | `ewts/reverse.rs` | Yes | Bidirectional conversion exists. |
| Composition and input state | `composition/`, `policy/composer.rs` | Yes | `Composer.handle(KeyInput)` returns `Outcome`. Hosts differ only in how they build `KeyInput`. |
| Key model | `policy/key.rs` | **Needs work** | Text is ASCII; no physical key, no modifier layer (issue #16). |
| Mode lock, shift tap | `policy/mode_lock.rs`, `shift_tap.rs` | Yes | Shared by all shells. |
| Accents, Sanskrit suggestions | `policy/accent.rs`, `sanskrit.rs` | Yes | Lexicon file loaded by the host; licence is the issue, not code. |
| Stacker, symbols models | `policy/stacker.rs`, `symbols_model.rs`, `symbols.rs` | Yes | Models are core; drawing is per platform. |
| Dictionary rules | `policy/dictionary.rs`, `dictionary_entry.rs` | Yes | Term selection and URL rules. Data: live Steinert site (network). |
| Personal lexicon | `policy/user_lexicon.rs` | Yes | SQLite (bundled via `rusqlite`). |
| macOS shell | `macos/Sources/*.swift` (~7.8k lines) | No (by design) | IMKit, AppKit, Core Text. 8 of 31 files call the FFI; the rest are UI. The Swift "model" files (`Composer`, `ShiftTap`, …) wrap the ABI, 45–460 lines each. |
| Windows shell | `windows/` (~11k lines C++) | No | TSF, WiX, MSIX. |
| Linux shells | `linux/` (~8k lines C/C++) | Linux only | Share `linux/common/` between IBus and Fcitx5. |
| Themes and artwork | `macos/Resources`, `linux/settings/assets` | Assets yes, code no | JPEG/PNG copies of macOS WebP; PDFs rendered to PNG. Provenance not recorded. |
| Settings | per platform | No | macOS `Preferences.swift`; Linux INI at `~/.config/t-time/ibus.ini`. A shared schema would help. |
| Build and release | `scripts/`, `.github/workflows/` | Partly | One version source (`Cargo.toml`). Per-platform packaging scripts. |

## 3. What would need extraction

Little. The extraction was done before this audit. The work that remains is
additions, not moves:

1. A physical-key `KeyInput` variant and a scheme trait in the core (#16).
2. A shared settings schema and defaults table in the core, so shells stop
   re-listing option names.
3. A localisation catalogue mechanism (strings are in Swift, C and C++ today).
4. The dictionary's data access (HTTP, SQLite, HTML page) behind one interface so
   that Linux can run without WebKitGTK and without network by default.

## 4. Language choice

Keep **Rust** for portable logic and the **C ABI** as the integration boundary.

- Swift for portable components would tie Linux and Windows to the Swift
  toolchain, which Debian does not package for all architectures in the way it
  packages Rust, and would duplicate the existing tested core. Rejected.
- C or C++ for the core would give up memory-safety on the one component that
  parses untrusted text from every application. Rejected.
- Rust costs on Debian are real (crate packaging, no network builds) and are
  addressed in `linux_packaging_and_debian.md`. They are a packaging cost, not a
  reason to rewrite.

## 5. Risks

- The ABI is `ttime.h` and the `ttime_*` functions in `ttime-ffi`, with
  `TTIME_ABI_VERSION` / `ttime_abi_version()`. The Linux cdylib uses
  `crates/ttime-ffi/ttime.version` so only `ttime_*` is exported;
  `scripts/check-ffi-symbols.sh` (CI) fails if the `.so` drifts from the header.
  Shells still link the staticlib. Do not ship a public shared library by
  accident without treating that ABI as stable.
- `rusqlite` with `bundled` compiles SQLite from source; Debian policy prefers
  the system `libsqlite3`. Tracked in the Debian audit.
- The web playground depends on `wasm-bindgen = "=0.2.130"`. It is on the
  retirement path, so it adds crates to the lock file for no shipped benefit.
