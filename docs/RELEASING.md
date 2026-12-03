# Releasing

## Cutting a release candidate

```sh
git tag v0.1.0-rc.1 && git push origin v0.1.0-rc.1
```

The tag is the version: there is nothing to bump first (see [Versions](#versions)).

`.github/workflows/release.yml` runs the tests, builds the universal
(arm64 + x86_64) macOS input method, signs and notarizes it when credentials
exist, builds the installer package, builds the Windows MSIs for x64 and ARM64
(on a native ARM64 runner), and builds Linux `ibus-ttime` and `fcitx5-ttime`
`.deb` packages for amd64 and arm64 (native runners). It then publishes a GitHub
pre-release with the `.pkg`, the app as a `.zip`, the two MSIs, the four `.deb`s,
the Fedora RPMs (Fcitx5 and IBus, x86_64 and aarch64, with the `.src.rpm` and the
non-commercial Sanskrit subpackage), the Arch `.pkg.tar.zst` packages (x86_64), a clean source tarball `ttime-<version>.tar.gz` (from
`scripts/make-source-tarball.sh`, no `target/` or build trees), and a
`SHA256SUMS` covering them all. `debian/watch` points uscan at that
tarball on the release. A tag without a `-` suffix (`v0.1.0`) is a full release.
Tags are made by hand; CI never tags. The release is published only if all
platforms build.

Then sign the Windows MSIs (next section). Once the release is published, the
release workflow runs `apt-repo.yml`, then `rpm-pacman-repo.yml` (the dnf and pacman repositories, same key and branch), which add the new `.deb`s to the **unstable** apt repo on `gh-pages`
(needs `APT_GPG_PRIVATE_KEY` and Pages enabled from that branch).

Continuous integration (`ci.yml`) runs on every push to `main` and every pull
request: `cargo fmt`, `clippy -D warnings`, the whole test suite, the Wasm
build, the macOS build (ad-hoc signed, kept as a 7-day artifact), the Linux
IBus engine on x86_64 and arm64 (binaries + `.deb` artifacts), and the Linux
Fcitx5 addon + `ttime-ui` helper (binaries + `.deb` artifacts), the Fedora RPMs (built from the source
RPM, installed and smoke-tested in a Fedora container) and the Arch packages.

## What signing needs

Without the secrets below the release still builds, but it is ad-hoc signed,
named `...-UNSIGNED.zip`, and macOS will refuse to open it on other machines.

| What | Where it comes from |
|---|---|
| Apple Developer Program membership (paid, per person or organization) | developer.apple.com/programs |
| **Developer ID Application** certificate and its private key, exported as a `.p12` | Xcode > Settings > Accounts > Manage Certificates, or developer.apple.com > Certificates; export from Keychain Access with a password |
| **Developer ID Installer** certificate (a different certificate from the Application one; same membership), exported as a `.p12`, which can be the same file as the Application one if both are exported together | developer.apple.com > Certificates |
| App Store Connect **API key** (`.p8`), its Key ID and the Issuer ID, for notarization | appstoreconnect.apple.com > Users and Access > Integrations > App Store Connect API (Team Key, role Developer or higher) |

Repository secrets (Settings > Secrets and variables > Actions):

| Secret | Value |
|---|---|
| `MACOS_CERT_P12` | the `.p12`, base64: `base64 -i cert.p12 \| pbcopy` |
| `MACOS_CERT_PASSWORD` | the password set when exporting the `.p12` |
| `MACOS_SIGN_IDENTITY` | the certificate's full name, e.g. `Developer ID Application: Your Name (TEAMID)` (`security find-identity -v -p codesigning` lists it) |
| `MACOS_INSTALLER_CERT_P12` | the Developer ID Installer `.p12`, base64 (omit if it is in `MACOS_CERT_P12`: then set this to the same value) |
| `MACOS_INSTALLER_CERT_PASSWORD` | its password |
| `MACOS_INSTALLER_SIGN_IDENTITY` | e.g. `Developer ID Installer: Your Name (TEAMID)` |
| `APPLE_API_KEY_P8` | the contents of `AuthKey_XXXX.p8` |
| `APPLE_API_KEY_ID` | the 10-character Key ID |
| `APPLE_API_ISSUER_ID` | the Issuer ID (a UUID) |
| `APT_GPG_PRIVATE_KEY` | ASCII-armored GPG secret key that signs the unstable apt repo on `gh-pages` (see `packaging/README.md`) |
| `APT_GPG_PASSPHRASE` | The passphrase of that key, if it has one |

Use a dedicated API key and revoke it if it leaks. The workflow imports the
certificate into a temporary keychain and deletes the key file after use.

## The installer

`scripts/build-pkg.sh` turns `build/macos/T-Time.app` and `build/macos/T-Time Tools.app`
into `build/macos/T-Time-<version>.pkg` (run `scripts/build-macos.sh` first). It
installs the input method into `/Library/Input Methods` and the converter companion
into `/Applications` for all users (administrator password), is non-relocatable,
stops a running copy afterwards, and shows the logo, the licence (`LICENSE-MIT`,
`LICENSE-APACHE`, the bundled font's OFL text and an artwork note, assembled by the
script), a welcome page and a closing page telling the user to choose T-Time from the input menu. The
postinstall registers and enables the input source in the user's session (`TTime --register`),
so no logout is needed. Its pages are in `macos/installer/`. Without
`PKG_SIGN_IDENTITY` the package is unsigned. In CI both apps are signed and
notarized first, so the stapled apps are what go into the package; the package is
then signed, notarized and stapled too. To remove T-Time: Settings > About > **Uninstall T-Time…** (the app carries a copy of
`macos/installer/uninstall.sh` and runs it after a password prompt), or
`sudo sh macos/installer/uninstall.sh`.

Without the installer secrets the release still publishes the `.pkg`, named
`...-UNSIGNED.pkg`.

## Versions

The version is kept in one place, `[workspace.package] version` in `Cargo.toml`, as
`x.y.z` or `x.y.z-rc.N` (other suffixes are refused). Every build job of the release
workflow first runs `scripts/set-version.sh` with the tag, which writes it there (and
in `Cargo.lock`), so the engine (`ttime_version()`), the macOS bundles, the Windows
MSI, MSIX and `TTime.exe`, the `.deb` and the IBus component all carry the tag's
version. The commit itself is not changed.

Between releases, keep it at the next release's version (`scripts/set-version.sh
0.2.0`, then commit `Cargo.toml` and `Cargo.lock`); local builds use it.

Each platform reads it rather than keeping a copy:

| Where | How | `1.2.0-rc.3` becomes |
|---|---|---|
| Rust crates, `ttime_version()` | `version.workspace = true` | `1.2.0-rc.3` |
| macOS `Info.plist` (placeholder `0.0.0`) | `build-macos.sh` via `scripts/version.sh` | `1.2.0-rc.3` |
| Windows MSI, MSIX, `TTime.exe` | `scripts/version.ps1`, CMake's generated `ttime_version.h` | `1.2.0.3` (`1.2.0` is `1.2.0.1000`) |
| Debian `.deb` | `package-linux-deb.sh` | `1.2.0~rc.3-1` |
| Arch (placeholder `pkgver=0.0.0`) | `package-linux-arch.sh` | `1.2.0rc.3` |

Each spelling sorts every release candidate before its release. Windows needs four
numbers, hence `.N` and `.1000` (so candidates go up to rc.999).

`scripts/check-version.sh`, run by CI's lint job and `scripts/lint.sh`, fails if the
version is spelled out anywhere else (Markdown, lockfiles, the Debian changelog and
test data aside).

## Installing over an older version, and updates

The installer's `postinstall` stops the old copy, refreshes LaunchServices for the
IME and for T-Time Tools (so Services appear), and runs `TTime --register` in the
logged-in user's session (it falls back to rebuilding the input source table), then
starts the new IME: no logout or restart.

The app checks GitHub releases (`ttime-ime/ttime`) at most every 6 hours and offers a
newer release once a day. A final build only follows final releases unless "Include release candidates" is on (off by default); a prerelease
build also follows prereleases. The installer asset must be named `T-Time-<version>.pkg`
(`-UNSIGNED` packages are ignored); GitHub's published SHA-256 digest is checked when present.
"Install updates in the background" is on by default: the app registers a LaunchDaemon
(`TTimeUpdateHelper`, inside the app bundle) that downloads and installs the notarized
package as root every 6 hours. macOS asks the user to approve it once under System
Settings > Login Items & Extensions; until then the app asks before installing. The helper
logs to `/var/log/TTimeUpdateHelper.log`. Settings are in the input method's menu.

## Signing the Windows MSIs (manual, after publication)

The MSIs are Authenticode-signed after the release is published, on the maintainer's
machine, because the certificate (Certum, through SimplySign) needs an interactive
login and cannot run in CI. Installed copies on Windows update themselves only from an
MSI signed with that certificate (`windows/README.md`, Updates), so a release reaches
them once its MSIs are signed. This is the same procedure as marinaMoji's. With SimplySign
Desktop running and logged in:

```bash
node scripts/sign-windows-release.mjs v0.1.0-rc.8            # dry run: download, sign, verify
node scripts/sign-windows-release.mjs v0.1.0-rc.8 --upload   # replace the assets on GitHub
```

The script downloads `T-Time-<version>-windows-x64.msi`, `…-windows-arm64.msi` and
`SHA256SUMS`. It refuses to go on if an MSI doesn't match `SHA256SUMS` or is already
signed. It signs each MSI with the local `sign-windows` command (Certum SimplySign via
PKCS#11) and verifies the signature and timestamp with `osslsigncode` against the
pinned CA bundle in `~/.config/sign-windows/ca/verify-bundle.pem`. Then it rewrites
the two MSI lines in `SHA256SUMS`. Without `--upload` nothing on GitHub changes: the
result is in `<work-dir>/new` for review. With `--upload` it replaces the MSIs and
then `SHA256SUMS`, downloads them again, and checks them against the staged files, the
signatures and GitHub's per-asset digests. The originals stay in `<work-dir>/orig`.

Needs `node`, `gh` (logged in with write access), `osslsigncode` and `sign-windows` on
PATH. GitHub recomputes an asset's digest when it is replaced, and the macOS updater
reads only the `.pkg` and its digest, so nothing else needs updating.

Only the MSIs are signed, as marinaMoji and Mozc do; the DLLs and `TTime.exe` inside
them are not. The signature shows the certificate's subject as the publisher. It is an
individual open-source certificate, so SmartScreen may still warn until the publisher
has a reputation.

## Windows (unsigned MSI in CI; MSIX for sideload tests)

`scripts/build-windows-msi.ps1` builds the text service for each architecture, the
companion app, and an MSI for the PC it runs on (WiX 5):
`build/windows/T-Time-<version>-x64.msi` on x64, `T-Time-<version>-arm64.msi` on ARM64
(the latter adds the ARM64 DLL and the ARM64X forwarder). Continuous integration builds
both, the ARM64 one on the native `windows-11-arm` runner, and uploads them as artifacts;
`release.yml` publishes them with each tag as `T-Time-<version>-windows-<arch>.msi`,
for "Intel/AMD" and "ARM" PCs, and they are signed afterwards (above). After
install, the user still adds Tibetan (PRC) and enables the T-Time keyboard in Windows
Settings (see `windows/README.md`).

`scripts/build-windows-msix.ps1` builds a Store-shaped `T-Time-<version>.msix`
signed with a local test certificate (`build/windows/msix-cert/`). Sideload with
`Add-AppxPackage`, then use **Register input method…** in the app (UAC) because
TSF profile registration writes HKLM. Partner Center / Store submission and a
real code-signing certificate are not set up yet; Win32 MSI may remain the Store
path for the TIP until Microsoft’s IME packaging story is clearer.

## Linux packages

The `.deb` files are the packages of the top-level `debian/`, built by
`scripts/package-linux-split-debs.sh` (amd64 and arm64). They are **not release
assets**: the release run puts them in the apt repository, which is how users install
them. The first release that may carry them is rc.13: `debian/control` declares Breaks
and Replaces against the single-package `.deb` files up to rc.12, and the script refuses
an older version.

| Package | What it is |
|---|---|
| `ibus-ttime_…_{amd64,arm64}.deb` | IBus engine |
| `fcitx5-ttime_…_{amd64,arm64}.deb` | Fcitx5 addon and `ttime-ui` |
| `ttime-tools_…_{amd64,arm64}.deb` | Preferences (`ttime-settings`) |
| `ttime-common_…_all.deb` | Dictionary page and font |
| `ttime-themes-art_…_all.deb` | Artwork (recommended) |
| `ttime-data-sanskrit_…_all.deb` | Sanskrit word list, non-commercial (recommended) |

Users run `sudo apt install ibus-ttime` or `sudo apt install fcitx5-ttime` (repository
setup in `packaging/README.md`); apt fetches the rest, the artwork and the Sanskrit list
included. The two frontends can be installed side by side.

CI (`ci.yml`) still builds the old single-package `.deb` files as artifacts
(`scripts/package-linux-deb.sh`); releases no longer publish them. Arch:
`scripts/package-linux-arch.sh` / `scripts/package-linux-fcitx5-arch.sh` (not built in
CI).

## Source tarball

Local dry-run (needs a checkout; GNU tar on Linux makes a reproducible file):

```sh
scripts/set-version.sh v0.1.0-rc.1   # optional; release.yml does this from the tag
SOURCE_DATE_EPOCH=$(git log -1 --format=%ct) scripts/make-source-tarball.sh 0.1.0-rc.1
# → build/dist/ttime-0.1.0-rc.1.tar.gz
```

## Not covered yet

- Arch Linux packages in CI/release (build with the Arch packaging scripts
  on an Arch/CachyOS machine; GitHub Actions publishes `.deb` files to the apt repository).
- Signing the source tarball (open question on issue #52).
- A `stable` apt suite (only **unstable** is published today).
- A shared `ttime-data` package so IBus and Fcitx5 `.deb`s can coexist.
- Signing the DLLs and `TTime.exe` inside the MSIs (only the MSIs are signed).
- Microsoft Store listing. As marinaMoji notes, an MSIX cannot host a text service,
  so the Store would list the signed MSI.
- Signing the Wasm site; it is deployed from the `playground` repository.
