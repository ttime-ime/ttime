#!/bin/sh
# Headless IBus smoke test (issue #59): starts Xvfb, a private D-Bus session and a
# real ibus-daemon, registers the built T-Time engine, and drives it with
# linux/tests/smoke/ibus_client.py (an input context that sends key events and
# reads back commit and preedit).
#
# Needs: scripts/build-linux-ibus.sh already run, plus xvfb, dbus-x11 (or dbus),
# ibus, python3-gi and gir1.2-ibus-1.0.
# TTIME_SMOKE_SCHEME=qwerty (or otani, dzongkha, prc, prc-ascii) tries a direct
# layout instead of EWTS; TTIME_SMOKE_EXPECT_Q is then the text Q should commit.
# TTIME_SMOKE_INSTALLED=1 tests the installed package (/usr) instead of build/linux.
# With no arguments the script runs EWTS, QWERTY (Q = ཨ) and Dzongkha (Q = ཀ).
set -eu
cd "$(dirname "$0")/.."
ROOT=$(pwd)

if [ -z "${TTIME_SMOKE_INSTALLED:-}" ] &&
  { [ ! -x build/linux/ibus-engine-ttime ] || [ ! -f build/linux/ttime.xml ]; }; then
  echo "smoke-ibus.sh: run scripts/build-linux-ibus.sh first" >&2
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
mkdir -p "$XDG_CONFIG_HOME/t-time"
if [ -n "${TTIME_SMOKE_SCHEME:-}" ]; then
  printf '[input]\nscheme=%s\n' "$TTIME_SMOKE_SCHEME" >"$XDG_CONFIG_HOME/t-time/ibus.ini"
fi
if [ -z "${TTIME_SMOKE_INSTALLED:-}" ]; then
  export IBUS_COMPONENT_PATH="$ROOT/build/linux"
fi
export GSETTINGS_BACKEND=memory

# The inner script is single-quoted on purpose: the inner shell expands it.
# shellcheck disable=SC2016
exec xvfb-run -a dbus-run-session -- sh -c '
  set -eu
  ibus-daemon --daemonize --replace --single --cache none 2>&1 || true
  # Wait for the daemon to answer.
  for i in 1 2 3 4 5 6 7 8 9 10; do
    if ibus address >/dev/null 2>&1; then break; fi
    sleep 0.5
  done
  status=0
  python3 linux/tests/smoke/ibus_client.py || status=$?
  ibus exit >/dev/null 2>&1 || true
  exit $status
'
