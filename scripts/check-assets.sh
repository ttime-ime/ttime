#!/usr/bin/env bash
# Checks docs/reference/asset-provenance.tsv against the tracked images, icons and fonts
# (issue #53). Errors:
#   - a tracked asset with no row (add a row: who made it, how, when, under what licence);
#   - a row for a file that is not tracked (delete the row);
#   - a row with no author or no licence (write "unknown" if it is, so the gap is explicit);
#   - a row whose copy_of file is missing, or whose bytes differ from it.
# Not covered: experiments/ (not part of a release; make-source-tarball.sh leaves it out).
set -euo pipefail
cd "$(dirname "$0")/.."

table=docs/reference/asset-provenance.tsv
ext='\.(png|jpe?g|webp|icns|ico|svg|pdf|tiff?|gif|ttf|otf|woff2?)$'
status=0

tracked=$(git ls-files | grep -Ei "$ext" | grep -v '^experiments/' | sort -u)
rows=$(grep -v '^#' "$table" | tail -n +2 | cut -f1 | sort -u)

missing=$(comm -23 <(printf '%s\n' "$tracked") <(printf '%s\n' "$rows"))
if [ -n "$missing" ]; then
    echo "Tracked assets with no row in $table:" >&2
    printf '%s\n' "$missing" | sed 's/^/  /' >&2
    status=1
fi

stale=$(comm -13 <(printf '%s\n' "$tracked") <(printf '%s\n' "$rows"))
if [ -n "$stale" ]; then
    echo "Rows in $table for files that are not tracked:" >&2
    printf '%s\n' "$stale" | sed 's/^/  /' >&2
    status=1
fi

# Columns: path kind style author method created git_added licence derived_from copy_of ...
header=$(grep -v '^#' "$table" | head -n 1)
col() { printf '%s\n' "$header" | tr '\t' '\n' | grep -nx "$1" | cut -d: -f1; }
c_author=$(col author)
c_licence=$(col licence)
c_copy=$(col copy_of)

while IFS=$'\t' read -r path author licence copy; do
    if [ -z "$author" ] || [ -z "$licence" ]; then
        echo "Row without an author or a licence: $path" >&2
        status=1
    fi
    if [ -n "$copy" ]; then
        if [ ! -f "$copy" ]; then
            echo "copy_of file is missing for $path: $copy" >&2
            status=1
        elif [ -f "$path" ] && [ "$(git hash-object "$path")" != "$(git hash-object "$copy")" ]; then
            echo "$path is not a byte-for-byte copy of $copy" >&2
            status=1
        fi
    fi
done < <(grep -v '^#' "$table" | tail -n +2 | awk -F'\t' -v a="$c_author" -v l="$c_licence" -v c="$c_copy" '{print $1 "\t" $a "\t" $l "\t" $c}')

if [ "$status" -eq 0 ]; then
    echo "assets: $(printf '%s\n' "$tracked" | wc -l | tr -d ' ') tracked assets, all in $table"
fi
exit "$status"
