#!/bin/sh
# Installs the T-Time IBus component for the current user (~/.local).
# Build first: scripts/build-linux-ibus.sh
# System packages use scripts/install-linux-prefix.sh with PREFIX=/usr instead.
set -eu
cd "$(dirname "$0")/.."
PREFIX="${HOME}/.local" exec ./scripts/install-linux-prefix.sh
