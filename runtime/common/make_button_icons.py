#!/usr/bin/env python3
"""Draws the button icons that replace the game's keyboard keys and writes button_icon_art.h next to this file.

    python make_button_icons.py [folder with DejaVuSans-Bold.ttf and DejaVuSansCondensed-Bold.ttf]

Own drawings; the letters are DejaVu Sans Bold (free, permissive licence), as in vkbd_font.h. Needs Pillow.

A cell covers one key of the game's image (20x19 of its 32x32 texels) at twice the resolution: 40x38. The game stretches
its 640x480 menus over 1280x720, so a cell is seen as 40x28.5 points: it is drawn in that shape and then stretched back.
Each texel is a byte: the high half how white it is, the low half how opaque.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFont

CELL_W, CELL_H, SCALE = 40, 38, 16
W, H = CELL_W * SCALE, int(28.5 * SCALE)
LINE = 2 * SCALE
FONTS = sys.argv[1] if len(sys.argv) > 1 else r"C:\Windows\Fonts"


class Cell:
    def __init__(self):
        self.white, self.alpha = Image.new("L", (W, H), 0), Image.new("L", (W, H), 0)
        self.w, self.a = ImageDraw.Draw(self.white), ImageDraw.Draw(self.alpha)

    def disc(self):
        r = H // 2 - SCALE // 4
        box = (W // 2 - r, H // 2 - r, W // 2 + r, H // 2 + r)
        self.a.ellipse(box, fill=255)
        self.w.ellipse(box, outline=255, width=LINE)

    def box(self, radius, x0=0.5, y0=0.5, x1=39.5, y1=28.0):
        box = tuple(int(v * SCALE) for v in (x0, y0, x1, y1))
        self.a.rounded_rectangle(box, radius * SCALE, fill=255)
        self.w.rounded_rectangle(box, radius * SCALE, outline=255, width=LINE)

    def text(self, text, size, cy=14.25, width=None, condensed=False):
        font = ImageFont.truetype(os.path.join(FONTS, "DejaVuSansCondensed-Bold.ttf" if condensed else "DejaVuSans-Bold.ttf"), int(size * SCALE))
        x0, y0, x1, y1 = font.getbbox(text)
        glyphs = Image.new("L", (x1 - x0, y1 - y0), 0)
        ImageDraw.Draw(glyphs).text((-x0, -y0), text, font=font, fill=255)
        if width:
            glyphs = glyphs.resize((int(width * SCALE), glyphs.height), Image.LANCZOS)
        self.white.paste(255, ((W - glyphs.width) // 2, int(cy * SCALE) - glyphs.height // 2), glyphs)

    def line(self, points, width=2.6):
        pts = [(W / 2 + x * SCALE, H / 2 + y * SCALE) for x, y in points]
        self.w.line(pts, fill=255, width=int(width * SCALE), joint="curve")
        r = width * SCALE / 2
        for x, y in pts:
            self.w.ellipse((x - r, y - r, x + r, y + r), fill=255)

    def dpad(self, lit):
        arm, reach = 4.3, 13.6
        cross = [(-arm, -reach), (arm, -reach), (arm, -arm), (reach, -arm), (reach, arm), (arm, arm), (arm, reach), (-arm, reach),
                 (-arm, arm), (-reach, arm), (-reach, -arm), (-arm, -arm)]
        pts = [(W / 2 + x * SCALE, H / 2 + y * SCALE) for x, y in cross]
        self.a.polygon(pts, fill=255)
        self.w.line(pts + pts[:2], fill=255, width=int(1.6 * SCALE), joint="curve")
        a = arm - 0.2
        arms = {"u": (-a, -reach, a, -a), "d": (-a, a, a, reach), "l": (-reach, -a, -a, a), "r": (a, -a, reach, a)}
        for k in lit:
            x0, y0, x1, y1 = arms[k]
            self.w.rectangle((W / 2 + x0 * SCALE, H / 2 + y0 * SCALE, W / 2 + x1 * SCALE, H / 2 + y1 * SCALE), fill=255)

    def texels(self):
        # the white is weighted by the opacity, so that edges do not darken
        white, alpha = (im.resize((CELL_W, CELL_H), Image.BOX) for im in (self.white, self.alpha))
        out = bytearray()
        for w, a in zip(white.tobytes(), alpha.tobytes()):
            w = min(255, w * 255 // a) if a else 0
            out.append(((w * 15 + 127) // 255) << 4 | (a * 15 + 127) // 255)
        return bytes(out)


def letter(text):
    c = Cell(); c.disc(); c.text(text, 18); return c


def shape(*strokes):
    c = Cell(); c.disc()
    for s in strokes:
        c.line(s)
    return c


def ring():
    c = Cell(); c.disc(); r = int(6.4 * SCALE)
    c.w.ellipse((W // 2 - r, H // 2 - r, W // 2 + r, H // 2 + r), outline=255, width=int(2.6 * SCALE)); return c


def shoulder(text):
    c = Cell(); c.box(7, 3, 2, 37, 26.5); c.text(text, 17); return c


def stick(text):
    c = Cell(); c.disc(); c.text(text, 14); return c


def start():
    c = Cell(); c.box(8, 0.2, 3, 39.8, 25.5); c.text("START", 13, width=32.5, condensed=True); return c


def quit_combo():
    c = Cell(); c.box(5, 0.2, 0.2, 39.8, 28.3); c.text("SELECT", 11.5, 9.0, 33.5, True); c.text("+START", 11.5, 19.8, 33.5, True); return c


def dpad(lit):
    c = Cell(); c.dpad(lit); return c


ICONS = [
    ("A", letter("A")), ("B", letter("B")), ("X", letter("X")), ("Y", letter("Y")),
    ("Cross", shape([(-5.6, -5.6), (5.6, 5.6)], [(-5.6, 5.6), (5.6, -5.6)])), ("Circle", ring()),
    ("Square", shape([(-5.6, -5.6), (5.6, -5.6), (5.6, 5.6), (-5.6, 5.6), (-5.6, -5.6)])),
    ("Triangle", shape([(0, -7.2), (6.8, 4.6), (-6.8, 4.6), (0, -7.2)])),
    ("L1", shoulder("L1")), ("R1", shoulder("R1")), ("L2", shoulder("L2")), ("R2", shoulder("R2")),
    ("LB", shoulder("LB")), ("RB", shoulder("RB")), ("LT", shoulder("LT")), ("RT", shoulder("RT")),
    ("L3", stick("L3")), ("LS", stick("LS")), ("Start", start()), ("SelectStart", quit_combo()),
    ("DpadUp", dpad("u")), ("DpadLeft", dpad("l")), ("DpadUpDown", dpad("ud")), ("DpadLeftRight", dpad("lr")),
]


def main():
    out = ["// Generated by make_button_icons.py: do not edit. Own drawings; letters from DejaVu Sans Bold (free, permissive licence).",
           "// A byte per texel: high half white, low half opacity.", "#pragma once", "#include <cstdint>", "namespace button_icons {",
           "constexpr int kCellW = %d, kCellH = %d;" % (CELL_W, CELL_H),
           "enum Art : int { %s, kArtCount };" % ", ".join("k" + n for n, _ in ICONS),
           "static const uint8_t kArt[kArtCount][kCellW * kCellH] = {"]
    for name, cell in ICONS:
        data = cell.texels()
        out.append("{   // " + name)
        out += [",".join(str(b) for b in data[i:i + CELL_W]) + "," for i in range(0, len(data), CELL_W)]
        out.append("},")
    out += ["};", "}  // namespace button_icons", ""]
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "button_icon_art.h"), "w", newline="\n") as f:
        f.write("\n".join(out))


if __name__ == "__main__":
    main()
