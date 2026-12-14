#!/usr/bin/env python3
"""The README's community-milestone banner (docs/images/thanks-<n>.jpg and .es.jpg), 2400x720.

    python3 tools/art/milestone_banner.py <fonts dir> <number> <out dir>

<fonts dir> holds Barlow Condensed (SIL Open Font License 1.1, not included in this repository) as
barlow-condensed-900-italic.woff2 and barlow-condensed-700.woff2 (or .ttf). Needs Pillow and fontTools
(with brotli, for .woff2).
"""
import io
import os
import sys

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 2400, 720
RED = (225, 29, 46)
DARK_RED = (150, 18, 30)
WHITE = (255, 255, 255)
GRAY = (196, 199, 205)

TEXT = {
    "en": dict(kicker="COMMUNITY MILESTONE", big="{n:,}+", word="DOWNLOADS", tail="AND COUNTING", thanks="THANK YOU!",
               body=["To everyone who played the port, tested it on their console,",
                     ("reported a bug with their ", "log.txt", " or shared it: this milestone"), "is yours."],
               chips=["PLAYED", "TESTED", "REPORTED", "SHARED"]),
    "es": dict(kicker="UN LOGRO DE LA COMUNIDAD", big="{n}+", word="DESCARGAS", tail="Y CONTANDO", thanks="¡GRACIAS!",
               body=["A todos los que jugaron el port, lo probaron en su consola,",
                     ("reportaron un error con su ", "log.txt", " o lo compartieron: este"), "logro es de ustedes."],
               chips=["JUGARON", "PROBARON", "REPORTARON", "COMPARTIERON"]),
}


def font(dirname, base, size):
    for ext in (".ttf", ".woff2"):
        p = os.path.join(dirname, base + ext)
        if os.path.isfile(p):
            if ext == ".ttf":
                return ImageFont.truetype(p, size)
            f = TTFont(p)
            f.flavor = None
            b = io.BytesIO()
            f.save(b)
            b.seek(0)
            return ImageFont.truetype(b, size)
    sys.exit(f"{base} not found in {dirname}")


def spaced(draw, x, y, text, f, fill, gap):
    for ch in text:
        draw.text((x, y), ch, font=f, fill=fill)
        x += draw.textlength(ch, font=f) + gap


def banner(fonts, n, lang):
    t = TEXT[lang]
    heavy = lambda s: font(fonts, "barlow-condensed-900-italic", s)
    bold = lambda s: font(fonts, "barlow-condensed-700", s)
    img = Image.new("RGB", (W, H), (14, 15, 19))
    d = ImageDraw.Draw(img)
    # a soft light at the top left
    glow = Image.new("L", (W, H), 0)
    ImageDraw.Draw(glow).ellipse((-500, -600, 1300, 700), fill=60)
    img.paste((30, 34, 44), mask=glow.filter(ImageFilter.GaussianBlur(220)))
    # checkered flag on the right, fading in
    check = Image.new("RGB", (W, H), (14, 15, 19))
    cd = ImageDraw.Draw(check)
    s = 64
    for yy in range(0, H, s):
        for xx in range(1300, W, s):
            if (xx // s + yy // s) % 2 == 0:
                cd.polygon([(xx + 18, yy), (xx + s + 18, yy), (xx + s, yy + s), (xx, yy + s)], fill=(27, 29, 34))
    mask = Image.linear_gradient("L").rotate(90).resize((W, H))
    img.paste(check, mask=mask.point(lambda v: int(max(0, v - 90) * 1.4)))
    d = ImageDraw.Draw(img)
    # the two red stripes
    d.polygon([(1420, 0), (1448, 0), (1272, H), (1244, H)], fill=RED)
    d.polygon([(1462, 0), (1474, 0), (1300, H), (1288, H)], fill=DARK_RED)
    d.rectangle((0, H - 12, W, H), fill=RED)
    # speed lines
    for y0, x1, a in [(275, 1280, 70), (292, 1235, 50), (392, 1085, 90), (448, 910, 60), (488, 1290, 45), (512, 990, 55)]:
        d.rectangle((420, y0, x1, y0 + 3), fill=(RED[0] * a // 255 + 14, RED[1] * a // 255 + 15, RED[2] * a // 255 + 19))
    # kicker
    spaced(d, 120, 98, t["kicker"], bold(34), RED, 13)
    # the number with red trails behind it
    big = t["big"].format(n=n)
    num, plus = big[:-1], big[-1]
    fb = heavy(330)
    x, y = 140, 160
    for k, col in [(3, (52, 14, 20)), (2, (78, 16, 25)), (1, (105, 19, 30))]:
        d.text((x - 12 * k, y + 2 * k), num, font=fb, fill=col)
    d.text((x, y), num, font=fb, fill=WHITE)
    nx = x + d.textlength(num, font=fb) + 10
    plus_layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(plus_layer).text((nx - 6, y + 20), plus, font=heavy(270), fill=RED + (255,))
    halo = plus_layer.filter(ImageFilter.GaussianBlur(18))
    img.paste(halo, (0, 0), halo)
    img.paste(plus_layer, (0, 0), plus_layer)
    d = ImageDraw.Draw(img)
    # DOWNLOADS and counting
    fw = heavy(128)
    d.text((118, 512), t["word"], font=fw, fill=RED)
    tx = 118 + d.textlength(t["word"], font=fw) + 26
    d.text((tx, 568), t["tail"], font=heavy(62), fill=WHITE)
    # the right side
    d.text((1475, 110), t["thanks"], font=heavy(170), fill=WHITE)
    fbody = bold(40)
    for i, line in enumerate(t["body"]):
        yy = 312 + i * 55
        if isinstance(line, tuple):
            xx = 1470
            for j, part in enumerate(line):
                d.text((xx, yy), part, font=fbody, fill=WHITE if j == 1 else GRAY)
                xx += d.textlength(part, font=fbody)
        else:
            d.text((1470, yy), line, font=fbody, fill=GRAY)
    fc = bold(30)
    xx = 1470
    for i, c in enumerate(t["chips"]):
        w = d.textlength(c, font=fc) + 2 * 3 * len(c) // len(c) + 40
        box = (xx, 508, xx + w, 566)
        if i == 0:
            d.rounded_rectangle(box, 4, fill=RED)
        else:
            d.rounded_rectangle(box, 4, outline=(90, 92, 98), width=2)
        spaced(d, xx + 20, 520, c, fc, WHITE, 3)
        xx += w + 14
    return img


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    fonts, n, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    for lang, suffix in (("en", ""), ("es", ".es")):
        p = os.path.join(out, f"thanks-{n}{suffix}.jpg")
        banner(fonts, n, lang).save(p, quality=92)
        print(p)


if __name__ == "__main__":
    main()
