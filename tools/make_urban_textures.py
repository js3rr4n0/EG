"""Generates tileable textures for buildings, roads and street props (assets/textures/urban).
Albedos are kept fairly neutral so the colour chosen in the editor tints them (red brick, blue plaster...).
Everything is procedural (no external art). Run:  python3 tools/make_urban_textures.py
"""
import os
import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "textures", "urban")
os.makedirs(OUT, exist_ok=True)
N = 512
rng = np.random.default_rng(7)


def save(arr, name):
    arr = np.clip(arr, 0, 1)
    if arr.ndim == 2:
        arr = np.stack([arr] * 3, -1)
    Image.fromarray((arr * 255 + 0.5).astype(np.uint8), "RGB").save(os.path.join(OUT, name))


def fractal(beta=2.0, seed=None):
    r = np.random.default_rng(seed)
    white = r.standard_normal((N, N))
    f = np.fft.fftfreq(N)
    fx, fy = np.meshgrid(f, f)
    k = np.sqrt(fx ** 2 + fy ** 2)
    k[0, 0] = 1.0
    spec = np.fft.fft2(white) / k ** (beta / 2.0)
    spec[0, 0] = 0
    out = np.real(np.fft.ifft2(spec))
    out -= out.min()
    return out / out.max()


def normal_from_height(h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.stack([-dx, dy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


def tint(gray, col):
    return gray[..., None] * np.array(col)[None, None, :]


def blocks(rows, cols, offset_odd=True, mortar=0.06, seed=0):
    """Running-bond blocks: returns (id map, mortar mask 0..1, per-pixel u/v inside the block)."""
    y = (np.arange(N)[:, None] + 0.5) / N * rows
    x = (np.arange(N)[None, :] + 0.5) / N * cols
    row = np.floor(y).astype(int)
    xo = x + np.where(row % 2 == 1, 0.5, 0.0) if offset_odd else x + 0 * y
    col = np.floor(xo).astype(int) % cols
    fy, fx = y - np.floor(y), xo - np.floor(xo)
    edge = np.minimum(np.minimum(fx, 1 - fx) / (mortar * cols / rows + 1e-6), np.minimum(fy, 1 - fy) / mortar)
    m = np.clip(1.0 - edge, 0, 1)
    ids = (row % rows) * 131 + col
    return ids, m, fx, fy


def per_block(ids, lo, hi, seed):
    r = np.random.default_rng(seed)
    table = r.uniform(lo, hi, ids.max() + 1)
    return table[ids]


# ------------------------------------------------------------------ plaster ---
h = fractal(2.4, 1) * 0.6 + fractal(1.2, 2) * 0.4
stain = fractal(3.2, 3)
g = 0.82 + (h - 0.5) * 0.10 - np.clip(stain - 0.62, 0, 1) * 0.35
save(tint(g, (1.0, 0.99, 0.97)), "plaster_albedo.png")
save(normal_from_height(fractal(1.0, 4) * 0.7 + h * 0.3, 3.0), "plaster_normal.png")

# -------------------------------------------------------------------- brick ---
ids, mortar, fx, fy = blocks(26, 8, True, 0.08)
var = per_block(ids, 0.72, 1.0, 5)
warm = per_block(ids, -0.05, 0.05, 6)
grain = fractal(1.0, 7)
g = var * (0.78 + grain * 0.22)
alb = np.stack([g * (1.0 + warm), g * (0.94 + warm * 0.4), g * (0.9 - warm * 0.3)], -1)
mcol = 0.92 + fractal(1.2, 8)[..., None] * 0.08
alb = alb * (1 - mortar[..., None]) + mcol * mortar[..., None]
save(alb, "brick_albedo.png")
hb = (1 - mortar) * (0.8 + grain * 0.2) + fractal(2.0, 9) * 0.1
save(normal_from_height(hb, 4.0), "brick_normal.png")

# ----------------------------------------------------------------- concrete ---
h = fractal(1.6, 10)
pores = (np.random.default_rng(11).random((N, N)) > 0.992).astype(float)
seam = np.zeros((N, N))
seam[:3, :] = 1
seam[:, :3] = 1
g = 0.74 + (fractal(2.6, 12) - 0.5) * 0.16 + (h - 0.5) * 0.06 - pores * 0.25 - seam * 0.18
save(tint(g, (1.0, 1.0, 0.99)), "concrete_albedo.png")
save(normal_from_height(h * 0.4 - pores * 0.8 - seam * 0.8, 3.0), "concrete_normal.png")

# ------------------------------------------------------------------ asphalt ---
r = np.random.default_rng(13)
speck = r.random((N, N))
agg = np.clip((speck - 0.82) * 4, 0, 1)
h = fractal(0.8, 14) * 0.5 + agg * 0.5
g = 0.20 + agg * 0.10 + (fractal(2.8, 15) - 0.5) * 0.06
save(tint(g, (1.0, 1.0, 1.02)), "asphalt_albedo.png")
save(normal_from_height(h, 3.5), "asphalt_normal.png")

# ---------------------------------------------------------------- roof tile ---
ids, mortar, fx, fy = blocks(12, 6, True, 0.03)
shade = 0.62 + 0.38 * fy               # lower edge of each tile catches light, top is tucked under
var = per_block(ids, 0.82, 1.0, 16)
g = shade * var * (0.85 + fractal(1.2, 17) * 0.15)
g = g * (1 - mortar * 0.7)
save(tint(g, (1.0, 0.98, 0.95)), "rooftile_albedo.png")
save(normal_from_height(fy * 0.9 + (1 - mortar) * 0.2, 5.0), "rooftile_normal.png")

# ------------------------------------------------------------------- planks ---
cols = 6
x = (np.arange(N)[None, :] + 0.5) / N * cols
y = (np.arange(N)[:, None] + 0.5) / N
board = np.floor(x).astype(int) % cols + 0 * y.astype(int)
fx = x - np.floor(x)
gap = np.clip(1 - np.minimum(fx, 1 - fx) / 0.03, 0, 1)
stretch = fractal(1.6, 18)
grain = 0.5 + 0.5 * np.sin((fx * 9 + stretch * 6 + per_block(board, 0, 10, 19)) * 3.0)
var = per_block(board, 0.8, 1.0, 20)
g = var * (0.62 + grain * 0.22) * (1 - gap * 0.75)
save(np.stack([g * 1.0, g * 0.78, g * 0.55], -1), "planks_albedo.png")
save(normal_from_height((1 - gap) * 0.7 + grain * 0.15, 4.0), "planks_normal.png")

# ----------------------------------------------------------------- sidewalk ---
ids, mortar, fx, fy = blocks(4, 4, False, 0.02)
var = per_block(ids, 0.86, 1.0, 21)
g = var * (0.72 + (fractal(1.4, 22) - 0.5) * 0.1) * (1 - mortar * 0.5)
save(tint(g, (1.0, 0.99, 0.96)), "sidewalk_albedo.png")
save(normal_from_height((1 - mortar) * 0.6 + fractal(1.0, 23) * 0.1, 4.0), "sidewalk_normal.png")
print("wrote urban textures to", OUT)
