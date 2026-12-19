"""Gathers the models, sounds and music of the sample game "The Lake That Remembers" into its project folder.

Sources (all free to use; see CREDITS.txt written next to the game):
  KayKit by Kay Lousberg (CC0)            github.com/KayKit-Game-Assets  - characters, skeletons, weapons, props, dungeon
  Ambience Redo by TenPlus1 (sounds CC0 / CC BY 3.0)   github.com/minetest-mirrors/ambience
  sounds mod by AntumMT (CC0 / CC BY / CC BY-SA)       github.com/AntumMT/mod-sounds
  Tanner Helland's free music (CC BY 4.0)              github.com/tannerhelland/free-music
The shovel and the memory stone are made here (same licence as Ember).

    python3 tools/import_lake_assets.py <folder with the clones> [<game folder>]
"""
import json
import math
import os
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(__file__))
from gltf_prune import prune  # noqa: E402

SRC = sys.argv[1] if len(sys.argv) > 1 else "/tmp/dl"
GAME = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), "..", "samples", "The Lake That Remembers")
ADV = os.path.join(SRC, "KayKit-Character-Pack-Adventures-1.0/addons/kaykit_character_pack_adventures")
SKL = os.path.join(SRC, "KayKit-Character-Pack-Skeletons-1.0/addons/kaykit_character_pack_skeletons")
HAL = os.path.join(SRC, "KayKit-Halloween-Bits-1.0/addons/kaykit_halloween_bits/Assets/gltf")
HEX = os.path.join(SRC, "KayKit-Medieval-Hexagon-Pack-1.0/addons/kaykit_medieval_hexagon_pack/Assets/gltf")
DUN = os.path.join(SRC, "KayKit-Dungeon-Remastered-1.0/addons/kaykit_dungeon_remastered/Assets/gltf")
AMB = os.path.join(SRC, "ambience/sounds")
MOD = os.path.join(SRC, "mod-sounds/sounds")
MUS = os.path.join(SRC, "free-music")


def out(*p):
    path = os.path.join(GAME, *p)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    return path


# ------------------------------------------------------------------ characters ---
HERO = ["Idle", "Walking_A", "Walking_Backwards", "Running_A", "Running_Strafe_Left", "Running_Strafe_Right", "Jump_Full_Short", "Jump_Start",
        "Jump_Idle", "Jump_Land", "1H_Melee_Attack_Chop", "1H_Melee_Attack_Slice_Diagonal", "1H_Melee_Attack_Slice_Horizontal",
        "2H_Melee_Attack_Chop", "2H_Melee_Attack_Spin", "Unarmed_Melee_Attack_Kick", "Block", "Dodge_Forward", "Hit_A", "Hit_B", "Death_A",
        "Interact", "PickUp", "Use_Item", "Cheer", "Sit_Floor_Idle", "Spellcast_Raise", "Throw"]
HERMIT = ["Idle", "Walking_A", "Interact", "Spellcast_Long", "Spellcasting", "Spellcast_Raise", "Sit_Floor_Idle", "Cheer", "Use_Item",
          "Hit_A", "Death_A", "PickUp"]
SKELETON = ["Idle", "Idle_Combat", "Walking_D_Skeletons", "Walking_A", "Running_A", "Running_B", "1H_Melee_Attack_Chop",
            "1H_Melee_Attack_Slice_Diagonal", "2H_Melee_Attack_Spin", "2H_Melee_Attack_Chop", "Block", "Hit_A", "Hit_B", "Death_C_Skeletons",
            "Death_A", "Skeletons_Awaken_Floor", "Skeletons_Inactive_Floor_Pose", "Spellcast_Shoot", "Spellcasting", "Taunt", "Cheer"]


def characters():
    jobs = [(os.path.join(ADV, "Characters/gltf/Rogue_Hooded.glb"), "models/characters/wanderer.glb", HERO),
            (os.path.join(ADV, "Characters/gltf/Mage.glb"), "models/characters/hermit.glb", HERMIT),
            (os.path.join(SKL, "Characters/gltf/Skeleton_Minion.glb"), "models/characters/skeleton_minion.glb", SKELETON),
            (os.path.join(SKL, "Characters/gltf/Skeleton_Warrior.glb"), "models/characters/skeleton_warrior.glb", SKELETON),
            (os.path.join(SKL, "Characters/gltf/Skeleton_Mage.glb"), "models/characters/skeleton_mage.glb", SKELETON)]
    for src, dst, keep in jobs:
        kept = prune(src, out(dst), keep)
        print("  %-38s %5d KB  %d animations" % (dst, os.path.getsize(out(dst)) // 1024, len(kept)))


# ---------------------------------------------------------------- gltf + its files ---
def copy_gltf(src, dst_dir, name=None):
    j = json.load(open(src))
    base = os.path.dirname(src)
    for coll in ("buffers", "images"):
        for b in j.get(coll, []):
            uri = b.get("uri")
            if uri and not uri.startswith("data:"):
                d = out(dst_dir, uri)
                if not os.path.exists(d): shutil.copyfile(os.path.join(base, uri), d)
    dst = out(dst_dir, name or os.path.basename(src))
    shutil.copyfile(src, dst)
    return dst


def props():
    weapons = [(os.path.join(ADV, "Assets/gltf"), n) for n in ["sword_1handed", "shield_round", "axe_1handed", "dagger", "staff"]]
    weapons += [(os.path.join(SKL, "Assets/gltf"), n) for n in ["Skeleton_Blade", "Skeleton_Shield_Large_A", "Skeleton_Shield_Small_A", "Skeleton_Staff",
                                                               "Skeleton_Axe"]]
    for d, n in weapons: copy_gltf(os.path.join(d, n + ".gltf"), "models/weapons")
    hal = ["arch", "arch_gate", "bench", "bone_A", "bone_B", "bone_C", "candle_triple", "candle_melted", "coffin", "coffin_decorated", "crypt", "fence",
           "fence_broken", "fence_gate", "fence_pillar", "fence_pillar_broken", "floor_dirt", "floor_dirt_grave", "floor_dirt_small", "grave_A",
           "grave_A_destroyed", "grave_B", "gravemarker_A", "gravemarker_B", "gravestone", "lantern_hanging", "lantern_standing", "path_A", "path_B",
           "pillar", "plaque_candles", "post_lantern", "post_skull", "ribcage", "shrine", "shrine_candles", "skull", "skull_candle", "tree_dead_large",
           "tree_dead_medium", "tree_dead_small", "tree_pine_yellow_large", "tree_pine_yellow_medium", "tree_pine_orange_large"]
    for n in hal: copy_gltf(os.path.join(HAL, n + ".gltf"), "models/graveyard")
    hexes = {"decoration/nature": ["tree_single_A", "tree_single_B", "trees_A_large", "trees_A_medium", "trees_A_small", "trees_B_large",
                                   "trees_B_medium", "trees_B_small", "rock_single_A", "rock_single_B", "rock_single_C", "rock_single_D",
                                   "rock_single_E", "mountain_A", "mountain_B", "mountain_C", "waterlily_A", "waterlily_B", "waterplant_A",
                                   "waterplant_B", "waterplant_C", "cloud_big", "cloud_small"],
             "decoration/props": ["tent", "barrel", "sack", "bucket_water", "wheelbarrow", "crate_A_big", "crate_open", "resource_lumber",
                                  "fence_wood_straight", "ladder", "weaponrack"]}
    for sub, names in hexes.items():
        for n in names:
            p = os.path.join(HEX, sub, n + ".gltf")
            if os.path.exists(p): copy_gltf(p, "models/lake")
            else: print("  (missing %s)" % p)
    for n in ["building_home_A_blue", "building_destroyed", "building_well_blue", "building_bridge_A"]:
        for root, _, files in os.walk(os.path.join(HEX, "buildings")):
            if n + ".gltf" in files: copy_gltf(os.path.join(root, n + ".gltf"), "models/lake"); break
    dun = ["wall", "wall_arched", "wall_doorway", "wall_corner", "wall_broken", "wall_half", "wall_cracked", "wall_gated", "wall_pillar",
           "wall_window_closed", "floor_tile_large", "floor_tile_large_rocks", "floor_tile_small_broken_A", "floor_tile_small_weeds_A",
           "floor_dirt_large", "floor_dirt_large_rocky", "stairs", "stairs_walled", "stairs_wide", "pillar", "pillar_decorated", "column",
           "torch_mounted", "torch_lit", "candle_lit", "candle_triple", "barrel_large", "barrel_small_stack", "box_large", "crates_stacked",
           "rubble_large", "rubble_half", "banner_patternA_blue", "banner_thin_blue", "key", "keyring_hanging", "coin_stack_large",
           "bottle_A_green", "table_medium_broken", "chair", "shelf_small_candles", "sword_shield_broken", "bed_floor", "trunk_large_A"]
    for n in dun:
        for cand in (n + ".gltf.glb", n + ".glb"):
            p = os.path.join(DUN, cand)
            if os.path.exists(p):
                shutil.copyfile(p, out("models/crypt", n + ".glb"))
                break
        else: print("  (missing dungeon piece %s)" % n)
    for n in ["chest", "chest_gold"]:
        shutil.copyfile(os.path.join(DUN, n + ".glb"), out("models/crypt", n + ".glb"))


# ------------------------------------------------------------ made here: shovel, stone ---
class GltfWriter:
    def __init__(self):
        self.blob = bytearray()
        self.j = {"asset": {"version": "2.0", "generator": "Ember tools/import_lake_assets.py"}, "buffers": [], "bufferViews": [],
                  "accessors": [], "meshes": [], "materials": [], "nodes": [], "scenes": [{"nodes": []}], "scene": 0}
        self.prims = []

    def _view(self, data, target):
        while len(self.blob) % 4: self.blob.append(0)
        self.j["bufferViews"].append({"buffer": 0, "byteOffset": len(self.blob), "byteLength": len(data), "target": target})
        self.blob += data
        return len(self.j["bufferViews"]) - 1

    def add(self, verts, norms, tris, color, metallic=0.0, rough=0.8, emissive=None):
        pv = self._view(struct.pack("<%df" % (len(verts) * 3), *[c for v in verts for c in v]), 34962)
        nv = self._view(struct.pack("<%df" % (len(norms) * 3), *[c for v in norms for c in v]), 34962)
        iv = self._view(struct.pack("<%dH" % (len(tris) * 3), *[i for t in tris for i in t]), 34963)
        mn = [min(v[k] for v in verts) for k in range(3)]
        mx = [max(v[k] for v in verts) for k in range(3)]
        a = len(self.j["accessors"])
        self.j["accessors"] += [{"bufferView": pv, "componentType": 5126, "count": len(verts), "type": "VEC3", "min": mn, "max": mx},
                                {"bufferView": nv, "componentType": 5126, "count": len(norms), "type": "VEC3"},
                                {"bufferView": iv, "componentType": 5123, "count": len(tris) * 3, "type": "SCALAR"}]
        mat = {"pbrMetallicRoughness": {"baseColorFactor": list(color) + [1.0], "metallicFactor": metallic, "roughnessFactor": rough}}
        if emissive: mat["emissiveFactor"] = list(emissive)
        self.j["materials"].append(mat)
        self.prims.append({"attributes": {"POSITION": a, "NORMAL": a + 1}, "indices": a + 2, "material": len(self.j["materials"]) - 1})

    def save(self, path, name):
        self.j["meshes"].append({"name": name, "primitives": self.prims})
        self.j["nodes"].append({"name": name, "mesh": 0})
        self.j["scenes"][0]["nodes"].append(0)
        while len(self.blob) % 4: self.blob.append(0)
        self.j["buffers"].append({"byteLength": len(self.blob)})
        js = json.dumps(self.j, separators=(",", ":")).encode()
        js += b" " * ((4 - len(js) % 4) % 4)
        data = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(self.blob)) + struct.pack("<II", len(js), 0x4E4F534A) + js + \
               struct.pack("<II", len(self.blob), 0x004E4942) + bytes(self.blob)
        open(path, "wb").write(data)


def flat(faces):
    """faces: list of polygons (lists of points, counter-clockwise seen from outside) -> flat-shaded verts, normals, tris"""
    V, N, T = [], [], []
    for poly in faces:
        a, b, c = poly[0], poly[1], poly[2]
        u = [b[k] - a[k] for k in range(3)]
        v = [c[k] - a[k] for k in range(3)]
        n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        l = math.sqrt(sum(x * x for x in n)) or 1.0
        n = [x / l for x in n]
        base = len(V)
        for p in poly:
            V.append(p); N.append(n)
        for k in range(1, len(poly) - 1): T.append((base, base + k, base + k + 1))
    return V, N, T


def cylinder(r, y0, y1, seg=8, cx=0.0, cz=0.0):
    f = []
    for i in range(seg):
        a0, a1 = i / seg * math.tau, (i + 1) / seg * math.tau
        p0 = (cx + math.cos(a0) * r, cz + math.sin(a0) * r)
        p1 = (cx + math.cos(a1) * r, cz + math.sin(a1) * r)
        f.append([(p0[0], y0, p0[1]), (p0[0], y1, p0[1]), (p1[0], y1, p1[1]), (p1[0], y0, p1[1])])
    f.append([(cx + math.cos(i / seg * math.tau) * r, y1, cz + math.sin(i / seg * math.tau) * r) for i in range(seg)][::-1])
    f.append([(cx + math.cos(i / seg * math.tau) * r, y0, cz + math.sin(i / seg * math.tau) * r) for i in range(seg)])
    return f


def box(x0, x1, y0, y1, z0, z1):
    return [[(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
            [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
            [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]]


def shovel():
    """Grip at the origin, the blade up (+Y), KayKit units (a character is about 2.25 tall)."""
    w = GltfWriter()
    wood = cylinder(0.055, -0.28, 1.12, 8)
    w.add(*flat(wood), color=(0.50, 0.33, 0.19), rough=0.9)
    grip = box(-0.17, 0.17, -0.42, -0.34, -0.05, 0.05) + box(-0.17, -0.11, -0.42, -0.2, -0.05, 0.05) + box(0.11, 0.17, -0.42, -0.2, -0.05, 0.05) + \
           box(-0.17, 0.17, -0.24, -0.18, -0.05, 0.05)
    w.add(*flat(grip), color=(0.36, 0.23, 0.13), rough=0.9)
    collar = cylinder(0.075, 1.04, 1.2, 8)
    w.add(*flat(collar), color=(0.42, 0.42, 0.44), metallic=0.8, rough=0.45)
    # the blade: a curved spade, a little thicker in the middle
    pts = []
    for i in range(9):
        t = i / 8
        x = -0.19 + 0.38 * t
        pts.append(x)
    faces = []
    def bz(x): return 0.035 * (1 - (x / 0.19) ** 2)   # bend
    def tip(x): return 1.62 - 0.12 * (x / 0.19) ** 2   # rounded point
    for i in range(8):
        xa, xb = pts[i], pts[i + 1]
        th = 0.012
        a0, a1 = (xa, 1.16, bz(xa)), (xa, tip(xa), bz(xa))
        b0, b1 = (xb, 1.16, bz(xb)), (xb, tip(xb), bz(xb))
        faces.append([(a0[0], a0[1], a0[2] + th), (b0[0], b0[1], b0[2] + th), (b1[0], b1[1], b1[2] + th), (a1[0], a1[1], a1[2] + th)])
        faces.append([(b0[0], b0[1], b0[2] - th), (a0[0], a0[1], a0[2] - th), (a1[0], a1[1], a1[2] - th), (b1[0], b1[1], b1[2] - th)])
        faces.append([(a1[0], a1[1], a1[2] + th), (b1[0], b1[1], b1[2] + th), (b1[0], b1[1], b1[2] - th), (a1[0], a1[1], a1[2] - th)])
    w.add(*flat(faces), color=(0.55, 0.56, 0.58), metallic=0.85, rough=0.38)
    w.save(out("models/items/shovel.glb"), "Shovel")


def stone():
    """A memory stone: a tall crystal on a little rough base."""
    w = GltfWriter()
    seg, faces = 6, []
    ring = [(math.cos(i / seg * math.tau) * 0.16, math.sin(i / seg * math.tau) * 0.16) for i in range(seg)]
    for i in range(seg):
        a, b = ring[i], ring[(i + 1) % seg]
        faces.append([(a[0], 0.05, a[1]), (b[0], 0.05, b[1]), (b[0] * 0.9, 0.45, b[1] * 0.9), (a[0] * 0.9, 0.45, a[1] * 0.9)][::-1])
        faces.append([(a[0] * 0.9, 0.45, a[1] * 0.9), (b[0] * 0.9, 0.45, b[1] * 0.9), (0.02, 0.72, 0.01)][::-1])
    w.add(*flat(faces), color=(0.62, 0.86, 0.95), metallic=0.1, rough=0.15, emissive=(0.25, 0.55, 0.7))
    base = []
    for i in range(seg):
        a, b = ring[i], ring[(i + 1) % seg]
        base.append([(a[0] * 1.5, 0.0, a[1] * 1.5), (b[0] * 1.5, 0.0, b[1] * 1.5), (b[0] * 1.1, 0.1, b[1] * 1.1), (a[0] * 1.1, 0.1, a[1] * 1.1)][::-1])
    base.append([(ring[i][0] * 1.1, 0.1, ring[i][1] * 1.1) for i in range(seg)][::-1])
    w.add(*flat(base), color=(0.35, 0.33, 0.3), rough=0.95)
    w.save(out("models/items/memory_stone.glb"), "Memory stone")


# ---------------------------------------------------------------------- sounds ---
def ogg(src, dst, mono=True, loudness=-18.0, trim=None, fade=0.0, q=4):
    af = ["loudnorm=I=%g:TP=-2:LRA=11" % loudness]
    if fade > 0:
        dur = float(subprocess.check_output(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", src]).decode().strip() or 0)
        if trim: dur = min(dur, trim)
        af.append("afade=t=in:d=%g,afade=t=out:st=%g:d=%g" % (min(fade, 0.05), max(0.0, dur - fade), fade))
    cmd = ["ffmpeg", "-v", "error", "-y", "-i", src, "-vn", "-map_metadata", "-1"]
    if trim: cmd += ["-t", str(trim)]
    cmd += ["-af", ",".join(af), "-ac", "1" if mono else "2", "-ar", "44100", "-c:a", "libvorbis", "-q:a", str(q), out(dst)]
    subprocess.check_call(cmd)


SOUNDS = [  # (source, destination, options)
    # the lake
    (AMB + "/beach.ogg", "sounds/ambience/lake_waves.ogg", {}),
    (AMB + "/wind.ogg", "sounds/ambience/wind_trees.ogg", {}),
    (MOD + "/sounds_wind.ogg", "sounds/ambience/wind_open.ogg", {"mono": False}),
    (MOD + "/sounds_cricket.ogg", "sounds/ambience/crickets.ogg", {}),
    (MOD + "/sounds_fire_crackle.ogg", "sounds/ambience/campfire.ogg", {}),
    (AMB + "/waterfall.ogg", "sounds/ambience/stream.ogg", {}),
    (MOD + "/sounds_loon_01.ogg", "sounds/animals/loon_1.ogg", {"fade": 0.3}),
    (MOD + "/sounds_loon_02.ogg", "sounds/animals/loon_2.ogg", {"fade": 0.3}),
    (MOD + "/sounds_loon_03.ogg", "sounds/animals/loon_3.ogg", {"fade": 0.3}),
    (MOD + "/sounds_owl_hoot.ogg", "sounds/animals/owl_1.ogg", {}),
    (AMB + "/hornedowl.ogg", "sounds/animals/owl_2.ogg", {}),
    (MOD + "/sounds_wolf_howl.ogg", "sounds/animals/wolves_1.ogg", {"fade": 0.4}),
    (AMB + "/wolves.ogg", "sounds/animals/wolves_2.ogg", {"fade": 0.4}),
    (MOD + "/sounds_crow_caw.ogg", "sounds/animals/crow_1.ogg", {}),
    (AMB + "/craw.ogg", "sounds/animals/crow_2.ogg", {}),
    (AMB + "/robin.ogg", "sounds/animals/bird_1.ogg", {}),
    (AMB + "/bluejay.ogg", "sounds/animals/bird_2.ogg", {}),
    (AMB + "/bird1.ogg", "sounds/animals/bird_3.ogg", {}),
    (MOD + "/sounds_frog.ogg", "sounds/animals/frog_1.ogg", {}),
    (MOD + "/sounds_woodpecker_peck.ogg", "sounds/animals/woodpecker.ogg", {}),
    # the crypt
    (AMB + "/drippingwater1.ogg", "sounds/crypt/drip_1.ogg", {}),
    (AMB + "/drippingwater2.ogg", "sounds/crypt/drip_2.ogg", {}),
    (MOD + "/sounds_door_creak.ogg", "sounds/crypt/door_creak.ogg", {}),
    (MOD + "/sounds_scrape_01.ogg", "sounds/crypt/stone_scrape.ogg", {}),
    (MOD + "/sounds_tree_creak.ogg", "sounds/ambience/tree_creak.ogg", {}),
    # the dead
    (MOD + "/sounds_skeleton_bones.ogg", "sounds/undead/bones.ogg", {}),
    (MOD + "/sounds_undead_moan_01.ogg", "sounds/undead/moan_1.ogg", {}),
    (MOD + "/sounds_undead_moan_02.ogg", "sounds/undead/moan_2.ogg", {}),
    (MOD + "/sounds_undead_moan_03.ogg", "sounds/undead/moan_3.ogg", {}),
    (MOD + "/sounds_zombie_damage.ogg", "sounds/undead/hurt.ogg", {}),
    (MOD + "/sounds_zombie_death.ogg", "sounds/undead/death.ogg", {}),
    # fighting
    (MOD + "/sounds_woosh_01.ogg", "sounds/combat/swing_1.ogg", {}),
    (MOD + "/sounds_woosh_02.ogg", "sounds/combat/swing_2.ogg", {}),
    (MOD + "/sounds_woosh_03.ogg", "sounds/combat/swing_3.ogg", {}),
    (MOD + "/sounds_melee_hit_01.ogg", "sounds/combat/hit_1.ogg", {}),
    (MOD + "/sounds_melee_hit_02.ogg", "sounds/combat/hit_2.ogg", {}),
    (MOD + "/sounds_melee_hit_03.ogg", "sounds/combat/hit_3.ogg", {}),
    (MOD + "/sounds_entity_hit.ogg", "sounds/combat/body_hit.ogg", {}),
    (MOD + "/sounds_fireball_01.ogg", "sounds/combat/frost_cast.ogg", {}),
    # digging, the shrine, little things
    (MOD + "/sounds_node_dig_crumbly.ogg", "sounds/dig/dig_1.ogg", {}),
    (MOD + "/sounds_node_dug.1.ogg", "sounds/dig/dig_2.ogg", {}),
    (MOD + "/sounds_node_dug.2.ogg", "sounds/dig/dig_3.ogg", {}),
    (MOD + "/sounds_node_dig_gravel.1.ogg", "sounds/dig/gravel.ogg", {}),
    (MOD + "/sounds_church_bells_01.ogg", "sounds/shrine/bells.ogg", {"mono": False, "trim": 24, "fade": 4}),
    (MOD + "/sounds_mermaid_song_01.ogg", "sounds/shrine/memory.ogg", {"mono": False, "fade": 1.0}),
    (MOD + "/sounds_coin.ogg", "sounds/items/coin.ogg", {}),
    (MOD + "/sounds_leaves_01.ogg", "sounds/items/rustle.ogg", {}),
    (MOD + "/sounds_match_ignite.ogg", "sounds/items/match.ogg", {}),
    (AMB + "/big_splash.ogg", "sounds/items/splash.ogg", {}),
]
STEPS = {"grass": "sounds_node_step_grass", "dirt": "sounds_node_step_dirt", "wood": "sounds_node_step_wood", "stone": "sounds_node_step_hard",
         "water": "sounds_node_step_water", "gravel": "sounds_node_step_gravel"}
MUSIC = [("ogg/A Memory Away.ogg", "music/a_memory_away.ogg"), ("ogg/The Forest Awakes.ogg", "music/the_forest_awakes.ogg"),
         ("mp3/Hidden Tears.mp3", "music/hidden_tears.ogg"), ("ogg/Deeper.ogg", "music/deeper.ogg"),
         ("mp3/Halls of Despair.mp3", "music/halls_of_despair.ogg"), ("ogg/Daybreak.ogg", "music/daybreak.ogg")]


def sounds():
    for src, dst, opt in SOUNDS:
        if not os.path.exists(src):
            # numbered files: x.1.ogg
            alt = src.replace(".ogg", ".1.ogg")
            if os.path.exists(alt): src = alt
            else: print("  (missing %s)" % src); continue
        ogg(src, dst, **opt)
    for surface, stem in STEPS.items():
        files = sorted(f for f in os.listdir(MOD) if f.startswith(stem + ".") or f == stem + ".ogg")
        for k, f in enumerate(files[:4]):
            ogg(os.path.join(MOD, f), "sounds/steps/%s_%d.ogg" % (surface, k + 1), loudness=-20)
    for src, dst in MUSIC:
        ogg(os.path.join(MUS, src), dst, mono=False, loudness=-20, q=3)


CREDITS = """THE LAKE THAT REMEMBERS - credits
=================================

Made with the Ember Engine. Level design, story, scripts and the shovel and memory stone models: the Ember project (MIT).

3D models (CC0 1.0, free for any use, no attribution required - thank you anyway!)
  KayKit by Kay Lousberg - kaylousberg.com, github.com/KayKit-Game-Assets
    Character Pack: Adventurers (the wanderer, the hermit, weapons), Character Pack: Skeletons,
    Halloween Bits (graveyard, dead trees, shrine), Medieval Hexagon Pack (trees, rocks, mountains, props),
    Dungeon Remastered (the crypt)

Music (CC BY 4.0) - Tanner Helland, github.com/tannerhelland/free-music
  "A Memory Away", "The Forest Awakes", "Hidden Tears", "Deeper", "Halls of Despair", "Daybreak"

Sound effects
  From the "sounds" mod by AntumMT (github.com/AntumMT/mod-sounds), recorded by:
    loons - Jonathon Jongsma, xeno-canto.org (CC BY-SA 3.0)
    owl hoot - Anthousai (CC0) / wolf howl - killyourpepe (CC0) / crow caw - Morris Gevirtz (CC BY 4.0)
    frog - kayceemixer (CC0) / woodpecker - Benboncan (CC BY 3.0) / crickets - GB01 (CC0)
    campfire - 16FThumaF (CC0) / wind - Jonathan Shaw, InspectorJ (CC BY 3.0) / tree creak - Department64 (CC0)
    church bells, door creak - Jonathan Shaw, InspectorJ (CC BY 3.0)
    skeleton bones, undead moans, stone scrape - AntumDeluge (CC0) / undead hurt and death - Under7dude (CC0)
    swings - denao270, mrickey13, BranndyBottle (CC0) / melee hits - CGEffex (CC BY 3.0) / body hit - sonictechtonic (CC BY 3.0)
    fireball - (see the mod's sources.md) / memory song - poots (CC BY 3.0) / coin - greenvwbeetle (CC0)
    leaves - DSOADigital (CC0) / match - (see the mod's sources.md)
    digging, footsteps on dirt, grass, wood and gravel - Mito551 (CC BY-SA 3.0); hard floor - Erdie (CC BY 3.0);
    water steps - AGFX (CC BY 3.0) and AntumDeluge (CC0)
  From "Ambience Redo" by TenPlus1 (github.com/minetest-mirrors/ambience):
    lake waves - Benboncan / c97059890 (CC BY 3.0 / CC0) / wind in the trees - laurent and felix.blume (CC BY 3.0 / CC0)
    stream - volivieri (CC BY 3.0) / robin - reinsamba (CC BY 3.0) / blue jay - UncleSigmund (CC0) / birdsong - HerbertBoland (CC BY 3.0)
    crow - inchadney (CC BY 3.0) / horned owl - Mike Koenig (CC BY 3.0) / wolves - fws.gov (public domain)
    dripping water - kddekadenz (CC0) / splash - qubodup (CC0)
  Sounds were trimmed, made mono and evened out in loudness for the game.

Licences: creativecommons.org/publicdomain/zero/1.0 - creativecommons.org/licenses/by/3.0 - creativecommons.org/licenses/by/4.0 -
creativecommons.org/licenses/by-sa/3.0 (the CC BY-SA sounds stay under CC BY-SA as separate files).
"""


if __name__ == "__main__":
    print("into", os.path.abspath(GAME))
    characters()
    props()
    shovel()
    stone()
    sounds()
    open(out("CREDITS.txt"), "w").write(CREDITS)
    total = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(GAME) for f in fs)
    print("done: %.1f MB" % (total / 1048576))
