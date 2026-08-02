"""
One-off script: builds daemon/gui/resources/icon.ico (16/32/48/256 px) from
imgs/expr_idle.png. Run it once and commit the resulting .ico — the
packaging task depends on this exact path existing.

IMPORTANT: every imgs/expr_*.png is actually a 4-column x 2-row sprite
sheet of animation frames on a solid black background, not a single
ready-to-use image (confirmed by inspection: expr_idle.png is 1774x887 =
4x2 cells of ~443x443 each). Using the whole sheet as an icon would show
all 8 tiny frames at once, badly squashed. This script extracts just the
top-left cell (frame 0 - the plain "rest" pose in every sheet we
sampled) and only uses that as the icon source. It also chroma-keys the
sheet's solid black background to transparent so the icon isn't a black
square.

Usage (from anywhere):
    python daemon/gui/resources/generate_icon.py
"""

import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE_PNG = os.path.abspath(os.path.join(HERE, "..", "..", "..", "imgs", "expr_idle.png"))
OUTPUT_ICO = os.path.join(HERE, "icon.ico")

SIZES = [(16, 16), (32, 32), (48, 48), (256, 256)]

# Sprite sheet layout shared by every imgs/expr_*.png (see gui/main_window.py's
# identical constants, used to crop the same first frame for on-screen display).
SPRITE_COLS = 4
SPRITE_ROWS = 2
SPRITE_INSET = 3  # trims the sheet's thin white cell-separator lines
BLACK_THRESHOLD = 24  # chroma-key: pixels with R,G,B all below this become transparent


def _extract_first_frame(img):
    w, h = img.size
    cell_w = w // SPRITE_COLS
    cell_h = h // SPRITE_ROWS
    box = (SPRITE_INSET, SPRITE_INSET, cell_w - SPRITE_INSET, cell_h - SPRITE_INSET)
    return img.crop(box)


def _chroma_key_black(img):
    """Turns the sheet's solid black background transparent. This also makes
    each face's black eye cutouts transparent, which matches how they read
    in the original sheet (black eyes on a black background = "background
    showing through") instead of turning into an unintended solid black
    patch once cropped onto a real (non-black) background."""
    rgba = img.convert("RGBA")
    pixels = rgba.load()
    w, h = rgba.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = pixels[x, y]
            if r < BLACK_THRESHOLD and g < BLACK_THRESHOLD and b < BLACK_THRESHOLD:
                pixels[x, y] = (r, g, b, 0)
    return rgba


def main():
    if not os.path.isfile(SOURCE_PNG):
        print(f"Source PNG not found: {SOURCE_PNG}")
        sys.exit(1)

    sheet = Image.open(SOURCE_PNG).convert("RGBA")
    frame = _extract_first_frame(sheet)
    frame = _chroma_key_black(frame)
    frame.save(OUTPUT_ICO, format="ICO", sizes=SIZES)
    print(f"Wrote {OUTPUT_ICO} with sizes {SIZES} (cropped from {SOURCE_PNG}'s first sprite frame)")


if __name__ == "__main__":
    main()
