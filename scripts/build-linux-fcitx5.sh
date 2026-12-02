#!/bin/sh
# Builds the T-Time fcitx5 addon, ttime-ui helper, and Preferences against ttime-ffi.
# Output: build/linux/fcitx5/ttime.so, ttime-ui, confs; build/linux/ttime-settings
set -eu
cd "$(dirname "$0")/.."

# Hardening the Debian way (lintian hardening-no-bindnow / hardening-no-fortify-functions,
# issue #55): stack protector, fortified libc calls, full RELRO with immediate binding.
HARDEN="-fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2 -Wl,-z,relro,-z,now"
export PATH="${HOME}/.cargo/bin:${PATH}"
TARGET_DIR=${CARGO_TARGET_DIR:-target}
case "$TARGET_DIR" in /*) ;; *) TARGET_DIR="$(pwd)/$TARGET_DIR" ;; esac # CMake needs a full path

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
  -DCMAKE_C_FLAGS="-fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2" \
  -DCMAKE_CXX_FLAGS="-fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2" \
  -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-z,relro,-z,now" \
  -DCMAKE_EXE_LINKER_FLAGS="-Wl,-z,relro,-z,now" \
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
UI=$(find "$BUILD_DIR" -type f -name 'ttime-ui' -perm -111 -print -quit 2>/dev/null | head -n 1)
if [ -z "$UI" ] || [ ! -f "$UI" ]; then
  echo "cmake build finished but ttime-ui was not found under $BUILD_DIR" >&2
  exit 1
fi
cp -f "$UI" build/linux/fcitx5/ttime-ui
cp -f "$BUILD_DIR/ttime-addon.conf" build/linux/fcitx5/ttime-addon.conf
cp -f "$BUILD_DIR/ttime.conf" build/linux/fcitx5/ttime-im.conf

# Lexicon + artwork: install puts these under share/ttime (fcitx5's exe is
# not our .so, so panels look in XDG data dirs rather than next to the binary).
if [ -f data/sanskrit/iast-lexicon.tsv ]; then
  cp -f data/sanskrit/iast-lexicon.tsv build/linux/fcitx5/iast-lexicon.tsv
fi
for logo in toolbar-logo.png toolbar-logo-brutal.png toolbar-logo-brutal-dark.png \
           symbols-art.png symbols-brutal.png stacker-art.png stacker-art-brutal.png \
           toolbar-logo-greentea.png toolbar-logo-greentea-dark.png symbols-greentea.png \
           stacker-art-greentea.png toolbar-logo-vessel.png toolbar-logo-vessel-dark.png \
           symbols-vessel.png stacker-art-vessel.png toolbar-logo-killme.png \
           toolbar-logo-killme-dark.png symbols-killme.png stacker-art-killme.png; do
  if [ -f "macos/Resources/$logo" ]; then
    cp -f "macos/Resources/$logo" "build/linux/fcitx5/$logo"
  elif [ -f "windows/panel/assets/$logo" ]; then
    cp -f "windows/panel/assets/$logo" "build/linux/fcitx5/$logo"
  elif [ -f "windows/toolbar/assets/$logo" ]; then
    cp -f "windows/toolbar/assets/$logo" "build/linux/fcitx5/$logo"
  fi
done
mkdir -p build/linux/fcitx5/dictionary/fonts
if [ -f assets/dictionary/dictionary.html ]; then
  cp -f assets/dictionary/dictionary.html build/linux/fcitx5/dictionary/
fi
for font in Nunito-Regular.ttf Nunito-SemiBold.ttf Nunito-Bold.ttf NotoSerifTibetan.ttf; do
  if [ -f "macos/Resources/Fonts/$font" ]; then
    cp -f "macos/Resources/Fonts/$font" "build/linux/fcitx5/dictionary/fonts/"
  elif [ -f "macos/Resources/$font" ]; then
    cp -f "macos/Resources/$font" "build/linux/fcitx5/dictionary/fonts/"
  elif [ -f "windows/panel/assets/fonts/$font" ]; then
    cp -f "windows/panel/assets/fonts/$font" "build/linux/fcitx5/dictionary/fonts/"
  fi
done

# Preferences window (same binary as IBus; shared ~/.config/t-time/ibus.ini).
if ! pkg-config --exists gtk4; then
  echo "gtk4 not found; needed for ttime-settings" >&2
  exit 1
fi
GTK_CFLAGS=$(pkg-config --cflags gtk4)
GTK_LIBS=$(pkg-config --libs gtk4)
SETTINGS=build/linux/ttime-settings
# shellcheck disable=SC2086
cc -std=c11 -Wall -Wextra -O2 $HARDEN -DTTIME_VERSION="\"$(./scripts/version.sh)\"" -o "$SETTINGS" \
  linux/settings/main.c \
  linux/common/prefs.c \
  linux/common/i18n.c \
  linux/common/convert_cli.c \
  linux/ui/panel_palette.c \
  -I "$INC" -I linux/common -I linux/ui \
  $GTK_CFLAGS \
  $GTK_LIBS \
  "$LIB" $NATIVE -ldl
SETTINGS_PATH=$(cd build/linux && pwd)/ttime-settings
sed "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  linux/settings/ttime-settings.desktop.in > build/linux/fcitx5/ttime-settings.desktop
for f in linux/settings/assets/*; do
  [ -f "$f" ] && cp -f "$f" "build/linux/fcitx5/$(basename "$f")"
done

echo "built build/linux/fcitx5/ttime.so and build/linux/fcitx5/ttime-ui"
echo "built $SETTINGS"
echo "Install (user-local): scripts/install-linux-fcitx5.sh"
