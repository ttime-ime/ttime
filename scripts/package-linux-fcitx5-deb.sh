#!/bin/sh
# Builds a .deb (fcitx5-ttime_*.deb) from the current tree.
# Prefers dpkg-deb when present; otherwise builds with ar+tar (works on Arch).
# Output: build/linux/fcitx5-ttime_<ver>-1_<arch>.deb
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

# CI builds first, then packages: reuse that output unless it is missing, stale
# (a source is newer than the addon) or FORCE_REBUILD=1.
stale=0
if [ -f build/linux/fcitx5/ttime.so ]; then
  newer=$(find linux crates scripts/build-linux-fcitx5.sh \
    \( -name '*.c' -o -name '*.h' -o -name '*.cpp' -o -name '*.rs' -o -name '*.txt' \
       -o -name '*.in' -o -name 'build-linux-fcitx5.sh' \) \
    -newer build/linux/fcitx5/ttime.so -print 2>/dev/null | head -n 1)
  [ -n "$newer" ] && stale=1
fi
if [ "${FORCE_REBUILD:-0}" = 1 ] || [ "$stale" = 1 ] ||
   [ ! -f build/linux/fcitx5/ttime.so ] ||
   [ ! -x build/linux/fcitx5/ttime-ui ] ||
   [ ! -x build/linux/ttime-settings ]; then
  ./scripts/build-linux-fcitx5.sh
fi

# Newest glibc symbol needed by either binary (helper or addon).
LIBC_MIN=$(
  { grep -haoE 'GLIBC_[0-9]+\.[0-9]+' build/linux/fcitx5/ttime-ui build/linux/fcitx5/ttime.so \
      build/linux/ttime-settings 2>/dev/null || true; } |
    sed 's/^GLIBC_//' | sort -u -t. -k1,1n -k2,2n | tail -n1
)
case "$LIBC_MIN" in
  [0-9]*.[0-9]*) ;;
  *) echo "could not find the glibc version the Fcitx5 binaries need" >&2; exit 1 ;;
esac
echo "needs glibc >= $LIBC_MIN"

# Lower bound from the headers we linked against (major.minor).
FCITX5_MIN=$(pkg-config --modversion Fcitx5Core 2>/dev/null | awk -F. '{print $1"."$2}')
case "$FCITX5_MIN" in
  [0-9]*.[0-9]*) ;;
  *) FCITX5_MIN=5.0 ;;
esac
echo "needs fcitx5 >= $FCITX5_MIN"

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

DESTDIR="$STAGE/root" PREFIX=/usr ./scripts/install-linux-fcitx5-prefix.sh

install -d "$STAGE/root/usr/share/doc/fcitx5-ttime"
MAINT=$(sed -n 's/^Maintainer: //p' packaging/debian/control | head -n1)
{
  printf 'fcitx5-ttime (%s) unstable; urgency=medium\n\n' "$DEBVER"
  printf '  * Upstream release %s; see CHANGELOG.md.\n\n' "$VERSION"
  printf ' -- %s  %s\n\n' "$MAINT" "$(LC_ALL=C date -u -R)"
} >"$STAGE/root/usr/share/doc/fcitx5-ttime/changelog.Debian"
gzip -9fn "$STAGE/root/usr/share/doc/fcitx5-ttime/changelog.Debian"

mkdir -p "$STAGE/DEBIAN"
SIZE=$(du -sk "$STAGE/root" | cut -f1)
sed -e "s|@VERSION@|$UPSTREAM|g" -e "s|@ARCH@|$ARCH|g" \
  -e "s|@LIBC_MIN@|$LIBC_MIN|g" -e "s|@FCITX5_MIN@|$FCITX5_MIN|g" \
  packaging/debian/control.fcitx5-ttime.in >"$STAGE/DEBIAN/control"
tmp=$(mktemp)
awk -v s="$SIZE" '
  /^Description:/ && !done { print "Installed-Size: " s; done=1 }
  { print }
' "$STAGE/DEBIAN/control" >"$tmp"
mv "$tmp" "$STAGE/DEBIAN/control"

sed '/#DEBHELPER#/d' packaging/debian/fcitx5-ttime.postinst >"$STAGE/DEBIAN/postinst"
sed '/#DEBHELPER#/d' packaging/debian/fcitx5-ttime.postrm >"$STAGE/DEBIAN/postrm"
chmod 755 "$STAGE/DEBIAN/postinst" "$STAGE/DEBIAN/postrm"

mkdir -p build/linux
DEB="build/linux/fcitx5-ttime_${DEBVER}_${ARCH}.deb"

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
