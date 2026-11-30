#!/bin/sh
# Install the T-Time fcitx5 addon and ttime-ui helper.
#   scripts/install-linux-fcitx5.sh            per-user, under ~/.local (needs FCITX_ADDON_DIRS)
#   scripts/install-linux-fcitx5.sh --system   into the prefix given to the build (run with sudo)
# Run scripts/build-linux-fcitx5.sh first.
set -eu
cd "$(dirname "$0")/.."

SRC=build/linux/fcitx5
if [ ! -f "$SRC/ttime.so" ]; then
  echo "missing $SRC/ttime.so; run scripts/build-linux-fcitx5.sh first" >&2
  exit 1
fi
if [ ! -f "$SRC/ttime-ui" ]; then
  echo "missing $SRC/ttime-ui; run scripts/build-linux-fcitx5.sh first" >&2
  exit 1
fi
if [ ! -x build/linux/ttime-settings ]; then
  echo "missing build/linux/ttime-settings; run scripts/build-linux-fcitx5.sh first" >&2
  exit 1
fi

install_share() {
  # $1 = share/ttime destination
  SHARE="$1"
  mkdir -p "$SHARE" "$SHARE/dictionary/fonts"
  if [ -f "$SRC/iast-lexicon.tsv" ]; then
    cp -f "$SRC/iast-lexicon.tsv" "$SHARE/iast-lexicon.tsv"
  elif [ -f data/sanskrit/iast-lexicon.tsv ]; then
    cp -f data/sanskrit/iast-lexicon.tsv "$SHARE/iast-lexicon.tsv"
  fi
  for f in "$SRC"/*.png; do
    [ -f "$f" ] && cp -f "$f" "$SHARE/"
  done
  if [ -f "$SRC/dictionary/dictionary.html" ]; then
    cp -f "$SRC/dictionary/dictionary.html" "$SHARE/dictionary/"
  elif [ -f assets/dictionary/dictionary.html ]; then
    cp -f assets/dictionary/dictionary.html "$SHARE/dictionary/"
  fi
  if [ -d "$SRC/dictionary/fonts" ]; then
    for f in "$SRC"/dictionary/fonts/*; do
      [ -f "$f" ] && cp -f "$f" "$SHARE/dictionary/fonts/"
    done
  fi
}

if [ "${1:-}" = "--system" ]; then
  # Prefer the packaging layout (includes ttime-settings + desktop entry).
  DESTDIR="" PREFIX="${FCITX5_PREFIX:-/usr}" scripts/install-linux-fcitx5-prefix.sh
  echo "Installed system-wide. Restart fcitx5 (fcitx5 -r) and add T-Time in fcitx5-configtool."
  exit 0
fi

DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
LIB="$HOME/.local/lib/fcitx5"
LIBEXEC="$HOME/.local/libexec"
APPS="$DATA/applications"

mkdir -p "$LIB" "$LIBEXEC" "$APPS" "$DATA/fcitx5/addon" "$DATA/fcitx5/inputmethod"

cp -f "$SRC/ttime.so" "$LIB/ttime.so"
cp -f "$SRC/ttime-ui" "$LIBEXEC/ttime-ui"
chmod 755 "$LIBEXEC/ttime-ui"
cp -f build/linux/ttime-settings "$LIBEXEC/ttime-settings"
chmod 755 "$LIBEXEC/ttime-settings"
cp -f "$SRC/ttime-addon.conf" "$DATA/fcitx5/addon/ttime.conf"
cp -f "$SRC/ttime-im.conf" "$DATA/fcitx5/inputmethod/ttime.conf"
sed "s|@SETTINGS_PATH@|$LIBEXEC/ttime-settings|g" \
  linux/settings/ttime-settings.desktop.in > "$APPS/ttime-settings.desktop"
install_share "$DATA/ttime"
for f in linux/settings/assets/*; do
  [ -f "$f" ] && cp -f "$f" "$DATA/ttime/$(basename "$f")"
done

echo "Installed:"
echo "  $LIB/ttime.so"
echo "  $LIBEXEC/ttime-ui  (floating toolbar / panels helper)"
echo "  $LIBEXEC/ttime-settings"
echo "  $DATA/fcitx5/addon/ttime.conf"
echo "  $DATA/fcitx5/inputmethod/ttime.conf"
echo "  $DATA/ttime/ (lexicon, toolbar art, dictionary)"
echo
echo "Fcitx5 does not look in $LIB by default. Before it starts, set"
echo "  FCITX_ADDON_DIRS=$LIB:<system addon dir>"
echo "in the session environment (for example ~/.config/environment.d/fcitx5.conf,"
echo "then log out and in), where the system dir is /usr/lib/fcitx5 or"
echo "/usr/lib/x86_64-linux-gnu/fcitx5. Or use: sudo scripts/install-linux-fcitx5.sh --system"
echo "Then restart fcitx5 (fcitx5 -r) and add T-Time in fcitx5-configtool."
echo "Preferences: $LIBEXEC/ttime-settings"
