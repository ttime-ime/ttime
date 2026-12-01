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

for bad in linux/tests/negative/*.trace; do
  if "$OUT" "$bad" >/dev/null 2>&1; then
    echo "test-host-traces: $bad should have failed but passed" >&2
    exit 1
  fi
  echo "negative trace failed as expected: $bad"
done
