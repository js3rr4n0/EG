"""Builds assets/scenes/lost_sanctuary.scene.json - the detailed jungle-ruins demo.
Everything is procedural except the explorer (tools/make_explorer.py) and the Khronos Fox sample.
Run:  python3 tools/make_jungle_scene.py
"""
import json, math, os, random

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "scenes", "lost_sanctuary.scene.json")
random.seed(11)
ents = []
_id = [5000]

STONE = {"texture": "textures/nature/stone_albedo.png", "normalMap": "textures/nature/stone_normal.png",
         "ormMap": "textures/nature/stone_orm.png", "triplanar": True, "triplanarScale": 0.32, "roughness": 0.9, "moss": 0.75}
PAVE = {"texture": "textures/nature/paving_albedo.png", "normalMap": "textures/nature/paving_normal.png",
        "ormMap": "textures/nature/paving_orm.png", "triplanar": True, "triplanarScale": 0.28, "roughness": 0.85, "moss": 0.45}


def ent(name, pos, rot=(0, 0, 0), scale=(1, 1, 1), **comps):
    _id[0] += 1
    e = {"id": str(_id[0]), "name": name,
         "transform": {"position": [round(v, 3) for v in pos], "rotation": [round(v, 2) for v in rot], "scale": [round(v, 3) for v in scale]}}
    e.update(comps)
    ents.append(e)
    return e


def mesh(m, **kw):
    d = {"mesh": m}
    d.update(kw)
    return d


def stone(m="Cube", tint=(1, 1, 1, 1), moss=None, **kw):
    d = dict(STONE)
    d.update({"mesh": m, "color": list(tint)})
    if moss is not None: d["moss"] = moss
    d.update(kw)
    return d


def collider(name, pos, half, rot=(0, 0, 0)):
    return ent(name, pos, rot, (1, 1, 1), boxCollider={"halfExtents": list(half), "offset": [0, 0, 0], "isTrigger": False})


def block(name, pos, size, rot=(0, 0, 0), solid=True, **kw):
    e = ent(name, pos, rot, size, meshRenderer=stone(**kw))
    if solid: e["boxCollider"] = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
    return e


def tone():
    g = random.uniform(0.82, 1.05)
    return (g, g * random.uniform(0.97, 1.02), g * random.uniform(0.92, 1.0), 1)


# ------------------------------------------------------------------ world ---
ent("Jungle Terrain", (0, 0, 0), terrain={
    "seed": 7, "chunkSize": 48, "resolution": 48, "viewChunks": 6, "heightScale": 17, "frequency": 0.0075, "octaves": 6,
    "flatCenter": [0, -2], "flatRadius": 30, "flatHeight": 0.0, "pondCenter": [5, 6], "pondRadius": 8.5, "pondDepth": 1.8,
    "grassDensity": 1.0, "treeDensity": 0.95, "rockDensity": 0.7, "fernDensity": 0.55, "bushDensity": 0.8,
    "grassColorBase": [0.07, 0.14, 0.03], "grassColorTip": [0.30, 0.46, 0.13], "grassHeight": 0.62, "tint": [1.0, 1.0, 0.95]})
ent("Pond", (5, -0.45, 6), scale=(26, 1, 26), water={"shallowColor": [0.30, 0.38, 0.26], "deepColor": [0.04, 0.10, 0.07],
                                                      "clarity": 1.3, "waveStrength": 0.6})

# ---------------------------------------------------------- stone path ------
path = [(-5.5, 20), (-5, 16.5), (-4.2, 13), (-3.2, 9.5), (-2.5, 6), (-1.6, 2.5), (-0.8, -1)]
for i in range(len(path) - 1):
    (x0, z0), (x1, z1) = path[i], path[i + 1]
    for k in range(4):
        t = k / 4
        x, z = x0 + (x1 - x0) * t + random.uniform(-0.6, 0.6), z0 + (z1 - z0) * t + random.uniform(-0.4, 0.4)
        if random.random() < 0.15: continue
        w, d = random.uniform(1.1, 1.8), random.uniform(0.9, 1.4)
        ent("Paving", (x, 0.0, z), (random.uniform(-2, 2), random.uniform(-25, 25), random.uniform(-2, 2)), (w, 0.3, d),
            meshRenderer=dict(PAVE, mesh="Cube", color=list(tone())))

# courtyard pavement fragments around the pond
for i in range(40):
    a = random.uniform(0, math.tau); r = random.uniform(9.5, 17)
    x, z = 5 + math.cos(a) * r, 6 + math.sin(a) * r * 0.8
    if x < -12 or z < -10: continue
    ent("Courtyard Tile", (x, 0.0, z), (random.uniform(-3, 3), random.uniform(0, 90), random.uniform(-3, 3)),
        (random.uniform(1.0, 1.7), 0.3, random.uniform(1.0, 1.7)), meshRenderer=dict(PAVE, mesh="Cube", color=list(tone())))

# pond rim stones
for i in range(26):
    a = i / 26 * math.tau + random.uniform(-0.05, 0.05)
    x, z = 5 + math.cos(a) * 8.6, 6 + math.sin(a) * 8.6
    block("Rim Stone", (x, 0.05, z), (1.6, 0.5, 0.7), (0, -math.degrees(a) + 90, random.uniform(-4, 4)), solid=False, tint=tone(), moss=0.9)

# -------------------------------------------------------- arcade (left) ------
for row, xoff in enumerate((-15.0, -19.5)):
    for i in range(4):
        z = -6 + i * 5.2
        if row == 1 and i == 3: continue
        broken = (row == 0 and i == 3)
        h = 6.0 if not broken else 4.0
        ent("Arch", (xoff, 0, z), (0, 90, 0), (5.2, h, 1.5), meshRenderer=stone("Arch", tone()))
        collider("Arch Pillar", (xoff, h * 0.3, z - 2.2), (0.75, h * 0.3, 0.55))
        collider("Arch Pillar", (xoff, h * 0.3, z + 2.2), (0.75, h * 0.3, 0.55))
        if not broken:
            block("Cornice", (xoff, h + 0.2, z), (1.9, 0.4, 5.4), tint=tone())
            ent("Vines", (xoff + random.uniform(-0.4, 0.4), h - 0.1, z + random.uniform(-1.4, 1.4)), (0, random.uniform(0, 180), 0),
                (1, random.uniform(0.7, 1.1), 1), meshRenderer=mesh("Vines %d" % random.randint(1, 3)))
    block("Arcade Wall", (xoff - 0.9, 1.0, 4.5), (0.6, 2.0, 22), tint=tone())

# ---------------------------------------------------- temple (background) ----
steps = 10
for s in range(steps):
    y = (s + 1) * 0.35
    block("Temple Step", (0, y / 2, -12 - s * 0.55), (14 - s * 0.2, y, 0.56), tint=tone(), moss=0.85)
block("Temple Terrace", (0, 1.75, -22), (16, 3.5, 14), tint=tone())
block("Temple Base", (0, 4.6, -24), (12, 2.2, 9), tint=tone())
block("Temple Wall L", (-4.2, 8.2, -24), (3.4, 5.2, 7.6), tint=tone())
block("Temple Wall R", (4.2, 8.2, -24), (3.4, 5.2, 7.6), tint=tone())
ent("Temple Door", (0, 5.7, -20.7), (0, 0, 0), (5.2, 5.6, 1.2), meshRenderer=stone("Arch", tone()))
block("Temple Back", (0, 8.2, -27.4), (5, 5.2, 0.8), tint=tone())
for k, (w, d) in enumerate([(12.5, 9.4), (10.5, 8), (8.5, 6.6), (6.2, 5), (4, 3.4)]):
    block("Temple Roof", (0, 11.1 + k * 0.85, -24), (w, 0.9, d), tint=tone(), moss=0.95)
for x in (-7.2, -4.6, 4.6, 7.2):
    h = 6.5 if abs(x) > 5 else 7.2
    if x == 7.2: h = 3.4   # broken column
    ent("Column", (x, 3.5 + h / 2, -16.4), (0, 0, 0), (0.9, h, 0.9), meshRenderer=stone("Cylinder", tone()),
        boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    block("Column Base", (x, 3.7, -16.4), (1.3, 0.4, 1.3), tint=tone())
    if x != 7.2: block("Column Capital", (x, 3.5 + h + 0.2, -16.4), (1.3, 0.4, 1.3), tint=tone())
block("Lintel", (-5.9, 10.95, -16.4), (4.2, 0.6, 1.3), tint=tone())
ent("Temple Vines", (-3.5, 13.2, -19.9), meshRenderer=mesh("Vines 2"), scale=(1.4, 1.3, 1))
ent("Temple Vines", (3.2, 13.0, -19.9), meshRenderer=mesh("Vines 3"), scale=(1.4, 1.4, 1))
for x in (-2.2, 2.2):
    block("Brazier", (x, 4.0, -18.6), (0.7, 1.0, 0.7), tint=tone())
    ent("Brazier Fire", (x, 4.65, -18.6), scale=(0.25, 0.12, 0.25),
        meshRenderer={"mesh": "Sphere", "color": [1, 0.55, 0.2, 1], "emissive": [5, 2.0, 0.5], "unlit": True, "castShadows": False},
        pointLight={"color": [1.0, 0.6, 0.3], "intensity": 3.0, "range": 9}, script={"class": "Flicker"},
        particles={"preset": "Fire", "spawnBox": [0.25, 0.05, 0.25]})
    ent("Brazier Smoke", (x, 5.4, -18.6), particles={"preset": "Smoke", "rate": 5})

# ------------------------------------------------------------ atmosphere ----
ent("Fireflies", (4, 1.2, 4), particles={"preset": "Fireflies", "spawnBox": [26, 1.6, 22]})
ent("Falling Leaves", (2, 13, 2), particles={"preset": "Falling Leaves", "spawnBox": [34, 2, 34]})
ent("Pond Mist", (5, 0.1, 6), particles={"preset": "Mist", "spawnBox": [14, 0.3, 12]})

# ------------------------------------------------------ ruins (right) -------
block("Ruin Wall", (15, 3, -4), (1.2, 6, 9), (0, 8, 0), tint=tone())
block("Ruin Wall Top", (15.2, 6.6, -6.5), (1.3, 1.2, 4), (0, 8, 4), tint=tone())
block("Ruin Wall 2", (12, 2, -9.5), (7, 4, 1.1), (0, 5, 0), tint=tone())
# breakable ruins: walk up and press E
DESTR = {"pieces": 3, "force": 6, "debrisLifetime": 25, "dust": True, "breakOnImpact": True, "impactSpeed": 9, "sound": "sounds/crumble.wav"}
for (pos, size, rot) in [((-9.5, 1.3, 12.5), (3.2, 2.6, 0.7), (0, 70, 0)), ((-12.5, 1.1, 4.0), (2.6, 2.2, 0.7), (0, 95, 2)),
                         ((10.5, 1.2, 12.0), (3.0, 2.4, 0.7), (0, -20, 0))]:
    e = block("Crumbling Wall", pos, size, rot, tint=tone(), moss=0.8)
    e["destructible"] = dict(DESTR)
e = ent("Cracked Pillar", (-7.5, 1.6, 7.5), (0, 0, 3), (0.8, 3.2, 0.8), meshRenderer=stone("Cube", tone(), moss=0.85),
        boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
e["destructible"] = dict(DESTR, pieces=2)
# floating crates in the pond (buoyancy) - push them in or drop them
for i, (x, z) in enumerate([(3.5, 4.5), (7.0, 8.0), (6.0, 3.0)]):
    ent("Floating Crate", (x, 1.5 + i, z), (0, random.uniform(0, 90), 8), (0.7, 0.7, 0.7),
        meshRenderer={"mesh": "Cube", "texture": "textures/nature/bark_albedo.png", "normalMap": "textures/nature/bark_normal.png",
                      "color": [0.85, 0.7, 0.55, 1], "roughness": 0.8},
        rigidBody={"type": 1, "mass": 1.5, "friction": 0.5, "bounciness": 0.1, "buoyancy": 1.6},
        boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
ent("Ruin Arch", (18.5, 0, 2), (0, 75, 0), (4.5, 5.5, 1.3), meshRenderer=stone("Arch", tone()))
for i in range(6):
    x, z = random.uniform(9, 16), random.uniform(-3, 9)
    ent("Fallen Column", (x, 0.35, z), (random.uniform(-5, 5), random.uniform(0, 180), 90), (0.8, random.uniform(1.2, 2.6), 0.8),
        meshRenderer=stone("Cylinder", tone(), moss=0.9), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
for i in range(14):
    x, z = random.uniform(-12, 18), random.uniform(-11, 16)
    if (x - 5) ** 2 + (z - 6) ** 2 < 100: continue
    s = random.uniform(0.5, 1.2)
    block("Rubble", (x, s * 0.3, z), (s * random.uniform(1, 1.6), s * 0.7, s), (random.uniform(-15, 15), random.uniform(0, 90), random.uniform(-15, 15)),
          tint=tone(), moss=0.9)

# --------------------------------------------------- hand-placed nature -----
for (x, z, s, k) in [(-24, -12, 1.35, 3), (21, -17, 1.45, 1), (25, 9, 1.3, 5), (-23, 16, 1.25, 2), (-9, -19, 1.2, 4), (12, 20, 1.15, 6)]:
    ent("Giant Tree", (x, -0.4, z), (0, random.uniform(0, 360), 0), (s, s, s), meshRenderer=mesh("Tree %d" % k),
        boxCollider={"halfExtents": [0.6, 4, 0.6], "offset": [0, 4, 0], "isTrigger": False})
for i in range(24):
    x, z = random.uniform(-13, 20), random.uniform(-12, 22)
    if (x - 5) ** 2 + (z - 6) ** 2 < 80 or abs(x + 3) < 2 and z > 0: continue
    ent("Fern", (x, 0, z), (0, random.uniform(0, 360), 0), [random.uniform(0.8, 1.5)] * 3, meshRenderer=mesh("Fern %d" % random.randint(1, 3)))
for i in range(10):
    x, z = random.uniform(-13, 20), random.uniform(-12, 20)
    if (x - 5) ** 2 + (z - 6) ** 2 < 90: continue
    s = random.uniform(0.6, 1.8)
    ent("Mossy Rock", (x, -0.1, z), (random.uniform(-10, 10), random.uniform(0, 360), 0), (s, s, s), meshRenderer=mesh("Rock %d" % random.randint(1, 6)),
        boxCollider={"halfExtents": [0.4, 0.25, 0.4], "offset": [0, 0.1, 0], "isTrigger": False})

# ------------------------------------------------------------- decals -------
for i in range(18):
    x, z = random.uniform(-10, 16), random.uniform(-10, 18)
    s = random.uniform(2, 4)
    ent("Moss Decal", (x, 0, z), (0, random.uniform(0, 360), 0), (s, 1.5, s), decal={"texture": "textures/nature/decal_moss.png", "color": [1, 1, 1, 0.9]})
for i in range(14):
    x, z = random.uniform(-8, 14), random.uniform(-10, 20)
    s = random.uniform(2.5, 4.5)
    ent("Leaf Litter", (x, 0, z), (0, random.uniform(0, 360), 0), (s, 1.5, s), decal={"texture": "textures/nature/decal_leaves.png"})
for (x, z) in [(-3.6, 11.5), (-1.9, 4.5), (1.5, 0.5), (-4.6, 15)]:
    ent("Puddle", (x, 0.1, z), (0, random.uniform(0, 360), 0), (2.2, 1, 1.6), decal={"texture": "textures/nature/decal_puddle.png", "wetness": 0.9})
ent("Step Moss", (0, 2.2, -14.4), (-32, 0, 0), (8, 2, 6), decal={"texture": "textures/nature/decal_moss.png", "color": [1, 1, 1, 0.85]})

# -------------------------------------------------------------- gameplay ----
ent("Player", (-5.2, 0.4, 19.5), (0, 8, 0), tag="Player",
    meshRenderer={"mesh": "models/explorer.glb"}, animator={"clip": "Idle", "blendTime": 0.2},
    rigidBody={"type": 1, "mass": 1, "friction": 0.0, "stepHeight": 0.45},
    boxCollider={"halfExtents": [0.25, 0.9, 0.25], "offset": [0, 0.9, 0], "isTrigger": False},
    script={"class": "ThirdPersonController"})
ent("Main Camera", (-5.5, 2.3, 23.6), (-10, 8, 0), camera={"primary": True, "fov": 62, "near": 0.1, "far": 900},
    script={"class": "OrbitCamera"})
ent("Fox", (7, 0, -3), (0, 200, 0), (0.011, 0.011, 0.011), meshRenderer={"mesh": "models/Fox.glb"},
    animator={"clip": "Survey"}, script={"class": "Wanderer"})
for i, (x, y, z) in enumerate([(0, 4.5, -19.5), (-15, 0.9, 7.5), (13.2, 1.3, 3), (5, 0.9, -8.5), (-19.5, 0.9, -3)]):
    ent("Relic %d" % (i + 1), (x, y, z), scale=(0.35, 0.35, 0.35), tag="Relic",
        meshRenderer={"mesh": "Sphere", "color": [1, 0.8, 0.35, 1], "metallic": 1, "roughness": 0.25, "emissive": [2.5, 1.6, 0.4]},
        pointLight={"color": [1, 0.75, 0.4], "intensity": 1.2, "range": 4},
        sphereCollider={"radius": 2.2, "offset": [0, 0, 0], "isTrigger": True}, script={"class": "Relic"})
# intro fly-through (Space skips)
ent("Intro Cinematic", (0, 0, 0), cinematic={
    "duration": 12, "playOnStart": True, "loop": False, "letterbox": True, "skippable": True, "subtitle": "The Lost Sanctuary",
    "keys": [
        {"time": 0, "position": [30, 9, 34], "rotation": [-8, 40, 0], "fov": 55, "aperture": 0.0, "focusDistance": 0},
        {"time": 4, "position": [16, 4.5, 20], "rotation": [-6, 25, 0], "fov": 55, "aperture": 0.6, "focusDistance": 18},
        {"time": 8, "position": [2, 3.2, 10], "rotation": [-4, 5, 0], "fov": 50, "aperture": 0.9, "focusDistance": 26},
        {"time": 12, "position": [-5.5, 2.3, 23.6], "rotation": [-10, 8, 0], "fov": 62, "aperture": 0.0, "focusDistance": 0}]})
ent("Courtyard Trigger", (2, 1, 4), scale=(12, 2, 12), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": True},
    script={"class": "ObjectiveTrigger"})

scene = {
    "engine": "Ember", "version": 2, "name": "The Lost Sanctuary", "gravity": [0, -20, 0],
    "hud": {"title": "THE LOST SANCTUARY", "objective": "Discover the inner courtyard"},
    "environment": {
        "skyTop": [0.42, 0.60, 0.80], "skyHorizon": [0.82, 0.86, 0.74], "ambient": [0.34, 0.40, 0.28], "ambientIntensity": 1.0,
        "sunDirection": [-0.25, -0.62, 0.74], "sunColor": [1.0, 0.88, 0.66], "sunIntensity": 1.0,
        "shadows": True, "shadowDistance": 70, "fogDensity": 0.009, "fogHeightFalloff": 0.06, "fogColor": [0.66, 0.70, 0.55],
        "drawSky": True, "clouds": True, "tonemap": 1, "exposure": 1.0, "bloom": 0.07, "godRays": 1.0,
        "contrast": 1.05, "saturation": 1.12, "temperature": 0.25, "vignette": 0.32, "windStrength": 0.8},
    "entities": ents,
}
with open(OUT, "w") as f:
    json.dump(scene, f, indent=1)
print("wrote", OUT, len(ents), "entities")
