#!/usr/bin/env python3
"""Render a TTF into a gint font (a folder of grid PNGs, one per Unicode block).

    mkfont.py <font.ttf> <pixel-size> <out-dir> [--preview file.png]

The folder is converted by fxconv (charset: unicode). Each cell holds one
glyph: black = ink, light grey = the glyph's advance box (fxconv trims on
white only, so the grey keeps spacing and the width of the space), white =
unused. Prints the grid size to put in the fxconv parameters.
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

# (first code point, cell count). Counts are multiples of 16.
BLOCKS = [
    (0x0020, 96),    # ASCII
    (0x00A0, 96),    # Latin-1: ± ² ³ ° × ÷ µ ½ and accents
    (0x0390, 64),    # Greek: α β γ θ λ μ π σ φ ω Δ Σ Ω
    (0x2190, 16),    # arrows: ← ↑ → ↓
    (0x2200, 112),   # maths: ∈ ∑ √ ∞ ∫ ≈ ≠ ≤ ≥
]
COLS = 16
GREY = (170, 170, 170)


def main(argv):
    if len(argv) < 4:
        print(__doc__)
        return 1
    ttf, size, out = argv[1], int(argv[2]), argv[3]
    preview = argv[argv.index("--preview") + 1] if "--preview" in argv else None

    font = ImageFont.truetype(ttf, size)
    ascent, descent = font.getmetrics()
    height = ascent + descent
    chars = [chr(start + i) for start, n in BLOCKS for i in range(n)]

    def advance(ch):
        return max(1, int(round(font.getlength(ch))))

    def render(ch):
        im = Image.new("L", (size * 3, height), 255)
        d = ImageDraw.Draw(im)
        d.fontmode = "1"
        d.text((0, 0), ch, font=font, fill=0)
        return im.tobytes()

    notdef = render("￿")

    def has_glyph(ch):
        if ch.isspace() or ord(ch) in (0x7F, 0xA0, 0xAD):
            return False
        # A missing glyph renders as the font's .notdef box
        return render(ch) != notdef

    width = max(advance(c) for c in chars)
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):
        if f.startswith("U+") and f.endswith(".png"):
            os.remove(os.path.join(out, f))

    missing = 0
    for start, n in BLOCKS:
        rows = n // COLS
        img = Image.new("RGB", (COLS * width, rows * height), (255, 255, 255))
        draw = ImageDraw.Draw(img)
        draw.fontmode = "1"   # no anti-aliasing: gint fonts are 1-bit
        for i in range(n):
            ch = chr(start + i)
            x, y = (i % COLS) * width, (i // COLS) * height
            if ch == " " or ord(ch) == 0xA0:
                w = advance(" ")
            elif not has_glyph(ch):
                missing += 1
                w = 1
                draw.rectangle([x, y, x + w - 1, y + height - 1], fill=GREY)
                continue
            else:
                w = advance(ch)
            cell = Image.new("RGB", (width, height), (255, 255, 255))
            cd = ImageDraw.Draw(cell)
            cd.fontmode = "1"
            cd.rectangle([0, 0, w - 1, height - 1], fill=GREY)
            cd.text((0, 0), ch, font=font, fill=(0, 0, 0))
            img.paste(cell, (x, y))
        img.save(os.path.join(out, "U+%04X.png" % start))

    print(f"{out}: grid.size:{width}x{height} height:{height} "
          f"({len(chars) - missing} glyphs, {missing} blank)")

    if preview:
        lines = ["The quick brown fox jumps over 0123456789",
                 "x² + 3x − 4 ≤ 0,  θ = π/3,  √2 ≈ 1.414",
                 "α β γ Δ Σ λ μ σ ω  ∫ ∑ ∞ ≠ ≥ → ± × ÷ °"]
        im = Image.new("RGB", (396, len(lines) * (height + 2) + 4), (255, 255, 255))
        d = ImageDraw.Draw(im)
        d.fontmode = "1"
        for k, line in enumerate(lines):
            d.text((4, 2 + k * (height + 2)), line, font=font, fill=(0, 0, 0))
        im.save(preview)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
