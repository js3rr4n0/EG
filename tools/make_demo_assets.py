"""Generates the small demo textures and sounds in assets/ (no external art needed).
Run:  python3 tools/make_demo_assets.py
"""
import math, os, random, struct, wave
from PIL import Image

ROOT = os.path.join(os.path.dirname(__file__), "..", "assets")
TEX = os.path.join(ROOT, "textures")
SND = os.path.join(ROOT, "sounds")
os.makedirs(TEX, exist_ok=True)
os.makedirs(SND, exist_ok=True)
random.seed(7)


def save(img, name):
    img.save(os.path.join(TEX, name))


# ---- 3D textures -------------------------------------------------------------
def prototype_grid(size=256):
    img = Image.new("RGB", (size, size))
    px = img.load()
    for y in range(size):
        for x in range(size):
            c = 0.62 if ((x // 128) + (y // 128)) % 2 == 0 else 0.55
            if x % 32 == 0 or y % 32 == 0: c -= 0.06
            if x % 128 in (0, 1) or y % 128 in (0, 1): c -= 0.12
            v = int(c * 255)
            px[x, y] = (v, v, int(v * 1.04))
    save(img, "grid.png")


def grass(size=128):
    img = Image.new("RGB", (size, size))
    px = img.load()
    for y in range(size):
        for x in range(size):
            n = random.random() * 0.25
            px[x, y] = (int((0.28 + n * 0.4) * 255), int((0.55 + n) * 255), int((0.22 + n * 0.3) * 255))
    save(img, "grass.png")


def crate(size=64):
    img = Image.new("RGB", (size, size))
    px = img.load()
    for y in range(size):
        for x in range(size):
            plank = (y // 8) % 2
            n = random.random() * 0.08
            base = (0.62 + n - plank * 0.05, 0.42 + n - plank * 0.04, 0.22 + n)
            edge = x < 5 or y < 5 or x >= size - 5 or y >= size - 5
            diag = abs(x - y) < 4 or abs(x - (size - 1 - y)) < 4
            if edge or diag: base = (base[0] * 0.7, base[1] * 0.7, base[2] * 0.7)
            px[x, y] = tuple(int(min(c, 1) * 255) for c in base)
    save(img, "crate.png")


def brick(size=128):
    img = Image.new("RGB", (size, size))
    px = img.load()
    for y in range(size):
        row = y // 16
        for x in range(size):
            off = 16 if row % 2 else 0
            mortar = y % 16 < 2 or (x + off) % 32 < 2
            n = random.random() * 0.08
            c = (0.75, 0.74, 0.7) if mortar else (0.62 + n, 0.28 + n, 0.22 + n)
            px[x, y] = tuple(int(v * 255) for v in c)
    save(img, "brick.png")


# ---- 2D pixel art (16x16) ------------------------------------------------------
def from_rows(rows, palette, name):
    h, w = len(rows), len(rows[0])
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch != ".": img.putpixel((x, y), palette[ch])
    save(img, name)


PLAYER = [  # "Bolt", an original little robot
    ".......AA.......",
    ".......YY.......",
    "...TTTTTTTTTT...",
    "..TTTTTTTTTTTT..",
    "..TTWWWTTWWWTT..",
    "..TTWKWTTWKWTT..",
    "..TTWWWTTWWWTT..",
    "..TTTTTTTTTTTT..",
    "..TTTDDDDDDTTT..",
    "...TTTTTTTTTT...",
    ".....GGGGGG.....",
    "..TTGGOOOOGGTT..",
    "..TTGGOOOOGGTT..",
    ".....GGGGGG.....",
    "....GG....GG....",
    "...KKK....KKK...",
]
from_rows(PLAYER, {"A": (255, 90, 60, 255), "Y": (200, 200, 210, 255), "T": (40, 190, 200, 255),
                   "W": (255, 255, 255, 255), "K": (25, 30, 45, 255), "D": (20, 110, 125, 255),
                   "G": (120, 130, 150, 255), "O": (255, 170, 40, 255)}, "player.png")

TILE = [
    "GGGGGGGGGGGGGGGG", "GgGGGGgGGGGGgGGG", "gggGgggggGggggGg", "DgDDDgDDDDgDDDgD",
    "DDDDDDDDDdDDDDDD", "DDdDDDDDDDDDDdDD", "DDDDDDdDDDDDDDDD", "DDDDDDDDDDDDdDDD",
    "DdDDDDDDDdDDDDDD", "DDDDDdDDDDDDDDDD", "DDDDDDDDDDDdDDDD", "DDdDDDDDDDDDDDdD",
    "DDDDDDDdDDDDDDDD", "DDDDDDDDDDDDDDDD", "DDDdDDDDDDDdDDDD", "DDDDDDDDDDDDDDDD"]
from_rows(TILE, {"G": (90, 190, 70, 255), "g": (60, 150, 50, 255), "D": (150, 100, 60, 255),
                 "d": (120, 80, 45, 255)}, "tile.png")

COIN = [
    "................", ".....YYYYYY.....", "...YYYYYYYYYY...", "..YYYWWYYYYYYY..",
    "..YYWYYOOOOYYY..", ".YYYWYOYYYYOYYY.", ".YYWYYOYYYYYYYY.", ".YYWYYOYYYYYYYY.",
    ".YYYYYOYYYYYYYY.", ".YYYYYOYYYYYYYY.", ".YYYYYYOYYYYOYY.", "..YYYYYYOOOOYY..",
    "..YYYYYYYYYYYY..", "...YYYYYYYYYY...", ".....YYYYYY.....", "................"]
from_rows(COIN, {"Y": (255, 205, 40, 255), "W": (255, 250, 200, 255), "O": (200, 140, 20, 255)}, "coin.png")

CLOUD = [
    "................................", "...........WWWWW................",
    ".........WWWWWWWWW..............", "....WWW.WWWWWWWWWWW.....WWWW....",
    "..WWWWWWWWWWWWWWWWWWW.WWWWWWWW..", ".WWWWWWWWWWWWWWWWWWWWWWWWWWWWWW.",
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW",
    ".LLLLLLLLLLLLLLLLLLLLLLLLLLLLLL.", "................................"]
from_rows(CLOUD, {"W": (255, 255, 255, 255), "L": (220, 230, 245, 255)}, "cloud.png")

prototype_grid(); grass(); crate(); brick()


# ---- sounds ------------------------------------------------------------------
def write_wav(name, samples, rate=22050):
    with wave.open(os.path.join(SND, name), "w") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 30000)) for s in samples))


def tone(freqs, dur, rate=22050, square=True):
    out, phase = [], 0.0
    n = int(dur * rate)
    for i in range(n):
        t = i / n
        f = freqs[min(int(t * len(freqs)), len(freqs) - 1)]
        phase += f / rate
        s = (1.0 if (phase % 1.0) < 0.5 else -1.0) if square else math.sin(phase * 2 * math.pi)
        out.append(s * 0.35 * (1 - t) ** 1.5)
    return out


write_wav("coin.wav", tone([988, 1319], 0.18))
write_wav("jump.wav", [s for s in (lambda n: [math.sin(2 * math.pi * (220 + 500 * i / n) * i / 22050) * 0.4 * (1 - i / n)
                                              for i in range(n)])(int(0.15 * 22050))])
print("assets generated")
