"""Builds the levels of the sample game "The Lake That Remembers" (samples/The Lake That Remembers/levels/*.scene.json).

The game is an ordinary Ember project: open its folder from the editor's start screen to change anything, then
File > Export game. This script only laid out the first version; the editor is where it is meant to be edited.

    python3 tools/import_lake_assets.py /path/to/clones     (models, sounds and music, once)
    python3 tools/make_lake_game.py
"""
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(__file__))
from make_templates import (rule, do, beh, ability, progression, combat_settings, bstate, act, cond, line,  # noqa
                            choice, talk, hud_text, stat, iact)

GAME = os.path.join(os.path.dirname(__file__), "..", "samples", "The Lake That Remembers")
NAME = "The Lake That Remembers"
K = 0.75          # KayKit pieces: a character is 2.25 units tall in the files, 1.7 m in the game


def GY(n): return "models/graveyard/%s.gltf" % n
def LK(n): return "models/lake/%s.gltf" % n
def CR(n): return "models/crypt/%s.glb" % n


class Level:
    def __init__(self, seed):
        self.ents = []
        self.nid = 5000
        self.rng = random.Random(seed)

    def ent(self, name, pos=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1), **comps):
        self.nid += 1
        if isinstance(rot, (int, float)): rot = (0, rot, 0)
        if isinstance(scale, (int, float)): scale = (scale, scale, scale)
        e = {"id": str(self.nid), "name": name,
             "transform": {"position": [round(v, 3) for v in pos], "rotation": [round(v, 2) for v in rot], "scale": [round(v, 3) for v in scale]}}
        for k, v in comps.items():
            if v is not None: e[k] = v
        self.ents.append(e)
        return e

    def model(self, name, mesh, pos, yaw=0.0, scale=1.0, snap=None, solid=None, surface=None, mr=None, **comps):
        m = {"mesh": mesh}
        if surface: m["surface"] = surface
        if mr: m.update(mr)
        e = self.ent(name, pos, yaw, scale, meshRenderer=m, **comps)
        if snap is not None: e["snap"] = {"offset": snap, "align": False}
        if solid: e["boxCollider"] = {"halfExtents": list(solid[0]), "offset": list(solid[1]), "isTrigger": False}
        return e

    def sound(self, name, pos, clip, volume=1.0, loop=True, spatial=True, rng=25.0, repeat=None, pitch=0.0, group=2, tag=None, active=True):
        a = {"clip": clip, "volume": volume, "loop": loop, "playOnStart": True, "spatial": spatial, "range": rng, "group": group}
        if repeat: a["repeatMin"], a["repeatMax"] = repeat
        if pitch: a["pitchVariation"] = pitch
        e = self.ent(name, pos, audioSource=a)
        if tag: e["tag"] = tag
        if not active: e["active"] = False
        return e

    def save(self, path, scene):
        scene = dict(scene)
        scene["entities"] = self.ents
        full = os.path.join(GAME, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w") as f:
            json.dump(scene, f, indent=1)
        print("  %-28s %4d objects" % (path, len(self.ents)))


# ===================================================================== shared ===
def steps(name, n): return ";".join("sounds/steps/%s_%d.ogg" % (name, k + 1) for k in range(n))


SOUND = {"music": "music/a_memory_away.ogg", "nightMusic": "music/hidden_tears.ogg", "musicVolume": 0.6,
         "steps": {"*": steps("dirt", 2), "Grass": steps("grass", 3), "Dirt": steps("dirt", 2), "Wood": steps("wood", 2),
                   "Stone": steps("stone", 3), "Water": steps("water", 4), "Gravel": steps("gravel", 4)},
         "stepVolume": 0.5, "everyoneSteps": True}

SWING = "sounds/combat/swing_1.ogg"
HITS = "sounds/combat/hit_1.ogg;sounds/combat/hit_2.ogg;sounds/combat/hit_3.ogg"
HERO_CLIPS = {"Idle": "Idle", "Walk": "Walking_A", "Run": "Running_A", "Jump": "Jump_Full_Short", "Fall": "Jump_Idle", "Land": "Jump_Land",
              "Swing": "1H_Melee_Attack_Chop", "Slash": "1H_Melee_Attack_Slice_Diagonal", "Spin": "2H_Melee_Attack_Spin",
              "Kick": "Unarmed_Melee_Attack_Kick", "Dig": "2H_Melee_Attack_Chop", "Hit": "Hit_A", "Die": "Death_A", "Dodge": "Dodge_Forward",
              "Block": "Block", "Use": "Interact", "Pick": "PickUp", "Cast": "Spellcast_Raise", "Cheer": "Cheer", "Sit": "Sit_Floor_Idle",
              "Attack": "1H_Melee_Attack_Chop", "Strike": "1H_Melee_Attack_Chop", "Survey": "Idle"}
SKEL_CLIPS = {"Idle": "Idle", "Walk": "Walking_D_Skeletons", "Run": "Running_A", "Attack": "1H_Melee_Attack_Chop", "Hit": "Hit_A",
              "Die": "Death_C_Skeletons", "Rise": "Skeletons_Awaken_Floor", "Lie": "Skeletons_Inactive_Floor_Pose", "Cast": "Spellcast_Shoot",
              "Taunt": "Taunt", "Spin": "2H_Melee_Attack_Spin", "Slam": "2H_Melee_Attack_Chop", "Survey": "Idle_Combat"}
HERMIT_CLIPS = {"Idle": "Sit_Floor_Idle", "Survey": "Sit_Floor_Idle", "Walk": "Walking_A", "Cast": "Spellcasting", "Use": "Interact"}

# --- abilities
SHOVEL_SWING = ability("Shovel swing", "Melee", "Mouse Left", 14, 2.4, 0.7, anim="Swing", hitDelay=0.32, sound=SWING, hitSound=HITS,
                       hitEffect="Debris Dust", knockback=3)
HEAVY = ability("Heavy swing", "Area", "Mouse Right", 24, 2.6, 3.5, radius=2.8, anim="Spin", hitDelay=0.5, costStat="Stamina", cost=30,
                knockback=9, sound="sounds/combat/swing_2.ogg", hitSound=HITS, hitEffect="Sparks", effect="")
SLASH = ability("Sword slash", "Melee", "Mouse Left", 22, 2.5, 0.55, anim="Slash", hitDelay=0.28, sound="sounds/combat/swing_3.ogg",
                hitSound=HITS, hitEffect="Sparks", knockback=4)
KICK = ability("Kick", "Melee", "F", 8, 2.0, 1.2, anim="Kick", hitDelay=0.25, knockback=9, status="Stun", statusChance=0.35,
               sound=SWING, hitSound="sounds/combat/body_hit.ogg", hitEffect="Debris Dust")
CLAW = ability("Bone claw", "Melee", "", 8, 1.9, 1.5, anim="Attack", hitDelay=0.45, sound=SWING, hitSound="sounds/combat/body_hit.ogg",
               hitEffect="Debris Dust", knockback=2)
BLADE = ability("Rusted blade", "Melee", "", 13, 2.2, 1.7, anim="Attack", hitDelay=0.45, sound=SWING, hitSound=HITS, knockback=3)
FROST = ability("Frost bolt", "Projectile", "", 9, 18, 2.8, type="Ice", speed=13, size=0.22, color=(0.55, 0.8, 1.0), anim="Cast",
                hitDelay=0.45, status="Chill", statusChance=0.7, hitEffect="Mist", sound="sounds/combat/frost_cast.ogg",
                hitSound="sounds/combat/body_hit.ogg")
CLEAVE = ability("Warden's cleave", "Melee", "", 22, 2.8, 2.0, anim="Spin", hitDelay=0.6, sound="sounds/combat/swing_2.ogg", hitSound=HITS,
                 knockback=8)
SLAM = ability("Grave slam", "Area", "", 18, 3.6, 7.0, radius=3.6, anim="Slam", hitDelay=0.65, status="Stun", statusChance=0.5, knockback=10,
               hitEffect="Debris Dust", sound="sounds/crypt/stone_scrape.ogg")

ITEMS = [
    {"name": "Shovel", "category": "Tools", "price": 0, "color": [0.55, 0.56, 0.58], "slot": "Weapon", "damage": 2,
     "model": "models/items/shovel.glb", "bone": "handslot.r", "abilities": [SHOVEL_SWING, HEAVY],
     "description": "An old gravedigger's shovel. It digs, and it hits. Left click: swing. Right click: heavy swing."},
    {"name": "Rusted sword", "category": "Weapons", "price": 40, "color": [0.75, 0.7, 0.62], "slot": "Weapon", "damage": 8,
     "model": "models/weapons/sword_1handed.gltf", "bone": "handslot.r", "abilities": [SLASH, HEAVY],
     "description": "A knight's sword from the crypt. Every hit does 8 more."},
    {"name": "Round shield", "category": "Armour", "price": 35, "color": [0.6, 0.45, 0.3], "slot": "Shield", "armor": 4,
     "model": "models/weapons/shield_round.gltf", "bone": "handslot.l", "description": "Takes 4 off every hit."},
    {"name": "Bone charm", "category": "Charms", "price": 30, "color": [0.92, 0.88, 0.76], "slot": "Neck", "immuneTo": "Chill",
     "bonuses": [["Health", 20]], "description": "Bone, herb and a knot of hair. The crypt's cold can't touch you, and 20 more health."},
    {"name": "Old bones", "category": "Remains", "price": 2, "color": [0.9, 0.86, 0.75], "description": "What the restless dead leave behind."},
    {"name": "Wild herbs", "category": "Herbs", "price": 3, "color": [0.45, 0.7, 0.35],
     "description": "Bitter and green. Cook them at the fire."},
    {"name": "Healing broth", "category": "Food", "price": 12, "usable": True, "consumed": True, "color": [0.75, 0.5, 0.25],
     "stats": [["Health", 45]], "description": "Restores 45 health."},
    {"name": "Old coin", "category": "Treasure", "price": 6, "color": [0.55, 0.6, 0.4], "description": "A coin of drowned Ashmere."},
    {"name": "Memory stone", "category": "Relics", "price": 0, "color": [0.62, 0.86, 0.95],
     "description": "A pale stone, warm in the hand. When you hold it you remember a life that was not yours."},
    {"name": "Crypt key", "category": "Keys", "price": 0, "color": [0.55, 0.42, 0.3], "description": "The keeper's key to the crypt."},
]
RECIPES = [{"result": "Healing broth", "count": 1, "needs": [["Wild herbs", 2]], "station": "Campfire"},
           {"result": "Bone charm", "count": 1, "needs": [["Old bones", 5], ["Wild herbs", 1]], "station": "Campfire", "needsFlag": "charm_known"}]
STATUS = [{"name": "Chill", "color": [0.55, 0.8, 1.0], "duration": 5, "speed": 0.6, "damagePerSecond": 1.5, "damageType": "Ice",
           "effect": "Mist"}]
TEAMS = [{"name": "Player", "color": [0.45, 0.7, 1.0]}, {"name": "Drowned", "color": [0.55, 0.8, 0.85]}]

QUESTS = [
    {"id": "lake", "title": "The Lake That Remembers", "main": True, "rewardScore": 0, "rewardItem": "",
     "description": "Ashmere lies under the lake. Its memories are buried along the shore.",
     "steps": ["Talk to Maren by the fire", "Find the four memory stones: the old house, the pier, the dead tree on the hill, the crypt",
               "Bring the stones to the shrine at the end of the pier"]},
    {"id": "keeper", "title": "The Keeper's Key", "main": False, "rewardScore": 0, "rewardItem": "",
     "description": "The crypt in the graveyard is locked. The old keeper was buried with its key.",
     "steps": ["Dig up the keeper's grave in the graveyard"]},
    {"id": "charm", "title": "A Charm of Bones", "main": False, "rewardScore": 0, "rewardItem": "",
     "description": "Maren knows a charm against the cold of the crypt. She needs bones of the restless dead.",
     "steps": ["Bring Maren five old bones"]},
]

MAREN = "Maren"
DIALOGUES = [
    talk("maren_intro", MAREN, [
        line("Another one drawn to the water at dawn. Sit. The fire is warm.", choices=[
            choice("Who are you?", 1), choice("What is this place?", 2), choice("I found a shovel by the shore.", 3)]),
        line("Maren. I watch the lake. Someone has to.", next=0),
        line("Ashmere. There was a village here, before the water rose. The lake keeps everything it swallowed: the houses, "
             "the bell... the memories of the people.", next=3, camera="wide"),
        line("That shovel waited for you. The lake gives its memories back only to those who dig. Four memory stones lie "
             "buried along the shore.", choices=[choice("Where should I dig?", 4)]),
        line("Look for soft earth and the pale lights above it. By the old house to the west, at the foot of the pier, under "
             "the dead tree on the southern hill... and the last one beneath the graveyard, in the keeper's crypt.", next=5, camera="wide"),
        line("Bring them to the shrine at the end of the pier, and Ashmere's bell will ring again. And mind the dead. "
             "They don't like to be woken.", actions=[act("NextQuestStep", "lake"), act("StartQuest", "keeper")],
             choices=[choice("I'll find them.", -1)]),
    ], when=cond("AtQuestStep", "lake", 1)),
    talk("maren_stones", MAREN, [
        line("You have them all. I can feel them from here. Go, to the end of the pier. Let the bell ring.", next=-1)],
        when=cond("AtQuestStep", "lake", 3)),
    talk("maren_charm_done", MAREN, [
        line("Five. Good. Watch: bone, a bitter herb, a knot of hair... and a word I won't say twice.", next=1,
             actions=[act("TakeItem", "Old bones", 5), act("GiveItem", "Bone charm"), act("SetFlag", "charm_known"),
                      act("CompleteQuest", "charm")]),
        line("Wear it in the crypt and the cold won't touch you. Now you know how: make more at the fire.", next=-1)],
        when=cond("FlagSet", "bones5")),
    talk("maren_charm_offer", MAREN, [
        line("The dead you put back to rest leave bones behind. Bring me five and I'll show you a charm against the crypt's cold.",
             choices=[choice("I'll bring them.", 1, [act("StartQuest", "charm")]), choice("Not now.", -1)]),
        line("And keep the herbs you find. Two of them make a broth that mends you. Cook it here, at the fire.", next=-1)],
        when=cond("QuestNotStarted", "charm")),
    talk("maren_progress", MAREN, [
        line("Keep digging. Soft earth and pale lights. Come back to the fire when you need to mend.", next=-1)]),
    talk("memory_house", "A memory", [
        line("...bread in the oven, a window full of morning. Someone laughs: \"Lina, the boats are back!\"", next=1, camera="keep"),
        line("You hold the stone, and for a moment you know whose house this was.", next=-1, camera="keep")]),
    talk("memory_pier", "A memory", [
        line("...nets heavy with silver fish. The bell of Ashmere rings for the evening, and the whole shore turns to listen.", next=1,
             camera="keep"),
        line("Your hands remember the rope. They were never yours.", next=-1, camera="keep")]),
    talk("memory_tree", "A memory", [
        line("...the water rising, slow and patient. The keeper carries the bell down into the crypt, so it won't be lost.", next=1,
             camera="keep"),
        line("\"Wait for me,\" he says to no one. And he does not come back up.", next=-1, camera="keep")]),
    talk("memory_crypt", "A memory", [
        line("...the Warden was the keeper. He stayed with the bell, all these years, in the dark.", next=1, camera="keep"),
        line("\"Ring it,\" the stone whispers in his voice. \"Ring it, and we can rest.\"", next=-1, camera="keep")]),
    talk("ending", "The lake", [
        line("The bell rings under the water, and the mist lets go of the shore.", next=1, camera="wide"),
        line("Bread, nets, laughter, a keeper's promise: Ashmere is remembered.", next=2, camera="wide"),
        line("And now, so is the one who dug.", next=-1, camera="wide", actions=[act("Win", "The lake remembers. Thank you for playing.")])]),
]


def wanderer(L, pos, yaw):
    return L.ent("Wanderer", pos, yaw, K, tag="Player", team="Player",
                 meshRenderer={"mesh": "models/characters/wanderer.glb", "color": [0.78, 0.55, 0.4, 1],
                               "hide": ["Knife", "Knife_Offhand", "1H_Crossbow", "2H_Crossbow", "Throwable"]},
                 animator={"clip": "Idle", "blendTime": 0.18, "clipNames": HERO_CLIPS},
                 behaviours=[beh("ThirdPersonCharacter", setup=False, useClassScreen=False, showGear=False, canFight=False, canBreak=False,
                                 canGlide=False, canClimb=False, walkSpeed=2.2, runSpeed=5.6, cameraDistance=4.8, cameraHeight=1.45)],
                 rigidBody={"type": 1, "friction": 0.0, "stepHeight": 0.45, "freezeRotation": True},
                 boxCollider={"halfExtents": [0.42, 1.15, 0.42], "offset": [0, 1.15, 0], "isTrigger": False},
                 health={"hp": 100, "maxHp": 100, "onDeath": 0, "ragdoll": False, "invulnerableTime": 0.45, "destroyOnDeath": False},
                 stats={"list": [stat("Stamina", 100, 14, (0.95, 0.78, 0.4), True, 100)], "showMood": False},
                 abilities={"list": [KICK], "playerKeys": True},
                 equipment={"Weapon": "Shovel"},
                 progression=progression(xp_first=80, growth=1.5, per_level=[("Health", 10), ("Stamina", 10)]),
                 snap={"offset": 0.02, "align": False})


def skeleton(L, name, kind, pos, yaw=0.0, hp=45, lying=False, tag="Drowned", active=True, weapon=None, scale=K, abilities=None, xp=15):
    states = []
    if lying:
        states.append(bstate("Lie", "Idle", 0, 0, anim="Lie", rules=[("PlayerNear", "", 9, 1), ("GetsHit", "", 0, 1)]))
    states.append(bstate("Rise", "Idle", 0, 0, anim="Rise", rules=[("InStateFor", "", 2.3, len(states) + 1)]))
    fight = len(states)
    ranged = kind == "mage"
    states.append(bstate("Fight", "KeepAway" if ranged else "Fight", 2.3 if not ranged else 2.0, 6 if ranged else 0,
                         rules=[("NoFoe", "", 8, fight + 1)]))
    states.append(bstate("Roam", "Wander", 1.0, 6, rules=[("SeesFoe", "", 0, fight)]))
    if not lying and active:   # the ones standing about from the start begin by roaming
        states = [states[-1]] + states[:-1]
        for st in states:
            st["next"] = [[w, a, v, (t + 1) % len(states)] for (w, a, v, t) in st["next"]]
    e = L.ent(name, pos, yaw, scale, tag=tag, team="Drowned",
              meshRenderer={"mesh": "models/characters/skeleton_%s.glb" % kind},
              animator={"clip": "Lie" if lying else "Idle", "blendTime": 0.2, "clipNames": SKEL_CLIPS},
              brain={"states": states, "sight": 15, "paths": True, "showState": False},
              rigidBody={"type": 1, "friction": 0.0, "stepHeight": 0.45, "freezeRotation": True},
              boxCollider={"halfExtents": [0.42, 1.1, 0.42], "offset": [0, 1.1, 0], "isTrigger": False},
              health={"hp": hp, "maxHp": hp, "destroyOnDeath": True, "ragdoll": False, "deathEffect": "Debris Dust", "invulnerableTime": 0.2},
              abilities={"list": abilities or ([FROST] if ranged else [BLADE] if kind == "warrior" else [CLAW]), "playerKeys": False},
              progression=progression(gives=xp, money=2),
              rules=[rule("Dies", [do("GiveItem", text="Old bones"), do("PlaySound", target="", text="sounds/undead/death.ogg", value=0.9)])],
              snap={"offset": 0.02, "align": False})
    if not active: e["active"] = False
    if weapon:
        L.ent(name + " - weapon", (0, 0, 0), 0, 1, meshRenderer={"mesh": weapon},
              attach={"to": name, "bone": "handslot.r", "offset": [0, 0, 0], "rotation": [0, 0, 0], "scale": 1})
    return e


def soft_earth(L, name, pos, tag=None, light=False, grave=False):
    mound = {"mesh": "Sphere", "color": [0.27, 0.2, 0.14, 1], "roughness": 1.0, "surface": "Dirt"}
    e = L.ent(name, pos, L.rng.uniform(0, 360), (1.5, 0.32, 1.3) if not grave else (1.2, 0.25, 2.0), meshRenderer=mound,
              interactable={"name": name, "actions": [dict(iact("Dig", secs=2.4, anim="Dig", particles="Debris Dust"),
                                                           sound="sounds/dig/dig_1.ogg;sounds/dig/dig_2.ogg;sounds/dig/dig_3.ogg")],
                            "range": 2.4, "spot": 0.9, "oneAtATime": True, "holdsUser": False},
              behaviours=[beh("LuaScript", setup=False, file="scripts/dig.lua")],
              snap={"offset": -0.06, "align": True})
    if tag: e["tag"] = tag
    if light:
        L.ent(name + " light", (pos[0], pos[1] + 1.6, pos[2]), 0, 0.12,
              meshRenderer={"mesh": "Sphere", "color": [0.8, 0.95, 1.0, 1], "emissive": [2.2, 3.4, 4.0], "unlit": True, "castShadows": False},
              pointLight={"color": [0.6, 0.85, 1.0], "intensity": 2.2, "range": 6},
              particles={"preset": "Fireflies", "rate": 6},
              behaviours=[beh("LuaScript", setup=False, file="scripts/wisp.lua")], snap={"offset": 1.6, "align": False})
    return e


def env_base(**kw):
    e = {"dayNight": True, "timeOfDay": 7.15, "dayLength": 2400, "weather": 0, "cloudCover": 0.6, "clouds": True, "drawSky": True,
         "skyTop": [0.16, 0.24, 0.42], "skyHorizon": [0.52, 0.58, 0.66], "ambient": [0.28, 0.3, 0.37], "ambientIntensity": 0.95,
         "sunColor": [1.0, 0.8, 0.55], "sunIntensity": 1.2, "shadows": True, "shadowDistance": 70,
         "fogDensity": 0.0007, "fogHeightFalloff": 0.03, "fogColor": [0.48, 0.54, 0.63], "volumetric": 0.12,
         "tonemap": 1, "exposure": 0.97, "bloom": 0.1, "godRays": 0.6, "contrast": 1.12, "saturation": 0.92, "temperature": 0.02,
         "vignette": 0.3, "windStrength": 0.45, "windDirection": [0.7, 0.7], "style": 18, "styleAmount": 1.0, "stylePixel": 4.0}
    e.update(kw)
    return e


def scene_common(name, env, objective):
    hud = {"title": "THE LAKE THAT REMEMBERS", "objective": "", "compass": True, "minimap": True, "health": True, "score": False,
           "scoreLabel": "Coins", "timer": False, "crosshair": False, "classSelect": False,
           "elements": [hud_text("Memory stones {item:Memory stone} / 4", anchor=2, offset=(24, 24), size=22, color=(0.75, 0.9, 1.0, 1),
                                 back=(0.05, 0.07, 0.1, 0.5))]}
    return {"engine": "Ember", "version": 3, "name": name, "gravity": [0, -20, 0], "environment": env, "hud": hud,
            "gameLanguage": "en", "items": ITEMS, "recipes": RECIPES, "statusEffects": STATUS, "combat": combat_settings(TEAMS, lock=True),
            "quests": QUESTS, "dialogues": DIALOGUES, "translations": {"es": dict(ES)},
            "menus": {"titleScreen": False, "title": "THE LAKE THAT REMEMBERS", "subtitle": "", "layout": 1, "buttonStyle": 2,
                      "accent": [0.95, 0.8, 0.5, 1], "textColor": [1, 0.97, 0.9, 1], "dim": 0.25, "titleSize": 64, "slowCamera": True,
                      "pauseTitle": "THE LAKE WAITS",
                      "titleButtons": [{"label": "Begin", "action": 0, "arg": ""}, {"label": "Continue", "action": 6, "arg": "slot1"},
                                       {"label": "Settings", "action": 1, "arg": ""}, {"label": "Quit", "action": 2, "arg": ""}],
                      "pauseButtons": [{"label": "Resume", "action": 0, "arg": ""}, {"label": "Save", "action": 5, "arg": ""},
                                       {"label": "Load", "action": 6, "arg": ""}, {"label": "Settings", "action": 1, "arg": ""},
                                       {"label": "Quit", "action": 2, "arg": ""}]}}


# =============================================================== THE LAKE ===
CAMP = (-38.0, -56.0)
PIER_X, PIER_Z0, PIER_Z1 = 14.0, -63.0, -41.0
GRAVE = (66.0, 18.0)


def lake():
    L = Level(7)
    r = L.rng
    L.ent("Land", terrain={"seed": 11, "chunkSize": 56, "resolution": 48, "viewChunks": 8, "heightScale": 75, "frequency": 0.0032, "octaves": 6,
                           "flatCenter": [0, 0], "flatRadius": 66, "flatHeight": 1.6, "pondCenter": [0, 0], "pondRadius": 72, "pondDepth": 9.5,
                           "grassDensity": 0.75, "treeDensity": 0.9, "forest": 2, "rockDensity": 0.45, "fernDensity": 0.55, "bushDensity": 0.4,
                           "grassColorBase": [0.13, 0.13, 0.06], "grassColorTip": [0.46, 0.4, 0.22], "grassHeight": 0.45,
                           "tint": [0.82, 0.72, 0.56]})
    L.ent("Lake", (0, 0.0, 0), 0, (156, 1, 156), water={"shallowColor": [0.32, 0.4, 0.42], "deepColor": [0.06, 0.1, 0.14], "clarity": 1.2,
                                                          "waveStrength": 0.35})
    # ---------------------------------------------------------------- the north shore: where it starts
    L.model("Lone pine", "Pine 3", (-6.5, 0, -61), 200, 0.55, snap=-0.3)
    L.model("Old pine", "Pine 5", (24, 0, -70), 40, 0.6, snap=-0.3)
    L.model("Shovel in the earth", "models/items/shovel.glb", (1.0, 0, -61.5), (0, 210, 165), 0.62, snap=0.55)
    wanderer(L, (2.5, 2.0, -66.5), 180)
    L.ent("Arrival", (2.5, 2.0, -66.5), 180)
    L.ent("Main Camera", (2.5, 4.5, -71), (-8, 180, 0), camera={"primary": True, "fov": 58, "near": 0.1, "far": 2000})
    # ---------------------------------------------------------------- Maren's camp
    cx, cz = CAMP
    L.ent("Campfire", (cx, 0, cz), 0, 1.0, meshRenderer={"mesh": "Campfire"}, particles={"preset": "Fire"},
          pointLight={"color": [1.0, 0.55, 0.25], "intensity": 4.5, "range": 11},
          audioSource={"clip": "sounds/ambience/campfire.ogg", "volume": 0.8, "loop": True, "playOnStart": True, "spatial": True, "range": 14,
                       "group": 2},
          interactable={"name": "Campfire", "actions": [
              iact("Rest by the fire", stats=[("Health", 70), ("Stamina", 100)], secs=3.0, anim="Sit",
                   effects=[do("Checkpoint"), do("SaveGame", text="slot1"), do("ShowMessage", text="Rested. The game is saved.", value=3)]),
              iact("Cook", effects=[do("OpenCrafting", text="Campfire")])], "range": 2.6, "spot": 1.3, "oneAtATime": True, "holdsUser": False},
          boxCollider={"halfExtents": [0.6, 0.3, 0.6], "offset": [0, 0.3, 0], "isTrigger": False}, snap={"offset": 0.0, "align": False})
    L.model("Maren's tent", LK("tent"), (cx - 5.0, 0, cz - 4.0), 30, 4.5, snap=0.0, solid=((0.24, 0.3, 0.24), (0, 0.3, 0)))
    L.model("Bench", GY("bench"), (cx + 2.8, 0, cz - 1.0), 75, K, snap=0.0)
    L.model("Lantern", GY("lantern_standing"), (cx - 2.2, 0, cz + 2.4), 0, K, snap=0.0,
            pointLight={"color": [1.0, 0.7, 0.35], "intensity": 1.5, "range": 6, "nightOnly": True})
    for k, (dx, dz, m, s) in enumerate([(-6.5, 0.5, "barrel", 5), (-6.0, 2.0, "sack", 6), (-7.0, -1.0, "crate_A_big", 5),
                                        (4.5, 3.5, "resource_lumber", 2.6), (1.5, -4.5, "wheelbarrow", 6)]):
        L.model("Camp " + m.replace("_", " "), LK(m), (cx + dx, 0, cz + dz), r.uniform(0, 360), s, snap=0.0)
    L.ent(MAREN, (cx + 1.6, 0, cz + 2.0), 200, K, tag="Hermit", team="Player",
          meshRenderer={"mesh": "models/characters/hermit.glb", "hide": ["Spellbook", "Spellbook_open", "1H_Wand"]},
          animator={"clip": "Idle", "blendTime": 0.3, "clipNames": HERMIT_CLIPS},
          behaviours=[beh("NPC", setup=False, name=MAREN, lines="The lake remembers.",
                          conversation="maren_stones|maren_charm_done|maren_intro|maren_charm_offer|maren_progress",
                          radius=2.4, lookAtPlayer=True)],
          shop={"name": "Maren", "sells": ["Healing broth", "Wild herbs"], "buysEverything": True, "buys": [], "sellPercent": 60,
                "limitedStock": False},
          boxCollider={"halfExtents": [0.5, 0.6, 0.5], "offset": [0, 0.6, 0], "isTrigger": False}, snap={"offset": 0.0, "align": False})
    L.model("Maren's basket", LK("bucket_water"), (cx + 3.4, 0, cz + 3.2), 0, 6.0, snap=0.0,
            interactable={"name": "Maren's basket", "actions": [iact("Trade with Maren", effects=[do("OpenShop", target="name:Maren")])],
                          "range": 2.0, "spot": 0.8, "oneAtATime": True, "holdsUser": False})
    # ---------------------------------------------------------------- the pier and the shrine
    for k in range(int((PIER_Z1 - PIER_Z0) / 2) + 1):
        z = PIER_Z0 + k * 2
        L.ent("Pier planks", (PIER_X, 0.85, z), r.uniform(-1.5, 1.5), (3.0, 0.18, 2.05),
              meshRenderer={"mesh": "Cube", "texture": "textures/made/wood_floor.png", "triplanar": True, "triplanarScale": 0.6,
                            "color": [0.62, 0.5, 0.38, 1], "surface": "Wood"},
              boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
        if k % 2 == 0:
            for sx in (-1.35, 1.35):
                L.ent("Pier post", (PIER_X + sx, -1.0, z), 0, (0.24, 3.8, 0.24),
                      meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/bark_albedo.png", "color": [0.5, 0.4, 0.3, 1]})
    L.ent("Shrine platform", (PIER_X, 0.85, PIER_Z1 + 3.5), 45, (5.2, 0.22, 5.2),
          meshRenderer={"mesh": "Cube", "texture": "textures/made/wood_floor.png", "triplanar": True, "triplanarScale": 0.6,
                        "color": [0.58, 0.47, 0.36, 1], "surface": "Wood"},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    sz = PIER_Z1 + 3.8
    L.model("Shrine of Ashmere", GY("shrine_candles"), (PIER_X, 0.96, sz), 180, 1.1,
            interactable={"name": "Shrine of Ashmere", "actions": [iact("Place the memory stones", anim="Cast")], "range": 2.6, "spot": 1.2,
                          "oneAtATime": True, "holdsUser": False},
            behaviours=[beh("LuaScript", setup=False, file="scripts/shrine.lua")],
            pointLight={"color": [1.0, 0.75, 0.45], "intensity": 1.4, "range": 5},
            solid=((0.5, 0.9, 0.5), (0, 0.9, 0)))
    for i in range(4):
        a = math.radians(45 + i * 90)
        e = L.model("Shrine stone %d" % (i + 1), "models/items/memory_stone.glb", (PIER_X + math.cos(a) * 1.5, 0.97, sz + math.sin(a) * 1.5),
                    i * 37, 1.4, mr={"emissive": [0.3, 0.7, 0.9]}, pointLight={"color": [0.6, 0.85, 1.0], "intensity": 1.2, "range": 4})
        e["active"] = False
    soft_earth(L, "Soft earth at the foot of the pier", (PIER_X + 3.4, 0, PIER_Z0 - 1.5), light=True)
    L.sound("Lake waves north", (PIER_X - 4, 0.3, -57), "sounds/ambience/lake_waves.ogg", 0.7, rng=22)
    # ---------------------------------------------------------------- the old house (west)
    hx, hz = -67.0, 8.0
    L.model("Old house", LK("building_destroyed"), (hx, 0, hz), 70, 6.5, snap=-0.15, solid=((0.6, 0.45, 0.5), (0, 0.45, 0)))
    for k in range(5):
        L.model("Rubble", CR("rubble_half"), (hx + r.uniform(-5, 5), 0, hz + r.uniform(-5, 5)), r.uniform(0, 360), r.uniform(0.25, 0.4),
                snap=-0.1)
    soft_earth(L, "Soft earth by the old house", (hx + 5.0, 0, hz + 4.5), light=True)
    skeleton(L, "Drowned villager", "minion", (hx + 8, 0, hz - 6), r.uniform(0, 360))
    skeleton(L, "Drowned fisher", "minion", (hx + 4, 0, hz + 11), r.uniform(0, 360))
    L.sound("Lake waves west", (-57, 0.3, 4), "sounds/ambience/lake_waves.ogg", 0.7, rng=22)
    # ---------------------------------------------------------------- the dead tree hill (south)
    tx, tz = 6.0, 74.0
    L.model("The dead tree", GY("tree_dead_large"), (tx, 0, tz), 30, 1.5, snap=-0.25, solid=((0.4, 2.0, 0.4), (0, 2.0, 0)))
    for k in range(3):
        L.model("Grave marker", GY("gravemarker_%s" % "AB"[k % 2]), (tx + r.uniform(-4, 4), 0, tz + r.uniform(-4, 4)), r.uniform(0, 360), K,
                snap=0.0)
    soft_earth(L, "Soft earth under the dead tree", (tx + 2.2, 0, tz - 2.0), light=True)
    skeleton(L, "Bone witch", "mage", (tx - 4, 0, tz - 5), 180, hp=50, xp=25)
    skeleton(L, "Bone witch's servant", "minion", (tx + 5, 0, tz - 6), 180)
    skeleton(L, "Bone witch's guard", "warrior", (tx - 6, 0, tz + 3), 180, hp=70, weapon="models/weapons/Skeleton_Blade.gltf", xp=20)
    L.sound("Lake waves south", (4, 0.3, 58), "sounds/ambience/lake_waves.ogg", 0.7, rng=22)
    # ---------------------------------------------------------------- the graveyard (east) and the crypt
    gx, gz = GRAVE
    for k in range(7):   # fence around it, open to the west
        for side in (-1, 1):
            L.model("Graveyard fence", GY("fence" if k % 3 else "fence_broken"), (gx - 6 + k * 3, 0, gz + side * 9.5), 0, K, snap=0.0,
                    solid=((2.0, 1.1, 0.25), (0, 1.1, 0)))
    for k in range(6):
        L.model("Graveyard fence", GY("fence"), (gx + 15, 0, gz - 7.5 + k * 3), 90, K, snap=0.0, solid=((2.0, 1.1, 0.25), (0, 1.1, 0)))
    L.model("Graveyard gate", GY("arch"), (gx - 7.5, 0, gz), 90, K, snap=0.0)
    graves = [(gx - 2, gz - 5), (gx + 2, gz - 5), (gx + 6, gz - 5), (gx - 2, gz + 5), (gx + 2, gz + 5), (gx + 6, gz + 5)]
    for k, (x, z) in enumerate(graves):
        L.model("Gravestone", GY(["grave_A", "grave_B", "gravestone"][k % 3]), (x, 0, z + (1.2 if z < gz else -1.2)),
                0 if z < gz else 180, K, snap=0.0, solid=((0.9, 0.9, 0.4), (0, 0.9, 0)))
        if k in (1, 3, 5):
            soft_earth(L, "Old grave", (x, 0, z - (0.6 if z < gz else -0.6)), tag="Grave", grave=True)
    L.model("The keeper's gravestone", GY("grave_A_destroyed"), (gx + 10, 0, gz + 2.5), 270, K, snap=0.0, solid=((0.9, 0.9, 0.4), (0, 0.9, 0)))
    soft_earth(L, "The keeper's grave", (gx + 10, 0, gz + 0.5), tag="Grave", grave=True)
    L.model("Crypt of Ashmere", GY("crypt"), (gx + 10, 0, gz - 5.0), 270, 0.85, snap=-0.1, solid=((3.0, 4.0, 4.0), (0, 4.0, 0)),
            rules=[rule("PlayerInteracts", [do("LoadScene", text="levels/crypt.scene.json#Crypt stairs")], arg="Enter the crypt", once=False,
                        requires="Crypt key")])
    L.ent("Crypt door", (gx + 5.6, 1.0, gz - 5.0), 270, snap={"offset": 0.1, "align": False})
    for (x, z) in [(gx - 6, gz - 8), (gx - 6, gz + 8), (gx + 13, gz + 8)]:
        L.model("Graveyard lantern", GY("post_lantern"), (x, 0, z), r.uniform(0, 360), K, snap=0.0,
                pointLight={"color": [1.0, 0.68, 0.35], "intensity": 2.2, "range": 9, "nightOnly": True})
    for k in range(3):
        L.model("Dead tree", GY("tree_dead_%s" % ["medium", "small", "large"][k]), (gx + r.uniform(-4, 12), 0, gz + r.uniform(-12, 12)),
                r.uniform(0, 360), K * 1.2, snap=-0.2)
    for k in range(4):
        L.model("Skull", GY(["skull", "bone_A", "bone_B", "ribcage"][k]), (gx + r.uniform(-4, 12), 0, gz + r.uniform(-7, 7)),
                r.uniform(0, 360), K * 0.6, snap=0.05)
    skeleton(L, "Graveyard watchman", "warrior", (gx - 9, 0, gz - 4), 270, hp=70, weapon="models/weapons/Skeleton_Blade.gltf", xp=20)
    for k in range(4):   # the dead that rise at night
        skeleton(L, "Night dead %d" % (k + 1), "minion", (gx + r.uniform(-3, 9), 0, gz + r.uniform(-6, 6)), r.uniform(0, 360), lying=True,
                 tag="NightDead", active=False)
    skeleton(L, "Restless dead", "minion", (gx, -40, gz), 0, active=False)   # every dug grave copies it
    hole = L.model("Dug hole", GY("floor_dirt_grave"), (gx, -40, gz), 0, 0.42, surface="Dirt")
    hole["active"] = False
    # ---------------------------------------------------------------- more soft earth, herbs, the lake around
    for (x, z) in [(-20, -64), (-55, -32), (40, -54), (56, -36), (42, 56), (-30, 64), (-58, 40), (-66, -16)]:
        soft_earth(L, "Soft earth", (x, 0, z))
    for k in range(12):
        a = r.uniform(0, math.tau)
        d = r.uniform(62, 80)
        L.ent("Wild herbs", (math.cos(a) * d, 0, math.sin(a) * d), r.uniform(0, 360), 0.55,
              meshRenderer={"mesh": "Fern %d" % (1 + k % 3), "color": [0.55, 0.85, 0.45, 1], "emissive": [0.02, 0.06, 0.01]},
              interactable={"name": "Wild herbs", "actions": [iact("Pick", anim="Pick", effects=[do("GiveItem", text="Wild herbs"),
                                                                                            do("PlaySound", text="sounds/items/rustle.ogg", value=0.7),
                                                                                            do("Destroy")])],
                            "range": 1.8, "spot": 0.6, "oneAtATime": True, "holdsUser": False},
              snap={"offset": 0.0, "align": True})
    for k in range(10):   # lily pads and reeds near the shore
        a = r.uniform(0, math.tau)
        d = r.uniform(50, 57)
        L.model("Water lily", LK("waterlily_%s" % "AB"[k % 2]), (math.cos(a) * d, 0.02, math.sin(a) * d), r.uniform(0, 360), 9.0)
        L.model("Reeds", LK("waterplant_%s" % "ABC"[k % 3]), (math.cos(a + 0.05) * (d + 2), 0, math.sin(a + 0.05) * (d + 2)), r.uniform(0, 360), 7,
                snap=-0.05)
    L.sound("Lake waves east", (57, 0.3, 4), "sounds/ambience/lake_waves.ogg", 0.7, rng=22)
    L.sound("Loons", (0, 3, 0), "sounds/animals/loon_1.ogg;sounds/animals/loon_2.ogg;sounds/animals/loon_3.ogg", 0.55, loop=False, rng=180,
            repeat=(18, 45), pitch=0.05)
    L.sound("Wind in the pines", (0, 0, 0), "sounds/ambience/wind_trees.ogg", 0.35, spatial=False)
    L.sound("Birds", (0, 6, -70), "sounds/animals/bird_1.ogg;sounds/animals/bird_2.ogg;sounds/animals/bird_3.ogg;sounds/animals/woodpecker.ogg",
            0.45, loop=False, rng=60, repeat=(6, 16), pitch=0.08, tag="Day")
    L.sound("Crows", (60, 8, 20), "sounds/animals/crow_1.ogg;sounds/animals/crow_2.ogg", 0.5, loop=False, rng=70, repeat=(14, 35), tag="Day")
    L.sound("Owls", (-30, 8, 40), "sounds/animals/owl_1.ogg;sounds/animals/owl_2.ogg", 0.5, loop=False, rng=90, repeat=(10, 25), tag="Night",
            active=False)
    L.sound("Wolves far away", (0, 10, 160), "sounds/animals/wolves_1.ogg;sounds/animals/wolves_2.ogg", 0.4, loop=False, rng=260,
            repeat=(60, 140), tag="Night", active=False)
    L.sound("Crickets", (0, 0, 0), "sounds/ambience/crickets.ogg", 0.35, spatial=False, tag="Night", active=False)
    L.sound("Frogs", (-20, 0.5, 52), "sounds/animals/frog_1.ogg", 0.5, loop=False, rng=20, repeat=(1.5, 6), pitch=0.2, tag="Night", active=False)
    L.ent("Lake keeper", behaviours=[beh("LuaScript", setup=False, file="scripts/lake.lua")])
    L.ent("Game rules", rules=[
        rule("GameStart", [do("StartQuest", text="lake"),
                           do("ShowMessage", text="WASD walk, Shift run, E dig and talk, left click swing, I bag, J journal.", value=7)]),
        rule("AfterNSeconds", [do("PlayMusic", text="music/the_forest_awakes.ogg", value=0.55)], value=120)])
    sc = scene_common(NAME, env_base(), "Talk to Maren by the fire, along the shore to the west")
    sc["menus"]["titleScreen"] = True
    sc["sound"] = SOUND
    L.save("levels/lake.scene.json", sc)


# =============================================================== THE CRYPT ===
def crypt():
    L = Level(9)
    r = L.rng
    T = 4 * K          # one tile = 3 m

    def floor(x, z, y=0.0, kind="floor_tile_large"):
        L.model("Floor", CR(kind), (x, y, z), r.choice([0, 90, 180, 270]), K, surface="Stone", solid=((2.0, 0.1, 2.0), (0, -0.05, 0)))

    def wall(x, z, yaw, y=0.0, kind="wall"):
        L.model("Wall", CR(kind), (x, y, z), yaw, K, surface="Stone", solid=((2.0, 2.0, 0.5), (0, 2.0, 0)))

    def room(x0, z0, nx, nz, y=0.0, doors=(), kinds=("wall", "wall", "wall_cracked", "wall_broken")):
        """floor tiles from (x0, z0), nx by nz; walls around; doors = (side, index) left open"""
        for i in range(nx):
            for j in range(nz):
                floor(x0 + i * T, z0 + j * T, y, "floor_tile_large_rocks" if (i * 7 + j * 3) % 5 == 0 else "floor_tile_large")
        for i in range(nx):
            if ("s", i) not in doors: wall(x0 + i * T, z0 - T / 2, 0, y, r.choice(kinds))
            if ("n", i) not in doors: wall(x0 + i * T, z0 + (nz - 0.5) * T, 180, y, r.choice(kinds))
        for j in range(nz):
            if ("w", j) not in doors: wall(x0 - T / 2, z0 + j * T, 90, y, r.choice(kinds))
            if ("e", j) not in doors: wall(x0 + (nx - 0.5) * T, z0 + j * T, 270, y, r.choice(kinds))

    def torch(x, y, z, yaw):
        L.model("Torch", CR("torch_mounted"), (x, y, z), yaw, K, mr={"emissive": [0.8, 0.35, 0.1]},
                pointLight={"color": [1.0, 0.55, 0.25], "intensity": 3.2, "range": 9},
                particles={"preset": "Fire", "rate": 10})

    # upper floor: the entrance hall (3 x 5 tiles), the stairs down at its north end
    room(-T, 0, 3, 5, 0.0, doors={("n", 1), ("e", 1)})
    L.ent("Crypt stairs", (0, 0.2, 4.5), 180)   # where the hero arrives (the camera behind clears the stairs)
    L.model("Stairs up", CR("stairs_walled"), (0, 0, -1.5), 180, K, surface="Stone")
    L.ent("Way out", (0, 0.5, -0.4), 0, (2.6, 2, 1), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": True},
          rules=[rule("PlayerInteracts", [do("LoadScene", text="levels/lake.scene.json#Crypt door")], arg="Climb back to the lake", once=False)])
    for z in (3, 9):
        torch(-T * 1.5 + 0.45, 1.7, z, 90)
        torch(T * 1.5 - 0.45, 1.7, z, 270)
    for k in range(3):
        L.model("Coffin", GY("coffin" if k % 2 else "coffin_decorated"), (-3.0 + k * 3.0, 0.05, 7.0), 0, K * 0.8, surface="Wood",
                solid=((1.0, 0.6, 1.5), (0, 0.6, 0)))
    L.model("Candles", CR("candle_triple"), (-3.6, 0.05, 1.0), 0, K, pointLight={"color": [1.0, 0.7, 0.4], "intensity": 1.2, "range": 4})
    L.model("Barrels", CR("barrel_small_stack"), (3.4, 0.05, 12.5), 90, K)
    # side room east (the lever and a chest), through the open east wall of the hall
    room(T * 2, T, 2, 2, 0.0, doors={("w", 0)}, kinds=("wall", "wall_cracked"))
    L.ent("Lever base", (T * 3.2, 0.5, T * 2.4), 0, (0.5, 1.0, 0.35), meshRenderer={"mesh": "Cube", "color": [0.3, 0.3, 0.32, 1], "metallic": 0.6},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    L.ent("Old lever", (T * 3.2, 1.1, T * 2.4 - 0.3), (0, 0, -35), (0.09, 0.9, 0.09),
          meshRenderer={"mesh": "Cylinder", "color": [0.45, 0.35, 0.25, 1], "metallic": 0.3},
          interactable={"name": "Old lever", "actions": [iact("Pull the lever", anim="Use")], "range": 2.2, "spot": 0.8, "oneAtATime": True,
                        "holdsUser": False},
          behaviours=[beh("LuaScript", setup=False, file="scripts/crypt_gate.lua")])
    L.model("Chest", CR("chest"), (T * 2.2, 0.05, T * 2.4), 180, K,
            rules=[rule("PlayerInteracts", [do("GiveItem", text="Rusted sword"), do("PlaySound", text="sounds/items/coin.ogg"),
                                            do("ShowMessage", text="A rusted sword. Press I to wear it.", value=4)], arg="Open the chest")],
            solid=((0.85, 0.65, 0.7), (0, 0.65, 0)))
    torch(T * 3.5 - 0.45, 1.7, T, 270)
    skeleton(L, "Crypt guard", "warrior", (T * 2.6, 0.1, T * 1.5), 270, hp=75, weapon="models/weapons/Skeleton_Blade.gltf", xp=25)
    # the stairs down to the bell chamber (an editable shape: real steps for walking and for the level map)
    L.ent("Stairs down", (0, -3.0, 16.0), 0, shape={"type": "Stairs", "params": {"width": 3.0, "height": 3.0, "length": 5.0, "steps": 12,
                                                                                  "material": 4, "color": [0.6, 0.58, 0.55, 1]}})
    for side in (-1, 1):
        L.ent("Stair wall", (side * 1.75, -1.5, 17.75), 0, (0.4, 6, 7.5), meshRenderer={"mesh": "Cube", "texture": "textures/nature/stone_albedo.png",
              "triplanar": True, "triplanarScale": 0.5, "color": [0.55, 0.54, 0.52, 1], "surface": "Stone"},
              boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    for z in (20.0, 21.6):   # the landing at the bottom
        floor(0, z, -3.0)
    # the iron gate at the bottom
    L.ent("Iron gate", (0, -1.5, 22.0), 0, (3.0, 3.0, 0.15), meshRenderer={"mesh": "Cube", "color": [0.18, 0.17, 0.17, 1], "metallic": 0.9,
          "roughness": 0.4}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    # lower floor: the bell chamber (y = -3), 5 x 4 tiles
    room(-T * 2, 22.5 + T / 2, 5, 4, -3.0, doors={("s", 2)}, kinds=("wall", "wall_pillar", "wall_cracked"))
    for (x, z) in [(-4.5, 26.5), (4.5, 26.5), (-4.5, 32.5), (4.5, 32.5)]:
        L.model("Pillar", CR("pillar_decorated"), (x, -3, z), 0, K, surface="Stone", solid=((1.0, 2.0, 0.8), (0, 2.0, 0)))
    for z in (25.5, 31.5):
        torch(-T * 2.5 + 0.45, -1.3, z, 90)
        torch(T * 2.5 - 0.45, -1.3, z, 270)
    # the drowned bell, hanging over an altar
    L.ent("Bell of Ashmere", (0, -0.4, 33.0), 0, (1.9, 2.0, 1.9), meshRenderer={"mesh": "Sphere", "color": [0.55, 0.42, 0.2, 1], "metallic": 0.9,
          "roughness": 0.35, "emissive": [0.05, 0.03, 0.0]})
    L.ent("Bell rim", (0, -1.3, 33.0), 0, (2.3, 0.3, 2.3), meshRenderer={"mesh": "Cylinder", "color": [0.5, 0.38, 0.18, 1], "metallic": 0.9,
          "roughness": 0.4})
    L.model("Altar", GY("plaque_candles"), (0, -3, 33.0), 0, K, pointLight={"color": [1.0, 0.7, 0.4], "intensity": 1.6, "range": 6},
            solid=((1.0, 0.5, 1.0), (0, 0.5, 0)))
    boss = skeleton(L, "The Warden", "warrior", (0, -2.9, 29.5), 180, hp=320, weapon="models/weapons/Skeleton_Axe.gltf", scale=K * 1.45,
                    abilities=[CLEAVE, SLAM], xp=150)
    boss["behaviours"] = [beh("LuaScript", setup=False, file="scripts/warden.lua")]
    boss["brain"]["sight"] = 13
    L.model("Warden's shield", "models/weapons/Skeleton_Shield_Large_A.gltf", (0, 0, 0), 0, 1,
            attach={"to": "The Warden", "bone": "handslot.l", "offset": [0, 0, 0], "rotation": [0, 0, 0], "scale": 1})
    skeleton(L, "Crypt dead", "minion", (0, -40, 30), 0, active=False)
    for k in range(2):
        skeleton(L, "Crypt sleeper %d" % (k + 1), "minion", (-5 + k * 10, -2.9, 27 + k * 3), r.uniform(0, 360), lying=True)
    skeleton(L, "Crypt witch", "mage", (5.5, -2.9, 33.5), 200, hp=55, xp=25)
    for k in range(6):
        L.model("Bones", GY(["skull", "bone_A", "bone_C", "ribcage", "bone_B", "skull_candle"][k]),
                (r.uniform(-6, 6), -2.95, r.uniform(25, 35)), r.uniform(0, 360), K * 0.6)
    L.model("Treasure", CR("chest_gold"), (-6.2, -2.95, 34.5), 90, K,
            rules=[rule("PlayerInteracts", [do("GiveItem", text="Round shield"), do("GiveItem", text="Old coin"), do("GiveItem", text="Old coin"),
                                            do("ShowMessage", text="A round shield and old coins.", value=4)], arg="Open the chest")],
            solid=((0.85, 0.65, 0.7), (0, 0.65, 0)))
    L.ent("Bell chamber", (0, -2, 27), 0, (12, 3, 6), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": True},
          rules=[rule("PlayerTouches", [do("PlayMusic", text="music/halls_of_despair.ogg", value=0.7),
                                         do("ShowMessage", text="The Warden of the bell. He has not let anyone near it in a hundred years.", value=5)])])
    L.sound("Drips", (0, -1, 28), "sounds/crypt/drip_1.ogg;sounds/crypt/drip_2.ogg", 0.6, loop=False, rng=30, repeat=(1.2, 4.5), pitch=0.15)
    L.sound("Drips above", (0, 2, 8), "sounds/crypt/drip_1.ogg;sounds/crypt/drip_2.ogg", 0.5, loop=False, rng=25, repeat=(2, 6), pitch=0.15)
    L.sound("Moans", (0, 0, 20), "sounds/undead/moan_1.ogg;sounds/undead/moan_3.ogg", 0.35, loop=False, rng=60, repeat=(20, 45))
    L.sound("Cold wind", (0, 0, 0), "sounds/ambience/wind_open.ogg", 0.18, spatial=False)
    L.ent("Main Camera", (0, 3, 0.5), (-10, 0, 0), camera={"primary": True, "fov": 60, "near": 0.08, "far": 300})
    hero = wanderer(L, (0, 0.2, 4.5), 180)
    del hero["snap"]
    env = {"dayNight": False, "timeOfDay": 12, "drawSky": False, "clouds": False, "clearColor": [0.02, 0.02, 0.03],
           "ambient": [0.22, 0.25, 0.32], "ambientIntensity": 0.55, "sunDirection": [-0.3, -1.0, -0.2], "sunColor": [0.5, 0.55, 0.7],
           "sunIntensity": 0.0, "shadows": True, "shadowDistance": 40, "fogDensity": 0.03, "fogHeightFalloff": 0.0, "fogColor": [0.05, 0.06, 0.08],
           "tonemap": 1, "exposure": 1.25, "bloom": 0.14, "godRays": 0.0, "contrast": 1.1, "saturation": 0.95, "temperature": 0.05,
           "vignette": 0.45, "volumetric": 0.3, "style": 18, "styleAmount": 1.0, "stylePixel": 3.5}
    sc = scene_common("The Crypt of Ashmere", env, "Find the last memory stone in the bell chamber below")
    s = dict(SOUND)
    s["music"], s["nightMusic"] = "music/deeper.ogg", ""
    sc["sound"] = s
    sc["navigation"] = {"bake": True, "cell": 0.4}
    L.save("levels/crypt.scene.json", sc)


# ============================================================ translations ===
ES = {
    # names and the HUD
    "The Lake That Remembers": "El lago que recuerda", "THE LAKE THAT REMEMBERS": "EL LAGO QUE RECUERDA", "The Crypt of Ashmere": "La cripta de Ashmere",
    "THE LAKE WAITS": "EL LAGO ESPERA", "Begin": "Empezar", "Continue": "Continuar", "Settings": "Ajustes", "Quit": "Salir", "Resume": "Seguir",
    "Save": "Guardar", "Load": "Cargar", "Coins": "Monedas",
    "Memory stones {item:Memory stone} / 4": "Piedras de memoria {item:Memory stone} / 4",
    "Talk to Maren by the fire, along the shore to the west": "Habla con Maren junto al fuego, por la orilla hacia el oeste",
    "Find the last memory stone in the bell chamber below": "Encuentra la última piedra de memoria en la sala de la campana, abajo",
    "WASD walk, Shift run, E dig and talk, left click swing, I bag, J journal.":
        "WASD caminar, Shift correr, E cavar y hablar, clic izquierdo golpear, I bolsa, J diario.",
    # items
    "Shovel": "Pala", "Tools": "Herramientas", "An old gravedigger's shovel. It digs, and it hits. Left click: swing. Right click: heavy swing.":
        "La vieja pala de un sepulturero. Cava, y golpea. Clic izquierdo: golpe. Clic derecho: golpe pesado.",
    "Rusted sword": "Espada oxidada", "Weapons": "Armas", "A knight's sword from the crypt. Every hit does 8 more.":
        "La espada de un caballero de la cripta. Cada golpe hace 8 más.",
    "Round shield": "Escudo redondo", "Armour": "Armaduras", "Takes 4 off every hit.": "Quita 4 a cada golpe.",
    "Bone charm": "Amuleto de hueso", "Charms": "Amuletos",
    "Bone, herb and a knot of hair. The crypt's cold can't touch you, and 20 more health.":
        "Hueso, hierba y un nudo de pelo. El frío de la cripta no te toca, y 20 de vida más.",
    "Old bones": "Huesos viejos", "Remains": "Restos", "What the restless dead leave behind.": "Lo que dejan los muertos inquietos.",
    "Wild herbs": "Hierbas silvestres", "Herbs": "Hierbas", "Bitter and green. Cook them at the fire.": "Amargas y verdes. Cocínalas en el fuego.",
    "Healing broth": "Caldo curativo", "Food": "Comida", "Restores 45 health.": "Recupera 45 de vida.",
    "Old coin": "Moneda antigua", "Treasure": "Tesoro", "A coin of drowned Ashmere.": "Una moneda de la Ashmere ahogada.",
    "Memory stone": "Piedra de memoria", "Relics": "Reliquias",
    "A pale stone, warm in the hand. When you hold it you remember a life that was not yours.":
        "Una piedra pálida, tibia en la mano. Al sostenerla recuerdas una vida que no fue tuya.",
    "Crypt key": "Llave de la cripta", "Keys": "Llaves", "The keeper's key to the crypt.": "La llave de la cripta del guardián.",
    # abilities, status, teams
    "Shovel swing": "Golpe de pala", "Heavy swing": "Golpe pesado", "Sword slash": "Tajo", "Kick": "Patada", "Bone claw": "Garra de hueso",
    "Rusted blade": "Hoja oxidada", "Frost bolt": "Rayo de escarcha", "Warden's cleave": "Tajo del Guardián", "Grave slam": "Golpe de tumba",
    "Chill": "Escalofrío", "Drowned": "Ahogados", "Stamina": "Aguante",
    # quests
    "Ashmere lies under the lake. Its memories are buried along the shore.":
        "Ashmere yace bajo el lago. Sus recuerdos están enterrados a lo largo de la orilla.",
    "Talk to Maren by the fire": "Habla con Maren junto al fuego",
    "Find the four memory stones: the old house, the pier, the dead tree on the hill, the crypt":
        "Encuentra las cuatro piedras de memoria: la casa vieja, el muelle, el árbol muerto de la colina, la cripta",
    "Bring the stones to the shrine at the end of the pier": "Lleva las piedras al santuario al final del muelle",
    "The Keeper's Key": "La llave del guardián", "The crypt in the graveyard is locked. The old keeper was buried with its key.":
        "La cripta del cementerio está cerrada. El viejo guardián fue enterrado con su llave.",
    "Dig up the keeper's grave in the graveyard": "Desentierra la tumba del guardián en el cementerio",
    "A Charm of Bones": "Un amuleto de huesos",
    "Maren knows a charm against the cold of the crypt. She needs bones of the restless dead.":
        "Maren conoce un amuleto contra el frío de la cripta. Necesita huesos de los muertos inquietos.",
    "Bring Maren five old bones": "Lleva a Maren cinco huesos viejos",
    # people and places
    "Maren": "Maren", "A memory": "Un recuerdo", "The lake": "El lago", "Campfire": "Hoguera", "Rest by the fire": "Descansar junto al fuego",
    "Cook": "Cocinar", "Maren's basket": "La cesta de Maren", "Trade with Maren": "Comerciar con Maren", "Shrine of Ashmere": "Santuario de Ashmere",
    "Place the memory stones": "Colocar las piedras de memoria", "Soft earth": "Tierra blanda", "Dig": "Cavar",
    "Soft earth at the foot of the pier": "Tierra blanda al pie del muelle", "Soft earth by the old house": "Tierra blanda junto a la casa vieja",
    "Soft earth under the dead tree": "Tierra blanda bajo el árbol muerto", "Old grave": "Tumba antigua", "The keeper's grave": "La tumba del guardián",
    "Enter the crypt": "Entrar en la cripta", "Climb back to the lake": "Subir de vuelta al lago", "Pick": "Recoger", "Old lever": "Palanca vieja",
    "Pull the lever": "Tirar de la palanca", "Open the chest": "Abrir el cofre", "The Warden": "El Guardián", "Talk to": "Hablar con",
    # messages
    "Rested. The game is saved.": "Descansaste. La partida está guardada.",
    "A rusted key, still in the keeper's hand. The crypt is open to you now.": "Una llave oxidada, aún en la mano del guardián. La cripta se abre para ti.",
    "Bones... and they are moving.": "Huesos... y se están moviendo.", "An old coin, green with age.": "Una moneda vieja, verde por los años.",
    "Roots and wild herbs. Maren can cook with these.": "Raíces y hierbas silvestres. Maren puede cocinar con ellas.",
    "Old bones. The lake has many.": "Huesos viejos. El lago tiene muchos.", "Something stirs under the earth...": "Algo se mueve bajo la tierra...",
    "Four memory stones. Take them to the shrine at the end of the pier.": "Cuatro piedras de memoria. Llévalas al santuario al final del muelle.",
    "Night falls. The dead of Ashmere are restless.": "Cae la noche. Los muertos de Ashmere están inquietos.",
    "Four hollows in the old stone. You need all four memory stones.": "Cuatro huecos en la piedra vieja. Necesitas las cuatro piedras de memoria.",
    "Somewhere, chains rattle. A gate is rising.": "En algún lugar suenan cadenas. Una reja se levanta.",
    "The Warden calls the drowned!": "¡El Guardián llama a los ahogados!",
    "A rusted sword. Press I to wear it.": "Una espada oxidada. Pulsa I para ponértela.", "A round shield and old coins.": "Un escudo redondo y monedas antiguas.",
    "The Warden of the bell. He has not let anyone near it in a hundred years.": "El Guardián de la campana. Hace cien años que no deja a nadie acercarse.",
    "The lake remembers. Thank you for playing.": "El lago recuerda. Gracias por jugar.",
    # dialogue
    "Another one drawn to the water at dawn. Sit. The fire is warm.": "Otro que el agua atrae al amanecer. Siéntate. El fuego calienta.",
    "Who are you?": "¿Quién eres?", "What is this place?": "¿Qué es este lugar?", "I found a shovel by the shore.": "Encontré una pala en la orilla.",
    "Maren. I watch the lake. Someone has to.": "Maren. Vigilo el lago. Alguien tiene que hacerlo.",
    "Ashmere. There was a village here, before the water rose. The lake keeps everything it swallowed: the houses, the bell... the memories of the people.":
        "Ashmere. Aquí había un pueblo, antes de que subiera el agua. El lago guarda todo lo que se tragó: las casas, la campana... los recuerdos de la gente.",
    "That shovel waited for you. The lake gives its memories back only to those who dig. Four memory stones lie buried along the shore.":
        "Esa pala te esperaba. El lago solo devuelve sus recuerdos a quien cava. Cuatro piedras de memoria yacen enterradas por la orilla.",
    "Where should I dig?": "¿Dónde debo cavar?",
    "Look for soft earth and the pale lights above it. By the old house to the west, at the foot of the pier, under the dead tree on the southern hill... and the last one beneath the graveyard, in the keeper's crypt.":
        "Busca tierra blanda y las luces pálidas sobre ella. Junto a la casa vieja al oeste, al pie del muelle, bajo el árbol muerto de la colina del sur... y la última bajo el cementerio, en la cripta del guardián.",
    "Bring them to the shrine at the end of the pier, and Ashmere's bell will ring again. And mind the dead. They don't like to be woken.":
        "Llévalas al santuario al final del muelle, y la campana de Ashmere volverá a sonar. Y cuidado con los muertos. No les gusta que los despierten.",
    "I'll find them.": "Las encontraré.",
    "You have them all. I can feel them from here. Go, to the end of the pier. Let the bell ring.":
        "Las tienes todas. Las siento desde aquí. Ve, al final del muelle. Que suene la campana.",
    "Five. Good. Watch: bone, a bitter herb, a knot of hair... and a word I won't say twice.":
        "Cinco. Bien. Mira: hueso, una hierba amarga, un nudo de pelo... y una palabra que no diré dos veces.",
    "Wear it in the crypt and the cold won't touch you. Now you know how: make more at the fire.":
        "Llévalo en la cripta y el frío no te tocará. Ahora sabes cómo: haz más en el fuego.",
    "The dead you put back to rest leave bones behind. Bring me five and I'll show you a charm against the crypt's cold.":
        "Los muertos que devuelves al descanso dejan huesos. Tráeme cinco y te enseñaré un amuleto contra el frío de la cripta.",
    "I'll bring them.": "Te los traeré.", "Not now.": "Ahora no.",
    "And keep the herbs you find. Two of them make a broth that mends you. Cook it here, at the fire.":
        "Y guarda las hierbas que encuentres. Con dos se hace un caldo que te cura. Cocínalo aquí, en el fuego.",
    "Keep digging. Soft earth and pale lights. Come back to the fire when you need to mend.":
        "Sigue cavando. Tierra blanda y luces pálidas. Vuelve al fuego cuando necesites curarte.",
    "...bread in the oven, a window full of morning. Someone laughs: \"Lina, the boats are back!\"":
        "...pan en el horno, una ventana llena de mañana. Alguien ríe: \"¡Lina, han vuelto los barcos!\"",
    "You hold the stone, and for a moment you know whose house this was.": "Sostienes la piedra, y por un momento sabes de quién era esta casa.",
    "...nets heavy with silver fish. The bell of Ashmere rings for the evening, and the whole shore turns to listen.":
        "...redes cargadas de peces de plata. La campana de Ashmere toca a la tarde, y toda la orilla se vuelve a escuchar.",
    "Your hands remember the rope. They were never yours.": "Tus manos recuerdan la cuerda. Nunca fueron tuyas.",
    "...the water rising, slow and patient. The keeper carries the bell down into the crypt, so it won't be lost.":
        "...el agua subiendo, lenta y paciente. El guardián baja la campana a la cripta, para que no se pierda.",
    "\"Wait for me,\" he says to no one. And he does not come back up.": "\"Espérame\", le dice a nadie. Y no vuelve a subir.",
    "...the Warden was the keeper. He stayed with the bell, all these years, in the dark.":
        "...el Guardián era el guardián. Se quedó con la campana, todos estos años, a oscuras.",
    "\"Ring it,\" the stone whispers in his voice. \"Ring it, and we can rest.\"": "\"Hazla sonar\", susurra la piedra con su voz. \"Hazla sonar, y podremos descansar.\"",
    "The bell rings under the water, and the mist lets go of the shore.": "La campana suena bajo el agua, y la niebla suelta la orilla.",
    "Bread, nets, laughter, a keeper's promise: Ashmere is remembered.": "Pan, redes, risas, la promesa de un guardián: Ashmere es recordada.",
    "And now, so is the one who dug.": "Y ahora, también quien cavó.",
}


if __name__ == "__main__":
    lake()
    crypt()
    proj = {"name": NAME, "startLevel": "levels/lake.scene.json", "engine": "Ember 4.0.0", "template": "sample",
            "description": {"en": "A complete adventure made with Ember: dig up four memories around a misty lake, fight the drowned dead "
                                  "with a shovel, go down into a crypt and ring the bell at dawn. Painted look, real models, sounds and music. "
                                  "Every part of it can be changed.",
                            "es": "Una aventura completa hecha con Ember: desentierra cuatro recuerdos alrededor de un lago con niebla, pelea "
                                  "con los ahogados usando una pala, baja a una cripta y toca la campana al amanecer. Aspecto pintado, modelos, "
                                  "sonidos y música reales. Todo se puede cambiar."},
            "length": {"en": "20-40 minutes", "es": "20-40 minutos"}}
    with open(os.path.join(GAME, "project.json"), "w") as f:
        json.dump(proj, f, indent=1)
    cat = os.path.join(GAME, "levels", "catalog.scene.json")
    if os.path.exists(cat): os.remove(cat)
