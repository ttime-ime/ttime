#!/bin/sh
# Builds the T-Time fcitx5 addon against ttime-ffi (Linux).
# Output: build/linux/fcitx5/ttime.so (+ addon / inputmethod conf files)
set -eu
cd "$(dirname "$0")/.."
export PATH="${HOME}/.cargo/bin:${PATH}"
TARGET_DIR=${CARGO_TARGET_DIR:-target}

mkdir -p build/linux/fcitx5
cargo build --release -p ttime-ffi

NATIVE=$(cargo rustc --color never -p ttime-ffi --release -- --print=native-static-libs 2>&1 \
  | sed -n 's/^note: native-static-libs: //p' | tail -n 1)
if [ -z "$NATIVE" ]; then
  echo "could not read the native libraries ttime-ffi needs" >&2
  exit 1
fi

if ! pkg-config --exists fcitx5; then
  # Fcitx5Core.pc may be named differently; CMake find_package is authoritative.
  if ! pkg-config --exists Fcitx5Core 2>/dev/null; then
    echo "Fcitx5 development files not found; install libfcitx5core-dev (Debian/Ubuntu)" >&2
    echo "or fcitx5 (Arch). Continuing so CMake can report a clearer error." >&2
  fi
fi

LIB="$TARGET_DIR/release/libttime_ffi.a"
INC="$(pwd)/crates/ttime-ffi/include"
COMMON="$(pwd)/linux/common"
BUILD_DIR="$(pwd)/build/linux/fcitx5-cmake"
VERSION_BASE=$(./scripts/version.sh)
VERSION_BASE=${VERSION_BASE%%-*} # CMake wants digits only
PREFIX_HINT="${FCITX5_PREFIX:-/usr}"

rm -rf "$BUILD_DIR"
cmake -S linux/fcitx5 -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$PREFIX_HINT" \
  -DTTIME_VERSION="$VERSION_BASE" \
  -DTTIME_FFI_LIB="$LIB" \
  -DTTIME_FFI_INCLUDE="$INC" \
  -DTTIME_LINUX_COMMON="$COMMON" \
  -DTTIME_FFI_NATIVE_LIBS="$NATIVE"

cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)"

# Stage artefacts next to the IBus build outputs for a simple local install.
mkdir -p build/linux/fcitx5
SO=$(find "$BUILD_DIR" -name 'ttime.so' -print -quit 2>/dev/null | head -n 1)
if [ -z "$SO" ] || [ ! -f "$SO" ]; then
  echo "cmake build finished but ttime.so was not found under $BUILD_DIR" >&2
  exit 1
fi
cp -f "$SO" build/linux/fcitx5/ttime.so
cp -f "$BUILD_DIR/ttime-addon.conf" build/linux/fcitx5/ttime-addon.conf
cp -f "$BUILD_DIR/ttime.conf" build/linux/fcitx5/ttime-im.conf

# Lexicon for Sanskrit: loaded when enabled, but with no candidate UI yet the
# suggestions are not shown. Found next to ttime.so or in the XDG data dirs.
if [ -f data/sanskrit/iast-lexicon.tsv ]; then
  cp -f data/sanskrit/iast-lexicon.tsv build/linux/fcitx5/iast-lexicon.tsv
fi

echo "built build/linux/fcitx5/ttime.so"
echo "Install (user-local): scripts/install-linux-fcitx5.sh"
