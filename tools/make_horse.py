"""Builds assets/models/horse.glb: a stylised rideable horse with Idle / Walk / Run (gallop) / Jump.
Run: python3 tools/make_horse.py"""
import math, os, sys
sys.path.insert(0, os.path.dirname(__file__))
from rigkit import Rig, quat, qmul, X, Y, Z

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "models", "horse.glb")
B = [("Body", None, (0, 1.22, 0)),
     ("Chest", "Body", (0, 0.04, -0.55)), ("Neck", "Chest", (0, 0.22, -0.22)), ("Head", "Neck", (0, 0.42, -0.22)),
     ("Tail", "Body", (0, 0.12, 0.78)),
     ("FrontUpper.L", "Chest", (-0.2, -0.24, -0.04)), ("FrontLower.L", "FrontUpper.L", (0, -0.42, 0)), ("FrontHoof.L", "FrontLower.L", (0, -0.4, 0)),
     ("FrontUpper.R", "Chest", (0.2, -0.24, -0.04)), ("FrontLower.R", "FrontUpper.R", (0, -0.42, 0)), ("FrontHoof.R", "FrontLower.R", (0, -0.4, 0)),
     ("HindUpper.L", "Body", (-0.2, -0.16, 0.58)), ("HindLower.L", "HindUpper.L", (0, -0.46, 0.04)), ("HindHoof.L", "HindLower.L", (0, -0.42, 0)),
     ("HindUpper.R", "Body", (0.2, -0.16, 0.58)), ("HindLower.R", "HindUpper.R", (0, -0.46, 0.04)), ("HindHoof.R", "HindLower.R", (0, -0.42, 0))]
M = {"coat": ((0.42, 0.25, 0.14), 0.75, 0.0), "dark": ((0.1, 0.07, 0.05), 0.85, 0.0), "hoof": ((0.14, 0.12, 0.11), 0.6, 0.0),
     "saddle": ((0.33, 0.18, 0.09), 0.5, 0.0), "blanket": ((0.62, 0.14, 0.1), 0.85, 0.0), "metal": ((0.6, 0.58, 0.55), 0.35, 0.8),
     "white": ((0.88, 0.86, 0.82), 0.8, 0.0)}
r = Rig(B, M)
g = r.g
# body
r.box("coat", "Body", g("Body", 0.0, 0, 0.12), (0.6, 0.6, 1.25), 0.55, 4)
r.box("coat", "Chest", g("Chest", 0.02, 0, 0.0), (0.58, 0.66, 0.5), 0.55, 3)
r.box("coat", "Body", g("Body", 0.02, 0, 0.62), (0.56, 0.58, 0.42), 0.6, 3)            # rump
r.box("blanket", "Body", g("Body", 0.28, 0, -0.08), (0.64, 0.08, 0.62), 0.3)
r.box("saddle", "Body", g("Body", 0.34, 0, -0.08), (0.42, 0.12, 0.5), 0.5)
r.box("saddle", "Body", g("Body", 0.42, 0, -0.3), (0.22, 0.1, 0.08), 0.5, 2)            # horn
for s in (-1, 1):
    r.box("metal", "Body", g("Body", -0.1, 0.33 * s, -0.08), (0.03, 0.34, 0.03), 0.2, 1)  # stirrup straps
    r.box("metal", "Body", g("Body", -0.28, 0.33 * s, -0.08), (0.09, 0.03, 0.12), 0.2, 1)
# neck + head
r.box("coat", "Neck", g("Neck", 0.12, 0, -0.05), (0.32, 0.5, 0.36), 0.55, 3)
r.box("coat", "Neck", g("Neck", 0.38, 0, -0.16), (0.28, 0.36, 0.3), 0.55, 3)
r.box("dark", "Neck", g("Neck", 0.32, 0, 0.1), (0.1, 0.6, 0.14), 0.5, 2)                # mane
r.box("coat", "Head", g("Head", 0.04, 0, -0.16), (0.26, 0.28, 0.42), 0.55, 3)
r.box("coat", "Head", g("Head", -0.03, 0, -0.42), (0.21, 0.22, 0.26), 0.6, 3)            # muzzle
r.box("white", "Head", g("Head", 0.08, 0, -0.38), (0.06, 0.16, 0.06), 0.5, 1)            # blaze
r.box("dark", "Head", g("Head", -0.08, 0, -0.55), (0.18, 0.08, 0.05), 0.5, 1)            # nostrils
for s in (-1, 1):
    r.box("dark", "Head", g("Head", 0.06, 0.13 * s, -0.22), (0.03, 0.05, 0.05), 0.5, 1)   # eyes
    r.box("coat", "Head", g("Head", 0.2, 0.08 * s, 0.0), (0.06, 0.14, 0.05), 0.5, 1)     # ears
r.box("dark", "Head", g("Head", 0.19, 0, 0.06), (0.12, 0.08, 0.14), 0.5, 1)              # forelock
r.box("dark", "Tail", g("Tail", -0.32, 0, 0.08), (0.14, 0.7, 0.14), 0.6, 2)
# legs
for side in "LR":
    for part in ("Front", "Hind"):
        up = part + "Upper." + side; lo = part + "Lower." + side; hf = part + "Hoof." + side
        r.box("coat", up, g(up, -0.2, 0, 0.02), (0.17, 0.48, 0.24), 0.55)
        r.box("coat", lo, g(lo, -0.2), (0.11, 0.44, 0.12), 0.55)
        r.box("hoof", hf, g(hf, -0.04, 0, -0.02), (0.14, 0.09, 0.16), 0.45)
        r.box("white" if part == "Hind" else "coat", lo, g(lo, -0.36), (0.12, 0.1, 0.13), 0.55)

LEGS = {"HL": ("HindUpper.L", "HindLower.L", "HindHoof.L", True), "HR": ("HindUpper.R", "HindLower.R", "HindHoof.R", True),
        "FL": ("FrontUpper.L", "FrontLower.L", "FrontHoof.L", False), "FR": ("FrontUpper.R", "FrontLower.R", "FrontHoof.R", False)}


def legs(ph, offsets, amp, bend):
    out = {}
    for k, off in offsets.items():
        u, l, h, hind = LEGS[k]
        p = ph + off * 2 * math.pi
        s = math.sin(p)
        lift = max(0.0, math.sin(p + math.pi * 0.5))
        out[u] = quat(X, amp * s)
        out[l] = quat(X, (bend * lift) if hind else (-bend * lift))
        out[h] = quat(X, -amp * s * 0.4)
    return out


def idle(ph, t):
    s = math.sin(ph)
    return {"Neck": quat(X, -4 + 3 * s), "Head": quat(X, 4 * math.sin(ph * 2)), "Tail": quat(Z, 10 * math.sin(ph * 1.5)),
            "Body": quat(X, 0.6 * s)}, 0.008 * s


def walk(ph, t):
    d = legs(ph, {"HL": 0.0, "FL": 0.25, "HR": 0.5, "FR": 0.75}, 22, 38)
    d.update({"Neck": quat(X, -6 + 5 * math.sin(ph * 2)), "Head": quat(X, 3 * math.sin(ph * 2)), "Tail": quat(Z, 8 * math.sin(ph)),
              "Body": quat(Z, 1.5 * math.sin(ph))})
    return d, 0.02 * abs(math.sin(ph))


def gallop(ph, t):
    d = legs(ph, {"HL": 0.0, "HR": 0.1, "FL": 0.48, "FR": 0.58}, 46, 70)
    d.update({"Body": quat(X, 7 * math.sin(ph + 0.8)), "Neck": quat(X, -14 + 12 * math.sin(ph + 2.4)), "Head": quat(X, 8 * math.sin(ph + 2.0)),
              "Tail": quat(X, 25 + 10 * math.sin(ph))})
    return d, 0.09 * math.sin(ph + 0.8)


def jump(ph, t):
    k = min(t / 0.9, 1.0)
    tuck = math.sin(k * math.pi)
    d = {}
    for kk, (u, l, h, hind) in LEGS.items():
        d[u] = quat(X, (-40 if hind else 55) * tuck)
        d[l] = quat(X, (60 if hind else -95) * tuck)
    d.update({"Body": quat(X, -12 * math.cos(k * math.pi)), "Neck": quat(X, -10 * tuck), "Tail": quat(X, 35 * tuck)})
    return d, 0.25 * tuck


r.clip("Idle", 3.0, 20, idle)
r.clip("Walk", 1.1, 30, walk)
r.clip("Run", 0.55, 30, gallop)
r.clip("Jump", 0.9, 30, jump)
r.write(OUT, "Horse")
