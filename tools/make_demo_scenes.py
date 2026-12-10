"""Builds the two demo scenes (3D and 2D) as Ember scene JSON files.
Run:  python3 tools/make_demo_scenes.py
You can then open and edit them in the editor.
"""
import json, os, random

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "scenes")
os.makedirs(OUT, exist_ok=True)
random.seed(3)
_id = [1000]


def ent(name, pos=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), **comps):
    _id[0] += 1
    e = {"id": str(_id[0]), "name": name,
         "transform": {"position": list(pos), "rotation": list(rot), "scale": list(scale)}}
    e.update(comps)
    return e


def mesh(m="Cube", color=(1, 1, 1, 1), texture="", tiling=(1, 1), **kw):
    d = {"mesh": m, "color": list(color), "texture": texture, "tiling": list(tiling)}
    d.update(kw)
    return d


def box(he=(0.5, 0.5, 0.5), trigger=False):
    return {"halfExtents": list(he), "offset": [0, 0, 0], "isTrigger": trigger}


STATIC = {"type": 0}

# ============================================================== 3D demo =====
e3 = []
e3.append(ent("Main Camera", (0, 7, 11), (-30, 0, 0),
              camera={"primary": True, "fov": 60}, script={"class": "CameraFollow"}))
e3.append(ent("Ground", (0, -0.5, 0), scale=(40, 1, 40),
              meshRenderer=mesh(color=(1, 1, 1, 1), texture="textures/grass.png", tiling=(12, 12), specular=0.05),
              rigidBody=STATIC, boxCollider=box()))
e3.append(ent("Player", (0, 1.5, 4), scale=(0.8, 1.6, 0.8), tag="Player",
              meshRenderer=mesh(color=(1.0, 0.45, 0.15, 1), specular=0.6, shininess=48),
              rigidBody={"type": 1, "mass": 1, "friction": 0.2}, boxCollider=box(),
              script={"class": "PlayerController3D"}))

# stairs of platforms with the prototype texture
steps = [(-4, 0.5, -2), (-7, 1.5, -5), (-4, 2.5, -8), (0, 3.5, -10), (4, 4.5, -8)]
for i, p in enumerate(steps):
    e3.append(ent(f"Platform {i + 1}", p, scale=(3, 0.6, 3),
                  meshRenderer=mesh(texture="textures/grid.png", tiling=(1.5, 1.5), color=(0.75, 0.8, 1.0, 1)),
                  rigidBody=STATIC, boxCollider=box()))
e3.append(ent("Moving Platform", (8, 4.5, -4), scale=(3, 0.6, 3),
              meshRenderer=mesh(texture="textures/grid.png", tiling=(1.5, 1.5), color=(0.55, 1.0, 0.65, 1)),
              rigidBody={"type": 2, "gravityScale": 0}, boxCollider=box(), script={"class": "MovingPlatform"}))

# brick wall + crates you can push
e3.append(ent("Wall", (8, 1.5, 4), scale=(0.8, 3, 8),
              meshRenderer=mesh(texture="textures/brick.png", tiling=(4, 1.5)), rigidBody=STATIC, boxCollider=box()))
for i in range(5):
    x, z = 3 + (i % 3) * 1.1, 2 - (i // 3) * 1.1
    e3.append(ent(f"Crate {i + 1}", (x, 0.5 + (i // 3) * 0.0, z),
                  meshRenderer=mesh(texture="textures/crate.png", specular=0.1),
                  rigidBody={"type": 1, "mass": 2, "friction": 0.8}, boxCollider=box()))

# trees
for i in range(8):
    import math
    a = i / 8 * 6.283
    x, z = math.cos(a) * 15, math.sin(a) * 15
    e3.append(ent(f"Tree Trunk {i + 1}", (x, 1.25, z), scale=(0.5, 2.5, 0.5),
                  meshRenderer=mesh("Cylinder", (0.45, 0.3, 0.18, 1)), rigidBody=STATIC, boxCollider=box()))
    e3.append(ent(f"Tree Leaves {i + 1}", (x, 3.3, z), scale=(2.4, 2.4, 2.4),
                  meshRenderer=mesh("Sphere", (0.2, 0.55 + random.random() * 0.15, 0.25, 1), specular=0.05)))

# coins on the platforms and on the ground
coin_spots = [(p[0], p[1] + 1.2, p[2]) for p in steps] + [(-2, 0.9, 6), (2, 0.9, 7), (6, 0.9, 0), (8, 5.7, -4)]
for i, p in enumerate(coin_spots):
    e3.append(ent(f"Coin {i + 1}", p, (90, 0, 0), (0.7, 0.12, 0.7), tag="Coin",
                  meshRenderer=mesh("Cylinder", (1.0, 0.8, 0.15, 1), specular=1.0, shininess=64,
                                    emissive=[0.25, 0.18, 0.0], castShadows=True),
                  sphereCollider={"radius": 0.9, "offset": [0, 0, 0], "isTrigger": True},
                  script={"class": "Coin"}))

e3.append(ent("Lamp", (0, 6.5, -10), meshRenderer=mesh("Sphere", (1, 0.85, 0.5, 1), unlit=True, castShadows=False),
              scale=(0.3, 0.3, 0.3), pointLight={"color": [1, 0.75, 0.4], "intensity": 2.0, "range": 9}))
e3.append(ent("Music", audioSource={"clip": "", "volume": 0.5, "loop": True, "playOnStart": False}))

scene3d = {"engine": "Ember", "version": 1, "name": "Demo 3D - Coin Hunt", "gravity": [0, -22, 0],
           "environment": {"sunDirection": [-0.45, -1.0, -0.35], "sunIntensity": 1.0, "shadows": True,
                           "shadowDistance": 25, "fogDensity": 0.018, "drawSky": True,
                           "ambient": [0.32, 0.34, 0.4]},
           "entities": e3}

# ============================================================== 2D demo =====
e2 = []
e2.append(ent("Main Camera", (0, 3, 10), camera={"primary": True, "orthographic": True, "orthoSize": 14},
              script={"class": "CameraFollow2D"}))
for i in range(6):
    e2.append(ent(f"Cloud {i + 1}", (-14 + i * 9, 7 + random.random() * 3, -5), scale=(6, 2, 1),
                  spriteRenderer={"texture": "textures/cloud.png", "order": -10, "color": [1, 1, 1, 0.9]}))
e2.append(ent("Hills", (10, -3, -6), scale=(120, 14, 1),
              spriteRenderer={"texture": "", "order": -20, "color": [0.55, 0.78, 0.5, 1]}))


def ground(name, x, y, w, h=1):
    return ent(name, (x, y, 0), scale=(w, h, 1),
               spriteRenderer={"texture": "textures/tile.png", "order": 0, "uvRect": [0, 0, w, h]},
               rigidBody=STATIC, boxCollider=box((0.5, 0.5, 0.5)))


e2.append(ground("Ground A", -4, -0.5, 24))
e2.append(ground("Ground B", 22, -0.5, 18))
e2.append(ground("Ledge 1", 4, 2.5, 4))
e2.append(ground("Ledge 2", 10, 5, 4))
e2.append(ground("Ledge 3", 17, 3, 3))
e2.append(ground("Ledge 4", 28, 4, 5))
e2.append(ent("Player", (-6, 2, 0), scale=(1.4, 1.4, 1), tag="Player",
              spriteRenderer={"texture": "textures/player.png", "order": 5},
              rigidBody={"type": 1, "lockZ": True, "friction": 0.0}, boxCollider=box((0.35, 0.5, 0.5)),
              script={"class": "PlayerController2D"}))
coins2 = [(-2, 1.2), (0, 1.2), (4, 4), (10, 6.5), (13.5, 7), (17, 4.5), (22, 1.2), (25, 1.2), (28, 5.5)]
for i, (x, y) in enumerate(coins2):
    e2.append(ent(f"Coin {i + 1}", (x, y, 0), tag="Coin",
                  spriteRenderer={"texture": "textures/coin.png", "order": 3},
                  boxCollider=box((0.4, 0.4, 0.5), True), script={"class": "Coin"}))
for i in range(4):
    e2.append(ent(f"Crate {i + 1}", (20 + i * 0.0, 1 + i * 1.0, 0),
                  spriteRenderer={"texture": "textures/crate.png", "pixelArt": False, "order": 1},
                  rigidBody={"type": 1, "lockZ": True, "mass": 1.5, "friction": 0.6}, boxCollider=box()))

scene2d = {"engine": "Ember", "version": 1, "name": "Demo 2D - Pixel Platformer", "gravity": [0, -38, 0],
           "environment": {"drawSky": True, "skyHorizon": [0.53, 0.78, 0.98], "shadows": False, "tonemap": 0, "bloom": 0, "clouds": False},
           "entities": e2}

empty = {"engine": "Ember", "version": 1, "name": "Empty", "entities": [
    ent("Main Camera", (0, 4, 10), (-15, 0, 0), camera={"primary": True}),
    ent("Ground", (0, -0.5, 0), scale=(20, 1, 20), meshRenderer=mesh(texture="textures/grid.png", tiling=(5, 5)),
        rigidBody=STATIC, boxCollider=box()),
    ent("Cube", (0, 0.5, 0), meshRenderer=mesh(color=(0.9, 0.9, 0.95, 1)))]}

for name, data in [("demo3d", scene3d), ("demo2d", scene2d), ("empty", empty)]:
    with open(os.path.join(OUT, f"{name}.scene.json"), "w") as f:
        json.dump(data, f, indent=2)
print("scenes written")
