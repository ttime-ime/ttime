#!/bin/sh
# Last touches on a staged .deb root, shared by package-linux-deb.sh and
# package-linux-fcitx5-deb.sh (issue #55, the lintian tags it names):
#   - shared objects are not executable (shared-library-is-executable);
#   - ELF files are stripped, with .comment and .note removed as dh_strip does
#     (unstripped-binary-or-object, binary-has-unneeded-section), if `strip` exists;
#   - DEBIAN/md5sums lists every file (no-md5sums-control-file).
# Run it after everything is staged and before Installed-Size is measured.
# Usage: deb-finish-root.sh <root> <control-dir>
set -eu
ROOT=$1
CONTROL=$2

find "$ROOT" -type f -name '*.so' -exec chmod 644 {} +

if command -v strip >/dev/null 2>&1; then
  find "$ROOT" -type f | while IFS= read -r f; do
    # An ELF file starts with 0x7f 'E' 'L' 'F'.
    if [ "$(head -c4 "$f" | od -An -c | tr -d ' ')" = '177ELF' ]; then
      strip --strip-unneeded --remove-section=.comment --remove-section=.note "$f"
    fi
  done
else
  echo "deb-finish-root.sh: strip not found; binaries stay unstripped" >&2
fi

mkdir -p "$CONTROL"
(cd "$ROOT" && find . -type f ! -path './DEBIAN/*' | sed 's|^\./||' | LC_ALL=C sort |
  while IFS= read -r f; do md5sum "$f"; done) >"$CONTROL/md5sums"
