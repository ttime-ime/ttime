#!/bin/sh
# Builds the release .deb files from the top-level debian/ (source package ttime):
# ibus-ttime, fcitx5-ttime, ttime-tools, ttime-common, ttime-themes-art and
# ttime-data-sanskrit. The version is Cargo.toml's (the release workflow writes the tag
# there first). Output: build/linux/split/*.deb, without the debug-symbol packages.
#
# Run as root in a Debian stable container: it installs the build-dependencies of
# debian/control (Rust included, from Debian's crates). Needs git, devscripts, equivs,
# build-essential and fakeroot.
set -eu
cd "$(dirname "$0")/.."

# The first version these packages may carry: debian/control's Breaks and Replaces
# against the hand-built .deb files of earlier releases end here.
FIRST_SPLIT='0.1.0~rc.13~'

VERSION=$(./scripts/version.sh)
# Debian spelling of a pre-release: 1.2.0-rc.3 -> 1.2.0~rc.3 (sorts before 1.2.0).
UPSTREAM=$(printf '%s' "$VERSION" | tr '-' '~')
DEBVER="${UPSTREAM}-1"
if dpkg --compare-versions "$UPSTREAM" lt "$FIRST_SPLIT"; then
  echo "version $VERSION is older than the first release allowed to ship these packages" >&2
  echo "(Breaks and Replaces in debian/control end at $FIRST_SPLIT)" >&2
  exit 1
fi

OUT=$(pwd)/build/linux/split
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

git config --global --add safe.directory "$(pwd)" 2>/dev/null || true
./scripts/make-source-tarball.sh "$VERSION" >/dev/null
tar -xzf "build/dist/ttime-$VERSION.tar.gz" -C "$WORK"
SRC=$(echo "$WORK"/ttime-*)
rm -rf "$SRC/debian"
cp -R debian "$SRC/debian"

# The packaged changelog starts with an entry for this version.
if ! head -n1 "$SRC/debian/changelog" | grep -qF "($DEBVER)"; then
  MAINT=$(sed -n 's/^Maintainer: //p' debian/control)
  {
    printf 'ttime (%s) unstable; urgency=medium\n\n' "$DEBVER"
    printf '  * Upstream release %s; see CHANGELOG.md.\n\n' "$VERSION"
    printf ' -- %s  %s\n\n' "$MAINT" "$(LC_ALL=C date -u -R)"
    cat debian/changelog
  } >"$SRC/debian/changelog"
fi

(cd "$SRC" && mk-build-deps -i -r -t 'apt-get -y --no-install-recommends' debian/control)
(cd "$SRC" && dpkg-buildpackage -us -uc -b)

rm -rf "$OUT"
mkdir -p "$OUT"
for deb in "$WORK"/*.deb; do
  case "$(dpkg-deb -f "$deb" Package)" in
    *-dbgsym | *-build-deps) ;;
    *) cp "$deb" "$OUT/" ;;
  esac
done
ls -l "$OUT"
