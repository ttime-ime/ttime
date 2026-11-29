#!/bin/sh
# Regenerates the Vessel style's identity assets in macos/Resources from the logo
# source (visual_design/logos/logo-vessel.svg):
#
#   vessel-wordmark.pdf          tile, wordmark, rule and slogan (the About column)
#   vessel-wordmark-dark.pdf     the same with a light wordmark and slogan, for dark mode
#   vessel-tile.pdf              the red tile with the vessel alone
#   toolbar-logo-vessel.pdf      tile and wordmark, no slogan (toolbar, tight spaces)
#   toolbar-logo-vessel-dark.pdf the same with a light wordmark, for dark mode
#   icon-vessel.tiff             the input-source (menu bar) icon, 44 x 32 px at 144 dpi
#
# The cream backdrop in the source is dropped so the marks sit on any surface. Text is
# converted to outlines, so the PDFs do not need Arial at run time. Needs Inkscape and
# Pillow.
# Usage: scripts/export-vessel-assets.sh [path/to/logo-vessel.svg]
set -eu
cd "$(dirname "$0")/.."
SRC="${1:-../visual_design/logos/logo-vessel.svg}"
INK=/Applications/Inkscape.app/Contents/MacOS/inkscape
OUT=macos/Resources
TMP=$(mktemp -d)

python3 - "$SRC" "$TMP" <<'PY'
import re, sys
src, tmp = sys.argv[1], sys.argv[2]
s = open(src).read()

def drop_rect(svg, ident):
    out, n = re.subn(r'<rect\s[^>]*?id="%s"[^>]*?/>' % ident, '', svg, count=1, flags=re.S)
    assert n == 1, ident
    return out

def drop_text(svg, ident):
    out, n = re.subn(r'<text[^>]*?id="%s".*?</text>' % ident, '', svg, count=1, flags=re.S)
    assert n == 1, ident
    return out

def light_text(svg):
    # The black wordmark and slogan become the dark palette's cream.
    return svg.replace("fill:#000000", "fill:#efe8da")

s = drop_rect(s, "rect111")  # the cream backdrop
def write(name, svg):
    open(f"{tmp}/{name}.svg", "w").write(svg)

write("wordmark", s)
write("wordmark-dark", light_text(s))
bare = drop_rect(drop_text(s, "text110"), "rect110")
write("tile", drop_text(bare, "text109"))
# Without the slogan the wordmark is centred on the tile (it sits high to leave room).
bare = bare.replace('transform="scale(0.96816566,1.0328811)"',
                    'transform="translate(0,78) scale(0.96816566,1.0328811)"')
# Just the white vessel, for the menu-bar icon.
vessel = bare
for ident in ("circle1", "circle2", "rect1"):
    vessel, n = re.subn(r'<(circle|path)\s[^>]*?id="%s"[^>]*?/>' % ident, '', vessel, count=1, flags=re.S)
    assert n == 1, ident
write("vessel", drop_text(vessel, "text109"))
write("toolbar", bare)
write("toolbar-dark", light_text(bare))
PY

for pair in "wordmark:vessel-wordmark" "wordmark-dark:vessel-wordmark-dark" "tile:vessel-tile" "toolbar:toolbar-logo-vessel" \
  "toolbar-dark:toolbar-logo-vessel-dark"; do
  in=${pair%%:*}
  out=${pair#*:}
  "$INK" "$TMP/$in.svg" --export-type=pdf --export-text-to-path --export-area-drawing \
    --export-filename="$OUT/$out.pdf" >/dev/null 2>&1
  echo "wrote $OUT/$out.pdf"
done

# The menu-bar icon, in the same format as icon-colour.tiff: a wide red tile with the
# white vessel centred on it, full colour, no colour profile.
"$INK" "$TMP/vessel.svg" --export-type=png --export-area-drawing --export-width=512 \
  --export-filename="$TMP/vessel.png" >/dev/null 2>&1
python3 - "$TMP/vessel.png" "$OUT/icon-vessel.tiff" <<'PY'
import sys
from PIL import Image, ImageDraw
cup = Image.open(sys.argv[1]).convert("RGBA")
cup = cup.crop(cup.getbbox())
red = (0xA6, 0x2E, 0x2F, 255)
S = 8
W, H = 44 * S, 32 * S
tile = Image.new("RGBA", (W, H), (0, 0, 0, 0))
ImageDraw.Draw(tile).rounded_rectangle((0, 0, W - 1, H - 1), radius=7 * S, fill=red)
scale = (H * 0.66) / cup.height
cup = cup.resize((round(cup.width * scale), round(cup.height * scale)), Image.LANCZOS)
tile.alpha_composite(cup, ((W - cup.width) // 2, (H - cup.height) // 2))
im = tile.resize((44, 32), Image.LANCZOS)
im.info.pop("icc_profile", None)
im.save(sys.argv[2], format="TIFF", compression="raw", dpi=(144, 144), icc_profile=None)
print("wrote", sys.argv[2])
PY
rm -rf "$TMP"
