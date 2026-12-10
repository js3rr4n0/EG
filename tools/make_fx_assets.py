"""Generates particle textures (assets/textures/fx) and effect sounds (assets/sounds).
Run:  python3 tools/make_fx_assets.py
"""
import math, os, struct, wave
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.join(os.path.dirname(__file__), "..", "assets")
FX = os.path.join(ROOT, "textures", "fx")
SND = os.path.join(ROOT, "sounds")
os.makedirs(FX, exist_ok=True)
rng = np.random.default_rng(5)
N = 128
ys, xs = np.mgrid[0:N, 0:N] / (N - 1) * 2 - 1
r = np.sqrt(xs ** 2 + ys ** 2)


def save(rgb, a, name):
    img = np.dstack([np.broadcast_to(rgb, (N, N, 3)) if np.ndim(rgb) == 1 else rgb, a])
    Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "RGBA").save(os.path.join(FX, name))


def noise(scale, seed):
    r_ = np.random.default_rng(seed)
    small = r_.random((scale, scale))
    return np.array(Image.fromarray((small * 255).astype(np.uint8)).resize((N, N), Image.BICUBIC)) / 255.0


# soft smoke puff with billowy edge
n = noise(6, 1) * 0.6 + noise(12, 2) * 0.3 + noise(24, 3) * 0.1
a = np.clip((1 - r) * 1.3 - (1 - n) * 0.6, 0, 1) ** 1.5
save(np.dstack([0.9 + n * 0.1] * 3), a, "smoke.png")
# flame: teardrop, hot core
fl = np.sqrt(xs ** 2 * 1.8 + ((ys + 0.2) * (0.8 if True else 1)) ** 2)
a = np.clip(1 - fl, 0, 1) ** 1.2 * (0.7 + 0.3 * noise(8, 4))
save(np.array([1.0, 0.9, 0.7]), a, "flame.png")
# glow dot
save(np.array([1.0, 1.0, 1.0]), np.clip(1 - r, 0, 1) ** 3, "glow.png")
# droplet / spray
save(np.array([0.95, 0.98, 1.0]), np.clip(1 - r * 1.15, 0, 1) ** 1.2, "droplet.png")
# leaf
img = Image.new("RGBA", (N * 2, N * 2), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
pts = []
for i in range(31):
    t = i / 30
    w = math.sin(t * math.pi) ** 0.9 * 50
    pts.append((40 + t * 180, N - w))
pts += [(p[0], 2 * N - p[1]) for p in reversed(pts)]
d.polygon(pts, fill=(176, 120, 40, 255))
d.line([(40, N), (225, N)], fill=(120, 80, 30, 255), width=4)
img.resize((N, N), Image.LANCZOS).save(os.path.join(FX, "leaf.png"))


# ------------------------------------------------------------------ sounds ---
def write(name, samples, rate=22050):
    with wave.open(os.path.join(SND, name), "w") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, s)) * 30000)) for s in samples))


rate = 22050
t = np.arange(int(rate * 1.6)) / rate
rumble = np.cumsum(rng.standard_normal(t.size)) ; rumble -= np.convolve(rumble, np.ones(200) / 200, "same")
rumble /= np.abs(rumble).max()
crack = rng.standard_normal(t.size) * np.exp(-t * 12)
rocks = np.zeros(t.size)
for k in range(28):   # little stone impacts
    s0 = int(rng.uniform(0.05, 1.4) * rate)
    ln = int(0.05 * rate)
    seg = rng.standard_normal(ln) * np.exp(-np.arange(ln) / (rate * 0.012)) * rng.uniform(0.2, 0.6)
    rocks[s0:s0 + ln] += seg[:max(0, min(ln, t.size - s0))]
snd = (rumble * 0.6 * np.exp(-t * 2.2) + crack * 0.7 + rocks * 0.6) * 0.8
write("crumble.wav", snd)
t = np.arange(int(rate * 0.7)) / rate
splash = rng.standard_normal(t.size) * np.exp(-t * 6) * (0.5 + 0.5 * np.sin(t * 40))
write("splash.wav", splash * 0.6)
t = np.arange(int(rate * 0.25)) / rate
write("land.wav", rng.standard_normal(t.size) * np.exp(-t * 30) * 0.5)
# rain: filtered noise with drops, seamless loop (crossfaded ends)
t = np.arange(int(rate * 4.0)) / rate
hiss = rng.standard_normal(t.size)
hiss = np.convolve(hiss, np.ones(3) / 3, "same") - np.convolve(hiss, np.ones(60) / 60, "same")
drops = np.zeros(t.size)
for k in range(260):
    s0 = int(rng.uniform(0, 3.95) * rate); ln = int(0.012 * rate)
    drops[s0:s0 + ln] += rng.standard_normal(ln) * np.exp(-np.arange(ln) / (rate * 0.003)) * rng.uniform(0.1, 0.5)
rain = hiss * 0.35 + drops * 0.5
fade = int(0.3 * rate)
rain[:fade] = rain[:fade] * np.linspace(0, 1, fade) + rain[-fade:] * np.linspace(1, 0, fade)
rain = rain[:-fade]
write("rain.wav", rain * 0.7)
# thunder: long low rumble with a sharp crack
t = np.arange(int(rate * 4.5)) / rate
low = np.cumsum(rng.standard_normal(t.size)); low -= np.convolve(low, np.ones(400) / 400, "same")
low /= np.abs(low).max() + 1e-9
env = np.exp(-t * 0.9) * (0.6 + 0.4 * np.sin(t * 3.3) ** 2)
crackT = rng.standard_normal(t.size) * np.exp(-t * 9)
write("thunder.wav", (low * env * 0.9 + crackT * 0.35) * 0.9)
# fire crackle loop
t = np.arange(int(rate * 3.0)) / rate
base = np.convolve(rng.standard_normal(t.size), np.ones(40) / 40, "same") * 0.6
pops = np.zeros(t.size)
for k in range(90):
    s0 = int(rng.uniform(0, 2.95) * rate); ln = int(0.006 * rate)
    pops[s0:s0 + ln] += rng.standard_normal(ln) * rng.uniform(0.2, 0.9)
write("fire.wav", (base + pops * 0.5) * 0.6)
print("fx assets written")
