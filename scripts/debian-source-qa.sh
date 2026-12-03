#!/bin/sh
# Debian QA on the policy-shaped source package (top-level debian/, issues #50, #55).
#
#   scripts/debian-source-qa.sh [full|free]
#
# Builds an orig tarball from the tracked files, the source package (dpkg-source), the
# binary packages (dpkg-buildpackage, offline, from Debian's crates), then:
#   - lintian on the source package and on the binaries; a tag not listed in
#     packaging/debian/lintian-known-ttime.txt (or the file for the variant,
#     lintian-known-ttime-<variant>.txt) is "new" and fails the script;
#   - the set of binary packages is the expected one for the variant;
#   - install / purge round trips: ibus-ttime alone, fcitx5-ttime alone, everything
#     (the two frontends must install together);
#   - autopkgtest (debian/tests: the headless IBus and Fcitx5 smoke tests against the
#     installed packages), when autopkgtest is installed.
#
# Variants:
#   full  the upstream channel: the tarball as released, all six packages.
#   free  what a Debian upload would be: the tarball repacked without the Sanskrit list
#         (Files-Excluded in debian/copyright, version +ds), built with the profile
#         pkg.ttime.freeonly: five packages, no Sanskrit list in any of them.
#
# Meant for a clean Debian container as root (.github/workflows/debian-source-qa.yml),
# with devscripts, equivs, build-essential, fakeroot, lintian, git, and optionally
# autopkgtest, installed. Reports go to $QA_OUT/<variant> (default build/qa-src).
set -u
cd "$(dirname "$0")/.." || exit 2

VARIANT=${1:-full}
case "$VARIANT" in
  full | free) ;;
  *) echo "usage: $0 [full|free]" >&2; exit 2 ;;
esac

OUT=${QA_OUT:-build/qa-src}/$VARIANT
rm -rf "$OUT"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
WORK=$OUT/work
mkdir -p "$WORK"
KNOWN=packaging/debian/lintian-known-ttime.txt
KNOWN_VARIANT=packaging/debian/lintian-known-ttime-$VARIANT.txt
status=0
fail() { echo "FAIL: $*"; status=1; }

# A container checkout is owned by another user.
git config --global --add safe.directory "$(pwd)" 2>/dev/null || true

# ---- a clean start --------------------------------------------------------------
# autopkgtest's null runner leaves the packages installed, and a second run in the same
# container must not inherit them.
purge_ttime() {
  left=""
  for p in ibus-ttime fcitx5-ttime ttime-tools ttime-common ttime-themes-art ttime-data-sanskrit; do
    dpkg -s "$p" 2>/dev/null | grep -q '^Status: install ok installed' && left="$left $p"
  done
  # shellcheck disable=SC2086
  [ -z "$left" ] || apt-get remove --purge -y $left >/dev/null 2>&1
}
purge_ttime

# ---- versions -------------------------------------------------------------------
FULLVER=$(dpkg-parsechangelog -l debian/changelog -SVersion)   # X.Y.Z~rc.N-1
UPSTREAM=${FULLVER%-*}                                         # X.Y.Z~rc.N
if [ "$VARIANT" = free ]; then
  ORIGVER="${UPSTREAM}+ds"
  EXPECTED="ibus-ttime fcitx5-ttime ttime-tools ttime-common ttime-themes-art"
  PROFILE="-Ppkg.ttime.freeonly"
else
  ORIGVER=$UPSTREAM
  EXPECTED="ibus-ttime fcitx5-ttime ttime-tools ttime-common ttime-themes-art ttime-data-sanskrit"
  PROFILE=""
fi
echo "== $VARIANT: $UPSTREAM -> source $ORIGVER-1"

# ---- orig tarball and source package --------------------------------------------
# The release script spells a pre-release with -rc.N; Debian spells it ~rc.N.
if ! scripts/make-source-tarball.sh "$(printf '%s' "$UPSTREAM" | tr '~' '-')" >"$OUT/tarball.log" 2>&1; then
  cat "$OUT/tarball.log"
  exit 2
fi
TARBALL=build/dist/ttime-$(printf '%s' "$UPSTREAM" | tr '~' '-').tar.gz
mkdir -p "$WORK/unpack"
tar -xzf "$TARBALL" -C "$WORK/unpack"
mv "$WORK/unpack"/ttime-* "$WORK/ttime-$ORIGVER"
if [ "$VARIANT" = free ]; then
  rm -f "$WORK/ttime-$ORIGVER/data/sanskrit/iast-lexicon.tsv"   # Files-Excluded
fi
tar -C "$WORK" -czf "$WORK/ttime_$ORIGVER.orig.tar.gz" "ttime-$ORIGVER"
# debian/ always comes from the tree being tested, not from the tarball.
rm -rf "$WORK/ttime-$ORIGVER/debian"
cp -R debian "$WORK/ttime-$ORIGVER/debian"
if [ "$VARIANT" = free ]; then
  sed -i "1s/^ttime ([^)]*)/ttime ($ORIGVER-1)/" "$WORK/ttime-$ORIGVER/debian/changelog"
fi
SRC=$WORK/ttime-$ORIGVER

echo "== dpkg-source"
if ! (cd "$SRC" && dpkg-source -b .) >"$OUT/dpkg-source.log" 2>&1; then
  tail -20 "$OUT/dpkg-source.log"
  fail "dpkg-source"
  exit 1
fi
DSC=$(ls "$WORK"/ttime_*.dsc)

# ---- lintian helper -------------------------------------------------------------
cat "$KNOWN" "$KNOWN_VARIANT" 2>/dev/null | grep -v '^[[:space:]]*#' | sed '/^[[:space:]]*$/d' | sort -u >"$OUT/known.txt"
lint() { # <label> <file>
  echo "== lintian $1"
  lintian --info --display-info --pedantic --tag-display-limit 0 "$2" >"$OUT/lintian-$1.txt" 2>&1
  sed -n 's/^\([EWXPI]\): [^:]*: \([A-Za-z0-9.+-]*\).*/\1 \2/p' "$OUT/lintian-$1.txt" | sort -u >"$OUT/tags-$1.txt"
  grep -vxFf "$OUT/known.txt" "$OUT/tags-$1.txt" >"$OUT/new-$1.txt" || true
  total=$(wc -l <"$OUT/tags-$1.txt" | tr -d ' ')
  fresh=$(wc -l <"$OUT/new-$1.txt" | tr -d ' ')
  echo "$1: $total distinct tags, $fresh not in $KNOWN or $KNOWN_VARIANT"
  if [ "$fresh" -gt 0 ]; then
    cat "$OUT/new-$1.txt"
    status=1
  fi
}
lint source "$DSC"

# ---- build ----------------------------------------------------------------------
echo "== build-dependencies"
if ! (cd "$SRC" && mk-build-deps -i -r -t 'apt-get -y --no-install-recommends' debian/control) \
  >"$OUT/build-deps.log" 2>&1; then
  tail -20 "$OUT/build-deps.log"
  fail "build-dependencies could not be installed"
  exit 1
fi

echo "== dpkg-buildpackage $PROFILE"
# shellcheck disable=SC2086
if ! (cd "$SRC" && dpkg-buildpackage -us -uc -b $PROFILE) >"$OUT/build.log" 2>&1; then
  tail -30 "$OUT/build.log"
  fail "dpkg-buildpackage"
  exit 1
fi
tail -3 "$OUT/build.log"

# ---- the package set ------------------------------------------------------------
echo "== package set"
built=""
for deb in "$WORK"/*.deb; do
  name=$(dpkg-deb -f "$deb" Package)
  case "$name" in *-dbgsym | *-build-deps) continue ;; esac
  built="$built $name"
done
# shellcheck disable=SC2086  # the package lists are space-separated on purpose
built=$(printf '%s\n' $built | sort | tr '\n' ' ')
# shellcheck disable=SC2086
want=$(printf '%s\n' $EXPECTED | sort | tr '\n' ' ')
echo "built:    $built"
echo "expected: $want"
[ "$built" = "$want" ] || fail "the built packages are not the expected set"

if [ "$VARIANT" = free ]; then
  # The free build must carry no Sanskrit list, whatever the tarball held.
  for deb in "$WORK"/*.deb; do
    if dpkg-deb -c "$deb" | grep -q 'iast-lexicon'; then
      fail "$(dpkg-deb -f "$deb" Package) contains the Sanskrit list"
    fi
  done
fi

lint binaries "$(ls "$WORK"/ttime_*.changes)"

# ---- install / purge ------------------------------------------------------------
# The built packages go into a local apt repository, so that apt resolves exactly what
# their Depends say (a missing Depends on a sibling package would show here).
REPO=$WORK/repo
mkdir -p "$REPO"
for deb in "$WORK"/*.deb; do
  case "$(dpkg-deb -f "$deb" Package)" in *-build-deps) continue ;; esac
  cp "$deb" "$REPO/"
done
(cd "$REPO" && dpkg-scanpackages . /dev/null >Packages 2>"$OUT/scanpackages.log")
echo "deb [trusted=yes] file:$REPO ./" >/etc/apt/sources.list.d/ttime-local.list
apt-get update >"$OUT/apt-update.log" 2>&1 || fail "apt-get update"

ALL_NAMES=$built
installed_ttime() {
  for p in $ALL_NAMES; do
    dpkg -s "$p" 2>/dev/null | grep -q '^Status: install ok installed' && printf '%s ' "$p"
  done
}
roundtrip() { # <label> <package>...
  label=$1
  shift
  echo "== install / purge: $label ($*)"
  # shellcheck disable=SC2068
  if ! apt-get install -y $@ >"$OUT/install-$label.log" 2>&1; then
    tail -15 "$OUT/install-$label.log"
    fail "$label: install failed"
    return
  fi
  now=$(installed_ttime)
  echo "installed: $now"
  case "$label:$now" in
    ibus-alone:*fcitx5-ttime*) fail "installing ibus-ttime pulled in fcitx5-ttime" ;;
    fcitx5-alone:*ibus-ttime*) fail "installing fcitx5-ttime pulled in ibus-ttime" ;;
  esac
  : >"$OUT/files-$label.txt"
  for p in $now; do
    dpkg -L "$p" >>"$OUT/files-$label.txt"
  done
  while IFS= read -r f; do
    [ -e "$f" ] || fail "$label: listed but missing: $f"
  done <"$OUT/files-$label.txt"
  # Purge every T-Time package, the shared ones too, so the next set starts clean.
  # shellcheck disable=SC2086
  if ! apt-get remove --purge -y $now >"$OUT/purge-$label.log" 2>&1; then
    tail -15 "$OUT/purge-$label.log"
    fail "$label: purge failed"
    return
  fi
  while IFS= read -r f; do
    if [ -f "$f" ] || [ -L "$f" ]; then
      fail "$label: left behind after purge: $f"
    fi
  done <"$OUT/files-$label.txt"
}
# Each frontend alone must pull what it needs, and not the other frontend.
roundtrip ibus-alone ibus-ttime
roundtrip fcitx5-alone fcitx5-ttime
# No Conflicts: both frontends together, and everything else the source builds.
# shellcheck disable=SC2086
roundtrip everything $ALL_NAMES

# ---- autopkgtest ----------------------------------------------------------------
if command -v autopkgtest >/dev/null 2>&1; then
  echo "== autopkgtest"
  # Not the .deb files on the command line: autopkgtest 6 refuses local binaries on a
  # testbed that cannot revert, as the null runner cannot. The local apt repository
  # set up above is still there, so the tests' Depends install our packages from it.
  # 0 = passed, 2 = some tests skipped; anything else is a failure (8 = no tests).
  autopkgtest --no-built-binaries "$SRC" -- null >"$OUT/autopkgtest.log" 2>&1
  rc=$?
  tail -12 "$OUT/autopkgtest.log"
  case "$rc" in
    0 | 2) echo "autopkgtest: ok (exit $rc)" ;;
    *) fail "autopkgtest exited $rc" ;;
  esac
else
  echo "== autopkgtest: not installed, skipped"
fi

purge_ttime
echo "== $VARIANT: $([ "$status" -eq 0 ] && echo passed || echo FAILED)"
exit "$status"
