#!/bin/sh
# Regenerates the GreenTea style's identity assets in macos/Resources from the
# T-TIME(TM) logo source (visual_design/logos/logo-consumer.svg):
#
#   greentea-wordmark.pdf        tile, wordmark and slogan (the About column)
#   greentea-wordmark-dark.pdf   the same with a light wordmark and slogan, for dark mode
#   greentea-tile.pdf            the rounded-square teacup alone
#   toolbar-logo-greentea.pdf    tile and wordmark, no slogan (toolbar, tight spaces)
#   toolbar-logo-greentea-dark.pdf  the same with a light wordmark, for dark mode
#   icon-greentea.tiff           the input-source (menu bar) icon, 44 x 32 px at 144 dpi
#
# The cup in the source is a hole in the green tile; a white tile is put behind it so
# the cup stays white on any background. Text is converted to outlines, so the PDFs
# do not need Arial or Helvetica at run time. Needs Inkscape and Pillow.
# Usage: scripts/export-greentea-assets.sh [path/to/logo-consumer.svg]
set -eu
cd "$(dirname "$0")/.."
SRC="${1:-../visual_design/logos/logo-consumer.svg}"
INK=/Applications/Inkscape.app/Contents/MacOS/inkscape
OUT=macos/Resources
TMP=$(mktemp -d)

python3 - "$SRC" "$TMP" <<'PY'
import re, sys
src, tmp = sys.argv[1], sys.argv[2]
s = open(src).read()
# The hidden outline copy of an older logo: drop it so it never widens the drawing.
s, n = re.subn(r'<path\s+style="display:none[^>]*?/>', '', s, count=1, flags=re.S)
assert n == 1, "hidden outline path not found"
# A white tile behind the green one shows through the cup-shaped hole.
backing = ('<rect id="cupBacking" style="fill:#ffffff;stroke:none" x="-429.8" y="-114" '
           'width="315.3" height="316.4" rx="40" />')
s, n = re.subn(r'(<path\s+style="fill:#006341)', backing + r'\1', s, count=1)
assert n == 1, "tile path not found"

def drop(svg, ident):
    out, n = re.subn(r'<text[^>]*?id="%s".*?</text>' % ident, '', svg, count=1, flags=re.S)
    assert n == 1, ident
    return out

def write(name, svg):
    open(f"{tmp}/{name}.svg", "w").write(svg)

def light_text(svg):
    # Every <text> element's green fill becomes the dark palette's primary text colour.
    return re.sub(r'(<text[^>]*?style="[^"]*?)fill:#006341', r'\1fill:#eef5f0', svg, flags=re.S)

write("wordmark", s)
write("wordmark-dark", light_text(s))
write("tile", drop(drop(drop(s, "text6"), "text7"), "text2"))
# Without the slogan the wordmark is centred on the tile (it sits high to leave room).
bare = drop(s, "text2")
for ident in ("text6", "text7"):
    bare = bare.replace(f'id="{ident}"', f'id="{ident}" transform="translate(0,35.4)"')
write("toolbar", bare)
write("toolbar-dark", light_text(bare))
PY

for pair in "wordmark:greentea-wordmark" "wordmark-dark:greentea-wordmark-dark" "tile:greentea-tile" "toolbar:toolbar-logo-greentea" \
  "toolbar-dark:toolbar-logo-greentea-dark"; do
  in=${pair%%:*}
  out=${pair#*:}
  "$INK" "$TMP/$in.svg" --export-type=pdf --export-text-to-path --export-area-drawing \
    --export-filename="$OUT/$out.pdf" >/dev/null 2>&1
  echo "wrote $OUT/$out.pdf"
done

# The menu-bar icon, in the same format as icon-colour.tiff: a wide green tile with
# the white cup centred on it, full colour, no colour profile.
"$INK" "$TMP/tile.svg" --export-type=png --export-area-drawing --export-width=256 --export-height=256 \
  --export-filename="$TMP/tile.png" >/dev/null 2>&1
python3 - "$TMP/tile.png" "$OUT/icon-greentea.tiff" <<'PY'
import sys
from PIL import Image, ImageDraw
logo = Image.open(sys.argv[1]).convert("RGBA")
green = (0x00, 0x63, 0x41, 255)
# The cup is the white part inside the tile.
r, g, b, a = logo.split()
white = Image.merge("RGB", (r, g, b)).convert("L").point(lambda v: 255 if v > 200 else 0)
white = Image.composite(white, Image.new("L", logo.size, 0), a.point(lambda v: 255 if v > 200 else 0))
box = white.getbbox()
cup = Image.new("RGBA", logo.size, (255, 255, 255, 0))
cup.putalpha(white)
cup = cup.crop(box)
S = 8
W, H = 44 * S, 32 * S
tile = Image.new("RGBA", (W, H), (0, 0, 0, 0))
ImageDraw.Draw(tile).rounded_rectangle((0, 0, W - 1, H - 1), radius=8 * S, fill=green)
scale = (H * 0.86) / cup.height
cup = cup.resize((round(cup.width * scale), round(cup.height * scale)), Image.LANCZOS)
tile.alpha_composite(cup, ((W - cup.width) // 2, (H - cup.height) // 2))
im = tile.resize((44, 32), Image.LANCZOS)
im.info.pop("icc_profile", None)
im.save(sys.argv[2], format="TIFF", compression="raw", dpi=(144, 144), icc_profile=None)
print("wrote", sys.argv[2])
PY
rm -rf "$TMP"
