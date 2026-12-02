# Fedora packaging (DRAFT)

Draft RPM packaging for the Fcitx5 and IBus frontends. Not yet published to COPR or Fedora;
the RPMs are attached to each GitHub release. Files:

| File | What it is |
| --- | --- |
| `fcitx5-ttime.spec` | The spec. Builds `fcitx5-ttime` (addon + `ttime-ui` + `ttime-settings`) and the noarch subpackage `ttime-data-sanskrit` (the CC BY-NC-SA word list). |
| `ibus-ttime.spec` | The IBus engine and Preferences, and `ibus-ttime-data-sanskrit` (conflicts with `ttime-data-sanskrit`; the two will merge when the packaging is reorganised). Build with `PKG=ibus-ttime packaging/fedora/make-srpm.sh`. |
| `make-srpm.sh` | Makes the source tarball, the vendored-crates tarball, and runs `rpmbuild` (source RPM by default). |

Status (2 December 2026): CI (`linux-rpm` in `ci.yml`) makes the source RPM, installs the build
dependencies, rebuilds the binary RPMs from it (the COPR route) and installs them, for both
packages on x86_64 and arm64, in a `fedora:latest` container; the release workflow does the same
(`build_rpm`) and attaches the files. A headless smoke test of the installed package runs under
IBus or Fcitx5 (not blocking yet). `%check` runs the `ttime-core` tests only: the `ttime-ffi`
cdylib fails to link on x86_64 under Fedora's linker flags, so the specs build just its static
library (`--crate-type staticlib`). Not yet tried in COPR itself.

## Build and test on this machine

```sh
# once (needs sudo)
sudo dnf install rpm-build rpmdevtools rpmlint mock cargo-rpm-macros rust cargo \
    cmake gcc gcc-c++ desktop-file-utils copr-cli
sudo usermod -aG mock "$USER"     # then log out and in again

cd ~/code/ttime
packaging/fedora/make-srpm.sh                  # -> build/rpm/SRPMS/fcitx5-ttime-<ver>-1.fcNN.src.rpm
sudo dnf builddep build/rpm/SRPMS/*.src.rpm    # installs the BuildRequires (-devel packages)
packaging/fedora/make-srpm.sh ba               # also builds the binary RPMs in build/rpm/RPMS/

rpmlint packaging/fedora/fcitx5-ttime.spec build/rpm/RPMS/*/*.rpm
```

A cleaner build in a throw-away Fedora chroot (what COPR does):

```sh
mock -r fedora-45-$(uname -m) --rebuild build/rpm/SRPMS/fcitx5-ttime-*.src.rpm
# results: /var/lib/mock/fedora-45-*/result/
```

Install and try it:

```sh
sudo dnf install ./build/rpm/RPMS/*/fcitx5-ttime-0*.rpm   # add the ttime-data-sanskrit rpm if wanted
fcitx5 -r &            # restart Fcitx5, then add "T-Time" in fcitx5-configtool
```

`make-srpm.sh` uses `git ls-files`, so new files must be `git add`-ed (not committed)
for them to be in the tarball. It copies working-tree contents, so uncommitted edits
are included.

## COPR (first target)

1. Make a FAS account (accounts.fedoraproject.org), then sign in at
   <https://copr.fedorainfracloud.org>, and get an API token (`~/.config/copr`).
2. Create the project (once):
   ```sh
   copr-cli create ttime --chroot fedora-44-x86_64 --chroot fedora-44-aarch64 \
       --chroot fedora-45-x86_64 --chroot fedora-45-aarch64 \
       --description "Tibetan EWTS input method for Fcitx5" \
       --instructions "sudo dnf copr enable <user>/ttime && sudo dnf install fcitx5-ttime"
   ```
3. Upload a build: `copr-cli build ttime build/rpm/SRPMS/fcitx5-ttime-*.src.rpm`.
   Uploading the SRPM is the simplest route: the vendored tarball is inside it, so
   COPR needs no network at build time.
4. Users then run `sudo dnf copr enable <user>/ttime` and `sudo dnf install fcitx5-ttime`.

Later, automate with a GitHub release workflow step that runs `make-srpm.sh` and
`copr-cli build` using a repository secret (the COPR API token); or switch the COPR
project to an SCM source with a `.copr/Makefile` whose `srpm` target calls
`make-srpm.sh`.

## Release flow (per version)

Releases are tagged `vX.Y.Z` (see `docs/RELEASING.md`). The spec reads the version
from `Cargo.toml` through `make-srpm.sh`; `X.Y.Z-rc.N` becomes `X.Y.Z~rc.N`.
Bump the `%changelog` for a real release. `Release:` stays `1%{?dist}` until a
packaging-only fix is shipped for the same version.

## Remaining blockers

For COPR (can proceed now, with the caveats):

- **Licence field.** The artwork has no reuse licence; the spec uses the
  placeholder `LicenseRef-T-Time-artwork`. COPR does not enforce licences, but
  distributing artwork nobody has licensed is a decision for the maintainer.
  Resolve by licensing the art (or leaving it out of the RPM).
- **Sanskrit word list is non-commercial** (CC BY-NC-SA 3.0). It is split into
  `ttime-data-sanskrit` and only *suggested* (dnf installs Recommends by default), so users opt in. COPR is
  acceptable for this; official Fedora is not.
- **Not tested end to end:** install the RPM, `fcitx5 -r`, type. Also not yet run in
  `mock` or on x86_64.

For official Fedora (later; see the plan in the Project store, `docs/fedora-packaging-path.md`):

- Vendored Rust crates are not allowed. Needs either packaged `rust-*-devel`
  crates, or a policy exception.
- `rusqlite` uses the `bundled` feature, which bundles SQLite. Fedora requires the
  system `sqlite-devel`. `rusqlite` 0.32 is not in Fedora (0.38 and 0.42 are), so
  `ttime-core` must move to a packaged version or make SQLite optional.
- The Sanskrit word list (NC) and the unlicensed artwork cannot ship. Needs a
  free lexicon (`docs/reference/sanskrit-free-lexicon-spike.md`) and licensed art.
- Fonts: bundled copies of Nunito and Noto Serif Tibetan must become `Requires:`
  on the Fedora font packages (`google-noto-serif-tibetan-fonts`, Nunito).
- Spec must satisfy the review: valid SPDX `License:`, `%{?dist}`, no bundled libs.
- `Conflicts: ibus-ttime` exists because both frontends use `/usr/share/ttime`.
  Better: a shared `ttime-common` noarch package.
