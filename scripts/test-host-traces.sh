#!/bin/sh
# Builds linux/tests/host_trace_test.c against the real composer_host and
# ttime-ffi, runs every linux/tests/traces/*.trace, then checks that each file in
# linux/tests/negative/ FAILS (a deliberately wrong expectation must be caught).
# Also builds and runs linux/tests/prefs_roundtrip.c (the Linux settings file: an
# old file still loads, a save keeps unknown keys and adds the version key).
# Needs glib-2.0 and gio-2.0 (pkg-config). No display, no IBus, no Fcitx5.
set -eu
cd "$(dirname "$0")/.."
export PATH="${HOME}/.cargo/bin:${PATH}"
TARGET_DIR=${CARGO_TARGET_DIR:-target}

mkdir -p build
cargo build --release -p ttime-ffi
NATIVE=$(cargo rustc --color never -p ttime-ffi --release -- --print=native-static-libs 2>&1 \
  | sed -n 's/^note: native-static-libs: //p' | tail -n 1)
LIB="$TARGET_DIR/release/libttime_ffi.a"
OUT=build/host-trace-test

# shellcheck disable=SC2046,SC2086
cc -std=gnu11 -Wall -Wextra -O1 -o "$OUT" \
  linux/tests/host_trace_test.c linux/common/composer_host.c linux/common/prefs.c \
  linux/common/lexicon_host.c \
  -I linux/common -I crates/ttime-ffi/include $(pkg-config --cflags --libs glib-2.0 gio-2.0) \
  "$LIB" $NATIVE -ldl

"$OUT" linux/tests/traces/*.trace

PREFS=build/prefs-roundtrip
# shellcheck disable=SC2046,SC2086
cc -std=gnu11 -Wall -Wextra -O1 -o "$PREFS" \
  linux/tests/prefs_roundtrip.c linux/common/prefs.c \
  -I linux/common -I crates/ttime-ffi/include $(pkg-config --cflags --libs glib-2.0 gio-2.0) \
  "$LIB" $NATIVE -ldl
"$PREFS"

# The shared --convert CLI (ttime-settings and ttime-ui): directions, errors, UTF-8.
CONV=build/convert-cli-test
# shellcheck disable=SC2046,SC2086
cc -std=gnu11 -Wall -Wextra -O1 -o "$CONV" \
  linux/tests/convert_cli_main.c linux/common/convert_cli.c linux/common/prefs.c \
  -I linux/common -I crates/ttime-ffi/include $(pkg-config --cflags --libs glib-2.0 gio-2.0) \
  "$LIB" $NATIVE -ldl
TIB=$(printf 'bkra' | "$CONV" --convert)
[ -n "$TIB" ] && [ "$TIB" != "bkra" ] || { echo "convert cli: auto Wylie->Tibetan failed" >&2; exit 1; }
BACK=$(printf '%s' "$TIB" | "$CONV" --convert)
[ "$BACK" = "bkra" ] || { echo "convert cli: auto Tibetan->Wylie gave '$BACK'" >&2; exit 1; }
[ "$(printf 'bkra' | "$CONV" --convert --to-tibetan)" = "$TIB" ] || { echo "convert cli: --to-tibetan differs from auto" >&2; exit 1; }
[ "$(printf '%s' "$TIB" | "$CONV" --convert --to-wylie)" = "bkra" ] || { echo "convert cli: --to-wylie failed" >&2; exit 1; }
for args in "--convert --bogus" "--to-tibetan" "--convert --to-tibetan --to-wylie"; do
  # shellcheck disable=SC2086
  if printf 'bkra' | "$CONV" $args >/dev/null 2>&1; then
    echo "convert cli: '$args' should have failed" >&2
    exit 1
  fi
done
if printf '\377\376' | "$CONV" --convert >/dev/null 2>&1; then
  echo "convert cli: invalid UTF-8 should have failed" >&2
  exit 1
fi
echo "convert cli: ok"

for bad in linux/tests/negative/*.trace; do
  if "$OUT" "$bad" >/dev/null 2>&1; then
    echo "test-host-traces: $bad should have failed but passed" >&2
    exit 1
  fi
  echo "negative trace failed as expected: $bad"
done
