#!/bin/sh
# Checks that the Linux cdylib exports exactly the ttime_* functions declared
# in crates/ttime-ffi/include/ttime.h (no Rust/stdlib leakage, no missing
# symbols). Run on Linux after building ttime-ffi; CI's ffi-linux job runs it.
set -eu
cd "$(dirname "$0")/.."

case "$(uname -s)" in
  Linux) ;;
  *)
    echo "check-ffi-symbols.sh: skip (Linux only; this host is $(uname -s))"
    exit 0
    ;;
esac

if ! command -v nm >/dev/null 2>&1; then
  echo "check-ffi-symbols.sh: nm not found" >&2
  exit 1
fi

export PATH="${HOME}/.cargo/bin:${PATH}"
TARGET_DIR=${CARGO_TARGET_DIR:-target}
SO="$TARGET_DIR/release/libttime_ffi.so"
HDR=crates/ttime-ffi/include/ttime.h

cargo build --release -p ttime-ffi
if [ ! -f "$SO" ]; then
  echo "check-ffi-symbols.sh: missing $SO (cdylib not built?)" >&2
  exit 1
fi

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# Function names from the public header (collapse line wraps so multi-line
# declarations still match).
tr '\n' ' ' <"$HDR" |
  grep -oE '\bttime_[a-z0-9_]+\s*\(' |
  sed 's/[[:space:]]*(//' |
  sort -u >"$TMP/expected"

# Dynamically exported defined symbols from the shared library.
nm -D --defined-only "$SO" |
  awk '$2 ~ /^[TDB]$/ { print $3 }' |
  sort -u >"$TMP/exported"

# Everything we export must be a ttime_* ABI symbol (version script should
# already enforce this; fail loudly if it does not).
if grep -vE '^ttime_[a-z0-9_]+$' "$TMP/exported" >"$TMP/leaked"; then
  if [ -s "$TMP/leaked" ]; then
    echo "check-ffi-symbols.sh: non-ttime symbols exported from $SO:" >&2
    cat "$TMP/leaked" >&2
    exit 1
  fi
fi

fail=0
if ! cmp -s "$TMP/expected" "$TMP/exported"; then
  echo "check-ffi-symbols.sh: exported symbols do not match $HDR" >&2
  echo "--- only in header ---" >&2
  comm -23 "$TMP/expected" "$TMP/exported" >&2 || true
  echo "--- only in .so ---" >&2
  comm -13 "$TMP/expected" "$TMP/exported" >&2 || true
  fail=1
fi

if [ "$fail" -ne 0 ]; then
  exit 1
fi

count=$(wc -l <"$TMP/expected" | tr -d ' ')
echo "check-ffi-symbols.sh: ok ($count ttime_* symbols in $SO)"
