#!/bin/sh
# Debian QA on the built .deb files (build/linux/*.deb): lintian, then an
# install / remove / purge round trip with the maintainer scripts. Meant for a
# clean Debian container (.github/workflows/debian-qa.yml); needs root, apt and
# lintian. Reports go to $QA_OUT (default build/qa).
#
# lintian: every tag is written to the report. A tag not listed in
# packaging/debian/lintian-known.txt is "new" and makes the script exit 1; the
# known list is how known failures are recorded (issue #55).
#
# Not covered yet: source-package lintian, autopkgtest, piuparts and reprotest need
# the policy-shaped top-level debian/ (issue #50).
set -u
cd "$(dirname "$0")/.." || exit 2
OUT=${QA_OUT:-build/qa}
KNOWN=packaging/debian/lintian-known.txt
mkdir -p "$OUT"
status=0

set -- build/linux/*.deb
if [ ! -e "$1" ]; then
  echo "debian-qa: no .deb found in build/linux" >&2
  exit 2
fi

# Known tags, one "<severity> <tag>" per line; comments and blank lines ignored.
grep -v '^[[:space:]]*#' "$KNOWN" 2>/dev/null | sed '/^[[:space:]]*$/d' | sort -u >"$OUT/known.txt"

for deb in "$@"; do
  name=$(dpkg-deb -f "$deb" Package)
  echo "== lintian $name"
  lintian --info --display-info --pedantic --tag-display-limit 0 "$deb" \
    >"$OUT/lintian-$name.txt" 2>&1
  sed -n 's/^\([EWXPI]\): [^:]*: \([A-Za-z0-9.+-]*\).*/\1 \2/p' "$OUT/lintian-$name.txt" |
    sort -u >"$OUT/tags-$name.txt"
  grep -vxFf "$OUT/known.txt" "$OUT/tags-$name.txt" >"$OUT/new-$name.txt" || true
  total=$(wc -l <"$OUT/tags-$name.txt" | tr -d ' ')
  fresh=$(wc -l <"$OUT/new-$name.txt" | tr -d ' ')
  echo "$name: $total distinct tags, $fresh not in $KNOWN"
  if [ "$fresh" -gt 0 ]; then
    cat "$OUT/new-$name.txt"
    status=1
  fi
done

for deb in "$@"; do
  name=$(dpkg-deb -f "$deb" Package)
  echo "== install / purge $name"
  if ! apt-get install -y "./$deb" >"$OUT/install-$name.log" 2>&1; then
    echo "$name: install failed (see $OUT/install-$name.log)"
    status=1
    continue
  fi
  dpkg -L "$name" >"$OUT/files-$name.txt"
  if ! dpkg -s "$name" | grep -q '^Status: install ok installed'; then
    echo "$name: not in the installed state"
    status=1
  fi
  missing=0
  while IFS= read -r f; do
    [ -e "$f" ] || { echo "$name: listed but missing: $f"; missing=1; }
  done <"$OUT/files-$name.txt"
  [ "$missing" -eq 0 ] || status=1
  if ! apt-get remove --purge -y "$name" >"$OUT/purge-$name.log" 2>&1; then
    echo "$name: purge failed (see $OUT/purge-$name.log)"
    status=1
    continue
  fi
  left=0
  while IFS= read -r f; do
    if [ -f "$f" ] || [ -L "$f" ]; then
      echo "$name: left behind after purge: $f"
      left=1
    fi
  done <"$OUT/files-$name.txt"
  [ "$left" -eq 0 ] || status=1
done

exit "$status"
