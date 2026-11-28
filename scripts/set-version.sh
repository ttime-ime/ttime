#!/bin/sh
# Sets T-Time's version, the [workspace.package] version in Cargo.toml.
#   scripts/set-version.sh 1.2.0-rc.3     (a leading "v", as in a tag, is dropped)
# The release workflow runs it with the tag before building, so every artifact
# carries the tag's version. Run it by hand to move to the next version, and
# commit Cargo.toml and Cargo.lock.
set -eu
cd "$(dirname "$0")/.."
[ "$#" -eq 1 ] || { echo "usage: $0 <x.y.z | x.y.z-rc.N>" >&2; exit 1; }
v=${1#v}
if ! printf '%s' "$v" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+(-rc\.[0-9]+)?$'; then
  echo "set-version.sh: '$v' is not x.y.z or x.y.z-rc.N" >&2
  exit 1
fi
tmp=$(mktemp)
awk -v v="$v" '
  /^\[/ { inpkg = ($0 == "[workspace.package]") }
  inpkg && /^version *=/ && !done { print "version = \"" v "\""; done = 1; next }
  { print }
  END { if (!done) exit 1 }
' Cargo.toml >"$tmp" || { rm -f "$tmp"; echo "no [workspace.package] version in Cargo.toml" >&2; exit 1; }
mv "$tmp" Cargo.toml
# Cargo.lock records our own crates' versions too. Edit those entries directly, which
# needs no cargo and no network (a fresh CI runner has neither a registry cache nor,
# on Windows ARM64, Rust yet).
tmp=$(mktemp)
awk -v v="$v" '
  /^name = "ttime-(core|cli|wasm|ffi)"$/ { ours = 1; print; next }
  ours && /^version = / { print "version = \"" v "\""; ours = 0; next }
  /^\[\[package\]\]/ { ours = 0 }
  { print }
' Cargo.lock >"$tmp"
mv "$tmp" Cargo.lock
[ "$(scripts/version.sh)" = "$v" ]
echo "version $v"
