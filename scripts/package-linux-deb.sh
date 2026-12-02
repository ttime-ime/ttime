#!/bin/sh
# Builds a .deb (ibus-ttime_*.deb) from the current tree using packaging/debian/
# metadata (copyright, changelog excerpt, control.binary.in, maintainer scripts).
# Prefers dpkg-deb when present; otherwise builds with ar+tar (works on Arch).
# Output: build/linux/ibus-ttime_<ver>-1_<arch>.deb
set -eu
cd "$(dirname "$0")/.."

VERSION=$(./scripts/version.sh)
# Debian spelling of a pre-release: 1.2.0-rc.3 -> 1.2.0~rc.3 (sorts before 1.2.0).
UPSTREAM=$(printf '%s' "$VERSION" | tr '-' '~')
DEBVER="${UPSTREAM}-1"
if command -v dpkg-architecture >/dev/null 2>&1; then
  ARCH=$(dpkg-architecture -qDEB_HOST_ARCH)
else
  ARCH=$(uname -m)
fi
case "$ARCH" in
  x86_64) ARCH=amd64 ;;
  aarch64|arm64) ARCH=arm64 ;;
esac

./scripts/build-linux-ibus.sh

# The engine needs the newest glibc whose symbols it uses, which depends on the
# machine that built it (2.39 on Ubuntu 24.04). Declare it, so apt refuses to
# install on an older system instead of installing an engine that cannot start.
LIBC_MIN=$(grep -aoE 'GLIBC_[0-9]+\.[0-9]+' build/linux/ibus-engine-ttime |
  sed 's/^GLIBC_//' | sort -u -t. -k1,1n -k2,2n | tail -n1)
case "$LIBC_MIN" in
  [0-9]*.[0-9]*) ;;
  *) echo "could not find the glibc version build/linux/ibus-engine-ttime needs" >&2; exit 1 ;;
esac
echo "needs glibc >= $LIBC_MIN"

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

DESTDIR="$STAGE/root" PREFIX=/usr ./scripts/install-linux-prefix.sh

# changelog.gz is customary in /usr/share/doc/<package>/
install -d "$STAGE/root/usr/share/doc/ibus-ttime"
# The packaged changelog starts with an entry for this version (packaging/debian/
# changelog keeps only hand-written history; CHANGELOG.md has the details).
MAINT=$(sed -n 's/^Maintainer: //p' packaging/debian/control | head -n1)
{
  if ! head -n1 packaging/debian/changelog | grep -qF "($DEBVER)"; then
    printf 'ibus-ttime (%s) unstable; urgency=medium\n\n' "$DEBVER"
    printf '  * Upstream release %s; see CHANGELOG.md.\n\n' "$VERSION"
    printf ' -- %s  %s\n\n' "$MAINT" "$(LC_ALL=C date -u -R)"
  fi
  cat packaging/debian/changelog
} >"$STAGE/root/usr/share/doc/ibus-ttime/changelog.Debian"
gzip -9fn "$STAGE/root/usr/share/doc/ibus-ttime/changelog.Debian"

mkdir -p "$STAGE/DEBIAN"
./scripts/deb-finish-root.sh "$STAGE/root" "$STAGE/DEBIAN"
SIZE=$(du -sk "$STAGE/root" | cut -f1)
sed -e "s|@VERSION@|$UPSTREAM|g" -e "s|@ARCH@|$ARCH|g" -e "s|@LIBC_MIN@|$LIBC_MIN|g" \
  packaging/debian/control.binary.in >"$STAGE/DEBIAN/control"
tmp=$(mktemp)
awk -v s="$SIZE" '
  /^Description:/ && !done { print "Installed-Size: " s; done=1 }
  { print }
' "$STAGE/DEBIAN/control" >"$tmp"
mv "$tmp" "$STAGE/DEBIAN/control"

# Strip dh tokens from maintainer scripts for a hand-built .deb.
sed '/#DEBHELPER#/d' packaging/debian/postinst >"$STAGE/DEBIAN/postinst"
sed '/#DEBHELPER#/d' packaging/debian/postrm >"$STAGE/DEBIAN/postrm"
chmod 755 "$STAGE/DEBIAN/postinst" "$STAGE/DEBIAN/postrm"

mkdir -p build/linux
DEB="build/linux/ibus-ttime_${DEBVER}_${ARCH}.deb"

if command -v dpkg-deb >/dev/null 2>&1; then
  mkdir -p "$STAGE/root/DEBIAN"
  cp -a "$STAGE/DEBIAN/." "$STAGE/root/DEBIAN/"
  dpkg-deb --root-owner-group --build "$STAGE/root" "$DEB"
else
  echo "2.0" >"$STAGE/debian-binary"
  tar -C "$STAGE/DEBIAN" --owner=0 --group=0 -czf "$STAGE/control.tar.gz" .
  tar -C "$STAGE/root" --owner=0 --group=0 -czf "$STAGE/data.tar.gz" .
  rm -f "$DEB"
  ar r "$DEB" "$STAGE/debian-binary" "$STAGE/control.tar.gz" "$STAGE/data.tar.gz" >/dev/null
fi

echo "built $DEB"
