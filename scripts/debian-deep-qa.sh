#!/bin/sh
# The slower half of the Debian QA (issue #55), run after scripts/debian-source-qa.sh
# on the packages it built:
#   - piuparts: install, purge and leftover files in a fresh chroot;
#   - the upgrade from the hand-built .deb files (scripts/debian-upgrade-test.sh);
#   - reprotest: two builds in varied environments give identical packages.
#
#   scripts/debian-deep-qa.sh <stable|unstable> <old.deb>...
#
# Needs a throwaway Debian container as root, started with --privileged (piuparts
# mounts /proc in its chroot), with piuparts, debootstrap, reprotest, disorderfs,
# faketime, locales-all, sudo and diffoscope-minimal installed, and the
# build-dependencies that debian-source-qa.sh leaves behind.
set -u
cd "$(dirname "$0")/.." || exit 2

SUITE=${1:?usage: $0 <stable|unstable> <old.deb>...}
shift
[ $# -gt 0 ] || { echo "usage: $0 <stable|unstable> <old.deb>..." >&2; exit 2; }

WORK=$(pwd)/${QA_OUT:-build/qa-src}/full/work
OUT=$(pwd)/${QA_OUT:-build/qa-src}/deep
[ -d "$WORK/repo" ] || { echo "run scripts/debian-source-qa.sh full first" >&2; exit 2; }
mkdir -p "$OUT"
# debian-source-qa.sh leaves its repository configured.
rm -f /etc/apt/sources.list.d/ttime-local.list
status=0
fail() { echo "FAIL: $*"; status=1; }

# piuparts gets a codename: it has read "stable" as the release before the one the
# packages were built on.
case "$SUITE" in
  stable) DIST=$(sed -n 's/^VERSION_CODENAME=//p' /etc/os-release) ;;
  unstable) DIST=sid ;;
  *) DIST=$SUITE ;;
esac

echo "== piuparts ($DIST)"
if ! (cd "$WORK" && piuparts -d "$DIST" --extra-repo "deb [trusted=yes] file:$WORK/repo ./" \
  --bindmount="$WORK/repo" ./*.changes) >"$OUT/piuparts.log" 2>&1; then
  grep -A8 'ERROR' "$OUT/piuparts.log" | head -30
  fail "piuparts"
fi

echo "== upgrade from the hand-built .deb files"
scripts/debian-upgrade-test.sh "$WORK/repo" "$@" >"$OUT/upgrade.log" 2>&1
rc=$?
grep -E '^(==|upgraded|FAIL)|trying to overwrite' "$OUT/upgrade.log"
[ "$rc" -eq 0 ] || fail "upgrade test"

# Not varied: domain_host and user_group need a host set up for them.
echo "== reprotest"
if ! (cd "$WORK" && reprotest --variations=+all,-domain_host,-user_group ./*.dsc -- null) \
  >"$OUT/reprotest.log" 2>&1; then
  tail -40 "$OUT/reprotest.log"
  fail "reprotest"
fi

echo "== deep QA: $([ "$status" -eq 0 ] && echo passed || echo FAILED)"
exit "$status"
