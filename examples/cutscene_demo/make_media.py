#!/usr/bin/env python3
"""Draws the pictures of this example: the emblem and the little film. Everything is drawn here, nothing is taken from elsewhere.

    python3 examples/cutscene_demo/make_media.py      (needs Pillow)
"""
import math
import pathlib

from PIL import Image, ImageDraw, ImageFilter

here = pathlib.Path(__file__).parent / "pictures"
(here / "dawn").mkdir(parents=True, exist_ok=True)
S = 4  # drawn larger, then made smaller: smooth edges


def emblem():
    w, h = 512 * S, 256 * S
    image = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(image)
    gold, dark = (232, 190, 96, 255), (40, 30, 26, 255)
    d.polygon([(x * S, y * S) for x, y in ((176, 24), (336, 24), (336, 140), (256, 232), (176, 140))], fill=gold)
    d.polygon([(x * S, y * S) for x, y in ((186, 34), (326, 34), (326, 136), (256, 217), (186, 136))], fill=dark)
    d.pieslice([216 * S, 60 * S, 296 * S, 140 * S], 180, 360, fill=gold)
    d.rectangle([216 * S, 100 * S, 296 * S, 160 * S], fill=gold)
    for x in (230, 252, 274):
        d.rectangle([x * S, 70 * S, (x + 7) * S, 160 * S], fill=dark)
    for y in (96, 126):
        d.rectangle([216 * S, y * S, 296 * S, (y + 6) * S], fill=dark)
    for side in (-1, 1):
        d.line([((256 + side * 96) * S, 120 * S), ((256 + side * 230) * S, 120 * S)], fill=gold, width=4 * S)
    image.resize((512, 256), Image.LANCZOS).save(here / "emblem.png", optimize=True)


def dawn(frames=40, w=480, h=270):
    def mix(a, b, t):
        return tuple(int(a[k] + (b[k] - a[k]) * t) for k in range(3))
    for i in range(frames):
        t = i / (frames - 1)
        image = Image.new("RGB", (w, h))
        d = ImageDraw.Draw(image)
        top, low = mix((14, 18, 44), (96, 140, 196), t), mix((40, 34, 70), (250, 190, 120), t)
        for y in range(h):
            d.line([(0, y), (w, y)], fill=mix(top, low, y / h))
        sun = 216 - 96 * t
        glow = Image.new("RGB", (w, h))
        ImageDraw.Draw(glow).ellipse([300 - 70, sun - 70, 300 + 70, sun + 70], fill=mix((40, 20, 10), (150, 100, 40), t))
        image = Image.blend(image, Image.composite(glow.filter(ImageFilter.GaussianBlur(28)), image, Image.new("L", (w, h), 255)), .25)
        d = ImageDraw.Draw(image)
        d.ellipse([300 - 20, sun - 20, 300 + 20, sun + 20], fill=mix((210, 110, 70), (255, 236, 180), t))
        for layer, (base, tone) in enumerate((((178), (52, 58, 84)), ((204), (34, 44, 50)), ((232), (18, 24, 24)))):
            shift = -t * (8 + 14 * layer)
            points = [(0, h)] + [(x, base + 13 * math.sin((x - shift) * (.011 + .006 * layer) + 2.1 * layer) + 6 * math.sin((x - shift) * .037 + layer)) for x in range(0, w + 8, 8)] + [(w, h)]
            d.polygon(points, fill=mix(tone, tuple(min(255, c + 40) for c in tone), t))
        for k in range(5):  # birds
            x, y = 90 + 34 * k + 120 * t, 80 + 9 * ((k * 7) % 5) - 20 * t
            beat = 5 * math.sin(i * 1.3 + k * 1.7)
            d.line([(x - 7, y - beat), (x, y), (x + 7, y - beat)], fill=(16, 18, 26), width=2)
        image.save(here / "dawn" / f"{i + 1:03d}.jpg", quality=82)


emblem()
dawn()
