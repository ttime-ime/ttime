#!/bin/sh
# TEMPORARY: swaps the pink boba-cup icons for the killme tile until the real icon is
# drawn. Each original is kept beside its replacement under a -bubblegum name (made
# once; never overwritten), and scripts/export-input-icon.sh still regenerates the
# pink ones. To go back: copy each *-bubblegum file over its replacement.
#
#   macos/installer/logo.png, background.png   the installer's pages and window background
#   macos/Resources/AppIcon.icns               the app icon (T-Time.app, T-Time Tools)
#   windows/settings/assets/ttime.ico          the Windows exe, installer and language-bar icon
#
# The menu-bar icon needs no swap: build-macos.sh now ships icon-killme.tiff
# (scripts/export-killme-assets.sh). Needs Inkscape, Pillow and iconutil.
# Usage: scripts/export-killme-icons.sh [path/to/visual_design]
set -eu
cd "$(dirname "$0")/.."
VD="${1:-../visual_design}"
INK=/Applications/Inkscape.app/Contents/MacOS/inkscape
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

python3 - "$VD/logos/logo-killme.svg" "$TMP/tile.svg" <<'PY'
import re, sys
s = open(sys.argv[1]).read()
s, n = re.subn(r'<text[^>]*?id="text2".*?</text>', '', s, count=1, flags=re.S)  # the slogan
assert n == 1
open(sys.argv[2], "w").write(s)
PY
"$INK" "$TMP/tile.svg" --export-type=png --export-area-drawing --export-width=3000 \
  --export-filename="$TMP/full.png" >/dev/null 2>&1

python3 - "$TMP" <<'PY'
import os, shutil, sys
from PIL import Image
tmp = sys.argv[1]
full = Image.open(f"{tmp}/full.png").convert("RGBA")
full = full.crop(full.getbbox())
tile = full.crop((0, 0, full.height, full.height))   # the square tile is the left end
tile = tile.crop(tile.getbbox())

def keep(path):
    base, ext = os.path.splitext(path)
    backup = f"{base}-bubblegum{ext}"
    if not os.path.exists(backup):
        shutil.copy2(path, backup)

def sized(px, fill=1.0):
    out = Image.new("RGBA", (px, px), (0, 0, 0, 0))
    t = tile.resize((round(px * fill), round(px * fill)), Image.LANCZOS)
    out.alpha_composite(t, ((px - t.width) // 2, (px - t.height) // 2))
    return out

for p, px in (("macos/installer/logo.png", 256), ("macos/installer/background.png", 72)):
    keep(p)
    sized(px).save(p, optimize=True)

keep("windows/settings/assets/ttime.ico")
sized(256).save("windows/settings/assets/ttime.ico", format="ICO",
                sizes=[(16, 16), (32, 32), (48, 48), (256, 256)])

# The macOS app icon: the tile at 80% of the canvas, as the system's own icons sit.
iconset = f"{tmp}/AppIcon.iconset"
os.makedirs(iconset)
for base in (16, 32, 128, 256, 512):
    for scale in (1, 2):
        name = f"icon_{base}x{base}{'@2x' if scale == 2 else ''}.png"
        sized(base * scale, 0.8).save(f"{iconset}/{name}")
keep("macos/Resources/AppIcon.icns")
PY
iconutil --convert icns "$TMP/AppIcon.iconset" --output macos/Resources/AppIcon.icns
echo "wrote the killme icons (originals kept as *-bubblegum)"
