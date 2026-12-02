# Building with Debian's Rust crates and the system SQLite (issue #54)

**Result, 2 December 2026.** The native build (`ttime-ffi`, `ttime-cli`, `ttime-core`)
needs one family of third-party crates, `rusqlite` and its dependencies. Debian
packages all of them. The code builds and its tests pass with Debian's versions of
`rusqlite` and the system SQLite, on Debian stable's Rust. Two changes were needed,
and are made: stop bundling SQLite for a distribution build, and accept the range of
`rusqlite` versions Debian has. `ttime-wasm` cannot be built from Debian's crates and
stays out of the Debian build.

## What the build needs

`cargo tree -p ttime-ffi -p ttime-cli` (normal and build dependencies, no
`ttime-wasm`): `ttime-core` depends only on the optional `rusqlite` (the personal
dictionary). The rest are its dependencies. The lock file's other crates (about 38 in
all) belong to `ttime-wasm` and the dev tools, not to the packages.

| Crate (lock) | Debian stable (trixie) | Debian unstable |
|---|---|---|
| `rusqlite` 0.32.1 | 0.29.0 | 0.40.2 |
| `libsqlite3-sys` 0.30.1 | 0.26.0 | 0.40.0 |
| `ahash` 0.8.15 | 0.8.11 | 0.8.15 |
| `bitflags` 2.13.2 | 2.8.0 | 2.13.2 |
| `cfg-if` 1.0.5 | 1.0.0 | 1.0.5 |
| `fallible-iterator` 0.3.0 | 0.3.0 | 0.3.0 |
| `fallible-streaming-iterator` 0.1.9 | 0.1.9 | 0.1.9 |
| `hashbrown` 0.14.5 | 0.14.5 | 0.14.5, 0.16.1 |
| `hashlink` 0.9.1 | 0.8.4 | 0.11.1 |
| `once_cell` 1.21.4 | 1.20.2 | 1.21.4 |
| `smallvec` 1.16.6 | 1.13.2 | 1.16.2 |
| `zerocopy` 0.8.66 | 0.7.34 | 0.8.26 |
| build: `cc`, `pkg-config`, `vcpkg`, `version_check`, `shlex` | all present | all present |

Source: the `librust-*-dev` entries of `dists/{stable,unstable}/main/binary-amd64/Packages.xz`
on deb.debian.org, 2 December 2026. Only versions were compared; the Debian packages
were not installed. A Debian build uses Debian's version of each crate, not the lock
file's.

## What was tried

In a scratch copy, with the lock file removed and `rusqlite` pinned, `bundled` off
(the system `libsqlite3`; on this Mac, Apple's):

| `rusqlite` | Rust | Result |
|---|---|---|
| 0.29.0 (stable) | 1.85.1 (stable's `rustc`) | builds; `ttime-core` tests pass (140 + 22 + 12 + 4 + 15) |
| 0.40.2 (unstable) | current | builds; the same tests pass |

Not tried: Debian's own chroot, `dh-cargo`, Debian's `libsqlite3` (3.46.1 in stable,
3.54.1 in unstable), or an arm64 build. Those belong to #50 and its `sbuild` run.

## Changes made

- `ttime-core`: `rusqlite` is `>=0.29, <0.41`, no longer pinned to 0.32 with `bundled`.
  A new default feature `bundled-sqlite` turns `rusqlite/bundled` on.
- `ttime-ffi` and `ttime-cli` forward it: default on, so every existing build and the
  upstream releases are unchanged. **A Debian build passes `--no-default-features`.**
  `cargo tree` confirms `libsqlite3-sys` then has no `bundled` feature, and the build
  no longer compiles SQLite.
- `Cargo.lock` is unchanged.

## For #50

- Build `-p ttime-ffi -p ttime-cli` only. `ttime-wasm` needs `wasm-bindgen =0.2.130`;
  Debian has 0.2.99 (stable) and 0.2.108 (unstable). With the crate in the workspace,
  Cargo would try to resolve it offline, so the Debian source package should drop
  `crates/ttime-wasm` from the workspace members (a patch, or a `sed` in `rules`).
- `scripts/build-linux-*.sh` read the native libraries from
  `cargo rustc -- --print=native-static-libs`, so `-lsqlite3` should arrive on its own
  once SQLite is not bundled. Check it in the chroot.
- `Build-Depends`: `libsqlite3-dev`, and `librust-rusqlite-dev` with its dependencies
  (or `dh-cargo`, which reads them).
- Stable's Rust (1.85.1) is enough; the crates use edition 2021.
