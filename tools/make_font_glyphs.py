"""Makes a font of pictures for an addon's font_load (docs/ADDONS.md, "Fonts") from a font file you may share.

One PNG per character (ASCII 33-126): a filled letter with a black outline and a drop shadow, in white (w_) and gold (g_).
metrics.txt holds the layout: "font <capPx> <pad> <height> <baseline>", then "c <code> <advance> <width>" per character,
then "k <a> <b> <adjust>" for kerned pairs. All values are pixels of the PNGs. Check the font's licence first: many don't
let you put its letters in a program.
Run: python tools/make_font_glyphs.py <font.ttf or .otf> <output folder>
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

SIZE = 128
STROKE = 7
SHADOW = 5
PAD = STROKE + SHADOW + 2
SETS = {"w": (255, 255, 255), "g": (255, 211, 107)}
if len(sys.argv) != 3:
    sys.exit(__doc__)
FONT, OUT = sys.argv[1], sys.argv[2]


def main():
    font = ImageFont.truetype(FONT, SIZE)
    ascent, descent = font.getmetrics()
    height = ascent + descent + PAD * 2
    baseline = PAD + ascent
    cap = font.getbbox("H", anchor="ls")
    cap_px = -cap[1]
    os.makedirs(OUT, exist_ok=True)
    chars = [chr(c) for c in range(33, 127)]
    lines = [f"font {cap_px} {PAD} {height} {baseline}", f"c 32 {font.getlength(' '):.2f} 0"]
    for ch in chars:
        adv = font.getlength(ch)
        box = font.getbbox(ch, anchor="ls", stroke_width=STROKE)
        width = int(max(adv, box[2]) + PAD * 2 + 1)
        lines.append(f"c {ord(ch)} {adv:.2f} {width}")
        for name, fill in SETS.items():
            img = Image.new("RGBA", (width, height), (0, 0, 0, 0))
            shadow = Image.new("RGBA", (width, height), (0, 0, 0, 0))
            ImageDraw.Draw(shadow).text((PAD + SHADOW * 0.6, baseline + SHADOW), ch, font=font, anchor="ls",
                                        fill=(0, 0, 0, 150), stroke_width=STROKE, stroke_fill=(0, 0, 0, 150))
            img.alpha_composite(shadow)
            ImageDraw.Draw(img).text((PAD, baseline), ch, font=font, anchor="ls", fill=fill + (255,),
                                     stroke_width=STROKE, stroke_fill=(0, 0, 0, 255))
            img.save(os.path.join(OUT, f"{name}_{ord(ch):03d}.png"), optimize=True)
    pairs = [c for c in chars if c.isalnum()]
    for a in pairs:
        for b in pairs:
            k = font.getlength(a + b) - font.getlength(a) - font.getlength(b)
            if abs(k) >= 0.5:
                lines.append(f"k {ord(a)} {ord(b)} {k:.2f}")
    with open(os.path.join(OUT, "metrics.txt"), "w", encoding="ascii") as f:
        f.write("\n".join(lines) + "\n")

    # A preview for checking by eye.
    text = "MAIN MENU  Vehicle Spawner  HOLIDAY EDITION"
    prev = Image.new("RGBA", (int(font.getlength(text)) + PAD * 4, height + 20), (10, 7, 19, 255))
    x = PAD
    for i, ch in enumerate(text):
        if ch != " ":
            set_ = "g" if i >= text.index("HOLIDAY") else "w"
            prev.alpha_composite(Image.open(os.path.join(OUT, f"{set_}_{ord(ch):03d}.png")), (int(x - PAD), 10))
        x += font.getlength(ch)
    prev.save(os.path.join(OUT, "preview.png"))


if __name__ == "__main__":
    main()
