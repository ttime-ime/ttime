# Linux distribution and Debian compliance

**Status:** Planning, 30 November 2026. Existing facts come from
`packaging/README.md` and the tree. **Debian Policy, Developer's Reference,
copyright-format, New Maintainers' Guide, reproducible-builds and Rust-team
documents were not read in full for this document**; the searches that were run
(30 November 2026) returned only secondary summaries. Every Debian rule below is
therefore **to be checked against the current text** before it is relied on.
Nothing here claims Debian compliance.

## 1. Three objectives

1. **An installable `.deb`.** Done: `scripts/package-linux-deb.sh`,
   `package-linux-fcitx5-deb.sh`, an unstable apt repository, amd64 and arm64.
2. **A Policy-compliant source and binary package.** Not claimed. Needs a
   top-level `debian/`, a `3.0 (quilt)` source with a clean orig tarball,
   `dpkg-buildpackage` working offline, lintian clean, DEP-5 copyright for every
   file.
3. **Eligibility for `main`.** Aspirational. Blockers are in
   `audits/debian-readiness.md`: data licence, artwork licence, bundled SQLite,
   network defaults.

Design now for (3) wherever it costs little; do not delay (1).

## 2. Engine versus ordinary application

An input-method package differs from an application package:

- It registers with a framework (IBus component XML under
  `/usr/share/ibus/component`; Fcitx5 addon and input-method conf files), not with
  the desktop menu.
- It is loaded by a daemon the user may not restart (`ibus restart`, `fcitx5 -r`),
  so install and upgrade must say so, or trigger it.
- It ships a shared library or an executable in a libexec path with an ABI
  contract to the framework.
- It must work for people who never open its settings.
- Multiarch applies to the Fcitx5 addon (`/usr/lib/<triplet>/fcitx5`).

## 3. Proposed package structure (names to be checked against the archive)

| Package | Arch | Contents | Licence |
|---|---|---|---|
| `ttime-common` | all | schema, docs, default settings, non-art data | MIT/Apache |
| `ibus-ttime` | any | IBus engine, component XML | MIT/Apache |
| `fcitx5-ttime` | any | addon, conf files, `ttime-ui` helper | MIT/Apache |
| `ttime-tools` | any | Stacker, Symbols, Dictionary, settings (companion) | MIT/Apache |
| `ttime-data-sanskrit` | all | IAST word list | **CC BY-NC-SA 3.0: non-free or outside Debian** |
| `ttime-themes-art` | all | illustrations and logos | decided by ADR 0007 |
| `ttime-data-<dict>` | all | one per dictionary source, licence stated | per source |

Existing `Conflicts:` between the two frontends comes from both shipping
`/usr/share/ttime`. A `ttime-common` package removes the reason.

`ibus-ttime` as a **source** package name is wrong for a project that also builds
`fcitx5-ttime`; use `ttime` and several binary packages.

## 4. Build compliance checklist

| Requirement | Present state | Plan |
|---|---|---|
| Build with no network | Cargo resolves the registry | Vendor crates for the source package or depend on Debian `librust-*-dev`; the Rust team documents `debcargo` and `dh-cargo` (unverified details) |
| Dependencies exist in Debian | ~38 crates in the lock file, `wasm-bindgen`, `syn`, `rusqlite` | Drop `ttime-wasm` from the Debian build; confirm each remaining crate is packaged |
| System SQLite | `rusqlite` feature `bundled` | Build without `bundled` for packages |
| Reproducible | Unknown | `reprotest`; remove timestamps; fixed `SOURCE_DATE_EPOCH` |
| Hardening | Unknown | `dpkg-buildflags` for C/C++; `hardening-check` on outputs |
| Debug symbols | Unknown | `-dbgsym` via debhelper; strip Rust output |
| Tests at build | `cargo test` exists | Run in `dh_auto_test`; skip GUI tests |
| FHS | `/usr/libexec` used | Confirm what current Policy requires |
| Cross arch | CI builds amd64/arm64 natively | Debian also builds other arches; WebKitGTK may limit; mark `Architecture:` carefully |
| No generated files without sources | Some images and ICNS are generated | Keep generator inputs |
| Desktop entry, AppStream | Desktop yes, AppStream not seen | Add and validate with `appstreamcli` |

## 5. Quality assurance (future)

Set up (issue #55, non-blocking): `.github/workflows/debian-qa.yml` builds the
`.deb` files in clean Debian stable and unstable containers on amd64 and arm64, then
`scripts/debian-qa.sh` runs `lintian` on each binary package and an install, remove
and purge round trip with the maintainer scripts. Reports and the `.deb` files are kept
as artifacts. Known lintian tags are listed in `packaging/debian/lintian-known.txt`;
the script reports any tag not on that list. The packages are stripped, their shared
objects are not executable, they carry an `md5sums` file (`scripts/deb-finish-root.sh`)
and the engines are built with the Debian hardening flags (`HARDEN` in the build scripts);
what remains on the list belongs to #50. The same job then runs the headless IBus and
Fcitx5 smoke tests (`scripts/smoke-ibus.sh`, `scripts/smoke-fcitx5.sh`) against the
engines it just built, in every container (the #63 cell for Debian stable amd64).

The policy-shaped top-level `debian/` (issue #50) has its own job,
`.github/workflows/debian-source-qa.yml`, which runs `scripts/debian-source-qa.sh` in
clean Debian stable and unstable containers (amd64 and arm64): `dpkg-source`, an offline
`dpkg-buildpackage`, `lintian` on the source package and the binaries (known tags in
`packaging/debian/lintian-known-ttime*.txt`), install and purge round trips against a
local apt repository (each frontend alone, then both together, so a missing `Depends`
or a file conflict shows), and `autopkgtest` (`debian/tests`: the same headless IBus and
Fcitx5 smoke tests, against the installed packages). It runs two variants: `full` (the
upstream channel, six packages) and `free` (the tarball without the Sanskrit list, profile
`pkg.ttime.freeonly`: four packages, none containing artwork or the list). Not blocking yet.
Run by hand in a Debian stable arm64 container on 2 December 2026, both variants passed;
the workflow itself has not run on GitHub, nor has unstable or amd64.

Not set up: `sbuild` or `pbuilder` chroot builds, `piuparts` (install, upgrade, remove) and
`reprotest`.

## 6. Official inclusion process (information only; nothing initiated)

- An **ITP** bug against `wnpp` announces the intent; do not file one now.
- A **sponsor** uploads until the maintainer is a Debian Developer; the mentors
  list is the route. Debian's input-method and i18n packagers are the people
  likely to review (to be identified).
- New source packages pass the **NEW queue** (ftp-masters licence review).
  Licence and copyright files drive the review.
- Long-term duties: respond to bugs, security updates, transitions of IBus,
  Fcitx5, GTK, WebKitGTK, and Rust crates. For a single-maintainer upstream this
  is the main risk, more than any technical item.
- Upstream practice that helps: signed tags, a changelog, `uscan`-friendly
  tarballs, no vendored binaries.

## 7. Other distributions

| Target | State | Plan |
|---|---|---|
| Debian/Ubuntu `.deb` | Built in CI (amd64, arm64) | Keep; add Policy-shaped source |
| apt repository | unstable suite on Pages | Keep as the user channel; consider `stable` suite when releases settle |
| Arch (PKGBUILD) | built in CI (Arch container, x86_64) and attached to each release as `.pkg.tar.zst` | Publish to the AUR as `ibus-ttime`, `fcitx5-ttime` when the AUR takes registrations; a pacman repo on Pages is optional |
| Fedora RPM | `packaging/fedora/` specs for both frontends, built in CI (Fedora container, x86_64 and arm64) from the source RPM and attached to each release with the `.src.rpm` | COPR or a dnf repo on Pages next; official Fedora needs packaged crates, system SQLite and licensed art (see `packaging/fedora/README.md`) |
| Source tarball | `scripts/make-source-tarball.sh` on each tag (`ttime-<ver>.tar.gz` in the release + `SHA256SUMS`; `debian/watch` for uscan) | Keep; signing the tarball is still open |
| Flatpak | none | Companion app only (the engine must stay on the host); see ADR 0006 |
| AppImage, Snap | none | Not recommended: an IM cannot live in a sandbox without host integration |

One release pipeline: tag → CI builds, writes version from the tag → `.deb`,
Arch tarball, source tarball → one `SHA256SUMS`. Distribution-specific files
stay under `packaging/<distro>/` and call the same `install-*-prefix.sh`
scripts, so a path change happens once.

## 8. ARM64

amd64 and arm64 are already built natively. Debian's other architectures are
not tested; the Rust core has no architecture assumptions that were found, but
this was not verified.
