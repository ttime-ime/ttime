#!/bin/sh
# Install the T-Time fcitx5 addon.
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

if [ "${1:-}" = "--system" ]; then
  # The prefix (default /usr, or FCITX5_PREFIX at build time) is baked into the build tree.
  cmake --install build/linux/fcitx5-cmake
  if [ -f "$SRC/iast-lexicon.tsv" ]; then
    install -Dm644 "$SRC/iast-lexicon.tsv" "${FCITX5_PREFIX:-/usr}/share/ttime/iast-lexicon.tsv"
  fi
  echo "Installed system-wide. Restart fcitx5 (fcitx5 -r) and add T-Time in fcitx5-configtool."
  exit 0
fi

DATA="${XDG_DATA_HOME:-$HOME/.local/share}"
LIB="$HOME/.local/lib/fcitx5"

mkdir -p "$LIB" "$DATA/fcitx5/addon" "$DATA/fcitx5/inputmethod" "$DATA/ttime"

cp -f "$SRC/ttime.so" "$LIB/ttime.so"
cp -f "$SRC/ttime-addon.conf" "$DATA/fcitx5/addon/ttime.conf"
cp -f "$SRC/ttime-im.conf" "$DATA/fcitx5/inputmethod/ttime.conf"

if [ -f "$SRC/iast-lexicon.tsv" ]; then
  cp -f "$SRC/iast-lexicon.tsv" "$DATA/ttime/iast-lexicon.tsv"
elif [ -f data/sanskrit/iast-lexicon.tsv ]; then
  cp -f data/sanskrit/iast-lexicon.tsv "$DATA/ttime/iast-lexicon.tsv"
fi

echo "Installed:"
echo "  $LIB/ttime.so"
echo "  $DATA/fcitx5/addon/ttime.conf"
echo "  $DATA/fcitx5/inputmethod/ttime.conf"
echo
echo "Fcitx5 does not look in $LIB by default. Before it starts, set"
echo "  FCITX_ADDON_DIRS=$LIB:<system addon dir>"
echo "in the session environment (for example ~/.config/environment.d/fcitx5.conf,"
echo "then log out and in), where the system dir is /usr/lib/fcitx5 or"
echo "/usr/lib/x86_64-linux-gnu/fcitx5. Or use: sudo scripts/install-linux-fcitx5.sh --system"
echo "Then restart fcitx5 (fcitx5 -r) and add T-Time in fcitx5-configtool."
