#!/bin/sh
# Installs T-Time Fcitx5 files under PREFIX (default /usr), honoring DESTDIR for
# packaging. Build first: scripts/build-linux-fcitx5.sh
#
#   User-local:  PREFIX="$HOME/.local" scripts/install-linux-fcitx5-prefix.sh
#                (still needs FCITX_ADDON_DIRS — prefer scripts/install-linux-fcitx5.sh)
#   Package:     DESTDIR="$pkgdir" PREFIX=/usr scripts/install-linux-fcitx5-prefix.sh
#
# Layout (PREFIX=/usr):
#   libexec/ttime-ui
#   libexec/ttime-settings
#   lib/<triplet>/fcitx5/ttime.so   (or lib/fcitx5/ttime.so)
#   share/fcitx5/addon/ttime.conf
#   share/fcitx5/inputmethod/ttime.conf
#   share/applications/ttime-settings.desktop
#   share/ttime/…                    (lexicon, art, dictionary — same as IBus)
set -eu
cd "$(dirname "$0")/.."

PREFIX="${PREFIX:-/usr}"
DESTDIR="${DESTDIR:-}"
ROOT="${DESTDIR}${PREFIX}"

SRC=build/linux/fcitx5
SETTINGS=build/linux/ttime-settings
if [ ! -f "$SRC/ttime.so" ] || [ ! -x "$SRC/ttime-ui" ]; then
  echo "missing build output; run scripts/build-linux-fcitx5.sh first" >&2
  exit 1
fi
if [ ! -x "$SETTINGS" ]; then
  echo "missing $SETTINGS; run scripts/build-linux-fcitx5.sh first" >&2
  exit 1
fi
if [ ! -f "$SRC/ttime-addon.conf" ] || [ ! -f "$SRC/ttime-im.conf" ]; then
  echo "missing conf files under $SRC; run scripts/build-linux-fcitx5.sh first" >&2
  exit 1
fi

# Prefer the libdir CMake/Fcitx5 would use (multiarch on Debian/Ubuntu).
detect_fcitx_libdir() {
  if [ -n "${FCITX_ADDON_LIBDIR:-}" ]; then
    printf '%s' "$FCITX_ADDON_LIBDIR"
    return
  fi
  if command -v pkg-config >/dev/null 2>&1; then
    libdir=$(pkg-config --variable=libdir Fcitx5Core 2>/dev/null || true)
    if [ -n "$libdir" ]; then
      # pkg-config may return an absolute /usr/lib/...; strip PREFIX.
      case "$libdir" in
        "$PREFIX"/*) libdir=${libdir#"$PREFIX"/} ;;
        /usr/*) libdir=${libdir#/usr/} ;;
      esac
      printf '%s/fcitx5' "$libdir"
      return
    fi
  fi
  # Fallbacks when packaging on a machine without Fcitx5.pc in DESTDIR builds.
  for cand in \
    "lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH 2>/dev/null || true)/fcitx5" \
    "lib/x86_64-linux-gnu/fcitx5" \
    "lib/aarch64-linux-gnu/fcitx5" \
    "lib64/fcitx5" \
    "lib/fcitx5"
  do
    [ -n "$cand" ] || continue
    case "$cand" in
      lib//fcitx5) continue ;;
    esac
    if [ -d "${PREFIX}/${cand}" ] || [ -d "/usr/${cand}" ]; then
      printf '%s' "$cand"
      return
    fi
  done
  printf 'lib/fcitx5'
}

FCITX_LIB=$(detect_fcitx_libdir)
LIBEXEC="${ROOT}/libexec"
ADDON_LIB="${ROOT}/${FCITX_LIB}"
ADDON_CONF="${ROOT}/share/fcitx5/addon"
IM_CONF="${ROOT}/share/fcitx5/inputmethod"
APPS="${ROOT}/share/applications"
SHARE="${ROOT}/share/ttime"

mkdir -p "$LIBEXEC" "$ADDON_LIB" "$ADDON_CONF" "$IM_CONF" "$APPS" "$SHARE/dictionary/fonts"

install -m 755 "$SRC/ttime-ui" "$LIBEXEC/ttime-ui"
install -m 755 "$SETTINGS" "$LIBEXEC/ttime-settings"
install -m 755 "$SRC/ttime.so" "$ADDON_LIB/ttime.so"
install -m 644 "$SRC/ttime-addon.conf" "$ADDON_CONF/ttime.conf"
install -m 644 "$SRC/ttime-im.conf" "$IM_CONF/ttime.conf"

SETTINGS_PATH="${PREFIX}/libexec/ttime-settings"
sed "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  linux/settings/ttime-settings.desktop.in > "$APPS/ttime-settings.desktop"

# Lexicon + artwork (same tree the IBus package uses).
if [ -f "$SRC/iast-lexicon.tsv" ]; then
  install -m 644 "$SRC/iast-lexicon.tsv" "$SHARE/iast-lexicon.tsv"
elif [ -f data/sanskrit/iast-lexicon.tsv ]; then
  install -m 644 data/sanskrit/iast-lexicon.tsv "$SHARE/iast-lexicon.tsv"
fi

for logo in toolbar-logo.png toolbar-logo-brutal.png toolbar-logo-brutal-dark.png \
           symbols-art.png symbols-brutal.png stacker-art.png stacker-art-brutal.png \
           toolbar-logo-greentea.png toolbar-logo-greentea-dark.png symbols-greentea.png \
           stacker-art-greentea.png toolbar-logo-vessel.png toolbar-logo-vessel-dark.png \
           symbols-vessel.png stacker-art-vessel.png toolbar-logo-killme.png \
           toolbar-logo-killme-dark.png symbols-killme.png stacker-art-killme.png; do
  if [ -f "$SRC/$logo" ]; then
    install -m 644 "$SRC/$logo" "$SHARE/$logo"
  elif [ -f "macos/Resources/$logo" ]; then
    install -m 644 "macos/Resources/$logo" "$SHARE/$logo"
  elif [ -f "windows/panel/assets/$logo" ]; then
    install -m 644 "windows/panel/assets/$logo" "$SHARE/$logo"
  elif [ -f "windows/toolbar/assets/$logo" ]; then
    install -m 644 "windows/toolbar/assets/$logo" "$SHARE/$logo"
  fi
done

# Preferences About column artwork.
for f in linux/settings/assets/*; do
  [ -f "$f" ] && install -m 644 "$f" "$SHARE/$(basename "$f")"
done

if [ -f "$SRC/dictionary/dictionary.html" ]; then
  install -m 644 "$SRC/dictionary/dictionary.html" "$SHARE/dictionary/dictionary.html"
elif [ -f assets/dictionary/dictionary.html ]; then
  install -m 644 assets/dictionary/dictionary.html "$SHARE/dictionary/dictionary.html"
fi
if [ -d "$SRC/dictionary/fonts" ]; then
  for f in "$SRC"/dictionary/fonts/*; do
    [ -f "$f" ] && install -m 644 "$f" "$SHARE/dictionary/fonts/"
  done
elif [ -d assets/dictionary/fonts ]; then
  for f in assets/dictionary/fonts/*; do
    [ -f "$f" ] && install -m 644 "$f" "$SHARE/dictionary/fonts/"
  done
fi

DOC="${ROOT}/share/doc/fcitx5-ttime"
mkdir -p "$DOC"
install -m 644 packaging/debian/copyright "$DOC/copyright"
if [ -f packaging/debian/README.fcitx5 ]; then
  install -m 644 packaging/debian/README.fcitx5 "$DOC/README.Debian"
fi
install -m 644 LICENSE-MIT LICENSE-APACHE "$DOC/"
install -m 644 data/sanskrit/README.md "$DOC/README.sanskrit"

if [ -z "$DESTDIR" ]; then
  echo "Installed under $PREFIX:"
  echo "  $LIBEXEC/ttime-ui"
  echo "  $LIBEXEC/ttime-settings"
  echo "  $ADDON_LIB/ttime.so"
  echo "  $ADDON_CONF/ttime.conf"
  echo "  $IM_CONF/ttime.conf"
  echo "  $APPS/ttime-settings.desktop"
  echo "  $SHARE/ (lexicon, toolbar art, dictionary)"
  echo
  echo "Restart fcitx5 (fcitx5 -r) and add T-Time in fcitx5-configtool."
  echo "Preferences: $SETTINGS_PATH (or the desktop entry)."
  if [ "$PREFIX" = "${HOME}/.local" ] || [ "$PREFIX" = "$HOME/.local" ]; then
    echo "Per-user addon dir also needs FCITX_ADDON_DIRS (see linux/README.md)."
  fi
fi
