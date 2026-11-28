#!/bin/sh
# Prints the Linux package / component version (packaging/VERSION).
set -eu
cd "$(dirname "$0")/.."
tr -d '[:space:]' < packaging/VERSION
