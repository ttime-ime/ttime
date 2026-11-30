#!/bin/sh
# Builds a clean upstream source tarball for GitHub releases and Debian uscan.
#
#   scripts/make-source-tarball.sh [version]
#
# Version defaults to scripts/version.sh (strip a leading "v" if you pass a tag).
# Output: build/dist/ttime-<version>.tar.gz with top directory ttime-<version>/.
# Excludes build trees and local-only paths (same idea as the Arch package scripts).
# On Linux (release.yml) GNU tar gives a reproducible archive (--sort=name).
# macOS BSD tar works for a local dry-run but is not bit-identical across runs.
# Set SOURCE_DATE_EPOCH for a fixed mtime (release.yml uses the tagged commit).
set -eu
cd "$(dirname "$0")/.."

VERSION="${1:-}"
if [ -z "$VERSION" ]; then
  VERSION=$(./scripts/version.sh)
fi
VERSION=${VERSION#v}
case "$VERSION" in
  [0-9]*.[0-9]*.[0-9]*) ;;
  *)
    echo "make-source-tarball.sh: bad version '$VERSION' (want x.y.z or x.y.z-rc.N)" >&2
    exit 1
    ;;
esac

OUT_DIR=build/dist
mkdir -p "$OUT_DIR"
ARCHIVE="$OUT_DIR/ttime-${VERSION}.tar.gz"
PREFIX="ttime-${VERSION}"

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/$PREFIX"

# Only git-tracked files (so target/, .claude/, local junk never ship). Drop a
# few tooling trees that are in the repo but not part of a release orig.
git ls-files -z -- . \
  ':(exclude)experiments' \
  ':(exclude)ffi-smoke' \
  ':(exclude)scripts/differential' |
  tar -C . --null -T - -cf - | tar -C "$STAGE/$PREFIX" -xf -

# If the caller ran set-version.sh, prefer the working-tree version files.
if [ -f Cargo.toml ] && [ -f Cargo.lock ]; then
  cp -f Cargo.toml Cargo.lock "$STAGE/$PREFIX/"
fi

if tar --version 2>/dev/null | head -n1 | grep -qi 'gnu tar'; then
  MTIME_ARGS=
  if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
    MTIME_ARGS="--mtime=@${SOURCE_DATE_EPOCH}"
  fi
  # shellcheck disable=SC2086
  tar -C "$STAGE" \
    --sort=name \
    --owner=0 --group=0 --numeric-owner \
    $MTIME_ARGS \
    --pax-option=exthdr.name=%d/PaxHeaders/%f,delete=atime,delete=ctime \
    -cf - "$PREFIX" | gzip -n >"$ARCHIVE"
else
  echo "make-source-tarball.sh: note: not GNU tar; archive may not be reproducible" >&2
  tar -C "$STAGE" -cf - "$PREFIX" | gzip -n >"$ARCHIVE"
fi

echo "built $ARCHIVE"
ls -l "$ARCHIVE"
