"""Pixel-art character sheets for the HD-2D template (assets/textures/sprites/*.png).

Each sheet is 4 columns (walk frames) x 4 rows (facing down, left, right, up), 24 x 32 pixels per frame,
drawn pixel by pixel with an outline, two-tone shading and a little walk bob.  Run:  python3 tools/make_pixel_sprites.py
"""
import os
from PIL import Image

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "textures", "sprites")
FW, FH = 24, 32


def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c) + (255,)


class Canvas:
    def __init__(self):
        self.px = {}

    def put(self, x, y, c):
        if 0 <= x < FW and 0 <= y < FH: self.px[(x, y)] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1): self.put(x, y, c)

    def outline(self, col):
        out = dict(self.px)
        for (x, y) in self.px:
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                if (x + dx, y + dy) not in self.px and 0 <= x + dx < FW and 0 <= y + dy < FH: out[(x + dx, y + dy)] = col
        self.px = out

    def image(self):
        im = Image.new("RGBA", (FW, FH), (0, 0, 0, 0))
        for (x, y), c in self.px.items(): im.putpixel((x, y), c)
        return im


def character(p, facing, frame):
    """facing: 0 down (toward the camera), 1 left, 3 up (away). frame 0..3: stand, left step, stand, right step."""
    c = Canvas()
    skin, hair, tunic, pants, boots, scarf, belt = p["skin"], p["hair"], p["tunic"], p["pants"], p["boots"], p["scarf"], p["belt"]
    step = [0, 1, 0, -1][frame]
    bob = 1 if frame in (1, 3) else 0
    top = 4 + bob
    side = facing in (1, 2)
    # legs
    if side:
        fx = 11
        a, b = (-2, 2) if step > 0 else (2, -2) if step < 0 else (0, 0)
        c.rect(fx + a, 22 + bob, fx + a + 2, 27, shade(pants, 0.8))
        c.rect(fx + b, 22 + bob, fx + b + 2, 27, shade(pants, 1.0))
        c.rect(fx + a - 1, 28, fx + a + 2, 29, shade(boots, 0.8))
        c.rect(fx + b - 1, 28, fx + b + 2, 29, shade(boots, 1.0))
    else:
        l = 1 if step > 0 else 0
        r = 1 if step < 0 else 0
        c.rect(8, 22 + bob, 10, 27 - l, shade(pants, 0.9))
        c.rect(13, 22 + bob, 15, 27 - r, shade(pants, 1.05))
        c.rect(8, 28 - l, 10, 29 - l, shade(boots, 0.9))
        c.rect(13, 28 - r, 15, 29 - r, shade(boots, 1.05))
    # body / tunic
    c.rect(7, top + 10, 16, top + 18, shade(tunic, 1.0))
    c.rect(7, top + 10, 8, top + 18, shade(tunic, 0.75))
    c.rect(15, top + 10, 16, top + 18, shade(tunic, 0.85))
    c.rect(6, top + 17, 17, top + 18, shade(tunic, 0.8))          # tunic skirt
    c.rect(7, top + 15, 16, top + 15, shade(belt, 1.0))
    if not side and facing == 0: c.put(11, top + 15, (230, 200, 90, 255)); c.put(12, top + 15, (230, 200, 90, 255))
    # arms (swing with the steps)
    sw = step
    if side:
        ax = 10 if facing == 1 else 12
        c.rect(ax, top + 11 - sw, ax + 2, top + 16 - sw, shade(tunic, 0.7))
        c.rect(ax, top + 17 - sw, ax + 2, top + 18 - sw, shade(skin, 1.0))
    else:
        c.rect(5, top + 11 + sw, 6, top + 16 + sw, shade(tunic, 0.8))
        c.rect(17, top + 11 - sw, 18, top + 16 - sw, shade(tunic, 0.9))
        c.rect(5, top + 17 + sw, 6, top + 18 + sw, shade(skin, 0.95))
        c.rect(17, top + 17 - sw, 18, top + 18 - sw, shade(skin, 1.0))
    # scarf
    c.rect(7, top + 9, 16, top + 10, shade(scarf, 1.0))
    if facing == 3 or side:
        tail = 8 if facing == 2 else 15 if facing == 1 else 14
        c.rect(tail, top + 11, tail + 1, top + 13 + (1 if bob else 0), shade(scarf, 0.8))
    # head
    c.rect(7, top, 16, top + 8, shade(skin, 1.0))
    c.rect(7, top + 6, 16, top + 8, shade(skin, 0.9))
    # hair
    if facing == 3:
        c.rect(7, top - 1, 16, top + 8, shade(hair, 1.0))
        c.rect(7, top + 5, 16, top + 8, shade(hair, 0.8))
    else:
        c.rect(7, top - 1, 16, top + 2, shade(hair, 1.0))
        c.rect(6, top, 7, top + 6, shade(hair, 0.85))
        c.rect(16, top, 17, top + 6, shade(hair, 0.85))
        if side:   # profile: hair at the back of the head
            back = 14 if facing == 1 else 7
            c.rect(back, top, back + 3, top + 7, shade(hair, 0.9))
        c.rect(9, top + 2, 10, top + 3, shade(hair, 1.1))    # fringe highlight
    # face
    if facing == 0:
        c.put(9, top + 4, (40, 30, 40, 255)); c.put(14, top + 4, (40, 30, 40, 255))
        c.put(9, top + 5, (40, 30, 40, 255)); c.put(14, top + 5, (40, 30, 40, 255))
        c.put(8, top + 6, shade((230, 120, 110), 1.0)); c.put(15, top + 6, shade((230, 120, 110), 1.0))
        c.rect(11, top + 7, 12, top + 7, shade(skin, 0.7))
    elif side:
        ex = 9 if facing == 1 else 14
        c.put(ex, top + 4, (40, 30, 40, 255)); c.put(ex, top + 5, (40, 30, 40, 255))
        nx = 7 if facing == 1 else 16
        c.put(nx - (1 if facing == 1 else -1), top + 5, shade(skin, 0.95))
    # extras: a sword on the back / a hat
    if p.get("sword"):
        if facing == 3:
            for i in range(9): c.put(15 - i // 2, top + 8 + i, (190, 195, 205, 255))
            c.rect(15, top + 7, 16, top + 8, (120, 80, 40, 255))
        elif facing == 0:
            c.rect(17, top + 6, 17, top + 9, (120, 80, 40, 255))
    if p.get("hat"):
        hc = p["hat"]
        c.rect(5, top - 1, 18, top, shade(hc, 0.85))
        c.rect(8, top - 4, 15, top - 1, shade(hc, 1.0))
        c.rect(8, top - 2, 15, top - 2, shade(scarf, 1.0))
    c.outline((26, 20, 28, 255))
    return c.image()


def sheet(name, p):
    im = Image.new("RGBA", (FW * 4, FH * 4), (0, 0, 0, 0))
    for row, facing in enumerate([0, 1, 2, 3]):
        for frame in range(4):
            if facing == 2:
                img = character(p, 1, frame).transpose(Image.FLIP_LEFT_RIGHT)
            else:
                img = character(p, facing, frame)
            im.paste(img, (frame * FW, row * FH))
    os.makedirs(OUT, exist_ok=True)
    im.save(os.path.join(OUT, name + ".png"))
    print("wrote", name)


sheet("traveler", {"skin": (245, 200, 160), "hair": (120, 70, 40), "tunic": (60, 90, 170), "pants": (80, 62, 50), "boots": (70, 45, 30),
                   "scarf": (200, 50, 45), "belt": (90, 55, 30), "sword": True})
sheet("villager", {"skin": (235, 185, 140), "hair": (60, 45, 40), "tunic": (170, 120, 60), "pants": (90, 80, 70), "boots": (60, 45, 35),
                   "scarf": (90, 140, 70), "belt": (70, 50, 30), "hat": (200, 170, 90)})
sheet("elder", {"skin": (225, 180, 150), "hair": (215, 215, 220), "tunic": (110, 60, 120), "pants": (70, 60, 80), "boots": (50, 40, 40),
                "scarf": (230, 190, 80), "belt": (60, 40, 30)})
