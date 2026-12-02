#!/usr/bin/env bash
# Checks the interface catalogue against the code that uses it.
#   - every L("key") (macOS), ttime_tr("key") / ttime_trf("key", ...) (Linux) and TT("key") /
#     ttime_i18n::Tr("key") / ttime_i18n::Trf("key", ...) (Windows) must be a key
#     in en.po (an error);
#   - every key in en.po must be used somewhere (an error, so dead text is removed).
# A key counts as used when it appears as a string literal in the sources (a table of keys is
# fine). The dictionary page (assets/dictionary, and the Windows copy) uses t("key"). Keys the core uses (diagnostic.*, stacker.error.*, stacker.hint.*, dictionary.section.*)
# are read from its Rust as literals. A key written as L("prefix." + x) counts as using every key that starts with "prefix.".
set -euo pipefail
cd "$(dirname "$0")/.."

po=crates/ttime-core/data/i18n/en.po
src=(macos/Sources macos/tools/Sources linux windows)
pages=(assets/dictionary windows/panel/assets)

defined=$(grep -E '^msgid "[^"]+"' "$po" | sed -E 's/^msgid "(.*)"$/\1/' | sort -u)
used=$(
    {
        grep -rhoE '\bL\("[a-z0-9._]+"' "${src[@]}" --include='*.swift'
        grep -rhoE 'ttime_trf?\("[a-z0-9._]+"' "${src[@]}" --include='*.c' --include='*.cpp' --include='*.h'
        grep -rhoE '\bTT\("[a-z0-9._]+"|ttime_i18n::Trf?\("[a-z0-9._]+"' "${src[@]}" --include='*.cpp' --include='*.h'
        # The shared dictionary page asks for text with t("key").
        grep -rhoE '\bt\("[a-z0-9._]+"' "${pages[@]}" --include='*.html'
        # The core names its keys as literals (tr, tr_args, Diagnostic::new). Keys of these
        # areas are checked; other string literals in Rust are not keys.
        grep -rhoE '"(diagnostic|stacker\.(error|hint)|dictionary\.section)\.[a-z0-9._]+"' crates/ttime-core/src --include='*.rs' | tr -d '"'
    } | sed -E 's/^[A-Za-z0-9_:]+\("(.*)"$/\1/' | sort -u
)
literals=$(grep -rhoE '"[a-z][a-z0-9._]*"' "${src[@]}" "${pages[@]}" --include='*.swift' --include='*.c' --include='*.cpp' --include='*.h' --include='*.html' | tr -d '"' | sort -u)

status=0

missing=$(comm -13 <(printf '%s\n' "$defined") <(printf '%s\n' "$used") | grep -v '\.$' || true)
if [ -n "$missing" ]; then
    echo "Keys used in code but missing from $po:" >&2
    printf '%s\n' "$missing" | sed 's/^/  /' >&2
    status=1
fi

prefixes=$(printf '%s\n' "$used" | grep '\.$' || true)
unused=""
while IFS= read -r key; do
    printf '%s\n' "$used" | grep -qxF "$key" && continue
    printf '%s\n' "$literals" | grep -qxF "$key" && continue
    hit=0
    for p in $prefixes; do
        case "$key" in "$p"*) hit=1 ;; esac
    done
    [ $hit -eq 1 ] || unused+="$key"$'\n'
done <<<"$defined"
if [ -n "$unused" ]; then
    echo "Keys in $po that nothing uses yet (remove them, or use them):" >&2
    printf '%s\n' "$unused" | sed 's/^/  /' >&2
    status=1
fi

[ $status -eq 0 ] && echo "i18n: $(printf '%s\n' "$defined" | wc -l | tr -d ' ') keys, all used and defined."
exit $status
