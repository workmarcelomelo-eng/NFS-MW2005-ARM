#!/usr/bin/env python3
"""Desenha montador/icone.ico (precisa do Pillow): um velocímetro dentro de um chip. Desenho próprio, sem marca do jogo."""
import math
import os

from PIL import Image, ImageDraw

DARK, AMBER, LIGHT, RED = (20, 23, 26, 255), (245, 179, 36, 255), (233, 236, 239, 255), (232, 72, 58, 255)
BIG = 1024


def draw(size):
    small = size <= 24                # few pixels: only the chip, the arc and the needle
    im = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    edge = 60 if small else 110
    if not small:                     # the chip's legs
        for i in range(4):
            a = 262 + i * 167 - 30
            for box in ((a, 20, a + 60, 200), (a, BIG - 200, a + 60, BIG - 20), (20, a, 200, a + 60), (BIG - 200, a, BIG - 20, a + 60)):
                d.rounded_rectangle(box, 24, fill=AMBER)
    d.rounded_rectangle((edge, edge, BIG - edge, BIG - edge), 150, fill=DARK, outline=AMBER, width=70 if small else 34)
    cx, cy, r, w = BIG // 2, 560, 300 if small else 290, 100 if small else 58
    box = (cx - r, cy - r, cx + r, cy + r)
    d.arc(box, 150, 390, fill=LIGHT, width=w)
    d.arc(box, 325, 390, fill=RED, width=w)
    if not small:
        for k in range(7):
            t = math.radians(150 + 40 * k)
            d.line([(cx + math.cos(t) * q, cy + math.sin(t) * q) for q in (r - 105, r - 72)], fill=LIGHT, width=20)
    t, n = math.radians(312), 90 if small else 44
    tip = (cx + math.cos(t) * (r - 60), cy + math.sin(t) * (r - 60))
    side = (math.cos(t + math.pi / 2) * n * .62, math.sin(t + math.pi / 2) * n * .62)
    d.polygon([tip, (cx + side[0], cy + side[1]), (cx - side[0], cy - side[1])], fill=AMBER)
    d.ellipse((cx - n, cy - n, cx + n, cy + n), fill=AMBER)
    return im.resize((size, size), Image.LANCZOS)


if __name__ == "__main__":
    sizes = [256, 128, 64, 48, 32, 24, 16]
    images = [draw(s) for s in sizes]
    images[0].save(os.path.join(os.path.dirname(os.path.abspath(__file__)), "icone.ico"), sizes=[(s, s) for s in sizes], append_images=images[1:])
