# Linux packaging

Hygiene for **upstream** Arch and `.deb` releases. This is not an official
Debian upload yet.

| Path | Role |
|---|---|
| `packaging/VERSION` | Single version string for component XML, PKGBUILD, and `.deb` |
| `packaging/arch/` | Arch `PKGBUILD` + `.install` |
| `packaging/debian/` | Policy-shaped metadata (`copyright`, `changelog`, `control`, `rules`, …) |
| `scripts/install-linux-prefix.sh` | `PREFIX` / `DESTDIR` install layout |
| `scripts/package-linux-arch.sh` | Build `build/linux/ibus-ttime-*.pkg.tar.zst` |
| `scripts/package-linux-deb.sh` | Build `build/linux/ibus-ttime_*.deb` |
| `scripts/linux-version.sh` | Print `packaging/VERSION` |

## Layout

System packages install:

- `/usr/libexec/ibus-engine-ttime`
- `/usr/libexec/ttime-settings`
- `/usr/share/ibus/component/ttime.xml`
- `/usr/share/applications/ttime-settings.desktop`
- `/usr/share/ttime/iast-lexicon.tsv`

## Licences

- **Code:** MIT OR Apache-2.0 (`LICENSE-MIT`, `LICENSE-APACHE`).
- **IAST lexicon:** CC BY-NC-SA 3.0 (`data/sanskrit/README.md`). Declared in
  `packaging/debian/copyright` and Arch `license=`.

Non-commercial data is why this should not go into Debian **main** until there
is a free lexicon plan (subset, optional download, or a separate non-free data
package).

## Day-to-day builds

```sh
scripts/package-linux-arch.sh
scripts/package-linux-deb.sh
```

Bump the version in `packaging/VERSION` (and add a `packaging/debian/changelog`
entry) when cutting a release. The Arch script rewrites `pkgver` from that file;
the IBus component XML is filled at build time.

## CI

GitHub Actions builds the engine and `.deb` on **x86_64** and **arm64** (native
runners). Arch `.pkg.tar.zst` is not built in CI (`makepkg` is Arch-only); use
`scripts/package-linux-arch.sh` locally or on CachyOS.

## Toward Debian

`packaging/debian/rules` can drive `dpkg-buildpackage` once you place or symlink
this metadata as top-level `debian/` on a release tarball. Still required before
an ITP for main: resolve the lexicon licence, and expect Rust-team crate
packaging work beyond this staging `.deb`.
