#!/bin/sh
# Prints the Linux package / component version: $TTIME_VERSION when set (the
# release workflow passes the tag without its "v", e.g. 0.1.0-rc.8), otherwise
# packaging/VERSION. This is the upstream form; package scripts convert it:
#   Debian  0.1.0-rc.8 -> 0.1.0~rc.8  (~ sorts before 0.1.0, so rc -> final upgrades)
#   Arch    0.1.0-rc.8 -> 0.1.0rc.8   (pkgver may not contain "-")
set -eu
cd "$(dirname "$0")/.."
if [ -n "${TTIME_VERSION:-}" ]; then
  printf '%s' "$TTIME_VERSION"
else
  tr -d '[:space:]' < packaging/VERSION
fi
