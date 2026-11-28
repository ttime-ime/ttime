#!/bin/sh
# Builds ffi-smoke against the ttime-ffi static library (macOS / Linux).
# Output: build/ffi-smoke
set -eu
cd "$(dirname "$0")/.."
export PATH="${HOME}/.cargo/bin:${PATH}"
TARGET_DIR=${CARGO_TARGET_DIR:-target}

mkdir -p build
cargo build --release -p ttime-ffi

# System libraries the Rust staticlib needs (pthread, Security, …).
# --color never: CI sets CARGO_TERM_COLOR=always, and colour codes hide the note.
NATIVE=$(cargo rustc --color never -p ttime-ffi --release -- --print=native-static-libs 2>&1 \
  | sed -n 's/^note: native-static-libs: //p' | tail -n 1)
if [ -z "$NATIVE" ]; then
  echo "could not read the native libraries ttime-ffi needs" >&2
  exit 1
fi

LIB="$TARGET_DIR/release/libttime_ffi.a"
INC=crates/ttime-ffi/include
OUT=build/ffi-smoke

# shellcheck disable=SC2086
# Strict C99 with warnings as errors, so a header that only compiles leniently fails here.
cc -std=c99 -Wall -Wextra -pedantic -Werror -O2 -o "$OUT" ffi-smoke/main.c -I "$INC" "$LIB" $NATIVE
echo "built $OUT"
"$OUT"

# The Windows shell's JSON reader (standard C++) against the core's real output.
JSON_TEST=build/json-test
# shellcheck disable=SC2086
c++ -std=c++17 -Wall -Wextra -pedantic -Werror -O2 -o "$JSON_TEST" \
  windows/common/Json.cpp windows/tests/json_test.cpp -I windows/common -I "$INC" "$LIB" $NATIVE
"$JSON_TEST"

# The Windows updater's decisions (standard C++): versions, releases, which MSI.
UPDATE_TEST=build/update-test
c++ -std=c++17 -Wall -Wextra -pedantic -Werror -O2 -o "$UPDATE_TEST" \
  windows/common/Json.cpp windows/common/UpdateLogic.cpp windows/tests/update_test.cpp -I windows/common
"$UPDATE_TEST"
