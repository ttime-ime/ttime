#!/bin/sh
# Prints T-Time's version: [workspace.package] version in Cargo.toml, the one place
# it is kept. Release builds set it from the tag first (scripts/set-version.sh).
# It is either x.y.z or x.y.z-rc.N. Package scripts spell a release candidate
# their own way, so that it sorts before the release it leads to:
#   Debian   1.2.0-rc.3 -> 1.2.0~rc.3
#   Arch     1.2.0-rc.3 -> 1.2.0rc.3   (pkgver may not contain "-")
#   Windows  1.2.0-rc.3 -> 1.2.0.3, 1.2.0 -> 1.2.0.1000 (scripts/version.ps1)
set -eu
cd "$(dirname "$0")/.."
v=$(sed -n '/^\[workspace\.package\]/,/^\[/s/^version *= *"\([^"]*\)".*/\1/p' Cargo.toml)
if ! printf '%s' "$v" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+(-rc\.[0-9]+)?$'; then
  echo "version.sh: [workspace.package] version in Cargo.toml is '$v'; expected x.y.z or x.y.z-rc.N" >&2
  exit 1
fi
printf '%s' "$v"
