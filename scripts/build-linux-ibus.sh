#!/bin/sh
# Builds the T-Time IBus engine and preferences app against ttime-ffi (Linux).
# Output: build/linux/ibus-engine-ttime, ttime-settings, ttime.xml
set -eu
cd "$(dirname "$0")/.."

# Hardening the Debian way (lintian hardening-no-bindnow / hardening-no-fortify-functions,
# issue #55): stack protector, fortified libc calls, full RELRO with immediate binding.
HARDEN="-fstack-protector-strong -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2 -Wl,-z,relro,-z,now"
export PATH="${HOME}/.cargo/bin:${PATH}"
TARGET_DIR=${CARGO_TARGET_DIR:-target}

mkdir -p build/linux
if [ -n "${TTIME_FFI_LIB:-}" ]; then
  # A package build (packaging/fedora/ibus-ttime.spec) has already built the Rust
  # library offline and read the system libraries it needs.
  LIB=$TTIME_FFI_LIB
  NATIVE=${TTIME_NATIVE_LIBS:?TTIME_NATIVE_LIBS must go with TTIME_FFI_LIB}
else
  cargo build --release -p ttime-ffi

  NATIVE=$(cargo rustc --color never -p ttime-ffi --release -- --print=native-static-libs 2>&1 \
    | sed -n 's/^note: native-static-libs: //p' | tail -n 1)
  if [ -z "$NATIVE" ]; then
    echo "could not read the native libraries ttime-ffi needs" >&2
    exit 1
  fi
  LIB="$TARGET_DIR/release/libttime_ffi.a"
fi
# Extra compiler and linker flags from a package build (debug info, build-id).
EXTRA=${TTIME_CFLAGS:-}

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
if ! pkg-config --exists libsoup-3.0; then
  echo "libsoup-3.0 not found; install libsoup-3.0-dev (Debian/Ubuntu) or libsoup3" >&2
  exit 1
fi
if ! pkg-config --exists webkitgtk-6.0; then
  echo "webkitgtk-6.0 not found; install libwebkitgtk-6.0-dev (Debian/Ubuntu) or webkitgtk6" >&2
  exit 1
fi

INC=crates/ttime-ffi/include
OUT=build/linux/ibus-engine-ttime
SETTINGS=build/linux/ttime-settings
IBUS_CFLAGS=$(pkg-config --cflags ibus-1.0)
IBUS_LIBS=$(pkg-config --libs ibus-1.0)
GTK_CFLAGS=$(pkg-config --cflags gtk4)
GTK_LIBS=$(pkg-config --libs gtk4)
JSON_CFLAGS=$(pkg-config --cflags json-glib-1.0)
JSON_LIBS=$(pkg-config --libs json-glib-1.0)
# libsoup 3: the Dictionary panel's two HTTPS requests.
SOUP_CFLAGS=$(pkg-config --cflags libsoup-3.0)
SOUP_LIBS=$(pkg-config --libs libsoup-3.0)
# WebKitGTK 6: shared dictionary.html UI (personal lexicon + Steinert).
WEBKIT_CFLAGS=$(pkg-config --cflags webkitgtk-6.0)
WEBKIT_LIBS=$(pkg-config --libs webkitgtk-6.0)
# X11 for marinaMoji-style DOCK / move hints on the floating toolbar (optional).
X11_CFLAGS=""
X11_LIBS=""
if pkg-config --exists x11; then
  X11_CFLAGS=$(pkg-config --cflags x11)
  X11_LIBS=$(pkg-config --libs x11)
fi

# Engine: IBus + GTK4 (toolbar, and the Symbols / Stacker / Dictionary navigator) + json-glib + libsoup + prefs
# shellcheck disable=SC2086
cc -std=c11 -Wall -Wextra -O2 $HARDEN $EXTRA -o "$OUT" \
  linux/ibus/src/main.c \
  linux/ibus/src/engine.c \
  linux/common/composer_host.c \
  linux/common/lexicon_host.c \
  linux/common/prefs.c \
  linux/common/i18n.c \
  linux/ui/mode_toolbar.c \
  linux/ui/symbols_panel.c \
  linux/ui/stacker_panel.c \
  linux/ui/dictionary_panel.c \
  linux/ui/convert_window.c \
  linux/ui/navigator.c \
  linux/ui/panel_theme.c \
  linux/ui/panel_palette.c \
  -I "$INC" -I linux/ibus/src -I linux/common -I linux/ui \
  $IBUS_CFLAGS $GTK_CFLAGS $JSON_CFLAGS $SOUP_CFLAGS $WEBKIT_CFLAGS $X11_CFLAGS \
  "$LIB" $NATIVE $IBUS_LIBS $GTK_LIBS $JSON_LIBS $SOUP_LIBS $WEBKIT_LIBS $X11_LIBS

# Preferences window (GTK4 + shared prefs.c). Also supports --get / --set / --list.
# prefs.c asks the shared settings schema, so this links ttime-ffi too.
# shellcheck disable=SC2086
cc -std=c11 -Wall -Wextra -O2 $HARDEN $EXTRA -DTTIME_VERSION="\"$(./scripts/version.sh)\"" -o "$SETTINGS" \
  linux/settings/main.c \
  linux/common/prefs.c \
  linux/common/i18n.c \
  linux/common/convert_cli.c \
  linux/ui/panel_palette.c \
  -I "$INC" -I linux/common -I linux/ui \
  $GTK_CFLAGS \
  $GTK_LIBS \
  "$LIB" $NATIVE -ldl

# Absolute paths so a user-local component can find the binaries without install.
VERSION=$(./scripts/version.sh)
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
# Shared Dictionary UI (HTML + fonts) for WebKitGTK.
mkdir -p build/linux/dictionary/fonts
cp -f assets/dictionary/dictionary.html build/linux/dictionary/
if [ -f macos/Resources/Fonts/Nunito-Regular.ttf ]; then
  cp -f macos/Resources/Fonts/Nunito-Regular.ttf macos/Resources/Fonts/Nunito-SemiBold.ttf \
     macos/Resources/Fonts/Nunito-Bold.ttf macos/Resources/NotoSerifTibetan.ttf \
     build/linux/dictionary/fonts/
elif [ -f windows/panel/assets/fonts/Nunito-Regular.ttf ]; then
  cp -f windows/panel/assets/fonts/Nunito-Regular.ttf windows/panel/assets/fonts/Nunito-SemiBold.ttf \
     windows/panel/assets/fonts/Nunito-Bold.ttf windows/panel/assets/fonts/NotoSerifTibetan.ttf \
     build/linux/dictionary/fonts/
fi
# Toolbar logos. Bubblegum hangs a paw below the bar; brutalist is the
# black-and-white wordmark (a dark-mode twin, as on macOS).
for logo in toolbar-logo.png toolbar-logo-brutal.png toolbar-logo-brutal-dark.png \
            toolbar-logo-greentea.png toolbar-logo-greentea-dark.png \
            toolbar-logo-vessel.png toolbar-logo-vessel-dark.png \
            toolbar-logo-killme.png toolbar-logo-killme-dark.png; do
  if [ -f "macos/Resources/$logo" ]; then
    cp -f "macos/Resources/$logo" "build/linux/$logo"
  elif [ -f "windows/toolbar/assets/$logo" ]; then
    cp -f "windows/toolbar/assets/$logo" "build/linux/$logo"
  fi
done
# Preferences About column: illustrations and the GreenTea / Vessel wordmarks.
for f in linux/settings/assets/*; do
  [ -f "$f" ] && cp -f "$f" "build/linux/$(basename "$f")"
done
# Panel illustrations. Bubblegum art is a PNG in the Windows tree; brutalist is in macOS.
for art in symbols-art.png:windows/panel/assets stacker-art.png:windows/panel/assets \
           symbols-brutal.png:macos/Resources stacker-art-brutal.png:macos/Resources \
           symbols-greentea.png:macos/Resources stacker-art-greentea.png:macos/Resources \
           symbols-vessel.png:macos/Resources stacker-art-vessel.png:macos/Resources \
           symbols-killme.png:macos/Resources stacker-art-killme.png:macos/Resources; do
  file="${art%%:*}"
  dir="${art#*:}"
  if [ -f "$dir/$file" ]; then
    cp -f "$dir/$file" "build/linux/$file"
  fi
done

echo "built $OUT"
echo "built $SETTINGS"
echo "component: build/linux/ttime.xml"
echo "Install (user-local): scripts/install-linux-ibus.sh"
