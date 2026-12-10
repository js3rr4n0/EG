"""Generates the tileable PBR nature textures used by Ember's procedural world.
All textures are procedural (no external art). Run:  python3 tools/make_nature_textures.py
"""
import math, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "textures", "nature")
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(42)


def save(arr, name):
    arr = np.clip(arr, 0, 1)
    mode = "RGBA" if arr.shape[2] == 4 else "RGB"
    Image.fromarray((arr * 255 + 0.5).astype(np.uint8), mode).save(os.path.join(OUT, name))


def fractal(n, beta=2.0, seed=None):
    """Tileable 1/f^beta noise in [0,1]."""
    r = np.random.default_rng(seed) if seed is not None else rng
    white = r.standard_normal((n, n))
    f = np.fft.fftfreq(n)
    fx, fy = np.meshgrid(f, f)
    k = np.sqrt(fx ** 2 + fy ** 2)
    k[0, 0] = 1.0
    spec = np.fft.fft2(white) / k ** (beta / 2.0)
    spec[0, 0] = 0
    out = np.real(np.fft.ifft2(spec))
    out -= out.min()
    return out / out.max()


def band(n, lo, hi, seed=None):
    """Tileable noise containing only frequencies between lo and hi cycles per tile."""
    r = np.random.default_rng(seed) if seed is not None else rng
    white = r.standard_normal((n, n))
    f = np.fft.fftfreq(n) * n
    fx, fy = np.meshgrid(f, f)
    k = np.sqrt(fx ** 2 + fy ** 2)
    mask = ((k >= lo) & (k <= hi)).astype(float)
    out = np.real(np.fft.ifft2(np.fft.fft2(white) * mask))
    out -= out.min()
    return out / max(out.max(), 1e-9)


def worley(n, cells, seed=0):
    """Tileable cellular noise: returns (F1 distance, F2-F1, cell id)."""
    r = np.random.default_rng(seed)
    pts = (np.arange(cells)[:, None, None] * 0 + 0)
    grid = r.random((cells, cells, 2))
    ys, xs = np.mgrid[0:n, 0:n] / n * cells
    cx, cy = np.floor(xs).astype(int), np.floor(ys).astype(int)
    f1 = np.full((n, n), 9.0); f2 = np.full((n, n), 9.0); ids = np.zeros((n, n))
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            gx, gy = (cx + dx) % cells, (cy + dy) % cells
            px = cx + dx + grid[gy, gx, 0]
            py = cy + dy + grid[gy, gx, 1]
            d = np.sqrt((xs - px) ** 2 + (ys - py) ** 2)
            closer = d < f1
            f2 = np.where(closer, f1, np.minimum(f2, d))
            ids = np.where(closer, gy * cells + gx, ids)
            f1 = np.where(closer, d, f1)
    return f1, f2 - f1, ids


def normal_map(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.dstack([-dx, dy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n * 0.5 + 0.5


def colorize(t, stops):
    """Map t in [0,1] through colour stops [(pos, (r,g,b)), ...]."""
    out = np.zeros(t.shape + (3,))
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]; p1, c1 = stops[i + 1]
        m = (t >= p0) & (t <= p1)
        w = ((t - p0) / max(p1 - p0, 1e-6))[..., None]
        out = np.where(m[..., None], np.array(c0) * (1 - w) + np.array(c1) * w, out)
    return out


def srgb(c):
    return np.array(c) / 255.0


# ------------------------------------------------------------------- ground ---
N = 512
h = fractal(N, 2.2, 1) * 0.6 + band(N, 20, 60, 2) * 0.4
streak = band(N, 40, 120, 3)
t = np.clip(h * 0.7 + streak * 0.3, 0, 1)
grass = colorize(t, [(0, srgb((38, 52, 18))), (0.45, srgb((70, 92, 32))), (0.75, srgb((104, 122, 48))), (1, srgb((140, 140, 70)))])
dry = fractal(N, 2.5, 4)
grass = grass * (1 - (dry[..., None] > 0.7) * 0.25) + (dry[..., None] > 0.7) * srgb((110, 92, 50)) * 0.25
save(grass, "ground_grass_albedo.png")
save(normal_map(h * 0.6 + streak * 0.4, 3.0), "ground_grass_normal.png")

f1, edge, ids = worley(N, 24, 5)
pebble = np.clip(1 - f1 * 2.2, 0, 1)
h = fractal(N, 2.0, 6) * 0.5 + pebble * 0.5
dirt = colorize(fractal(N, 1.8, 7), [(0, srgb((40, 33, 24))), (0.5, srgb((66, 56, 40))), (1, srgb((96, 86, 66)))])
dirt = dirt * (1 - pebble[..., None] * 0.6) + pebble[..., None] * srgb((128, 118, 100)) * 0.6
litter = band(N, 30, 90, 8) > 0.72
dirt = np.where(litter[..., None], dirt * 0.5 + srgb((96, 66, 34)) * 0.5, dirt)
save(dirt, "ground_dirt_albedo.png")
save(normal_map(h, 4.0), "ground_dirt_normal.png")

# --------------------------------------------------------------------- rock ---
N = 512
ridged = 1 - np.abs(band(N, 3, 40, 9) * 2 - 1)
h = fractal(N, 2.0, 10) * 0.55 + ridged ** 3 * 0.45
cracks = np.clip((np.abs(band(N, 6, 30, 11) - 0.5) < 0.02) * 1.0, 0, 1)
h = h - cracks * 0.3
rock = colorize(fractal(N, 1.6, 12), [(0, srgb((70, 72, 66))), (0.5, srgb((110, 110, 100))), (1, srgb((150, 148, 136)))])
lichen = band(N, 15, 50, 13) > 0.7
rock = np.where(lichen[..., None], rock * 0.6 + srgb((120, 128, 80)) * 0.4, rock)
rock *= (1 - cracks[..., None] * 0.5)
save(rock, "rock_albedo.png")
save(normal_map(h, 5.0), "rock_normal.png")

# --------------------------------------------------------------------- moss ---
h = band(N, 30, 140, 14) * 0.6 + fractal(N, 2.0, 15) * 0.4
moss = colorize(h, [(0, srgb((30, 48, 14))), (0.5, srgb((64, 96, 26))), (0.85, srgb((108, 140, 40))), (1, srgb((150, 170, 70)))])
save(moss, "moss_albedo.png")
save(normal_map(h, 4.0), "moss_normal.png")

# --------------------------------------------------------------------- bark ---
N = 512
ys, xs = np.mgrid[0:N, 0:N] / N
fib = np.zeros((N, N))
for i in range(1, 7):
    fib += np.sin((xs * 24 * i + band(N, 2, 12, 20 + i) * 3) * math.pi * 2) * (1.0 / i)
fib = (fib - fib.min()) / (fib.max() - fib.min())
h = fib * 0.6 + fractal(N, 2.0, 30) * 0.4
bark = colorize(h, [(0, srgb((40, 32, 26))), (0.5, srgb((88, 76, 62))), (1, srgb((130, 120, 104)))])
save(bark, "bark_albedo.png")
save(normal_map(h, 6.0), "bark_normal.png")

# -------------------------------------------------------- ruins: stone blocks ---
def blocks(N, rows, seed, paving=False):
    r = np.random.default_rng(seed)
    hmap = np.zeros((N, N)); col = np.zeros((N, N, 3)); ao = np.ones((N, N))
    rh = N // rows
    base = fractal(N, 2.0, seed + 1)
    for row in range(rows):
        y0 = row * rh
        x = int(r.integers(0, N // 4))
        widths = []
        while sum(widths) < N:
            widths.append(int(r.integers(N // 6, N // 3)) if not paving else int(r.integers(N // 5, N // 3)))
        widths[-1] -= sum(widths) - N
        for w in widths:
            if w <= 4: continue
            tint = r.uniform(0.75, 1.15)
            hue = r.uniform(-0.04, 0.04)
            xs_ = (np.arange(x, x + w) % N)
            gap = 5 if not paving else 7
            yy, xx = np.meshgrid(np.arange(y0, y0 + rh), np.arange(w), indexing="ij")
            # bevelled block height
            dx = np.minimum(xx, w - 1 - xx); dy = np.minimum(yy - y0, y0 + rh - 1 - yy)
            d = np.minimum(dx, dy).astype(float)
            bev = np.clip((d - gap) / 10.0, 0, 1)
            region = (slice(y0, y0 + rh), xs_)
            hmap[y0:y0 + rh][:, xs_] = np.maximum(hmap[y0:y0 + rh][:, xs_], bev * (0.75 + 0.25 * r.random()))
            c = np.array([0.52 + hue, 0.50, 0.44 - hue]) * tint
            col[y0:y0 + rh][:, xs_] = c
            ao[y0:y0 + rh][:, xs_] = np.where(bev > 0, 1.0, 0.45)
            x += w
    weather = band(N, 4, 64, seed + 2)
    chips = (band(N, 20, 80, seed + 3) > 0.78) * (hmap > 0.5)
    hmap = hmap * (0.85 + weather * 0.15) - chips * 0.15 + base * 0.08
    albedo = col * (0.75 + 0.35 * base[..., None]) * (0.85 + 0.25 * weather[..., None])
    mortar = (hmap < 0.05)[..., None]
    albedo = np.where(mortar, srgb((40, 44, 30)) if paving else srgb((62, 60, 52)), albedo)
    albedo *= (1 - chips[..., None] * 0.2)
    # dark grime streaks running down
    grime = np.clip(band(N, 2, 20, seed + 4) * 1.4 - 0.6, 0, 1)
    albedo *= (1 - grime[..., None] * 0.35)
    rough = np.clip(0.8 + base * 0.15 - (hmap > 0.5) * 0.05, 0, 1)
    orm = np.dstack([ao * (0.8 + 0.2 * hmap), rough, np.zeros_like(rough)])
    return albedo, normal_map(hmap, 9.0 if not paving else 7.0), orm

a, n, o = blocks(1024, 6, 50)
save(a, "stone_albedo.png"); save(n, "stone_normal.png"); save(o, "stone_orm.png")
a, n, o = blocks(1024, 5, 60, paving=True)
save(a, "paving_albedo.png"); save(n, "paving_normal.png"); save(o, "paving_orm.png")

# ------------------------------------------------------------ foliage cards ---
def leaf_shape(draw, cx, cy, length, width, angle, fill, vein):
    pts = []
    for i in range(21):
        t = i / 20.0
        w = math.sin(t * math.pi) ** 0.9 * width * (1 - 0.25 * t)
        pts.append((t * length, w))
    poly = pts + [(p[0], -p[1]) for p in reversed(pts)]
    ca, sa = math.cos(angle), math.sin(angle)
    poly = [(cx + x * ca - y * sa, cy + x * sa + y * ca) for x, y in poly]
    draw.polygon(poly, fill=fill)
    draw.line([(cx, cy), (cx + length * 0.95 * ca, cy + length * 0.95 * sa)], fill=vein, width=max(1, int(width * 0.08)))


S = 1024  # drawn at 2x, downsampled
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
r = np.random.default_rng(7)
for i in range(260):
    ang = r.uniform(0, math.tau)
    rad = math.sqrt(r.uniform(0, 1)) * S * 0.36
    cx, cy = S / 2 + math.cos(ang) * rad, S / 2 + math.sin(ang) * rad
    L = r.uniform(70, 150); W = L * r.uniform(0.25, 0.4)
    g = r.uniform(0.6, 1.25)
    base = np.array([58, 98, 32]) * g
    if r.random() < 0.12: base = np.array([120, 130, 40]) * g
    fill = tuple(int(min(255, v)) for v in base) + (255,)
    vein = tuple(int(min(255, v * 1.3)) for v in base) + (255,)
    leaf_shape(d, cx, cy, L, W, ang + r.uniform(-0.8, 0.8), fill, vein)
# twigs
for i in range(14):
    ang = r.uniform(0, math.tau)
    d.line([(S / 2, S / 2), (S / 2 + math.cos(ang) * S * 0.33, S / 2 + math.sin(ang) * S * 0.33)], fill=(70, 55, 35, 255), width=5)
img = img.resize((512, 512), Image.LANCZOS)
img.save(os.path.join(OUT, "leaves.png"))

# fern frond (stem along the texture's vertical axis, base at the bottom)
W_, H_ = 512, 1024
img = Image.new("RGBA", (W_, H_), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
d.line([(W_ / 2, H_), (W_ / 2, 20)], fill=(60, 80, 30, 255), width=8)
for i in range(34):
    t = i / 34
    y = H_ - 40 - t * (H_ - 80)
    L = (W_ * 0.47) * math.sin(math.pi * (0.1 + 0.9 * t)) ** 0.8 * (1 - t * 0.35)
    g = 0.8 + 0.4 * r.random()
    col = (int(60 * g), int(112 * g), int(30 * g), 255)
    for side in (-1, 1):
        ang = math.radians(-18 - 25 * t) if side > 0 else math.radians(198 + 25 * t)
        leaf_shape(d, W_ / 2, y, L, max(6, L * 0.075), ang if side > 0 else ang, col, (int(90 * g), int(140 * g), int(50 * g), 255))
img = img.resize((256, 512), Image.LANCZOS)
img.save(os.path.join(OUT, "fern.png"))

# hanging vines
img = Image.new("RGBA", (512, 1024), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
for s in range(5):
    x = 60 + s * 95 + r.uniform(-20, 20)
    pts = [(x + math.sin(y * 0.01 + s) * 18, y) for y in range(0, 1024, 16)]
    d.line(pts, fill=(70, 75, 35, 255), width=5)
    for y in range(10, 1000, 26):
        px = x + math.sin(y * 0.01 + s) * 18
        g = 0.8 + 0.4 * r.random()
        leaf_shape(d, px, y, r.uniform(30, 55), 12, math.radians(r.choice([20, 160]) + r.uniform(-30, 30)),
                   (int(55 * g), int(100 * g), int(28 * g), 255), (int(80 * g), int(130 * g), int(45 * g), 255))
img = img.resize((256, 512), Image.LANCZOS)
img.save(os.path.join(OUT, "vines.png"))

# ------------------------------------------------------------------- decals ---
N = 512
ys, xs = np.mgrid[0:N, 0:N] / N - 0.5
rad = np.sqrt(xs ** 2 + ys ** 2)
blob = np.clip(1 - rad * 2.2 + (band(N, 3, 24, 70) - 0.5) * 0.9, 0, 1)
blob = np.clip(blob * 2.5, 0, 1)
mossd = np.dstack([moss[:N, :N] if moss.shape[0] >= N else moss, blob])
save(mossd, "decal_moss.png")
puddle = np.clip(1 - rad * 2.3 + (band(N, 2, 12, 71) - 0.5) * 0.8, 0, 1)
puddle = np.clip(puddle * 3.0, 0, 1)
save(np.dstack([np.full((N, N, 3), 0.2), puddle]), "decal_puddle.png")
# fallen leaf litter
img = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
for i in range(400):
    ang = r.uniform(0, math.tau); rr = math.sqrt(r.uniform(0, 1)) * 470
    cx, cy = 512 + math.cos(ang) * rr, 512 + math.sin(ang) * rr
    c = [(120, 80, 30), (90, 70, 30), (140, 110, 50), (70, 80, 30)][int(r.integers(0, 4))]
    g = r.uniform(0.7, 1.1)
    leaf_shape(d, cx, cy, r.uniform(25, 50), r.uniform(8, 14), r.uniform(0, math.tau),
               tuple(int(v * g) for v in c) + (255,), tuple(int(v * g * 0.8) for v in c) + (255,))
img = img.resize((512, 512), Image.LANCZOS)
img.save(os.path.join(OUT, "decal_leaves.png"))
print("nature textures written to", OUT)
