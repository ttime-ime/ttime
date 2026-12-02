# Debian readiness audit

**Date:** 30 November 2026. **Scope:** what stands between the repository and a
Debian-policy-shaped source package, and then Debian `main`. **Not done:** no ITP,
no contact with Debian, no lintian run, no clean-chroot build.

Three separate goals (see `linux_packaging_and_debian.md`):
(1) an installable `.deb` (done: upstream scripts);
(2) a Policy-compliant source and binary package (not claimed);
(3) eligibility for `main` (aspirational).

## Status legend

| Status | Meaning |
|---|---|
| Compliant | Evidence in the repository |
| Verify | Probably fine; a named check is missing |
| Modify | Known change required |
| Blocker | Prevents `main` as the tree stands |
| Unknown | No evidence either way |

## Audit

| Item | Status | Evidence / reason | Action |
|---|---|---|---|
| T-Time code, MIT OR Apache-2.0 | Compliant | `LICENSE-*`, `Cargo.toml`, `packaging/debian/copyright` | None |
| Sanskrit word list, CC BY-NC-SA 3.0 | **Blocker** | `data/sanskrit/README.md`; `copyright` says so; NC clause fails DFSG 6 | ADR 0007 + issue #45: free source must omit NC data and NC test fixtures; rebuild Path A from Hellwig CoNLL-U (awaiting licence pin); optional NC only outside `main` |
| Illustrations and logos | **Blocker** (until licensed) | README: "not licensed for reuse"; DFSG needs a licence to modify and redistribute | Choose licence, or exclude from `main` and ship a plain theme. Record author and method per asset |
| AI-generated or AI-assisted images | **Verify** (provenance now stated) | Maintainer statement, 30 Nov 2026: all images and logos were created by Daniel Morgan, alone or using ChatGPT; the maintainer holds the copyright as owner of the Output under OpenAI's terms (read, §3). Which files used ChatGPT is not recorded | Record per file and the terms version at creation; read the Sharing and Publication Policy; choose a licence; see §3 |
| Noto Serif Tibetan (OFL 1.1) | Verify | `NOTICE`; licence file present. Debian packages `fonts-noto-*`; prefer a dependency to a bundled copy | Depend on system font, or keep with OFL text |
| Nunito (OFL 1.1) | Verify | `macos/Resources/Fonts/OFL-Nunito.txt` | Same; Linux path uses which font? check |
| Dictionary: Steinert site | **Modify** | Network access at runtime; nothing bundled. Policy allows optional network, but defaults should be off in Debian | Make the Dictionary tab opt-in; document privacy |
| Dictionary data planned (botok-data, BoCorpus, Wiktionary) | Unknown | Not yet bundled. botok-data has a CC BY 4.0 file and a public-domain base; Wiktionary is share-alike | Per-file licence table before bundling; keep in separate package |
| `rusqlite` with `bundled` (compiles SQLite) | **Modify** | Debian prefers the system SQLite and Debian's Rust packages | Build with the system library: `--no-default-features` drops the `bundled-sqlite` feature (done, #54; see `debian-crates.md`) |
| Other Rust crates (≈38 in lock) | Verify | Mostly `syn`, `proc-macro2`, `wasm-bindgen*` (playground) | Drop `ttime-wasm` from the Debian build; the remaining crates all exist as `librust-*-dev` (checked, #54: `debian-crates.md`) |
| Network-free build | Verify | `cargo build` currently resolves from the registry (`scripts/build-linux-*.sh`) | Add `--offline` with vendored or Debian-provided crates |
| Reproducible build | Unknown | Not tested | `reprotest`; fix embedded dates and paths |
| Hardening flags | Unknown | `rules` is hand-rolled; Rust and CMake flags not audited | Use `dpkg-buildflags` for the C/C++ side; check `hardening-check` |
| Binary files in source | Verify | 231 image/font/PDF/TIFF files tracked; `target/` is not tracked | Confirm none are generated binaries lacking source |
| Preferred form for modification (images) | Unknown | WebP/PNG copies derived from PDF/TIFF; originals unknown | Keep originals or generation inputs in the tree, or state in `copyright` that the image is the source |
| Generated files | Verify | `scripts/export-*.sh` produce PNG/ICNS | List each generator and its inputs |
| `debian/` directory | **Modify** | Lives in `packaging/debian/`, format `3.0 (native)`, `ibus-ttime` as source name, one `rules` that builds IBus only | Move to top-level `debian/` in a packaging branch; source `ttime`, format `3.0 (quilt)` for a non-native upstream |
| `debian/copyright` (DEP-5) | Verify | Format header present; `Files:` stanzas cover code and lexicon only | Add stanzas for fonts, images, icons, docs, fixtures |
| `debian/watch` | Verify | Version 4 pointing at the release asset `ttime-<version>.tar.gz` | Test with `uscan --report` once a tag has published that asset |
| Package names | Verify | `ibus-ttime`, `fcitx5-ttime` follow existing `ibus-*`/`fcitx5-*` conventions | Check `apt-cache` / packages.debian.org for conflicts before any ITP |
| Shared `/usr/share/ttime` with `Conflicts:` | **Modify** | Two frontends that both ship `/usr/share/ttime` must conflict; a shared arch-all data package would let them coexist (design judgement, not a Policy rule) | Split `ttime-common` (arch-all data) |
| FHS paths | Verify | `/usr/libexec` is used (whether current Policy accepts it for these files is unverified); `/usr/lib/<triplet>/fcitx5` for the addon | Check against Policy 9.1 and the multiarch rules |
| `postinst/postrm` | Verify | Scripts exist for fcitx5 | Use debhelper triggers (`dh_installdeb`); avoid manual restarts |
| Desktop entry and AppStream metadata | Unknown | `ttime-settings.desktop.in` exists; no AppStream file seen | Add `metainfo.xml`; validate with `appstreamcli` |
| Input method registration | Verify | IBus component XML, Fcitx5 conf files shipped | Check `im-config` integration |
| Architecture support | Verify | CI builds amd64 and arm64 | Debian also builds armhf, i386, riscv64, ppc64el, s390x; Rust and WebKitGTK availability vary |
| Build deps availability | Verify | `libwebkitgtk-6.0-dev`, `libsoup-3.0-dev`, `libgtk-4-dev` exist in Debian | The WebKitGTK dependency is heavy for an IM; see ADR 0006 |
| Autopkgtest | Unknown | None | Add: install, remove, and a headless smoke test of the FFI (`ffi-smoke` exists) |
| Security and telemetry | Verify | Update helper exists on macOS; Linux has none | Confirm no Linux update/phone-home path |
| Translations | Unknown | English only | Use gettext; keep catalogues in the source |
| Upstream maintenance capacity | Unknown | Single-maintainer project | A Debian maintainer commitment is long-term: see ADR 0007 |

## 3. AI-generated images and Debian

**Provenance (maintainer statement, 30 November 2026):** all images and logos
were created by Daniel Morgan, either by hand or with ChatGPT. The repository
does not record which files used ChatGPT, and the README only says they were
"made for T-Time by the project". The per-file split is still needed.

**Tool terms (read 30 November 2026):** OpenAI's EU Terms of Use, updated 16
January 2026 (previous version 29 April 2025), say that as between the user and
OpenAI, and to the extent permitted by law, the user owns the Output, and OpenAI
assigns "all our right, title, and interest, if any" in it. Caveats: the "if any"
means no warranty that OpenAI held rights; Output may not be unique and others
may receive similar output; the terms forbid using Output to build competing
models, and incorporate a Sharing and Publication Policy and Usage Policies that
were not read. Nothing read there restricts licensing images under an open
licence. The terms in force when each image was made may differ from the
current ones. These terms settle ownership **between the maintainer and OpenAI**
only; they do not decide whether the output is copyrightable, which depends on
law and on the human creative contribution.

What this changes: the rights holder is a single known person, so relicensing
is the maintainer's decision alone, and there is no third-party artist to
clear. What stays open: (a) the terms of use of the tool at the time each image
was made, (b) whether purely machine-generated output carries copyright at
all (unsettled; jurisdiction-dependent), which affects what a licence grant
covers, and (c) the preferred form for modification, which for a generated
image may be the prompt and any edits, not only the file. None of these is a
known Debian rule; they are the questions a ftp-master licence review could
raise.

What was found externally (30 November 2026):

- Debian has no policy text on AI-generated artwork that this audit could find.
  A 2024 debian-project thread discussed whether the "preferred form of
  modification" of a generated image is the image itself or the prompt/model,
  and did not settle it.
- A General Resolution, "LLM usage in Debian", ran 15–28 August 2026. The
  results page reports (from a partial read, **unverified in detail**) that the
  winning option neither endorses nor prohibits generative AI, states that
  copyright status of output is unsettled, and takes no position on it. It says
  nothing specific about images in the portions that were read verbatim.
- Consequence: the Debian-specific risk is not a rule but **provenance and
  licensing certainty**. The DFSG require a licence that lets anyone modify and
  redistribute. For any asset whose rights holder, tool terms or training-data
  claims are uncertain, the safe course is to keep that asset out of the core
  package.

Recommended record per asset (cheap now): file, author, tool or method, tool
terms version, date, licence granted, source file kept in tree (yes/no).

## 4. Separating a free core

A DFSG-clean core is feasible:

- `ttime-core`, the engines, the settings app, the stacker/symbol models and
  system fonts are all free or substitutable.
- The Sanskrit list, themed illustrations and any non-free dictionary data
  become optional packages (`ttime-data-sanskrit`, `ttime-themes-art`), in
  `non-free` or outside Debian.
- The Dictionary tab ships disabled or as a link to the site.

## 5. Inexpensive changes now

Listed in `linux_expansion_roadmap.md` §7. In short: asset provenance table,
licence-per-data-directory, no default network, no `-sys` crates that bundle C
libraries, reproducible generators.
