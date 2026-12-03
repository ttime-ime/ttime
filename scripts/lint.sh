#!/bin/sh
# Checks formatting and lint for every language in the repository, the same way CI
# does. `scripts/lint.sh --fix` rewrites files instead of only reporting.
#
# Tools (CI pins these versions; other versions may format slightly differently):
#   cargo fmt, cargo clippy   rustup component add rustfmt clippy
#   swift-format              ships with Xcode (xcrun swift-format); macOS only
#   clang-format 23           brew install clang-format, or pip install clang-format==23.1.5
#   ruff 0.12.0               pip install ruff==0.12.0
#   ShellCheck                brew install shellcheck
# A tool that is not installed is skipped with a note, so the script runs anywhere.
set -u
cd "$(dirname "$0")/.." || exit 1

fix=0
[ "${1:-}" = "--fix" ] && fix=1
failed=""

have() { command -v "$1" >/dev/null 2>&1; }
step() { printf '\n== %s\n' "$1"; }
fail() { failed="$failed $1"; }
skip() { echo "skipped: $1 is not installed"; }

c_files() { git ls-files -z '*.c' '*.cc' '*.cpp' '*.h' '*.hpp'; }

step "Version (kept only in Cargo.toml)"
scripts/check-version.sh || fail version

step "Asset provenance table"
scripts/check-assets.sh || fail assets

step "Rust (cargo fmt, clippy)"
if have cargo; then
    if [ $fix = 1 ]; then cargo fmt --all; else cargo fmt --all -- --check || fail rustfmt; fi
    cargo clippy --quiet --workspace --all-targets -- -D warnings || fail clippy
else skip cargo; fi

step "Swift (swift-format)"
if xcrun --find swift-format >/dev/null 2>&1; then
    if [ $fix = 1 ]; then xcrun swift-format format -i -r -p macos; fi
    xcrun swift-format lint --strict -r -p macos || fail swift-format
else skip swift-format; fi

step "C and C++ (clang-format)"
if have clang-format; then
    if [ $fix = 1 ]; then c_files | xargs -0 clang-format -i; fi
    c_files | xargs -0 clang-format --dry-run --Werror || fail clang-format
else skip clang-format; fi

step "Python (ruff)"
if have ruff; then
    if [ $fix = 1 ]; then ruff format . && ruff check --fix .; fi
    ruff format --check . || fail ruff-format
    ruff check . || fail ruff
else skip ruff; fi

step "Shell (shellcheck)"
if have shellcheck; then
    git ls-files -z '*.sh' | xargs -0 shellcheck || fail shellcheck
else skip shellcheck; fi

echo
if [ -n "$failed" ]; then
    echo "FAILED:$failed"
    [ $fix = 1 ] || echo "Run scripts/lint.sh --fix to apply the formatters."
    exit 1
fi
echo "All checks passed."
