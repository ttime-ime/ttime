#!/bin/sh
# Upgrade test (issue #55): a system with the hand-built .deb of an earlier release
# (packaging/debian/, one package per frontend, everything inside it) moves to the
# packages of the top-level debian/, which split the shared files into other packages.
# Without Replaces/Breaks in debian/control, dpkg refuses to overwrite those files.
#
#   scripts/debian-upgrade-test.sh <apt-repo-with-new-debs> <old.deb>...
#
# Each old .deb is installed alone and then upgraded to the new package of the same
# name. CI uses the released files. They are relabelled with the last hand-built
# release's version first, so that .deb files built from the current tree can also
# stand in for it. Run as root in a throwaway
# container: it installs and purges packages.
set -eu

# The last release published as hand-built .deb files only.
LAST_HANDBUILT='0.1.0~rc.12-1'

REPO=$(cd "$1" && pwd)
shift
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"; rm -f /etc/apt/sources.list.d/ttime-upgrade.list' EXIT
chmod 755 "$TMP"

ours() {
  dpkg-query -W -f='${Package} ${db:Status-Status}\n' '*ttime*' 2>/dev/null |
    awk '$2 != "not-installed" { print $1 }'
}
purge_all() {
  # shellcheck disable=SC2046
  [ -z "$(ours)" ] || apt-get remove --purge -y $(ours) >/dev/null
}

status=0
for old in "$@"; do
  name=$(dpkg-deb -f "$old" Package)
  echo "== upgrade: hand-built $name $LAST_HANDBUILT -> source package ttime"
  purge_all
  rm -rf "$TMP/root"
  dpkg-deb -R "$old" "$TMP/root"
  sed -i "s/^Version: .*/Version: $LAST_HANDBUILT/" "$TMP/root/DEBIAN/control"
  dpkg-deb --root-owner-group -b "$TMP/root" "$TMP/old-$name.deb" >/dev/null

  rm -f /etc/apt/sources.list.d/ttime-upgrade.list
  apt-get update >/dev/null
  apt-get install -y "$TMP/old-$name.deb" >"$TMP/install.log" 2>&1 || {
    tail -15 "$TMP/install.log"
    echo "FAIL: $name: could not install the old package"
    status=1
    continue
  }

  echo "deb [trusted=yes] file:$REPO ./" >/etc/apt/sources.list.d/ttime-upgrade.list
  apt-get update >/dev/null
  if ! apt-get install -y "$name" >"$TMP/upgrade.log" 2>&1; then
    tail -20 "$TMP/upgrade.log"
    echo "FAIL: $name: upgrade failed"
    status=1
    # Leave dpkg usable for the next case.
    dpkg --purge --force-all "$name" ttime-common ttime-tools ttime-themes-art ttime-data-sanskrit >/dev/null 2>&1 || true
    continue
  fi
  now=$(dpkg-query -W -f='${Version}' "$name")
  [ "$now" != "$LAST_HANDBUILT" ] || {
    echo "FAIL: $name: still at the old version"
    status=1
  }
  [ -z "$(dpkg --audit)" ] || {
    dpkg --audit
    echo "FAIL: $name: dpkg --audit reports problems"
    status=1
  }
  for p in $(ours); do
    dpkg --verify "$p" || {
      echo "FAIL: $name: files of $p are missing or changed"
      status=1
    }
  done
  echo "upgraded: $name $now"
done
purge_all
exit $status
