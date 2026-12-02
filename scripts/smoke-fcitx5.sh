#!/bin/sh
# Headless Fcitx5 smoke test (issue #59): starts Xvfb, a private D-Bus and a real
# fcitx5 with the built T-Time addon, and drives it through Fcitx5's D-Bus
# frontend with linux/tests/smoke/fcitx5_client.py.
#
# Needs: scripts/build-linux-fcitx5.sh already run, plus fcitx5, xvfb, dbus-x11
# and python3-gi. With no arguments it runs EWTS, QWERTY (Q = ཨ) and Dzongkha (Q = ཀ);
# TTIME_SMOKE_SCHEME / TTIME_SMOKE_EXPECT_Q run one by hand. TTIME_SMOKE_INSTALLED=1
# tests the installed package (/usr) instead of build/linux.
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)
SRC="$ROOT/build/linux/fcitx5"

if [ -z "${TTIME_SMOKE_INSTALLED:-}" ] && [ ! -f "$SRC/ttime.so" ]; then
  echo "smoke-fcitx5.sh: run scripts/build-linux-fcitx5.sh first" >&2
  exit 1
fi

if [ -z "${TTIME_SMOKE_SCHEME:-}" ] && [ -z "${TTIME_SMOKE_ONE:-}" ]; then
  export TTIME_SMOKE_ONE=1
  "$0" || exit 1
  TTIME_SMOKE_SCHEME=qwerty TTIME_SMOKE_EXPECT_Q="ཨ" "$0" || exit 1
  TTIME_SMOKE_SCHEME=dzongkha TTIME_SMOKE_EXPECT_Q="ཀ" "$0" || exit 1
  exit 0
fi

HOME_DIR=$(mktemp -d)
trap 'rm -rf "$HOME_DIR"' EXIT
export HOME="$HOME_DIR"
export XDG_CONFIG_HOME="$HOME_DIR/config"
export XDG_CACHE_HOME="$HOME_DIR/cache"
export XDG_DATA_HOME="$HOME_DIR/data"

if [ -z "${TTIME_SMOKE_INSTALLED:-}" ]; then
  # A throwaway prefix laid out the way Fcitx5 looks for addons and input methods.
  P="$HOME_DIR/prefix"
  mkdir -p "$P/lib/fcitx5" "$P/share/fcitx5/addon" "$P/share/fcitx5/inputmethod"
  cp "$SRC/ttime.so" "$P/lib/fcitx5/ttime.so"
  cp "$SRC/ttime-addon.conf" "$P/share/fcitx5/addon/ttime.conf"
  cp "$SRC/ttime-im.conf" "$P/share/fcitx5/inputmethod/ttime.conf"
  ARCH=$(uname -m)
  export FCITX_ADDON_DIRS="$P/lib/fcitx5:/usr/lib/fcitx5:/usr/lib64/fcitx5:/usr/lib/$ARCH-linux-gnu/fcitx5"
  export XDG_DATA_DIRS="$P/share:/usr/local/share:/usr/share"
fi

# The profile that makes T-Time the only input method.
mkdir -p "$XDG_CONFIG_HOME/fcitx5" "$XDG_CONFIG_HOME/t-time"
cat >"$XDG_CONFIG_HOME/fcitx5/profile" <<PROFILE
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=ttime

[Groups/0/Items/0]
Name=ttime
Layout=

[GroupOrder]
0=Default
PROFILE
if [ -n "${TTIME_SMOKE_SCHEME:-}" ]; then
  printf '[input]\nscheme=%s\n' "$TTIME_SMOKE_SCHEME" >"$XDG_CONFIG_HOME/t-time/ibus.ini"
fi

# The inner script is single-quoted on purpose: the inner shell expands it.
# shellcheck disable=SC2016
exec xvfb-run -a dbus-run-session -- sh -c '
  set -eu
  fcitx5 >"$HOME/fcitx5.log" 2>&1 &
  for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    if gdbus introspect --session --dest org.fcitx.Fcitx5 --object-path /org/freedesktop/portal/inputmethod >/dev/null 2>&1; then break; fi
    sleep 0.5
  done
  status=0
  python3 linux/tests/smoke/fcitx5_client.py || status=$?
  if [ "$status" -ne 0 ]; then echo "--- fcitx5.log"; tail -40 "$HOME/fcitx5.log"; fi
  fcitx5-remote -e >/dev/null 2>&1 || true
  exit $status
'
