#!/bin/sh
# Builds an Arch package (ibus-ttime-*.pkg.tar.zst) from the current tree.
# pkgver comes from scripts/version.sh, without "-" (1.2.0-rc.3 -> 1.2.0rc.3, which pacman
# sorts before 1.2.0). Needs: makepkg, rust, ibus/gtk4 headers.
# Output: build/linux/ibus-ttime-<ver>-<rel>-<arch>.pkg.tar.zst
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
OUT=build/linux
mkdir -p "$OUT"

VERSION=$(./scripts/version.sh | tr -d '-')
PKGBUILD_DIR=packaging/arch
pkgrel=$(sed -n 's/^pkgrel=//p' "$PKGBUILD_DIR/PKGBUILD" | head -n1)
name=ibus-ttime
archive="${name}-${VERSION}.tar.gz"

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

mkdir -p "$STAGE/ttime-$VERSION"
tar -C "$ROOT" \
  --exclude='./.git' \
  --exclude='./target' \
  --exclude='./build' \
  --exclude='./macos/build' \
  --exclude='./experiments' \
  --exclude='./ffi-smoke' \
  --exclude='./scripts/differential' \
  -cf - . | tar -C "$STAGE/ttime-$VERSION" -xf -

tar -C "$STAGE" -czf "$STAGE/$archive" "ttime-$VERSION"

WORK=$(mktemp -d)
trap 'rm -rf "$STAGE" "$WORK"' EXIT
cp "$PKGBUILD_DIR/PKGBUILD" "$PKGBUILD_DIR/${name}.install" "$WORK/"
cp "$STAGE/$archive" "$WORK/"
(
  cd "$WORK"
  sed -i \
    -e "s|^pkgver=.*|pkgver=$VERSION|" \
    -e "s|^source=.*|source=('$archive')|" \
    -e "s|^sha256sums=.*|sha256sums=('SKIP')|" \
    PKGBUILD
  makepkg -f --noconfirm
  pkg=""
  for f in "${name}-${VERSION}-${pkgrel}"-*.pkg.tar.*; do
    [ -f "$f" ] && pkg=$f && break
  done
  [ -n "$pkg" ] || { echo "makepkg produced no package" >&2; exit 1; }
  cp -f "$pkg" "$ROOT/$OUT/"
  echo "built $OUT/$pkg"
)
