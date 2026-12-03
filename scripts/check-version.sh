#!/bin/sh
# Fails if T-Time's version is kept anywhere but [workspace.package] in Cargo.toml.
# Run by CI's lint job and scripts/lint.sh. Everything else reads that one line
# (scripts/version.sh, version.ps1, CARGO_PKG_VERSION) or holds a 0.0.0 placeholder
# that the build fills in, so a version written out by hand is a copy that will
# go stale.
set -eu
cd "$(dirname "$0")/.."

v=$(scripts/version.sh) # also checks the format
base=${v%%-*}
fail=0

# Every workspace crate inherits the version.
for toml in crates/*/Cargo.toml; do
    if ! grep -q '^version.workspace = true$' "$toml"; then
        echo "$toml: set version.workspace = true instead of a version of its own"
        fail=1
    fi
done

# No other tracked file spells it out. Allowed: lockfiles (written by cargo and
# set-version.sh), Markdown, the hand-written Debian history, and test data.
pattern="(^|[^0-9.])$(printf '%s' "$base" | sed 's/\./\\./g')([^0-9]|\$)"
hits=$(git grep -n -I -E -e "$pattern" -- . \
    ':!Cargo.toml' ':!**/Cargo.lock' ':!Cargo.lock' ':!*.md' \
    ':!packaging/debian/changelog' ':!debian/changelog' ':!macos/Tests/' ':!windows/tests/' ':!experiments/' |
    # Fixed boundaries in the past, not copies of the current version.
    grep -Ev '^debian/control:[0-9]+: .*\(<< |^debian/README\.source:[0-9]+:Releases up to |^scripts/debian-upgrade-test\.sh:[0-9]+:LAST_HANDBUILT=|^scripts/package-linux-split-debs\.sh:[0-9]+:FIRST_SPLIT=|^\.github/workflows/debian-source-qa\.yml:[0-9]+: +OLD_TAG: ' || true)
if [ -n "$hits" ]; then
    echo "$hits"
    echo "These lines spell out the version ($base). Read it from Cargo.toml instead"
    echo "(scripts/version.sh, version.ps1), or use a 0.0.0 placeholder the build fills in."
    fail=1
fi

[ $fail = 0 ] && echo "version $v is kept only in Cargo.toml"
exit $fail
