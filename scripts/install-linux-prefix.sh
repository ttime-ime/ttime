#!/bin/sh
# Installs T-Time IBus files under PREFIX (default /usr), honoring DESTDIR for
# packaging. Build first: scripts/build-linux-ibus.sh
#
#   User-local:  PREFIX="$HOME/.local" scripts/install-linux-prefix.sh
#   Package:     DESTDIR="$pkgdir" PREFIX=/usr scripts/install-linux-prefix.sh
set -eu
cd "$(dirname "$0")/.."

PREFIX="${PREFIX:-/usr}"
DESTDIR="${DESTDIR:-}"
ROOT="${DESTDIR}${PREFIX}"

ENGINE=build/linux/ibus-engine-ttime
SETTINGS=build/linux/ttime-settings
if [ ! -x "$ENGINE" ] || [ ! -x "$SETTINGS" ]; then
  echo "missing build output; run scripts/build-linux-ibus.sh first" >&2
  exit 1
fi

LIBEXEC="${ROOT}/libexec"
COMP="${ROOT}/share/ibus/component"
APPS="${ROOT}/share/applications"
SHARE="${ROOT}/share/ttime"
mkdir -p "$LIBEXEC" "$COMP" "$APPS" "$SHARE"

install -m 755 "$ENGINE" "$LIBEXEC/ibus-engine-ttime"
install -m 755 "$SETTINGS" "$LIBEXEC/ttime-settings"

if [ -f data/sanskrit/iast-lexicon.tsv ]; then
  install -m 644 data/sanskrit/iast-lexicon.tsv "$SHARE/iast-lexicon.tsv"
elif [ -f build/linux/iast-lexicon.tsv ]; then
  install -m 644 build/linux/iast-lexicon.tsv "$SHARE/iast-lexicon.tsv"
fi

# Same artwork as macOS/Windows. The engine also looks next to its own binary.
for logo in toolbar-logo.png toolbar-logo-brutal.png toolbar-logo-brutal-dark.png \
           symbols-art.png symbols-brutal.png stacker-art.png stacker-art-brutal.png \
           toolbar-logo-greentea.png toolbar-logo-greentea-dark.png symbols-greentea.png stacker-art-greentea.png \
           toolbar-logo-vessel.png toolbar-logo-vessel-dark.png symbols-vessel.png stacker-art-vessel.png \
           toolbar-logo-killme.png toolbar-logo-killme-dark.png symbols-killme.png stacker-art-killme.png; do
  if [ -f "build/linux/$logo" ]; then
    install -m 644 "build/linux/$logo" "$SHARE/$logo"
  elif [ -f "macos/Resources/$logo" ]; then
    install -m 644 "macos/Resources/$logo" "$SHARE/$logo"
  elif [ -f "windows/panel/assets/$logo" ]; then
    install -m 644 "windows/panel/assets/$logo" "$SHARE/$logo"
  elif [ -f "windows/toolbar/assets/$logo" ]; then
    install -m 644 "windows/toolbar/assets/$logo" "$SHARE/$logo"
  fi
done

# Preferences About column: illustrations and wordmarks.
for f in linux/settings/assets/*; do
  [ -f "$f" ] && install -m 644 "$f" "$SHARE/$(basename "$f")"
done

# Shared Dictionary UI for WebKitGTK.
DICT_SRC=""
if [ -f build/linux/dictionary/dictionary.html ]; then
  DICT_SRC=build/linux/dictionary
elif [ -f assets/dictionary/dictionary.html ]; then
  DICT_SRC=assets/dictionary
fi
if [ -n "$DICT_SRC" ]; then
  mkdir -p "$SHARE/dictionary/fonts"
  install -m 644 "$DICT_SRC/dictionary.html" "$SHARE/dictionary/dictionary.html"
  if [ -d "$DICT_SRC/fonts" ]; then
    for f in "$DICT_SRC"/fonts/*; do
      [ -f "$f" ] && install -m 644 "$f" "$SHARE/dictionary/fonts/"
    done
  fi
fi

# Absolute paths as the installed machine will see them (no DESTDIR).
VERSION=$(./scripts/version.sh)
EXEC_PATH="${PREFIX}/libexec/ibus-engine-ttime"
SETTINGS_PATH="${PREFIX}/libexec/ttime-settings"
sed -e "s|@EXEC_PATH@|$EXEC_PATH|g" -e "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  -e "s|@VERSION@|$VERSION|g" \
  linux/ibus/ttime.xml.in > "$COMP/ttime.xml"
sed "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  linux/settings/ttime-settings.desktop.in > "$APPS/ttime-settings.desktop"

# Doc + licence hygiene (system packages and user installs).
DOC="${ROOT}/share/doc/ibus-ttime"
mkdir -p "$DOC"
install -m 644 packaging/debian/copyright "$DOC/copyright"
install -m 644 packaging/debian/README.Debian "$DOC/README.Debian"
install -m 644 LICENSE-MIT LICENSE-APACHE "$DOC/"
install -m 644 data/sanskrit/README.md "$DOC/README.sanskrit"

if [ -z "$DESTDIR" ]; then
  echo "Installed under $PREFIX:"
  echo "  $LIBEXEC/ibus-engine-ttime"
  echo "  $LIBEXEC/ttime-settings"
  echo "  $COMP/ttime.xml"
  echo "  $APPS/ttime-settings.desktop"
  if [ -f "$SHARE/iast-lexicon.tsv" ]; then
    echo "  $SHARE/iast-lexicon.tsv"
  fi
  if [ "$PREFIX" = "${HOME}/.local" ] || [ "$PREFIX" = "$HOME/.local" ]; then
    echo ""
    echo "Next: ibus restart (or kill ibus-engine-ttime so IBus respawns it)."
    echo "If ibus list-engine misses ttime, see linux/README.md (IBUS_COMPONENT_PATH)."
  else
    echo ""
    echo "Next: ibus write-cache; ibus restart (or re-login)."
  fi
  echo "Add input source: Settings → Keyboard → Input Sources → Tibetan / T-Time."
fi
