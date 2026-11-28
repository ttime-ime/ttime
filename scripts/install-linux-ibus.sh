#!/bin/sh
# Installs the T-Time IBus component and preferences app for the current user (~/.local).
# Build first: scripts/build-linux-ibus.sh
set -eu
cd "$(dirname "$0")/.."

ENGINE=build/linux/ibus-engine-ttime
SETTINGS=build/linux/ttime-settings
XML=build/linux/ttime.xml
if [ ! -x "$ENGINE" ] || [ ! -x "$SETTINGS" ] || [ ! -f "$XML" ]; then
  echo "missing build output; run scripts/build-linux-ibus.sh first" >&2
  exit 1
fi

LIBEXEC="${HOME}/.local/libexec"
COMP="${HOME}/.local/share/ibus/component"
APPS="${HOME}/.local/share/applications"
SHARE="${HOME}/.local/share/ttime"
mkdir -p "$LIBEXEC" "$COMP" "$APPS" "$SHARE"

install -m 755 "$ENGINE" "$LIBEXEC/ibus-engine-ttime"
install -m 755 "$SETTINGS" "$LIBEXEC/ttime-settings"
if [ -f data/sanskrit/iast-lexicon.tsv ]; then
  install -m 644 data/sanskrit/iast-lexicon.tsv "$SHARE/iast-lexicon.tsv"
elif [ -f build/linux/iast-lexicon.tsv ]; then
  install -m 644 build/linux/iast-lexicon.tsv "$SHARE/iast-lexicon.tsv"
fi
EXEC_PATH="$LIBEXEC/ibus-engine-ttime"
SETTINGS_PATH="$LIBEXEC/ttime-settings"
sed -e "s|@EXEC_PATH@|$EXEC_PATH|g" -e "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  linux/ibus/ttime.xml.in > "$COMP/ttime.xml"
sed "s|@SETTINGS_PATH@|$SETTINGS_PATH|g" \
  linux/settings/ttime-settings.desktop.in > "$APPS/ttime-settings.desktop"

echo "Installed:"
echo "  $LIBEXEC/ibus-engine-ttime"
echo "  $LIBEXEC/ttime-settings"
echo "  $COMP/ttime.xml"
echo "  $APPS/ttime-settings.desktop"
if [ -f "$SHARE/iast-lexicon.tsv" ]; then
  echo "  $SHARE/iast-lexicon.tsv"
fi
echo ""
echo "Next: ibus restart"
echo "Preferences: $SETTINGS_PATH   (or search for “T-Time Preferences”)"
echo "Then add the T-Time input source (Settings → Keyboard → Input Sources → Tibetan / T-Time)."
echo "Check: ibus list-engine | grep -i ttime"
echo "If it is missing, see linux/README.md (IBUS_COMPONENT_PATH or a system install)."
