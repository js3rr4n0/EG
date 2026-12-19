"""Draws the pine needle sprigs used by the built-in pines (assets/textures/nature/needles.png).
Each sprig has a solid core under its needles, so the card keeps its shape when it is far away (small mip levels)."""
import math, os, random
import cairocffi as cairo
S = 512
surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, S, S)
cx = cairo.Context(surf)
rnd = random.Random(5)
cx.set_line_cap(cairo.LINE_CAP_ROUND)

def sprig(y0, x0, x1, droop, shade):
    n = int((x1 - x0) / 3.0)
    # the solid core: a tapered band along the twig
    cx.set_source_rgba(0.09 * shade, 0.17 * shade, 0.08 * shade, 1)
    cx.move_to(x0, y0 - 20)
    cx.curve_to(x0 + (x1 - x0) * 0.4, y0 - 22, x0 + (x1 - x0) * 0.8, y0 + droop * 0.6 - 12, x1, y0 + droop)
    cx.curve_to(x0 + (x1 - x0) * 0.8, y0 + droop * 0.6 + 12, x0 + (x1 - x0) * 0.4, y0 + 22, x0, y0 + 20)
    cx.close_path()
    cx.fill()
    for i in range(n):
        t = i / n
        x = x0 + (x1 - x0) * t
        y = y0 + droop * t * t
        L = (36 - 16 * t) * (0.8 + 0.4 * rnd.random())
        for side in (-1, 1):
            a = math.radians(rnd.uniform(30, 58)) * side
            g = shade * rnd.uniform(0.75, 1.2)
            cx.set_source_rgba(0.14 * g, 0.26 * g, 0.12 * g, 1)
            cx.set_line_width(rnd.uniform(2.0, 3.0))
            cx.move_to(x, y)
            cx.line_to(x + math.cos(a) * L * 0.5, y + math.sin(a) * L)
            cx.stroke()
    cx.set_source_rgba(0.26, 0.18, 0.1, 1)
    cx.set_line_width(3.0)
    cx.move_to(x0, y0)
    cx.curve_to(x0 + (x1 - x0) * 0.4, y0, x0 + (x1 - x0) * 0.7, y0 + droop * 0.5, x1, y0 + droop)
    cx.stroke()

for k in range(8):
    y = 40 + k * 61 + rnd.uniform(-6, 6)
    sprig(y, 8 + rnd.uniform(0, 20), 504 - rnd.uniform(0, 30), rnd.uniform(-8, 12), rnd.uniform(0.85, 1.15))
surf.write_to_png(os.path.join(os.path.dirname(__file__), "..", "assets", "textures", "nature", "needles.png"))
print("needles.png written")
