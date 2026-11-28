#!/bin/sh
# Builds the T-Time IBus engine and preferences app against ttime-ffi (Linux).
# Output: build/linux/ibus-engine-ttime, ttime-settings, ttime.xml
set -eu
cd "$(dirname "$0")/.."
export PATH="${HOME}/.cargo/bin:${PATH}"
TARGET_DIR=${CARGO_TARGET_DIR:-target}

mkdir -p build/linux
cargo build --release -p ttime-ffi

NATIVE=$(cargo rustc --color never -p ttime-ffi --release -- --print=native-static-libs 2>&1 \
  | sed -n 's/^note: native-static-libs: //p' | tail -n 1)
if [ -z "$NATIVE" ]; then
  echo "could not read the native libraries ttime-ffi needs" >&2
  exit 1
fi

if ! pkg-config --exists ibus-1.0; then
  echo "ibus-1.0 not found; install libibus-1.0-dev (Debian/Ubuntu) or ibus-devel" >&2
  exit 1
fi
if ! pkg-config --exists gtk4; then
  echo "gtk4 not found; install libgtk-4-dev (Debian/Ubuntu) or gtk4" >&2
  exit 1
fi
if ! pkg-config --exists json-glib-1.0; then
  echo "json-glib-1.0 not found; install libjson-glib-dev (Debian/Ubuntu) or json-glib" >&2
  exit 1
fi

LIB="$TARGET_DIR/release/libttime_ffi.a"
INC=crates/ttime-ffi/include
OUT=build/linux/ibus-engine-ttime
SETTINGS=build/linux/ttime-settings
IBUS_CFLAGS=$(pkg-config --cflags ibus-1.0)
IBUS_LIBS=$(pkg-config --libs ibus-1.0)
GTK_CFLAGS=$(pkg-config --cflags gtk4)
GTK_LIBS=$(pkg-config --libs gtk4)
JSON_CFLAGS=$(pkg-config --cflags json-glib-1.0)
JSON_LIBS=$(pkg-config --libs json-glib-1.0)
# X11 for marinaMoji-style DOCK / move hints on the floating toolbar (optional).
X11_CFLAGS=""
X11_LIBS=""
if pkg-config --exists x11; then
  X11_CFLAGS=$(pkg-config --cflags x11)
  X11_LIBS=$(pkg-config --libs x11)
fi

# Engine: IBus + GTK4 (toolbar / Symbols / Stacker) + json-glib + prefs
# shellcheck disable=SC2086
cc -std=c11 -Wall -Wextra -O2 -o "$OUT" \
  linux/ibus/src/main.c \
  linux/ibus/src/engine.c \
  linux/ibus/src/composer_host.c \
  linux/ibus/src/lexicon_host.c \
  linux/common/prefs.c \
  linux/ui/mode_toolbar.c \
  linux/ui/symbols_panel.c \
  linux/ui/stacker_panel.c \
  -I "$INC" -I linux/ibus/src -I linux/common -I linux/ui \
  $IBUS_CFLAGS $GTK_CFLAGS $JSON_CFLAGS $X11_CFLAGS \
  "$LIB" $NATIVE $IBUS_LIBS $GTK_LIBS $JSON_LIBS $X11_LIBS

# Preferences app (GTK4 + prefs only)
# shellcheck disable=SC2086
cc -std=c11 -Wall -Wextra -O2 -o "$SETTINGS" \
  linux/settings/main.c \
  linux/common/prefs.c \
  -I linux/common \
  $GTK_CFLAGS \
  $GTK_LIBS

# Absolute paths so a user-local component can find the binaries without install.
VERSION=$(./scripts/linux-version.sh)
EXEC_PATH=$(cd build/linux && pwd)/ibus-engine-ttime
SETTINGS_PATH=$(cd build/linux && pwd)/ttime-settings
sed -e "s|@EXEC_PATH@|$EXEC_PATH|g" -e "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  -e "s|@VERSION@|$VERSION|g" \
  linux/ibus/ttime.xml.in > build/linux/ttime.xml
sed "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  linux/settings/ttime-settings.desktop.in > build/linux/ttime-settings.desktop

cp -f "$LIB" build/linux/libttime_ffi.a
# Lexicon next to the engine for local runs; install script also copies it.
if [ -f data/sanskrit/iast-lexicon.tsv ]; then
  cp -f data/sanskrit/iast-lexicon.tsv build/linux/iast-lexicon.tsv
fi

echo "built $OUT"
echo "built $SETTINGS"
echo "component: build/linux/ttime.xml"
echo "Install (user-local): scripts/install-linux-ibus.sh"
