# Linux packaging

Hygiene for **upstream** Arch and `.deb` releases. This is not an official
Debian upload yet.

| Path | Role |
|---|---|
| `packaging/arch/` | Arch `PKGBUILD` + `.install` (IBus and Fcitx5) |
| `packaging/fedora/` | RPM specs for `fcitx5-ttime` and `ibus-ttime`, `make-srpm.sh` (see its README) |
| `debian/` | The Policy-shaped source package `ttime` (3.0 (quilt)): `control`, `rules`, `copyright`, `patches/`, `watch`. A draft, see `debian/README.source` |
| `packaging/debian/` | Metadata for the hand-built upstream `.deb` files (`control.*.in`, maintainer scripts, `changelog`, `lintian-known.txt`) |
| `scripts/install-linux-prefix.sh` | IBus `PREFIX` / `DESTDIR` install layout |
| `scripts/install-linux-fcitx5-prefix.sh` | Fcitx5 `PREFIX` / `DESTDIR` install layout |
| `scripts/package-linux-arch.sh` | Build `build/linux/ibus-ttime-*.pkg.tar.zst` |
| `scripts/package-linux-fcitx5-arch.sh` | Build `build/linux/fcitx5-ttime-*.pkg.tar.zst` |
| `scripts/package-linux-deb.sh` | Build `build/linux/ibus-ttime_*.deb` |
| `scripts/package-linux-fcitx5-deb.sh` | Build `build/linux/fcitx5-ttime_*.deb` |
| `scripts/build-apt-repo.sh` | Build suite `unstable` apt tree from `.deb` files |
| `scripts/version.sh` | Print the version (`[workspace.package]` in `Cargo.toml`) |

## Layout

**IBus** (`ibus-ttime`):

- `/usr/libexec/ibus-engine-ttime`
- `/usr/libexec/ttime-settings`
- `/usr/share/ibus/component/ttime.xml`
- `/usr/share/ttime/…` (lexicon, art, dictionary)

**Fcitx5** (`fcitx5-ttime`):

- `/usr/libexec/ttime-ui` (floating toolbar / panels helper)
- `/usr/libexec/ttime-settings` (Preferences; same as IBus)
- `/usr/share/applications/ttime-settings.desktop`
- `/usr/lib/<triplet>/fcitx5/ttime.so` (or `/usr/lib/fcitx5/ttime.so`)
- `/usr/share/fcitx5/addon/ttime.conf`
- `/usr/share/fcitx5/inputmethod/ttime.conf`
- `/usr/share/ttime/…` (same tree as IBus)

The two packages **Conflict** because both ship `/usr/share/ttime`. Install the
frontend that matches your session; you can still build the other under
`~/.local` (see `linux/README.md`).

## Licences

- **Code:** MIT OR Apache-2.0 (`LICENSE-MIT`, `LICENSE-APACHE`).
- **IAST lexicon:** CC BY-NC-SA 3.0 (`data/sanskrit/README.md`). Declared in
  `debian/copyright` and Arch `license=`.

Non-commercial data is why this should not go into Debian **main** until there
is a free lexicon plan (subset, optional download, or a separate non-free data
package).

## Day-to-day builds

```sh
scripts/package-linux-arch.sh
scripts/package-linux-fcitx5-arch.sh
scripts/package-linux-deb.sh
scripts/package-linux-fcitx5-deb.sh
```

The version is the one in `Cargo.toml` (see "Versions" in `docs/RELEASING.md`);
a release writes the tag there before building. The `.deb` spells `1.2.0-rc.3` as
`1.2.0~rc.3-1`, so that each release candidate upgrades the previous one and the
release upgrades them all; Arch spells it `1.2.0rc.3`. The packaged Debian changelog
gets an entry for the version at build time, so `packaging/debian/changelog` needs
one only for notes worth keeping. The IBus component XML is filled at build time.

## CI

GitHub Actions builds both engines and `.deb`s on **x86_64** and **arm64** (native
runners). The Fedora RPMs (`packaging/fedora/`, a Fedora container, x86_64 and arm64)
and the Arch `.pkg.tar.zst` files (an Arch container, x86_64, built by an ordinary user
because `makepkg` refuses root) are built in CI too, and attached to each release. The RPM jobs
also install the package and run the headless smoke test against it
(`TTIME_SMOKE_INSTALLED=1`).

## dnf and pacman repositories

The release workflow also calls `.github/workflows/rpm-pacman-repo.yml` (after the apt job; one
`gh-pages-repo` concurrency group keeps the three jobs from pushing at once). It adds the release's
RPMs to `rpm/<arch>/` (built by `scripts/build-rpm-repo.sh`: `createrepo_c`, packages signed with
`rpmsign`, `repomd.xml` signed for `repo_gpgcheck`) and the Arch packages to `arch/x86_64/`
(`scripts/build-pacman-repo.sh`: `repo-add`, a detached `.sig` per package and for the database).
They use the apt repository's key (`APT_GPG_PRIVATE_KEY`, `APT_GPG_PASSPHRASE`) and its public
half, `gpg.key`. CI tests both scripts on every push with a throwaway key: a Fedora container
installs the package from the dnf repository with `gpgcheck` and `repo_gpgcheck` on, and an Arch
container does the same with `SigLevel = Required`, then both run the headless smoke test.

Users (also on the landing page, <https://ttime-ime.github.io/ttime/>):

```sh
# Fedora
sudo curl -fsSL -o /etc/yum.repos.d/ttime.repo https://ttime-ime.github.io/ttime/rpm/ttime.repo
sudo dnf install ibus-ttime            # or fcitx5-ttime

# Arch: trust the key, add [ttime] to /etc/pacman.conf, then pacman -Sy
curl -fsSLO https://ttime-ime.github.io/ttime/gpg.key
sudo pacman-key --add gpg.key
sudo pacman-key --lsign-key "$(gpg --show-keys --with-colons gpg.key | awk -F: '/^fpr/ {print $10; exit}')"
# [ttime]  SigLevel = Required  Server = https://ttime-ime.github.io/ttime/arch/$arch
```

## Apt repository (unstable)

After each GitHub release, the release workflow calls
`.github/workflows/apt-repo.yml`, which rebuilds an apt
repo on the `gh-pages` branch (suite **unstable**, amd64 + arm64). Enable
**Settings → Pages → Deploy from branch → `gh-pages` / root**.

### One-time: signing key

```sh
gpg --batch --passphrase '' --quick-gen-key \
  'T-Time apt <noreply@ttime-ime.github.io>' default default never
gpg --list-secret-keys --keyid-format LONG   # note the KEYID
gpg --armor --export-secret-keys KEYID
```

Add the exported secret key as repository secret **`APT_GPG_PRIVATE_KEY`**, and
its passphrase, if it has one, as **`APT_GPG_PASSPHRASE`**.
Keep a backup of the private key offline; rotating it means every user must
reinstall the keyring.

### Users

```sh
curl -fsSL https://ttime-ime.github.io/ttime/gpg.key \
  | sudo gpg --dearmor -o /usr/share/keyrings/ttime-archive-keyring.gpg

echo 'deb [signed-by=/usr/share/keyrings/ttime-archive-keyring.gpg] https://ttime-ime.github.io/ttime unstable main' \
  | sudo tee /etc/apt/sources.list.d/ttime.list

sudo apt update
# IBus (GNOME and other IBus sessions):
sudo apt install ibus-ttime
# or Fcitx5 (KDE and other Fcitx5 sessions):
sudo apt install fcitx5-ttime
# apt also installs the artwork and the (non-commercial) Sanskrit word list.
```

Then add the input source (IBus: Keyboard → Input Sources → Tibetan / T-Time;
Fcitx5: `fcitx5 -r`, then fcitx5-configtool). Prerelease tags feed the same
**unstable** suite (older `.deb`s stay in the pool).

Local smoke test (unsigned):

```sh
scripts/package-linux-deb.sh
scripts/package-linux-fcitx5-deb.sh
scripts/build-apt-repo.sh /tmp/ttime-apt build/linux
```

## Source tarball

Each GitHub release includes `ttime-<version>.tar.gz` (from
`scripts/make-source-tarball.sh`) and lists it in `SHA256SUMS`.
`debian/watch` is written for uscan against that asset.

```sh
SOURCE_DATE_EPOCH=$(git log -1 --format=%ct) scripts/make-source-tarball.sh
# → build/dist/ttime-<version>.tar.gz
```

## Toward Debian

`debian/` at the top of the tree is a Policy-shaped source package, `ttime`, format
`3.0 (quilt)`, that builds `ibus-ttime`, `fcitx5-ttime`, `ttime-tools` (Preferences),
`ttime-common`, `ttime-themes-art` and `ttime-data-sanskrit` with `dpkg-buildpackage`,
offline, from Debian's Rust crates and the system SQLite (issue #50). Nothing is
uploaded to Debian and no ITP is filed until the Sanskrit list licence (#45) and the
application name are settled. `debian/README.source` says how
it is built, how the free and the upstream variants differ, and what is not done.

From rc.13 these packages are what releases publish, through the apt repository only
(`scripts/package-linux-split-debs.sh`, `docs/RELEASING.md`). They declare `Breaks` and
`Replaces` against the hand-built `.deb` files up to rc.12. CI still builds those old
files (`scripts/package-linux-*-deb.sh`) as artifacts; do not publish them to the same
apt repository again.
