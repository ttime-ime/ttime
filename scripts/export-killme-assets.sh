#!/bin/sh
# Regenerates the killme style's artwork from the sources in visual_design/:
#
#   logos/logo-killme.svg     tile, wordmark and slogan
#   app/settings-killme.png   the About picture
#   app/stacker-killme.png    the Stacker picture
#   app/symbols-killme.png    the Symbols banner
#
# killme looks like Brutalist in every respect (colours, shapes, type, layout); only
# these pictures and the logo differ. Output:
#
#   macos/Resources    toolbar-logo-killme(.png, -dark.png)  tile and wordmark, 739 x 200
#                      about-killme.webp                      1254 x 1254
#                      stacker-art-killme.png                 872 x 960
#                      symbols-killme.png                     1600 x 533
#                      icon-killme.tiff                       the menu-bar icon, 44 x 32 at 144 dpi
#   windows/...        the same logos and pictures (about as an 800 x 800 JPEG)
#   linux/settings/assets/about-killme.jpg
#
# The slogan is left out of the toolbar logo, as it is for the other styles. The dark
# logo has a lighter green wordmark. Needs Inkscape and Pillow.
# Usage: scripts/export-killme-assets.sh [path/to/visual_design]
set -eu
cd "$(dirname "$0")/.."
VD="${1:-../visual_design}"
INK=/Applications/Inkscape.app/Contents/MacOS/inkscape
MAC=macos/Resources
WIN=windows
TMP=$(mktemp -d)

python3 - "$VD/logos/logo-killme.svg" "$TMP" <<'PY'
import re, sys
src, tmp = sys.argv[1], sys.argv[2]
s = open(src).read()
# The slogan ("APP DESC. OF SIMILAR LENGTH"): the toolbar logo is the tile and the name.
s, n = re.subn(r'<text[^>]*?id="text2".*?</text>', '', s, count=1, flags=re.S)
assert n == 1, "slogan text not found"
open(f"{tmp}/toolbar.svg", "w").write(s)
# The wordmark's #006341 green is too dark on a dark bar.
assert "fill:#006341" in s
open(f"{tmp}/toolbar-dark.svg", "w").write(s.replace("fill:#006341", "fill:#7ed8b0"))
PY

for n in toolbar toolbar-dark; do
  "$INK" "$TMP/$n.svg" --export-type=png --export-area-drawing --export-width=3000 \
    --export-filename="$TMP/$n.png" >/dev/null 2>&1
done

python3 - "$TMP" "$VD/app" "$MAC" "$WIN" <<'PY'
import sys
from PIL import Image
tmp, app, mac, win = sys.argv[1:5]
Image.MAX_IMAGE_PIXELS = None

def rgb(path):
    im = Image.open(path)
    if im.mode == "RGBA":
        bg = Image.new("RGB", im.size, (255, 255, 255))
        bg.paste(im, mask=im.getchannel("A"))
        return bg
    return im.convert("RGB")

def fit_canvas(path, w, h, margin=0.04):
    im = Image.open(path).convert("RGBA")
    im = im.crop(im.getbbox())
    scale = min(w * (1 - 2 * margin) / im.width, h * (1 - 2 * margin) / im.height)
    im = im.resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS)
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    out.alpha_composite(im, ((w - im.width) // 2, (h - im.height) // 2))
    return out

# Toolbar logos: the brutalist canvas, 739 x 200.
for name in ("toolbar", "toolbar-dark"):
    suffix = "-dark" if name.endswith("dark") else ""
    out = fit_canvas(f"{tmp}/{name}.png", 739, 200)
    for d in (mac, f"{win}/toolbar/assets"):
        out.save(f"{d}/toolbar-logo-killme{suffix}.png", optimize=True)

# The About picture.
about = rgb(f"{app}/settings-killme.png")
about.resize((1254, 1254), Image.LANCZOS).save(f"{mac}/about-killme.webp", quality=88, method=6)
small = about.resize((800, 800), Image.LANCZOS)
small.save(f"{win}/settings/assets/about-killme.jpg", quality=90, optimize=True)
small.save("linux/settings/assets/about-killme.jpg", quality=90, optimize=True)

# The Stacker and Symbols pictures, at the sizes of the other styles' pictures.
for src, dst, size in (("stacker-killme.png", "stacker-art-killme.png", (872, 960)),
                       ("symbols-killme.png", "symbols-killme.png", (1600, 533))):
    im = rgb(f"{app}/{src}").resize(size, Image.LANCZOS)
    for d in (mac, f"{win}/panel/assets"):
        im.save(f"{d}/{dst}", optimize=True)

# The menu-bar icon: the tile alone, centred in the 44 x 32 icon.
S = 8
tile = Image.open(f"{tmp}/toolbar.png").convert("RGBA")
tile = tile.crop(tile.getbbox())
tile = tile.crop((0, 0, tile.height, tile.height))  # the square tile is the left end
tile = tile.crop(tile.getbbox())
H = 32 * S
tile = tile.resize((H, H), Image.LANCZOS)
icon = Image.new("RGBA", (44 * S, H), (0, 0, 0, 0))
icon.alpha_composite(tile, ((44 * S - H) // 2, 0))
icon = icon.resize((44, 32), Image.LANCZOS)
icon.info.pop("icc_profile", None)
icon.save(f"{mac}/icon-killme.tiff", format="TIFF", compression="raw", dpi=(144, 144), icc_profile=None)
print("wrote the killme assets")
PY
rm -rf "$TMP"
