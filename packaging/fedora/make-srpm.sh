#!/bin/sh
# Builds the source RPM (and optionally the binary RPMs) for fcitx5-ttime from the
# current working tree. Nothing is installed or committed; everything lands in
# build/rpm/ (already git-ignored via build/).
#
#   packaging/fedora/make-srpm.sh        # source RPM only  (what COPR wants)
#   packaging/fedora/make-srpm.sh ba     # source + binary RPMs (needs the BuildRequires
#                                        # installed: `sudo dnf builddep` on the SRPM)
#   packaging/fedora/make-srpm.sh ba --nodeps   # skip the BuildRequires check
#
# Needs: rpm-build, rpmdevtools (optional), cargo (to run `cargo vendor` once,
# with network), git, GNU tar.
set -eu
cd "$(dirname "$0")/../.."
ROOT=$(pwd)

MODE=${1:-bs}
[ $# -gt 0 ] && shift
case "$MODE" in
  bs|ba|bb) ;;
  *) echo "usage: $0 [bs|ba|bb] [extra rpmbuild args]" >&2; exit 2 ;;
esac

VERSION=$(./scripts/version.sh)
TOPDIR="$ROOT/build/rpm"
mkdir -p "$TOPDIR"/SOURCES "$TOPDIR"/SPECS "$TOPDIR"/SRPMS "$TOPDIR"/RPMS "$TOPDIR"/BUILD

# 1. Upstream source tarball (git-tracked files, same as the GitHub release asset).
./scripts/make-source-tarball.sh "$VERSION" >/dev/null
cp -f "build/dist/ttime-${VERSION}.tar.gz" "$TOPDIR/SOURCES/"

# 2. Vendored crates, built from the Cargo.lock inside that tarball so the two
#    always match. `--locked` fails rather than touching Cargo.lock.
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
tar -C "$WORK" -xzf "build/dist/ttime-${VERSION}.tar.gz"
( cd "$WORK/ttime-${VERSION}" && cargo vendor --locked vendor >/dev/null )
tar -C "$WORK/ttime-${VERSION}" --sort=name --owner=0 --group=0 --numeric-owner \
    -cf - vendor | gzip -n > "$TOPDIR/SOURCES/ttime-${VERSION}-vendor.tar.gz"

# 3. Spec + rpmbuild.
cp -f packaging/fedora/fcitx5-ttime.spec "$TOPDIR/SPECS/"
rpmbuild "-$MODE" "$@" \
  --define "_topdir $TOPDIR" \
  --define "upstream_version $VERSION" \
  "$TOPDIR/SPECS/fcitx5-ttime.spec"

echo
echo "Output under $TOPDIR:"
find "$TOPDIR/SRPMS" "$TOPDIR/RPMS" -name '*.rpm' 2>/dev/null
