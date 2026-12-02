#!/bin/sh
# Builds the source RPM (and optionally the binary RPMs) for fcitx5-ttime from the
# current working tree. Nothing is installed or committed; everything lands in
# build/rpm/ (already git-ignored via build/).
#
#   packaging/fedora/make-srpm.sh        # source RPM only  (what COPR wants)
#   PKG=ibus-ttime packaging/fedora/make-srpm.sh   # the IBus package instead
#   packaging/fedora/make-srpm.sh ba     # source + binary RPMs (needs the BuildRequires
#                                        # installed: `sudo dnf builddep` on the SRPM)
#   packaging/fedora/make-srpm.sh ba --nodeps   # skip the BuildRequires check
#
# Needs: rpm-build, rpmdevtools (optional), cargo (to run `cargo vendor` once,
# with network), git. GNU tar is preferred (reproducible archives).
set -eu
cd "$(dirname "$0")/../.."
ROOT=$(pwd)
# Which package: fcitx5-ttime (default) or ibus-ttime (PKG=ibus-ttime).
PKG=${PKG:-fcitx5-ttime}
[ -f "packaging/fedora/$PKG.spec" ] || { echo "no packaging/fedora/$PKG.spec" >&2; exit 2; }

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
# GNU tar gives a reproducible archive; BSD tar (macOS) lacks these flags, so a
# local dry run there just skips them.
TAR_OPTS=
if tar --version 2>/dev/null | head -n1 | grep -qi 'gnu tar'; then
  TAR_OPTS="--sort=name --owner=0 --group=0 --numeric-owner"
fi
# shellcheck disable=SC2086
tar -C "$WORK/ttime-${VERSION}" $TAR_OPTS -cf - vendor |
  gzip -n > "$TOPDIR/SOURCES/ttime-${VERSION}-vendor.tar.gz"

# 3. Spec + rpmbuild.
# rpmbuild --define is not stored in the SRPM, so a rebuild (mock, COPR) would fall
# back to the spec's default version. Bake the real version into the default.
sed "s|^\(%{!?upstream_version: %global upstream_version \)[^}]*}|\1${VERSION}}|" \
  "packaging/fedora/$PKG.spec" > "$TOPDIR/SPECS/$PKG.spec"
grep -q "upstream_version ${VERSION}}" "$TOPDIR/SPECS/$PKG.spec" || {
  echo "make-srpm.sh: could not set the default upstream_version in the spec" >&2; exit 1; }
rpmbuild "-$MODE" "$@" \
  --define "_topdir $TOPDIR" \
  --define "upstream_version $VERSION" \
  "$TOPDIR/SPECS/$PKG.spec"

echo
echo "Output under $TOPDIR:"
find "$TOPDIR/SRPMS" "$TOPDIR/RPMS" -name '*.rpm' 2>/dev/null
