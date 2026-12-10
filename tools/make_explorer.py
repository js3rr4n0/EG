"""Builds assets/models/explorer.glb: an original stylised explorer with a skeleton and
Idle / Walk / Run / Jump animations - a real skinned glTF, the same kind of file Blender or
Mixamo (via Blender) produce. Run:  python3 tools/make_explorer.py
"""
import json, math, os, struct
import numpy as np

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "models", "explorer.glb")
os.makedirs(os.path.dirname(OUT), exist_ok=True)

# ---------------------------------------------------------------- skeleton ---
# name, parent, local offset (rest pose built facing -Z, written out facing +Z like other glTF characters)
BONES = [
    ("Hips", None, (0, 0.98, 0)),
    ("Spine", "Hips", (0, 0.12, 0)),
    ("Chest", "Spine", (0, 0.22, 0)),
    ("Neck", "Chest", (0, 0.22, 0)),
    ("Head", "Neck", (0, 0.08, 0)),
    ("UpperArm.L", "Chest", (-0.21, 0.16, 0)),
    ("LowerArm.L", "UpperArm.L", (0, -0.29, 0)),
    ("Hand.L", "LowerArm.L", (0, -0.26, 0)),
    ("UpperArm.R", "Chest", (0.21, 0.16, 0)),
    ("LowerArm.R", "UpperArm.R", (0, -0.29, 0)),
    ("Hand.R", "LowerArm.R", (0, -0.26, 0)),
    ("UpperLeg.L", "Hips", (-0.1, -0.06, 0)),
    ("LowerLeg.L", "UpperLeg.L", (0, -0.43, 0)),
    ("Foot.L", "LowerLeg.L", (0, -0.42, 0)),
    ("UpperLeg.R", "Hips", (0.1, -0.06, 0)),
    ("LowerLeg.R", "UpperLeg.R", (0, -0.43, 0)),
    ("Foot.R", "LowerLeg.R", (0, -0.42, 0)),
]
IDX = {b[0]: i for i, b in enumerate(BONES)}
glob = {}
for name, parent, off in BONES:
    glob[name] = np.array(off, float) + (glob[parent] if parent else 0)

# ---------------------------------------------------------------- geometry ---
MATS = {
    "skin": (0.78, 0.56, 0.42), "hair": (0.16, 0.10, 0.06), "shirt": (0.80, 0.74, 0.60), "leather": (0.42, 0.25, 0.13),
    "pants": (0.28, 0.24, 0.18), "boots": (0.20, 0.13, 0.08), "canvas": (0.50, 0.40, 0.25), "metal": (0.55, 0.52, 0.48),
}
prims = {k: {"p": [], "n": [], "j": [], "i": []} for k in MATS}


def add_box(mat, bone, center, size, round_=0.35, seg=3):
    """Rounded box (superellipsoid-ish) rigidly bound to a bone."""
    P = prims[mat]
    base = len(P["p"])
    c = np.array(center, float); s = np.array(size, float) / 2
    # build from a subdivided cube projected toward a rounded shape
    verts, idx = [], []
    faces = [((1, 0, 0), (0, 1, 0), (0, 0, 1)), ((-1, 0, 0), (0, 0, 1), (0, 1, 0)), ((0, 1, 0), (0, 0, 1), (1, 0, 0)),
             ((0, -1, 0), (1, 0, 0), (0, 0, 1)), ((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (0, 1, 0), (1, 0, 0))]
    for n, u, v in faces:
        n, u, v = map(np.array, (n, u, v))
        start = len(verts)
        for a in range(seg + 1):
            for b in range(seg + 1):
                q = n + u * (a / seg * 2 - 1) + v * (b / seg * 2 - 1)
                # round: blend cube point toward sphere point
                sph = q / np.linalg.norm(q)
                q = q * (1 - round_) + sph * round_ * np.sqrt(3) * 0.75
                verts.append(q)
        for a in range(seg):
            for b in range(seg):
                i0 = start + a * (seg + 1) + b
                i1, i2, i3 = i0 + 1, i0 + seg + 1, i0 + seg + 2
                idx += [i0, i2, i3, i0, i3, i1]
    verts = np.array(verts)
    verts = verts / np.abs(verts).max(axis=0) * s
    norms = np.zeros_like(verts)
    for k in range(0, len(idx), 3):
        a, b, cc = verts[idx[k]], verts[idx[k + 1]], verts[idx[k + 2]]
        fn = np.cross(b - a, cc - a)
        # ensure outward
        if np.dot(fn, a + b + cc) < 0:
            idx[k + 1], idx[k + 2] = idx[k + 2], idx[k + 1]
            fn = -fn
        for t in (idx[k], idx[k + 1], idx[k + 2]): norms[t] += fn
    norms /= np.linalg.norm(norms, axis=1, keepdims=True) + 1e-9
    for p, nn in zip(verts, norms):
        P["p"].append(tuple(p + c)); P["n"].append(tuple(nn)); P["j"].append(IDX[bone])
    P["i"] += [base + i for i in idx]


def g(name, dy=0.0, dx=0.0, dz=0.0):
    return glob[name] + np.array([dx, dy, dz])


# torso
add_box("pants", "Hips", g("Hips", 0.0), (0.34, 0.2, 0.22))
add_box("leather", "Hips", g("Hips", 0.09), (0.36, 0.06, 0.24), 0.2)                # belt
add_box("metal", "Hips", g("Hips", 0.09, 0, -0.125), (0.07, 0.05, 0.02), 0.1, 1)    # buckle
add_box("shirt", "Spine", g("Spine", 0.1), (0.33, 0.24, 0.21))
add_box("leather", "Chest", g("Chest", 0.08), (0.40, 0.3, 0.25), 0.3)               # vest
add_box("shirt", "Chest", g("Chest", 0.2, 0, -0.04), (0.18, 0.06, 0.12), 0.4)      # collar
add_box("canvas", "Chest", g("Chest", 0.05, 0, 0.2), (0.32, 0.42, 0.18), 0.25)      # backpack
add_box("leather", "Chest", g("Chest", 0.1, 0, 0.295), (0.22, 0.16, 0.05), 0.25)    # pocket
add_box("hair", "Chest", g("Chest", 0.3, 0, 0.2), (0.38, 0.11, 0.11), 0.7)         # bedroll
add_box("leather", "Chest", g("Chest", 0.1, -0.12, -0.13), (0.04, 0.42, 0.02), 0.1, 1)  # straps
add_box("leather", "Chest", g("Chest", 0.1, 0.12, -0.13), (0.04, 0.42, 0.02), 0.1, 1)
# head
add_box("skin", "Neck", g("Neck", 0.04), (0.1, 0.1, 0.1), 0.6)
add_box("skin", "Head", g("Head", 0.12), (0.2, 0.25, 0.22), 0.75, 4)
add_box("hair", "Head", g("Head", 0.2, 0, 0.02), (0.215, 0.14, 0.22), 0.8, 4)
add_box("skin", "Head", g("Head", 0.11, 0, -0.115), (0.04, 0.05, 0.04), 0.6, 1)     # nose
# arms
for side in "LR":
    add_box("shirt", "UpperArm." + side, g("UpperArm." + side, -0.13), (0.11, 0.3, 0.11), 0.5)
    add_box("skin", "LowerArm." + side, g("LowerArm." + side, -0.12), (0.09, 0.26, 0.09), 0.5)
    add_box("leather", "LowerArm." + side, g("LowerArm." + side, -0.17), (0.105, 0.12, 0.105), 0.4)  # bracer
    add_box("skin", "Hand." + side, g("Hand." + side, -0.06), (0.08, 0.12, 0.05), 0.5)
    add_box("pants", "UpperLeg." + side, g("UpperLeg." + side, -0.2), (0.15, 0.44, 0.16), 0.45)
    add_box("pants", "LowerLeg." + side, g("LowerLeg." + side, -0.12), (0.13, 0.24, 0.14), 0.45)
    add_box("boots", "LowerLeg." + side, g("LowerLeg." + side, -0.32), (0.14, 0.22, 0.15), 0.4)
    add_box("boots", "Foot." + side, g("Foot." + side, -0.02, 0, -0.05), (0.13, 0.08, 0.25), 0.35)

# ---------------------------------------------------------------- animation ---
def quat(axis, deg):
    a = math.radians(deg) / 2
    ax = np.array(axis, float); ax /= np.linalg.norm(ax)
    return (*(ax * math.sin(a)), math.cos(a))


def qmul(a, b):
    x1, y1, z1, w1 = a; x2, y2, z2, w2 = b
    return (w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2, w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
            w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2, w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2)


X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


def clip(name, duration, fps, pose_fn):
    frames = int(duration * fps) + 1
    times = [i / fps for i in range(frames)]
    rot = {b[0]: [] for b in BONES}
    hip_t = []
    for t in times:
        ph = t / duration * 2 * math.pi
        rots, hy = pose_fn(ph, t)
        for b in BONES:
            rot[b[0]].append(rots.get(b[0], (0, 0, 0, 1)))
        hip_t.append(tuple(np.array(BONES[0][2]) + np.array([0, hy, 0])))
    return name, times, rot, hip_t


def idle(ph, t):
    br = math.sin(ph)
    return {"Chest": quat(X, 2 * br), "Head": quat(Y, 6 * math.sin(ph * 0.5)),
            "UpperArm.L": quat(Z, -4 - br), "UpperArm.R": quat(Z, 4 + br),
            "LowerArm.L": quat(X, 8), "LowerArm.R": quat(X, 8)}, 0.005 * br


def gait(amp_leg, amp_knee, amp_arm, elbow, lean, bob):
    def f(ph, t):
        s = math.sin(ph)
        kneeL = max(0.0, math.sin(ph + math.pi * 0.5)) * amp_knee
        kneeR = max(0.0, math.sin(ph + math.pi * 1.5)) * amp_knee
        return {
            "UpperLeg.L": quat(X, amp_leg * s), "UpperLeg.R": quat(X, -amp_leg * s),
            "LowerLeg.L": quat(X, -kneeL - 4), "LowerLeg.R": quat(X, -kneeR - 4),
            "Foot.L": quat(X, kneeL * 0.3 - amp_leg * s * 0.3), "Foot.R": quat(X, kneeR * 0.3 + amp_leg * s * 0.3),
            "UpperArm.L": qmul(quat(X, -amp_arm * s), quat(Z, -6)), "UpperArm.R": qmul(quat(X, amp_arm * s), quat(Z, 6)),
            "LowerArm.L": quat(X, elbow + 10 * max(0, -s)), "LowerArm.R": quat(X, elbow + 10 * max(0, s)),
            "Spine": quat(X, lean), "Chest": quat(Y, 6 * s), "Hips": quat(Y, -5 * s),
            "Head": quat(X, -lean * 0.6),
        }, -bob * abs(math.cos(ph))
    return f


def jump(ph, t):
    k = min(t / 0.8, 1.0)
    crouch = math.sin(k * math.pi)
    return {"UpperLeg.L": quat(X, 40 * crouch), "UpperLeg.R": quat(X, 25 * crouch),
            "LowerLeg.L": quat(X, -70 * crouch), "LowerLeg.R": quat(X, -50 * crouch),
            "UpperArm.L": quat(Z, -40 * crouch), "UpperArm.R": quat(Z, 40 * crouch),
            "LowerArm.L": quat(X, 30 * crouch), "LowerArm.R": quat(X, 30 * crouch), "Spine": quat(X, 8 * crouch)}, 0.0


def swim(ph, t):
    s, c = math.sin(ph), math.cos(ph)
    return {"UpperArm.L": qmul(quat(X, 70 + 25 * s), quat(Z, -35 - 30 * c)), "UpperArm.R": qmul(quat(X, 70 + 25 * s), quat(Z, 35 + 30 * c)),
            "LowerArm.L": quat(X, 35 + 25 * c), "LowerArm.R": quat(X, 35 + 25 * c),
            "UpperLeg.L": quat(X, 20 + 25 * s), "UpperLeg.R": quat(X, 20 - 25 * s),
            "LowerLeg.L": quat(X, -35 - 20 * c), "LowerLeg.R": quat(X, -35 + 20 * c),
            "Spine": quat(X, 12), "Head": quat(X, -18)}, 0.04 * s


def fall(ph, t):
    s = math.sin(ph * 2)
    return {"UpperArm.L": quat(Z, -70 + 8 * s), "UpperArm.R": quat(Z, 70 - 8 * s), "LowerArm.L": quat(X, 20), "LowerArm.R": quat(X, 20),
            "UpperLeg.L": quat(X, 25 + 10 * s), "UpperLeg.R": quat(X, 5 - 10 * s), "LowerLeg.L": quat(X, -40), "LowerLeg.R": quat(X, -25),
            "Spine": quat(X, -6), "Head": quat(X, 8)}, 0.0


def land(ph, t):
    k = min(t / 0.45, 1.0)
    c = math.sin(k * math.pi) * (1 - k * 0.3)
    return {"UpperLeg.L": quat(X, 45 * c), "UpperLeg.R": quat(X, 45 * c), "LowerLeg.L": quat(X, -80 * c), "LowerLeg.R": quat(X, -80 * c),
            "Foot.L": quat(X, 35 * c), "Foot.R": quat(X, 35 * c), "Spine": quat(X, 20 * c),
            "UpperArm.L": quat(Z, -25 * c), "UpperArm.R": quat(Z, 25 * c)}, -0.28 * c


def interact(ph, t):
    k = min(t / 0.7, 1.0)
    wind = math.sin(min(k / 0.45, 1.0) * math.pi * 0.5)
    hit = max(0.0, (k - 0.45) / 0.55)
    swing = wind * (1 - hit) * -60 + hit * 95 * math.sin(hit * math.pi * 0.5) * (1 - hit * 0.4)
    return {"UpperArm.R": qmul(quat(X, 40 + swing), quat(Z, 20)), "LowerArm.R": quat(X, 60 - hit * 40),
            "UpperArm.L": quat(X, 25), "LowerArm.L": quat(X, 45), "Chest": quat(Y, -25 * wind + 45 * hit),
            "Spine": quat(X, 8 * hit), "UpperLeg.L": quat(X, 18), "UpperLeg.R": quat(X, -12), "LowerLeg.R": quat(X, -15)}, -0.03 * hit


def climb(ph, t):
    s, c = math.sin(ph), math.cos(ph)
    return {"UpperArm.L": qmul(quat(X, 150 + 25 * s), quat(Z, -15)), "UpperArm.R": qmul(quat(X, 150 - 25 * s), quat(Z, 15)),
            "LowerArm.L": quat(X, 30 + 25 * max(0, -s)), "LowerArm.R": quat(X, 30 + 25 * max(0, s)),
            "UpperLeg.L": quat(X, 35 + 30 * max(0, -s)), "UpperLeg.R": quat(X, 35 + 30 * max(0, s)),
            "LowerLeg.L": quat(X, -60 - 25 * max(0, -s)), "LowerLeg.R": quat(X, -60 - 25 * max(0, s)),
            "Spine": quat(X, 10), "Head": quat(X, -25)}, 0.02 * c


def glide(ph, t):
    s = math.sin(ph)
    return {"UpperArm.L": qmul(quat(X, 165), quat(Z, -18 + 3 * s)), "UpperArm.R": qmul(quat(X, 165), quat(Z, 18 + 3 * s)),
            "LowerArm.L": quat(X, 15), "LowerArm.R": quat(X, 15), "UpperLeg.L": quat(X, -12 + 5 * s), "UpperLeg.R": quat(X, -8 - 5 * s),
            "LowerLeg.L": quat(X, -20), "LowerLeg.R": quat(X, -15), "Spine": quat(X, 6), "Chest": quat(Z, 4 * s)}, 0.0


def ride(ph, t):
    s = math.sin(ph * 2)
    return {"UpperLeg.L": qmul(quat(X, 75), quat(Z, -22)), "UpperLeg.R": qmul(quat(X, 75), quat(Z, 22)),
            "LowerLeg.L": quat(X, -85), "LowerLeg.R": quat(X, -85), "Foot.L": quat(X, 15), "Foot.R": quat(X, 15),
            "UpperArm.L": qmul(quat(X, 45), quat(Z, -8)), "UpperArm.R": qmul(quat(X, 45), quat(Z, 8)),
            "LowerArm.L": quat(X, 55), "LowerArm.R": quat(X, 55), "Spine": quat(X, 10 + 3 * s), "Head": quat(X, -8)}, -0.48 + 0.02 * s


def slash(direction, raise_=0.0):
    def f(ph, t):
        k = min(t / 0.5, 1.0)
        wind = math.sin(min(k / 0.35, 1.0) * math.pi * 0.5)
        hit = max(0.0, (k - 0.35) / 0.65)
        sw = (-70 * wind * (1 - hit) + 120 * math.sin(hit * math.pi * 0.5)) * direction
        return {"UpperArm.R": qmul(quat(X, 80 + raise_ * (1 - hit) - raise_ * 0.6 * hit), quat(Y, sw)), "LowerArm.R": quat(X, 25),
                "Chest": quat(Y, sw * 0.45), "Spine": quat(Y, sw * 0.2), "UpperArm.L": qmul(quat(X, 30), quat(Z, -25)),
                "LowerArm.L": quat(X, 50), "UpperLeg.L": quat(X, 22), "UpperLeg.R": quat(X, -14), "LowerLeg.L": quat(X, -18),
                "LowerLeg.R": quat(X, -10)}, -0.04 * hit
    return f


def slam(ph, t):
    k = min(t / 0.7, 1.0)
    up = math.sin(min(k / 0.45, 1.0) * math.pi * 0.5)
    down = max(0.0, (k - 0.45) / 0.55)
    a = 170 * up * (1 - down) + (170 - 150 * math.sin(down * math.pi * 0.5)) * (1 if down > 0 else 0)
    if down == 0: a = 170 * up
    return {"UpperArm.R": quat(X, a), "UpperArm.L": quat(X, a * 0.9), "LowerArm.R": quat(X, 20), "LowerArm.L": quat(X, 20),
            "Spine": quat(X, -10 * up + 30 * down), "UpperLeg.L": quat(X, 30 * down), "LowerLeg.L": quat(X, -40 * down),
            "UpperLeg.R": quat(X, -15 * down)}, -0.12 * down


def block(ph, t):
    s = math.sin(ph) * 2
    return {"UpperArm.L": qmul(quat(X, 75), quat(Z, 25)), "UpperArm.R": qmul(quat(X, 75), quat(Z, -25)),
            "LowerArm.L": quat(X, 95), "LowerArm.R": quat(X, 95), "Spine": quat(X, 10), "Head": quat(X, 6),
            "UpperLeg.L": quat(X, 25 + s), "UpperLeg.R": quat(X, -5), "LowerLeg.L": quat(X, -30), "LowerLeg.R": quat(X, -20)}, -0.06


def dodge(ph, t):
    k = min(t / 0.55, 1.0)
    tuck = math.sin(k * math.pi)
    return {"Hips": quat(X, -360 * k), "Spine": quat(X, 40 * tuck), "Head": quat(X, 30 * tuck),
            "UpperLeg.L": quat(X, 90 * tuck), "UpperLeg.R": quat(X, 90 * tuck), "LowerLeg.L": quat(X, -120 * tuck),
            "LowerLeg.R": quat(X, -120 * tuck), "UpperArm.L": quat(X, 60 * tuck), "UpperArm.R": quat(X, 60 * tuck),
            "LowerArm.L": quat(X, 90 * tuck), "LowerArm.R": quat(X, 90 * tuck)}, -0.45 * tuck


def cast(ph, t):
    k = min(t / 0.6, 1.0)
    push = math.sin(min(k / 0.5, 1.0) * math.pi * 0.5) * (1 - max(0.0, (k - 0.7) / 0.3) * 0.5)
    return {"UpperArm.L": qmul(quat(X, 40 + 50 * push), quat(Z, 10)), "UpperArm.R": qmul(quat(X, 40 + 50 * push), quat(Z, -10)),
            "LowerArm.L": quat(X, 60 - 50 * push), "LowerArm.R": quat(X, 60 - 50 * push), "Spine": quat(X, -6 + 10 * push),
            "UpperLeg.L": quat(X, 20), "UpperLeg.R": quat(X, -10), "LowerLeg.L": quat(X, -15)}, 0.0


def bow(ph, t):
    s = math.sin(ph) * 1.5
    return {"UpperArm.L": qmul(quat(X, 88), quat(Z, -8)), "LowerArm.L": quat(X, 5), "UpperArm.R": qmul(quat(X, 85), quat(Y, 35)),
            "LowerArm.R": quat(X, 130), "Chest": quat(Y, -35), "Spine": quat(Y, -20), "Head": quat(Y, 40),
            "UpperLeg.L": quat(X, 15 + s), "UpperLeg.R": quat(X, -10)}, 0.0


CLIPS = [clip("Idle", 3.0, 20, idle), clip("Swim", 1.4, 30, swim), clip("Fall", 0.8, 30, fall), clip("Land", 0.45, 30, land),
         clip("Strike", 0.7, 30, interact), clip("Walk", 1.0, 30, gait(28, 45, 22, 15, 4, 0.03)),
         clip("Run", 0.66, 30, gait(48, 95, 45, 75, 12, 0.06)), clip("Jump", 0.8, 30, jump),
         clip("Climb", 0.9, 30, climb), clip("Glide", 1.2, 30, glide), clip("Ride", 0.5, 30, ride),
         clip("Attack1", 0.5, 30, slash(1.0)), clip("Attack2", 0.5, 30, slash(-1.0, 20)), clip("Attack3", 0.7, 30, slam),
         clip("Block", 1.0, 20, block), clip("Dodge", 0.55, 30, dodge), clip("Cast", 0.6, 30, cast), clip("Bow", 1.0, 20, bow)]

# ---------------------------------------------------------------- glb write ---
blob = bytearray()
views, accessors = [], []


def push(data, target=None):
    while len(blob) % 4: blob.append(0)
    off = len(blob)
    blob.extend(data)
    v = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
    if target: v["target"] = target
    views.append(v)
    return len(views) - 1


def accessor(arr, ctype, typ, target=None, minmax=False, normalized=False):
    raw = arr.tobytes()
    v = push(raw, target)
    count = arr.shape[0]
    a = {"bufferView": v, "componentType": ctype, "count": count, "type": typ}
    if minmax:
        a["min"] = arr.min(axis=0).tolist() if arr.ndim > 1 else [float(arr.min())]
        a["max"] = arr.max(axis=0).tolist() if arr.ndim > 1 else [float(arr.max())]
    accessors.append(a)
    return len(accessors) - 1


# Face +Z like standard glTF / Blender / Mixamo characters: rotate everything 180 degrees around Y.
FLIP = np.array([-1.0, 1.0, -1.0], np.float32)
def flip_q(q):   # R q R^-1 with R = 180 deg about Y  ->  (-x, y, -z, w)
    return (-q[0], q[1], -q[2], q[3])

materials, primitives = [], []
for mat, col in MATS.items():
    P = prims[mat]
    if not P["i"]: continue
    materials.append({"name": mat, "pbrMetallicRoughness": {"baseColorFactor": [*col, 1.0], "metallicFactor": 0.8 if mat == "metal" else 0.0,
                                                           "roughnessFactor": 0.45 if mat in ("metal", "leather", "boots") else 0.8}})
    pos = np.array(P["p"], np.float32) * FLIP
    nrm = np.array(P["n"], np.float32) * FLIP
    jnt = np.zeros((len(P["j"]), 4), np.uint16); jnt[:, 0] = P["j"]
    wgt = np.zeros((len(P["j"]), 4), np.float32); wgt[:, 0] = 1.0
    ind = np.array(P["i"], np.uint32)
    primitives.append({"attributes": {"POSITION": accessor(pos, 5126, "VEC3", 34962, True), "NORMAL": accessor(nrm, 5126, "VEC3", 34962),
                                      "JOINTS_0": accessor(jnt, 5123, "VEC4", 34962), "WEIGHTS_0": accessor(wgt, 5126, "VEC4", 34962)},
                       "indices": accessor(ind, 5125, "SCALAR", 34963), "material": len(materials) - 1})

nodes = []
for name, parent, off in BONES:
    nodes.append({"name": name, "translation": list(map(float, np.array(off) * FLIP))})
for i, (name, parent, off) in enumerate(BONES):
    kids = [j for j, b in enumerate(BONES) if b[1] == name]
    if kids: nodes[i]["children"] = kids
inv = []
for name, parent, off in BONES:
    m = np.eye(4, dtype=np.float32); m[:3, 3] = -glob[name] * FLIP
    inv.append(m.T.flatten())   # column-major
ibm = accessor(np.array(inv, np.float32), 5126, "MAT4")
mesh_node = len(nodes)
nodes.append({"name": "ExplorerMesh", "mesh": 0, "skin": 0})

anims = []
for name, times, rot, hip_t in CLIPS:
    tacc = accessor(np.array(times, np.float32), 5126, "SCALAR", None, True)
    samplers, channels = [], []
    for b in BONES:
        vals = np.array([flip_q(q) for q in rot[b[0]]], np.float32)
        samplers.append({"input": tacc, "output": accessor(vals, 5126, "VEC4"), "interpolation": "LINEAR"})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": IDX[b[0]], "path": "rotation"}})
    samplers.append({"input": tacc, "output": accessor(np.array(hip_t, np.float32) * FLIP, 5126, "VEC3"), "interpolation": "LINEAR"})
    channels.append({"sampler": len(samplers) - 1, "target": {"node": 0, "path": "translation"}})
    anims.append({"name": name, "samplers": samplers, "channels": channels})

gltf = {
    "asset": {"version": "2.0", "generator": "Ember make_explorer.py"},
    "scene": 0, "scenes": [{"nodes": [0, mesh_node]}],
    "nodes": nodes, "meshes": [{"name": "Explorer", "primitives": primitives}],
    "skins": [{"joints": list(range(len(BONES))), "inverseBindMatrices": ibm, "skeleton": 0}],
    "materials": materials, "animations": anims,
    "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}],
}
js = json.dumps(gltf, separators=(",", ":")).encode()
while len(js) % 4: js += b" "
while len(blob) % 4: blob.append(0)
with open(OUT, "wb") as f:
    f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
    f.write(struct.pack("<II", len(js), 0x4E4F534A)); f.write(js)
    f.write(struct.pack("<II", len(blob), 0x004E4942)); f.write(blob)
print("wrote", OUT, os.path.getsize(OUT), "bytes,", sum(len(p["i"]) // 3 for p in prims.values()), "triangles")
