"""Builds the starter templates offered by the editor hub (assets/templates/<id>/scene.json + templates.json).

Templates are ordinary scenes: every building, road, car, character, rule and setting in them is a normal
object you can select, move, delete, duplicate and change. Nothing is locked or "baked".
Run:  python3 tools/make_templates.py
"""
import json
import math
import os
import random

ROOT = os.path.join(os.path.dirname(__file__), "..", "assets", "templates")

TRIG = {n: i for i, n in enumerate(["GameStart", "PlayerTouches", "PlayerInteracts", "KeyPressed", "EveryNSeconds", "AfterNSeconds",
                                    "Dies", "Destroyed", "ScoreReaches", "AllCollected", "AnythingTouches", "PlayerLeaves",
                                    "StatEmpty", "StatBelow", "NewDay", "TimeReaches", "ActionDone", "ItemUsed", "LevelUp", "GetsHit",
                                    "Grows", "ChangesForm"])}
ACT = {n: i for i, n in enumerate(["ShowMessage", "SetObjective", "PlaySound", "SpawnEffect", "Destroy", "Break", "Enable", "Disable",
                                   "Move", "Rotate", "TeleportPlayer", "AddScore", "DamagePlayer", "HealPlayer", "GiveItem", "Win",
                                   "Lose", "PlayCinematic", "LoadScene", "Push", "SpawnCopy", "Checkpoint", "ShakeCamera", "Ignite",
                                   "Extinguish", "SetWeather", "SetTime", "TakeItem", "StartQuest", "QuestStep", "CompleteQuest",
                                   "StartConversation", "SetFlag", "ChangeStat", "SetStat", "SleepUntil", "SkipTime", "OpenShop",
                                   "OpenInventory", "Hurt", "GiveXP", "UseAbility", "SetTeam", "SetBrainState", "Harvest", "Water",
                                   "ChangeForm", "SaveGame", "LoadGame", "GiveStatus", "CureStatus", "OpenCrafting", "Equip", "PlayMusic"])}


def rule(when, steps, value=1.0, once=True, arg="", requires=""):
    r = {"when": TRIG[when], "once": once, "value": value, "do": steps}
    if arg: r["arg"] = arg
    if requires: r["requires"] = requires
    return r


def do(action, target="", text="", value=1.0, vec=None, delay=0.0):
    s = {"action": ACT[action], "value": value}
    if target: s["target"] = target
    if text: s["text"] = text
    if vec: s["vec"] = list(vec)
    if delay: s["delay"] = delay
    return s



# ---- 3.3 building blocks: stats, interactions (presets = the editor's "From a preset..."), items, shops
def stat(name, value=100.0, per=0.0, color=(0.45, 0.7, 1.0), hud=True, mx=100.0):
    return {"name": name, "value": value, "min": 0.0, "max": mx, "perSecond": per, "color": list(color), "hud": hud}


NEED_RATES = [("Hunger", -0.385, (0.95, 0.65, 0.3)), ("Energy", -0.24, (0.45, 0.7, 1.0)), ("Fun", -0.42, (0.95, 0.5, 0.85)),
              ("Social", -0.3, (0.5, 0.9, 0.5)), ("Hygiene", -0.21, (0.4, 0.85, 0.9)), ("Bladder", -0.4, (0.95, 0.88, 0.4))]


def needs(rng, player=False):
    return {"list": [stat(n, round(rng.uniform(62, 95), 1), r, c) for n, r, c in NEED_RATES], "showMood": player}


def iact(name, stats=(), secs=0.0, cost=0, anim="Idle", pose=0, particles="", effects=(), player_only=False, ai_only=False, object_stats=()):
    d = {"name": name, "duration": secs, "pose": pose, "anim": anim}
    if cost: d["cost"] = cost
    if stats: d["stats"] = [[a, b] for a, b in stats]
    if object_stats: d["objectStats"] = [[a, b] for a, b in object_stats]
    if effects: d["effects"] = list(effects)
    if particles: d["particles"] = particles
    if player_only: d["playerOnly"] = True
    if ai_only: d["aiOnly"] = True
    return d


def _person():
    v = [("Chat", [("Social", 45), ("Fun", 10)], 6, "Cast"), ("Tell a joke", [("Fun", 35), ("Social", 25)], 5, "Cast"),
         ("Hug", [("Social", 35)], 3, "Idle"), ("Talk about life", [("Social", 60), ("Energy", -5)], 9, "Cast")]
    return [iact(n, st, t, anim=a, object_stats=st) for n, st, t, a in v]


PRESETS = {   # name: (actions, stand distance, faces the user)
    "Fridge": ([iact("Grab a snack", [("Hunger", 30)], 4, 3), iact("Have a quick meal", [("Hunger", 65)], 8, 8)], 0.45, False),
    "Stove": ([iact("Cook dinner", [("Hunger", 100), ("Fun", 10)], 12, 12, "Cast", particles="Smoke"),
               iact("Make breakfast", [("Hunger", 60)], 7, 5, "Cast", particles="Smoke")], 0.45, False),
    "Bed": ([iact("Sleep until morning", [("Energy", 100)], 3, pose=1, player_only=True, effects=[do("SleepUntil", value=6.0)]),
             iact("Sleep", [("Energy", 100)], 20, pose=1, ai_only=True), iact("Take a nap", [("Energy", 35)], 6, pose=1)], 0.45, False),
    "Sofa": ([iact("Sit and relax", [("Energy", 15), ("Fun", 20)], 6), iact("Nap on the sofa", [("Energy", 30)], 8, pose=1)], 0.45, False),
    "Chair": ([iact("Sit down", [("Energy", 8)], 4)], 0.3, False),
    "TV": ([iact("Watch TV", [("Fun", 55), ("Energy", -5)], 8), iact("Watch the news", [("Fun", 25), ("Social", 5)], 6)], 1.6, False),
    "Shower": ([iact("Take a shower", [("Hygiene", 100)], 7, particles="Splash")], -0.5, False),
    "Toilet": ([iact("Use the toilet", [("Bladder", 100)], 4)], 0.45, False),
    "Computer": ([iact("Play games", [("Fun", 50), ("Energy", -5)], 8),
                  iact("Work from home", [("Fun", -15), ("Energy", -12)], 10, anim="Strike", player_only=True, effects=[do("AddScore", value=60)]),
                  iact("Chat online", [("Social", 35), ("Fun", 10)], 6)], 0.45, False),
    "Bookshelf": ([iact("Read a book", [("Fun", 35)], 8)], 0.45, False),
    "Plant": ([iact("Water the plant", [("Fun", 5)], 2.5, anim="Cast")], 0.45, False),
    "Sink": ([iact("Wash your hands", [("Hygiene", 30)], 3)], 0.45, False),
    "Exercise": ([iact("Work out", [("Energy", -25), ("Fun", 15), ("Hygiene", -20)], 8, anim="Attack1")], 0.45, False),
    "Person": (_person(), 0.6, True),
    "Shop counter": ([iact("Shop", effects=[do("OpenShop")])], 0.6, False),
    "Sleep spot": ([iact("Sleep until morning", [("Energy", 100)], 2, player_only=True, effects=[do("SleepUntil", value=6.0)])], 0.6, False),
}


def interactable(preset, name="", reach=2.5):
    actions, spot, holds = PRESETS[preset]
    return {"name": name, "actions": json.loads(json.dumps(actions)), "range": reach, "spot": spot, "oneAtATime": True, "holdsUser": holds}


def item_def(name, category, price, usable=False, stats=(), color=(0.8, 0.8, 0.8), description=""):
    d = {"name": name, "category": category, "price": price, "usable": usable, "consumed": True, "color": list(color)}
    if stats: d["stats"] = [[a, b] for a, b in stats]
    if description: d["description"] = description
    return d

def beh(behaviour_type, setup=True, **params):
    b = {"type": behaviour_type}
    if setup: b["setup"] = True
    if params: b["params"] = params
    return b


# ---- combat (3.4): abilities, teams, resistances, levels (see engine/include/ember/Combat.h)
AKIND = {"Melee": 0, "Shot": 1, "Projectile": 2, "Area": 3, "Self": 4, "Dash": 5}


def ability(name, kind, key="", damage=20, rng=2.2, cooldown=0.5, **kw):
    a = {"name": name, "kind": AKIND[kind], "key": key, "damage": damage, "damageType": kw.pop("type", "Physical"), "range": rng,
         "cooldown": cooldown, "anim": kw.pop("anim", "Attack" if kind == "Melee" else "Cast" if kind in ("Self", "Area") else ""),
         "hitEffect": kw.pop("hitEffect", "Sparks")}
    for k in ("selfStats", "targetStats"):
        if k in kw: a[k] = [[st, amt] for st, amt in kw.pop(k)]
    if "color" in kw: a["color"] = list(kw.pop("color"))
    a.update(kw)
    return a


# mirrors AbilityPresets() in editor/CombatUI.cpp
ABILITIES = {
    "Sword slash": lambda: ability("Sword slash", "Melee", "Mouse Left", 20, 2.2, 0.45, sound="sounds/land.wav"),
    "Rifle": lambda: ability("Rifle", "Shot", "Mouse Left", 25, 80, 0.14, hold=True, effect="Sparks", sound="sounds/jump.wav", turnBased=False),
    "Rocket launcher": lambda: ability("Rocket launcher", "Projectile", "Mouse Left", 70, 80, 1.2, radius=4, speed=30, size=0.3, ammo=10,
                                       type="Fire", color=(1, 0.55, 0.2), turnBased=False),
    "Bow": lambda: ability("Bow", "Projectile", "Mouse Left", 30, 60, 0.6, speed=45, gravity=0.35, size=0.08, color=(0.55, 0.4, 0.25)),
    "Grenade": lambda: ability("Grenade", "Projectile", "G", 60, 25, 2.0, radius=4, speed=16, gravity=1.0, size=0.18, color=(0.25, 0.4, 0.2),
                               turnBased=False),
    "Fireball": lambda: ability("Fireball", "Projectile", "Q", 25, 40, 0.8, type="Fire", speed=22, radius=2, costStat="Mana", cost=10,
                                color=(1, 0.5, 0.15), hitEffect="Fire", effect="Fire", power=1.7),
    "Ice shard": lambda: ability("Ice shard", "Projectile", "1", 20, 40, 0.6, type="Ice", speed=30, size=0.15, costStat="Mana", cost=8,
                                 color=(0.6, 0.85, 1), hitEffect="Mist", power=1.6),
    "Lightning": lambda: ability("Lightning", "Shot", "2", 35, 40, 1.5, type="Thunder", costStat="Mana", cost=15, color=(1, 0.95, 0.5),
                                 sound="sounds/thunder.wav", power=2.5),
    "Ground slam": lambda: ability("Ground slam", "Area", "R", 30, 4, 3.0, radius=4, knockback=10, effect="Debris Dust", anim="Attack"),
    "Heal": lambda: ability("Heal", "Self", "3", 0, 0, 4.0, selfStats=[("Health", 35)], costStat="Mana", cost=15, effect="Fireflies",
                            hitEffect="", power=1.5),
    "Dash": lambda: ability("Dash", "Dash", "V", 0, 6, 1.2, costStat="Stamina", cost=15, effect="Debris Dust", anim="Run", hitEffect="",
                            turnBased=False),
}


def abilities(*items, player_keys=True):
    out = []
    for it in items:
        out.append(ABILITIES[it]() if isinstance(it, str) else it)
    return {"list": out, "playerKeys": player_keys}


# the turn-based skills (BattleSkill in game/Battle.cpp)
def battle_skill(key, min_level=1):
    k = {"powerStrike": ("Power strike", "Melee", 1.8, 4, 30, "Physical", "Sparks"), "fire": ("Fire", "Projectile", 1.7, 6, 25, "Fire", "Fire"),
         "ice": ("Ice", "Projectile", 1.6, 6, 22, "Ice", "Mist"), "thunder": ("Thunder", "Shot", 2.5, 11, 40, "Thunder", "Sparks"),
         "heal": ("Heal", "Area", 1.5, 5, -30, "Holy", "Fireflies")}[key]
    a = ability(k[0], k[1], "", k[4], 30 if k[1] == "Shot" else 2.2, 0.5, type=k[5], hitEffect=k[6], power=k[2], costStat="MP", cost=k[3],
                realTime=False)
    if k[1] == "Area": a["radius"] = 4
    if min_level > 1: a["minLevel"] = min_level
    return a


def resist(armor=0, **types):
    return {"list": [[t, m] for t, m in types.items()], "armor": armor}


def progression(level=1, xp_first=100, growth=1.35, per_level=(), gives=0, money=0, max_level=50):
    return {"level": level, "maxLevel": max_level, "xp": 0, "xpFirst": xp_first, "xpGrowth": growth,
            "perLevel": [[st, amt] for st, amt in per_level], "xpGives": gives, "moneyGives": money}


def combat_settings(teams=(), lock=True, numbers=True, friendly_fire=False):
    return {"teams": [dict(t) for t in teams], "damageTypes": ["Physical", "Fire", "Ice", "Thunder", "Poison", "Holy", "Dark"],
            "lockOn": lock, "lockKey": "Tab", "lockRange": 25, "numbers": numbers, "friendlyFire": friendly_fire}


# ---- 3.5: brains, growth, forms, HUD pieces (see engine/include/ember/AI.h and Growth.h)
BA = {"Idle": 0, "Wander": 1, "Patrol": 2, "GoTo": 3, "Follow": 4, "Chase": 5, "Fight": 6, "KeepAway": 7, "Flee": 8, "Needs": 9, "Interact": 10}
BC = {"Always": 0, "SeesFoe": 1, "NoFoe": 2, "HealthBelow": 3, "HealthAbove": 4, "StatBelow": 5, "StatAbove": 6, "InStateFor": 7, "HourAfter": 8,
      "HourBefore": 9, "FlagSet": 10, "PlayerNear": 11, "PlayerFar": 12, "FarFromHome": 13, "Arrived": 14, "GetsHit": 15, "Chance": 16,
      "HourBetween": 17}


def bstate(name, action, speed=2.0, radius=6.0, target="", rules=(), **kw):
    st = {"name": name, "action": BA[action], "speed": speed, "radius": radius}
    if target: st["target"] = target
    st.update(kw)
    if rules: st["next"] = [[BC[w], arg, val, to] for (w, arg, val, to) in rules]
    return st


def brain(*states, sight=15, paths=True):
    return {"states": list(states), "sight": sight, "paths": paths, "showState": False}


# mirrors BrainPresets() in editor/AIUI.cpp
BRAINS = {
    "Shy animal": lambda: brain(bstate("Graze", "Wander", 1.0, 8, rules=[("PlayerNear", "", 6, 1), ("GetsHit", "", 0, 1)]),
                                bstate("Run away", "Flee", 5.5, rules=[("PlayerFar", "", 14, 0)])),
    "Companion": lambda: brain(bstate("Follow", "Follow", 3.5, 3, rules=[("SeesFoe", "", 0, 1)]),
                               bstate("Fight", "Fight", 4.5, rules=[("NoFoe", "", 2, 0), ("PlayerFar", "", 15, 0)])),
    "Villager with a day": lambda: brain(
        bstate("Home", "GoTo", 1.6, target="Home", rules=[("HourBetween", "18", 8, 1), ("HourBetween", "22", 18, 2)]),
        bstate("Work", "GoTo", 1.6, target="Work", rules=[("HourBetween", "22", 18, 2), ("HourBetween", "8", 22, 0)]),
        bstate("Stroll", "Wander", 1.2, 8, rules=[("HourBetween", "8", 22, 0), ("HourBetween", "18", 8, 1)])),
    "Guard": lambda: brain(bstate("Watch", "Wander", 1.4, 4, rules=[("SeesFoe", "", 0, 1)]),
                           bstate("Fight", "Fight", 4.2, rules=[("HealthBelow", "", 25, 2), ("NoFoe", "", 4, 3)]),
                           bstate("Flee", "Flee", 5.0, rules=[("InStateFor", "", 6, 3)]),
                           bstate("Back to post", "GoTo", 2.0, rules=[("SeesFoe", "", 0, 1), ("Arrived", "", 0, 0)])),
}

CHARACTER_BODY = {"rigidBody": {"type": 1, "friction": 0.0, "stepHeight": 0.45, "freezeRotation": True},
                  "boxCollider": {"halfExtents": [0.3, 0.9, 0.3], "offset": [0, 0.9, 0], "isTrigger": False}}


def growth_def(name, stages, per_stage=1, by_time=False, water=False, seasons=(), seed="", harvest="", count=1, regrow=-1):
    d = {"name": name, "stages": stages, "perStage": per_stage, "byTime": by_time, "needsWater": water, "harvestCount": count, "regrowTo": regrow}
    if seasons: d["seasons"] = list(seasons)
    if seed: d["seed"] = seed
    if harvest: d["harvest"] = harvest
    return d


def stage(mesh="", scale=1.0, color=None):
    st = {"scale": scale}
    if mesh: st["mesh"] = mesh
    if color: st["color"] = list(color)
    return st


def crop_growth():
    out = []
    for name, (days, regrows) in {"Turnip": (1, False), "Potato": (2, False), "Tomato": (2, True), "Corn": (2, True), "Pumpkin": (3, False)}.items():
        out.append(growth_def(name, [stage("Crop %s %d" % (name, k)) for k in range(4)], days, water=True, seasons=("Spring", "Summer", "Fall"),
                              seed=name + " seeds", harvest=name, regrow=2 if regrows else -1))
    return out


def hud_text(text, anchor=0, offset=(24, 24), size=26, color=(1, 0.85, 0.45, 1), back=(0, 0, 0, 0.55), show_if=""):
    e = {"type": 0, "text": text, "anchor": anchor, "offset": list(offset), "size": [260, 22], "color": list(color), "back": list(back), "fontSize": size}
    if show_if: e["showIf"] = show_if
    return e


def hud_bar(stat, text="", anchor=6, offset=(40, 120), size=(300, 22), color=(0.35, 0.55, 1.0, 1)):
    return {"type": 1, "stat": stat, "text": text, "anchor": anchor, "offset": list(offset), "size": list(size), "color": list(color),
            "back": [0, 0, 0, 0.55], "fontSize": 17}


# ---- story: conversations and quests (see engine/include/ember/Story.h)
SACT = {"StartQuest": 0, "NextQuestStep": 1, "CompleteQuest": 2, "FailQuest": 3, "SetFlag": 4, "ClearFlag": 5, "GiveItem": 6, "TakeItem": 7,
       "AddScore": 8, "ShowMessage": 9, "StartConversation": 10, "Win": 11, "Lose": 12}
COND = {"Always": 0, "HasItem": 1, "FlagSet": 2, "FlagNotSet": 3, "QuestNotStarted": 4, "QuestActive": 5, "QuestDone": 6, "AtQuestStep": 7}
CAM = {"speaker": 0, "player": 1, "wide": 2, "keep": 3}


def act(kind, arg="", value=1):
    return {"type": SACT[kind], "arg": arg, "value": value}


def cond(kind, arg="", value=0):
    return {"type": COND[kind], "arg": arg, "value": value}


def line(text, next=-2, choices=None, actions=None, speaker="", camera="speaker"):
    l = {"speaker": speaker, "text": text, "next": next, "camera": CAM[camera]}
    if choices: l["choices"] = choices
    if actions: l["actions"] = actions
    return l


def choice(text, next=-1, actions=None, when=None):
    c = {"text": text, "next": next}
    if actions: c["actions"] = actions
    if when: c["if"] = when
    return c


def talk(tid, speaker, lines, when=None):
    d = {"id": tid, "speakerName": speaker, "lines": lines}
    if when: d["when"] = when
    return d


class Builder:
    def __init__(self, seed=1):
        self.ents = []
        self.nid = 1000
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

    def shape(self, name, kind, pos, rot=0, params=None, snap=None, **comps):
        sh = {"type": kind, "params": params or {}}
        e = self.ent(name, pos, rot, **comps)
        e["shape"] = sh
        if snap is not None: e["snap"] = {"offset": snap, "align": False}
        return e

    def save(self, tid, name, env, hud, gravity=(0, -20, 0), classes=None, story=None, extra=None):
        scene = {"engine": "Ember", "version": 3, "name": name, "gravity": list(gravity), "hud": hud, "environment": env,
                 "entities": self.ents}
        if classes: scene["classes"] = classes
        if story: scene.update(story)
        if extra: scene.update(extra)
        d = os.path.join(ROOT, tid)
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, "scene.json"), "w") as f:
            json.dump(scene, f, indent=1)
        print("  %-14s %4d objects" % (tid, len(self.ents)))


# ------------------------------------------------------------- characters ---
HAIR = [(0.12, 0.07, 0.04), (0.05, 0.04, 0.035), (0.55, 0.36, 0.18), (0.75, 0.6, 0.35), (0.35, 0.12, 0.06), (0.6, 0.6, 0.62)]


def hero(b, pos, yaw=0.0, class_screen=True, cls=0, style=1, hair=(0.1, 0.06, 0.035), **params):
    p = {"useClassScreen": class_screen, "class": cls}
    p.update(params)
    return b.ent("Hero", pos, yaw, meshRenderer={"mesh": "models/explorer.glb"}, animator={"clip": "Idle", "blendTime": 0.2},
                 behaviours=[beh("ThirdPersonCharacter", **p)],
                 hair={"style": style, "strands": 160, "length": 0.3 if style == 1 else 0.18, "color": list(hair)}, snap={"offset": 0.05, "align": False})


def camera(b, pos=(0, 3, 6), rot=(-12, 0, 0), far=1500, fov=62, **extra):
    return b.ent("Main Camera", pos, rot, camera={"primary": True, "fov": fov, "near": 0.1, "far": far, **extra})


def person(b, name, pos, yaw, kind="Pedestrian", tint=None, style=None, **params):
    r = b.rng
    tint = tint or [round(r.uniform(0.6, 1.1), 2), round(r.uniform(0.6, 1.05), 2), round(r.uniform(0.6, 1.1), 2), 1]
    style = r.choice([0, 1, 2, 3]) if style is None else style
    e = b.ent(name, pos, yaw, meshRenderer={"mesh": "models/explorer.glb", "color": tint}, animator={"clip": "Idle", "blendTime": 0.25},
              behaviours=[beh(kind, **params)], snap={"offset": 0.05, "align": False},
              hair={"style": style, "strands": 110, "length": 0.28 if style in (1, 2) else 0.14, "color": list(r.choice(HAIR))})
    return e


def enemy(b, name, pos, yaw=0, hp=60, tint=(0.55, 0.32, 0.28, 1), **params):
    p = {"sightRange": 18, "patrolRadius": 7, "damage": 12}
    p.update(params)
    return b.ent(name, pos, yaw, meshRenderer={"mesh": "models/explorer.glb", "color": list(tint)}, animator={"clip": "Idle", "blendTime": 0.2},
                 behaviours=[beh("Enemy", **p)], snap={"offset": 0.05, "align": False},
                 health={"hp": hp, "maxHp": hp, "destroyOnDeath": True, "scoreOnDeath": 0, "deathEffect": "Dust", "invulnerableTime": 0.25},
                 hair={"style": 3, "strands": 90, "length": 0.12, "color": [0.08, 0.05, 0.03]})


def relic(b, name, pos, snap=0.9, light=True):
    return b.ent(name, pos, 0, (0.4, 0.4, 0.4), tag="Collectible",
                 meshRenderer={"mesh": "Sphere", "color": [1, 0.82, 0.35, 1], "metallic": 1, "roughness": 0.2, "emissive": [2.6, 1.7, 0.45]},
                 pointLight={"color": [1, 0.78, 0.4], "intensity": 2.0, "range": 6} if light else None,
                 sphereCollider={"radius": 2.6, "offset": [0, 0, 0], "isTrigger": True},
                 behaviours=[beh("Collectible", setup=False, score=1, message="You found an ancient relic!", effect="Sparks")],
                 snap={"offset": snap, "align": False} if snap is not None else None)


# ================================================================ OPEN WORLD ===
def open_world():
    b = Builder(21)
    r = b.rng
    FLAT = 4.5
    b.ent("Island Terrain", terrain={
        "seed": 21, "chunkSize": 64, "resolution": 48, "viewChunks": 5, "heightScale": 170, "frequency": 0.0021, "octaves": 6,
        "flatCenter": [0, 0], "flatRadius": 110, "flatHeight": FLAT, "islandRadius": 900, "islandCenter": [0, -450], "seaLevel": 0,
        "snowHeight": 92, "grassDensity": 0.9, "treeDensity": 0.75, "rockDensity": 0.55, "fernDensity": 0.4, "bushDensity": 0.6,
        "grassColorBase": [0.09, 0.17, 0.04], "grassColorTip": [0.36, 0.5, 0.16], "grassHeight": 0.5})
    b.ent("Ocean", water={"ocean": True, "waveHeight": 0.55, "waveLength": 18, "shallowColor": [0.1, 0.42, 0.45], "deepColor": [0.02, 0.1, 0.18],
                          "clarity": 1.0, "waveStrength": 1.0})

    # ---- town: streets on a grid, crossroads at every intersection
    streets = [-75, -25, 25, 75]
    road_y = FLAT + 0.14
    cross = 12.0                                   # 2 lanes x 3.5 m + 2 x 2.5 m sidewalks
    for x in streets:
        for z in streets:
            b.shape("Crossroads", "Crossing", (x, road_y, z), 0, {"crosswalks": True})
    for i in range(3):
        a, c = streets[i], streets[i + 1]
        mid, ln = (a + c) / 2, (c - a) - cross
        for s in streets:
            b.shape("Road", "Road", (s, road_y, mid), 0, {"length": ln})
            b.shape("Road", "Road", (mid, road_y, s), 90, {"length": ln})
    for s in streets:   # roads leaving town
        for sign in (-1, 1):
            ln = 106 - 81
            b.shape("Road", "Road", (s, road_y, sign * (81 + ln / 2)), 0, {"length": ln, "sidewalks": 3})
            b.shape("Road", "Road", (sign * (81 + ln / 2), road_y, s), 90, {"length": ln, "sidewalks": 3})

    # ---- building designs (shared shapes keep the GPU happy; every building stays individually editable)
    downtown = [
        {"floors": 4, "width": 12, "depth": 12, "roof": 0, "wallMaterial": 2, "wallColor": [0.86, 0.84, 0.8, 1], "shopFront": True, "awningColor": [0.18, 0.42, 0.7, 1], "balconies": True},
        {"floors": 5, "width": 11, "depth": 12, "roof": 0, "wallMaterial": 1, "wallColor": [0.72, 0.38, 0.28, 1], "shopFront": True},
        {"floors": 3, "width": 12, "depth": 12, "roof": 3, "wallMaterial": 0, "wallColor": [0.93, 0.85, 0.62, 1], "shopFront": True, "awningColor": [0.2, 0.55, 0.3, 1]},
        {"floors": 6, "width": 13, "depth": 12, "roof": 0, "wallMaterial": 2, "wallColor": [0.62, 0.66, 0.7, 1], "windows": 1, "glassColor": [0.18, 0.25, 0.32, 1]},
        {"floors": 4, "width": 10, "depth": 12, "roof": 0, "wallMaterial": 0, "wallColor": [0.75, 0.82, 0.88, 1], "balconies": True, "trimColor": [0.95, 0.95, 0.95, 1]},
        {"floors": 3, "width": 11, "depth": 12, "roof": 1, "wallMaterial": 1, "wallColor": [0.82, 0.62, 0.48, 1], "shopFront": True, "awningColor": [0.8, 0.2, 0.15, 1]},
    ]
    homes = [
        {"floors": 1, "width": 9, "depth": 8, "roof": 1, "wallMaterial": 0, "wallColor": [0.96, 0.9, 0.72, 1], "windowSpacing": 2.4},
        {"floors": 2, "width": 9, "depth": 8, "roof": 2, "wallMaterial": 3, "wallColor": [0.78, 0.6, 0.44, 1], "roofColor": [0.3, 0.3, 0.32, 1]},
        {"floors": 2, "width": 8, "depth": 8, "roof": 1, "wallMaterial": 0, "wallColor": [0.72, 0.84, 0.78, 1]},
        {"floors": 1, "width": 10, "depth": 8, "roof": 2, "wallMaterial": 1, "wallColor": [0.75, 0.42, 0.32, 1]},
        {"floors": 2, "width": 9, "depth": 8, "roof": 1, "wallMaterial": 0, "wallColor": [0.95, 0.78, 0.7, 1], "roofColor": [0.45, 0.2, 0.15, 1]},
    ]

    def block(cx, cz, designs, gap, residential):
        half = 19.0 - 0.6
        depth = designs[0]["depth"]
        y = FLAT - 0.15
        sides = [("N", 0, -1), ("S", 180, 1), ("W", 90, -1), ("E", -90, 1)]
        for side, yaw, sgn in sides:
            if side in "NS":
                a0, a1 = cx - half, cx + half
            else:
                a0, a1 = cz - half + depth + 0.8, cz + half - depth - 0.8
            u = a0
            while True:
                d = dict(r.choice(designs))
                w = d["width"]
                if u + w > a1 + 0.01:
                    break
                c = u + w / 2
                if side == "N": pos = (c, y, cz - half + depth / 2)
                elif side == "S": pos = (c, y, cz + half - depth / 2)
                elif side == "W": pos = (cx - half + depth / 2, y, c)
                else: pos = (cx + half - depth / 2, y, c)
                b.shape("House" if residential else "Building", "Building", pos, yaw, d)
                u += w + r.uniform(*gap)
        if residential:   # garden fence around the back yard and a tree
            b.ent("Garden Tree", (cx + r.uniform(-4, 4), FLAT - 0.4, cz + r.uniform(-4, 4)), r.uniform(0, 360), 0.42, meshRenderer={"mesh": "Tree %d" % r.randint(1, 6)},
                  boxCollider={"halfExtents": [0.6, 4, 0.6], "offset": [0, 4, 0], "isTrigger": False})

    for bx in (-50, 0, 50):
        for bz in (-50, 0, 50):
            if bx == 0 and bz == 0:
                continue
            if bx == 0 or bz == 0:
                block(bx, bz, downtown, (0.0, 0.6), False)
            else:
                block(bx, bz, homes, (2.0, 4.5), True)

    # ---- the plaza (centre block)
    P = FLAT + 0.02
    b.ent("Plaza", (0, FLAT - 0.08, 0), 0, (38, 0.3, 38), meshRenderer={"mesh": "Cube", "texture": "textures/urban/sidewalk_albedo.png",
          "normalMap": "textures/urban/sidewalk_normal.png", "triplanar": True, "triplanarScale": 0.5, "color": [0.95, 0.92, 0.86, 1]},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    b.ent("Fountain", (0, P, 0), 0, (7, 0.7, 7), meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png",
          "normalMap": "textures/nature/stone_normal.png", "triplanar": True, "triplanarScale": 0.4, "color": [0.9, 0.88, 0.84, 1]},
          boxCollider={"halfExtents": [0.45, 0.5, 0.45], "offset": [0, 0, 0], "isTrigger": False})
    b.ent("Fountain Water", (0, P + 0.62, 0), 0, (6.2, 1, 6.2), water={"shallowColor": [0.3, 0.55, 0.6], "deepColor": [0.08, 0.25, 0.3], "clarity": 1.4, "waveStrength": 0.4})
    b.ent("Fountain Column", (0, P + 1.2, 0), 0, (0.8, 2.0, 0.8), meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png",
          "triplanar": True, "triplanarScale": 0.5, "color": [0.92, 0.9, 0.86, 1]})
    b.ent("Fountain Spray", (0, P + 2.3, 0), particles={"preset": "Waterfall", "spawnBox": [0.25, 0.1, 0.25], "rate": 60})
    for i in range(8):
        a = i / 8 * math.tau + 0.39
        rr = 13.5
        b.ent("Plaza Tree", (math.cos(a) * rr, FLAT - 0.3, math.sin(a) * rr), r.uniform(0, 360), 0.36, meshRenderer={"mesh": "Tree %d" % (i % 6 + 1)},
              boxCollider={"halfExtents": [0.5, 4, 0.5], "offset": [0, 4, 0], "isTrigger": False})
        b.shape("Bench", "Bench", (math.cos(a + 0.2) * 9.5, P, math.sin(a + 0.2) * 9.5), -math.degrees(a + 0.2) - 90, {"length": 2.0})
    for i, (x, z, col) in enumerate([(-12, 15, [0.85, 0.25, 0.18, 1]), (-6, 15.5, [0.2, 0.5, 0.75, 1]), (6, 15.5, [0.95, 0.7, 0.2, 1]), (12, 15, [0.3, 0.6, 0.3, 1])]):
        b.shape("Market Stall", "MarketStall", (x, P, z), 180, {"awning": col, "seed": i * 17})
    for x in (-6, 6):
        b.ent("Flag Pole", (x, P, -15), 0, meshRenderer={"mesh": "Flag Pole"}, boxCollider={"halfExtents": [0.1, 3.5, 0.1], "offset": [0, 3.5, 0], "isTrigger": False})
        b.ent("Flag", (x + 0.05, P + 6.85, -15), 0, cloth={"width": 2.0, "height": 1.3, "columns": 14, "rows": 10, "pin": 2, "stiffness": 0.9,
                                                       "wind": 1.3, "gravity": 1.0, "color": [0.8, 0.12, 0.1, 1] if x < 0 else [0.1, 0.25, 0.65, 1], "collidePlayer": False})
    # street lamps at the crossroads
    for x in streets:
        for z in streets:
            for k, (dx, dz) in enumerate([(-5.4, -5.4), (5.4, 5.4)]):
                b.shape("Street Lamp", "LampPost", (x + dx, road_y + 0.15, z + dz), 45 + k * 180, {"arms": 0},
                        pointLight={"color": [1.0, 0.82, 0.58], "intensity": 3.5, "range": 16, "nightOnly": True})

    # ---- people, the mayor (quest giver), a weather shrine
    b.ent("Mayor", (3.5, P, -9), 200, meshRenderer={"mesh": "models/explorer.glb", "color": [0.55, 0.5, 0.75, 1]}, animator={"clip": "Idle"},
          behaviours=[beh("NPC", name="Mayor Alva", lines="Welcome to Emberport, traveller!", conversation="mayor_done|mayor_progress|mayor_intro")],
          hair={"style": 0, "strands": 100, "length": 0.12, "color": [0.6, 0.6, 0.62]},
          rules=[rule("PlayerInteracts", [do("SetObjective", text="")])])
    for i in range(12):
        a = r.uniform(0, math.tau)
        rr = r.uniform(6, 17)
        person(b, "Townsperson %d" % (i + 1), (math.cos(a) * rr, P, math.sin(a) * rr), r.uniform(0, 360), radius=14)
    for i, (x, z) in enumerate([(-50, -25), (25, 52), (52, -25), (-25, 52)]):
        person(b, "Shopper %d" % (i + 1), (x, P + 0.15, z), r.uniform(0, 360), radius=18)
    b.ent("Weather Shrine", (-15, P, -15), 0, (0.8, 1.4, 0.8), meshRenderer={"mesh": "Cylinder", "color": [0.4, 0.55, 0.9, 1], "emissive": [0.2, 0.4, 1.2]},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": False},
          rules=[rule("PlayerInteracts", [do("SetWeather", value=3), do("ShowMessage", text="Storm clouds gather...")], once=False, arg="E   Call a storm"),
                 rule("KeyPressed", [do("SetWeather", value=0)], once=False, arg="K")])

    # ---- traffic: cars driving loops around the plaza block
    route = []
    lane = 1.8
    corners = [(-25 + lane, -25 + lane), (-25 + lane, 25 - lane), (25 - lane, 25 - lane), (25 - lane, -25 + lane)]
    for k in range(4):
        (x0, z0), (x1, z1) = corners[k], corners[(k + 1) % 4]
        for t in (0.0, 0.5):
            route.append((x0 + (x1 - x0) * t, z0 + (z1 - z0) * t))
    for i, (x, z) in enumerate(route):
        b.ent("Town Loop %d" % (i + 1), (x, road_y, z))
    paints = [[0.75, 0.08, 0.06, 1], [0.08, 0.25, 0.7, 1], [0.9, 0.9, 0.88, 1], [0.12, 0.12, 0.13, 1], [0.95, 0.65, 0.08, 1], [0.15, 0.45, 0.25, 1]]
    for i, idx in enumerate((0, 3, 6)):
        x, z = route[idx]
        nx, nz = route[(idx + 1) % len(route)]
        yaw = math.degrees(math.atan2(-(nx - x), -(nz - z)))
        b.shape("Traffic Car %d" % (i + 1), "Car", (x, road_y, z), yaw, {"body": i % 5, "paint": paints[(i + 2) % 6]},
                rigidBody={"type": 2}, behaviours=[beh("FollowRoute", setup=False, route="Town Loop", speed=7.5, turnSpeed=110, reach=4)])
    # drivable cars (walk up and press F)
    for i, (x, z, yaw, body) in enumerate([(-21.6, 8, 0, 0), (21.6, -6, 180, 2), (-48, 23.4, 90, 3), (60, 73.4, 90, 4)]):
        b.shape("Car %d" % (i + 1), "Car", (x, road_y + 0.1, z), yaw, {"body": body, "paint": paints[i % 6]},
                behaviours=[beh("Vehicle", maxSpeed=150 if body == 2 else 120)])
    # parked cars
    for i in range(10):
        s = r.choice(streets)
        along = r.choice([-12, -6, 6, 12]) + r.choice([-50, 0, 50])
        side = r.choice([-1, 1])
        if r.random() < 0.5:
            pos, yaw = (s + side * 2.6, road_y, along), (0 if side < 0 else 180)
        else:
            pos, yaw = (along, road_y, s + side * 2.6), (90 if side > 0 else -90)
        if abs(pos[0]) < 21 and abs(pos[2]) < 21: continue
        b.shape("Parked Car", "Car", pos, yaw, {"body": r.randint(0, 4), "paint": r.choice(paints)})

    # ---- countryside: horse, bandit camp, landmarks with relics
    b.ent("Horse", (-95, FLAT, 22), 90, meshRenderer={"mesh": "models/horse.glb"}, animator={"clip": "Idle", "blendTime": 0.25},
          behaviours=[beh("Mount")], snap={"offset": 0.0, "align": False})
    for k in range(4):
        b.shape("Corral Fence", "Fence", (-95 + [0, 0, -5, 5][k], FLAT, 22 + [-5, 5, 0, 0][k]), [0, 0, 90, 90][k], {"length": 10, "style": 1, "color": [0.55, 0.4, 0.26, 1]}, snap=0.0)
    camp = (-255, -110)
    b.ent("Bandit Campfire", (camp[0], 0, camp[1]), 0, meshRenderer={"mesh": "Campfire"}, snap={"offset": 0.0, "align": False},
          particles={"preset": "Fire", "spawnBox": [0.4, 0.1, 0.4]}, pointLight={"color": [1, 0.6, 0.3], "intensity": 4, "range": 12},
          behaviours=[beh("Flicker", setup=False)])
    for k in range(4):
        a = k / 4 * math.tau + 0.4
        b.shape("Bandit Tent", "Tent", (camp[0] + math.cos(a) * 9, 0, camp[1] + math.sin(a) * 9), -math.degrees(a) + 90,
                {"size": 2.6, "color": [0.55, 0.45, 0.32, 1]}, snap=0.0,
                flammable={"burning": False, "burnTime": 20, "spreadRadius": 4, "catchTime": 2, "damage": 10, "destroyWhenBurnt": True})
    for k in range(5):
        a = r.uniform(0, math.tau)
        b.shape("Explosive Barrel", "Barrel", (camp[0] + math.cos(a) * 5, 0, camp[1] + math.sin(a) * 5), 0, {"hazard": True}, snap=0.0,
                behaviours=[beh("Explosive", radius=5, damage=90)])
    for k in range(4):
        a = k / 4 * math.tau
        enemy(b, "Bandit %d" % (k + 1), (camp[0] + math.cos(a) * 6, 0, camp[1] + math.sin(a) * 6), r.uniform(0, 360), hp=70)
    # watchtower ruins (east hill)
    wt = (125, -325)
    b.shape("Watchtower", "Building", (wt[0], 0, wt[1]), 20, {"floors": 5, "width": 5, "depth": 5, "roof": 0, "wallMaterial": 4,
            "wallColor": [0.75, 0.72, 0.66, 1], "door": True, "windows": 2, "litWindows": 0.0}, snap=-0.3)
    b.shape("Watchtower Stairs", "Stairs", (wt[0] + 6, 0, wt[1] + 1), 0, {"height": 3, "length": 5, "material": 4, "color": [0.75, 0.72, 0.66, 1]}, snap=-0.1)
    relic(b, "Relic of the Watchtower", (wt[0], 0, wt[1]), snap=16.9)
    # snowy peak shrine
    sp = (450, -700)
    for k in range(6):
        a = k / 6 * math.tau
        b.ent("Shrine Pillar", (sp[0] + math.cos(a) * 5, 0, sp[1] + math.sin(a) * 5), 0, (0.9, 4.5, 0.9),
              meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png", "triplanar": True, "triplanarScale": 0.4, "color": [0.85, 0.85, 0.9, 1]},
              boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}, snap={"offset": 1.8, "align": False})
    relic(b, "Relic of the Peak", (sp[0], 0, sp[1]), snap=1.2)
    # northern temple
    nt = (0, -775)
    b.shape("Temple Steps", "Stairs", (nt[0], 0, nt[1] + 9), 0, {"width": 10, "height": 2.5, "length": 5, "steps": 8, "material": 4, "color": [0.8, 0.76, 0.68, 1]}, snap=-0.2)
    for k, (dx, dz, yaw, op) in enumerate([(0, -6.5, 0, 0), (-6.5, 0, 90, 0), (6.5, 0, 90, 0), (0, 6.5, 0, 1)]):
        b.shape("Temple Wall", "Wall", (nt[0] + dx, 0, nt[1] + dz), yaw, {"width": 13, "height": 6, "thickness": 0.8, "material": 4, "opening": 3 if op else 0,
                "openingWidth": 4, "openingHeight": 4, "color": [0.78, 0.74, 0.66, 1], "cap": True}, snap=2.2)
    b.ent("Temple Floor", (nt[0], 0, nt[1]), 0, (13, 0.4, 13), meshRenderer={"mesh": "Cube", "texture": "textures/nature/paving_albedo.png", "triplanar": True,
          "triplanarScale": 0.3, "color": [0.9, 0.88, 0.82, 1]}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
          snap={"offset": 2.3, "align": False})
    relic(b, "Relic of the Temple", (nt[0], 0, nt[1]), snap=3.4)
    # lake hut
    lk = (-345, -590)
    b.shape("Fisherman's Hut", "Building", (lk[0], 0, lk[1]), 35, {"floors": 1, "width": 6, "depth": 5, "roof": 1, "wallMaterial": 3,
            "wallColor": [0.62, 0.46, 0.32, 1], "litWindows": 0.6}, snap=-0.2)
    relic(b, "Relic of the Lake", (lk[0] + 6, 0, lk[1] + 4), snap=0.9)
    # beach houses + relic
    bh = (240, 360)
    for k in range(3):
        b.shape("Beach House", "Building", (bh[0] + k * 12 - 12, 0, bh[1]), 180, dict(r.choice(homes), floors=1), snap=-0.2)
    relic(b, "Relic of the Beach", (bh[0] + 2, 0, bh[1] + 30), snap=0.9)
    for k in range(3):
        b.ent("Fox", (r.uniform(-120, 120), 0, -420 + r.uniform(-60, 60)), r.uniform(0, 360), 0.011, meshRenderer={"mesh": "models/Fox.glb"},
              animator={"clip": "Survey"}, behaviours=[beh("Wanderer", setup=False, radius=25)], snap={"offset": 0.0, "align": False})

    # ---- the player
    hero(b, (0, P, 8), 180)
    camera(b, (0, P + 3, 13), (-12, 180, 0), far=2000)
    b.ent("Game Rules", rules=[
        rule("GameStart", [do("ShowMessage", text="Welcome to Emberport. Talk to the mayor in the square (E).", value=6)]),
        rule("AllCollected", [do("QuestStep", text="relics"), do("ShowMessage", text="All five relics found! Bring them to Mayor Alva.", value=5)]),
        rule("EveryNSeconds", [do("SetWeather", value=2), do("ShowMessage", text="Rain is coming...", value=3), do("SetWeather", value=0, delay=150)],
             value=480, once=False)])
    env = {"dayNight": True, "timeOfDay": 9.0, "dayLength": 900, "weather": 0, "cloudCover": 0.45, "volumetric": True,
           "skyTop": [0.32, 0.52, 0.85], "skyHorizon": [0.78, 0.86, 0.95], "ambient": [0.28, 0.3, 0.34], "ambientIntensity": 1.0,
           "sunDirection": [-0.4, -0.8, -0.3], "sunColor": [1.0, 0.95, 0.85], "sunIntensity": 1.0, "shadows": True, "shadowDistance": 90,
           "fogDensity": 0.0011, "fogHeightFalloff": 0.012, "fogColor": [0.7, 0.78, 0.88], "drawSky": True, "clouds": True, "tonemap": 1,
           "exposure": 1.0, "bloom": 0.06, "godRays": 0.7, "contrast": 1.04, "saturation": 1.08, "temperature": 0.05, "vignette": 0.2,
           "windStrength": 0.7, "windDirection": [0.8, 0.6]}
    hud = {"title": "EMBERPORT ISLAND", "objective": "Talk to the mayor in the town square", "compass": True, "minimap": True, "health": True,
           "score": True, "scoreLabel": "Relics", "timer": False, "crosshair": True, "classSelect": True}
    story = {
        "quests": [{"id": "relics", "title": "The Five Relics", "main": True, "rewardScore": 500, "rewardItem": "Key to the city",
                    "description": "Mayor Alva says five ancient relics are hidden around Emberport Island.",
                    "steps": ["Find the five relics (watchtower, snowy peak, temple, lake, beach)", "Bring them back to Mayor Alva"]}],
        "dialogues": [
            talk("mayor_intro", "Mayor Alva", [
                line("Welcome to Emberport, traveller! You arrived just in time.", choices=[
                    choice("In time for what?", 1), choice("Who are you?", 2), choice("Just passing through.", 5)]),
                line("Five ancient relics are hidden around the island: the watchtower on the eastern hill, the snowy peak, "
                     "the northern temple, the lake and the southern beach.", next=3, camera="wide"),
                line("Alva, mayor of this little port. Thirty years, two storms and one volcano.", next=0),
                line("Bring all five back to me and this island will remember your name.", choices=[
                    choice("I'll find them.", 4, [act("StartQuest", "relics"), act("GiveItem", "Island map")]),
                    choice("What's in it for me?", 6)]),
                line("Take this map. And mind the bandits in the western hills.", next=-1),
                line("Then enjoy the view. Come back if you get bored.", next=-1),
                line("Five hundred gold coins and the best room at the inn.", choices=[
                    choice("Deal.", 4, [act("StartQuest", "relics"), act("GiveItem", "Island map"), act("SetFlag", "greedy")]),
                    choice("I'll think about it.", 5)]),
            ], when=cond("QuestNotStarted", "relics")),
            talk("mayor_progress", "Mayor Alva", [
                line("Any luck? The temple is to the north and the peak is above the clouds. Take a car if your feet hurt.", next=-1),
            ], when=cond("AtQuestStep", "relics", 1)),
            talk("mayor_done", "Mayor Alva", [
                line("You found them all! Emberport owes you everything.", choices=[
                    choice("It was nothing.", 1, [act("CompleteQuest", "relics")]),
                    choice("Where's my gold?", 2, [act("CompleteQuest", "relics")], when=cond("FlagSet", "greedy"))]),
                line("Here: the key to the city. The inn will never charge you again.", next=-1, actions=[act("Win", "You brought the five relics home!")]),
                line("Ha! A deal is a deal. Five hundred coins, and the key to the city.", next=-1, actions=[act("Win", "You brought the five relics home!")]),
            ], when=cond("AtQuestStep", "relics", 2)),
        ]}
    b.save("open_world", "Emberport Island", env, hud, story=story)


# ================================================================ ADVENTURE ===
def adventure():
    src = os.path.join(os.path.dirname(__file__), "..", "assets", "scenes", "lost_sanctuary.scene.json")
    scene = json.load(open(src))
    b = Builder(5)
    b.ents = []
    for e in scene["entities"]:
        cls = e.pop("script", {}).get("class", "")
        if cls in ("ThirdPersonController", "PlayerController3D"):
            e["behaviours"] = [beh("ThirdPersonCharacter", setup=False, useClassScreen=False, **{"class": 0})]
            e["hair"] = {"style": 2, "strands": 150, "length": 0.32, "color": [0.12, 0.07, 0.04]}
            e["health"] = {"hp": 100, "maxHp": 100}
        elif cls == "OrbitCamera":
            pass
        elif cls == "Relic":
            e["behaviours"] = [beh("Collectible", setup=False, score=1, message="An ancient relic!", effect="Sparks")]
            e["tag"] = "Collectible"
        elif cls == "ObjectiveTrigger":
            e["rules"] = [rule("PlayerTouches", [do("SetObjective", text="Collect the 5 relics, then open the temple door")])]
        elif cls:
            e["behaviours"] = [beh(cls, setup=False)]
        b.ents.append(e)
    b.nid = 9000
    b.ent("Temple Door Seal", (0, 5.7, -20.4), 0, (4.2, 4.6, 0.6),
          meshRenderer={"mesh": "Cube", "color": [0.4, 0.35, 0.3, 1], "texture": "textures/nature/stone_albedo.png", "triplanar": True, "triplanarScale": 0.35},
          behaviours=[beh("Goal", setup=False, needsCollectibles=5, message="The Lost Sanctuary awakens!")],
          boxCollider={"halfExtents": [0.5, 0.5, 1.2], "offset": [0, 0, 0], "isTrigger": True})
    for k, (x, z) in enumerate([(12, 4), (-12, -6)]):
        enemy(b, "Jungle Guardian %d" % (k + 1), (x, 0.1, z), 0, hp=50, tint=(0.45, 0.6, 0.4, 1), sightRange=12, patrolRadius=4)
    b.ent("Checkpoint", (-1.6, 0.2, 2.5), 0, behaviours=[beh("Checkpoint", setup=False)],
          sphereCollider={"radius": 1.5, "offset": [0, 0, 0], "isTrigger": True})
    env = scene["environment"]
    env.update({"volumetric": True})
    hud = {"title": "THE LOST SANCTUARY", "objective": "Discover the inner courtyard", "compass": True, "minimap": True, "health": True,
           "score": True, "scoreLabel": "Relics", "timer": False, "crosshair": True, "classSelect": False}
    b.save("adventure", "The Lost Sanctuary", env, hud, tuple(scene.get("gravity", [0, -20, 0])))


# ======================================================================= FPS ===
def fps():
    b = Builder(3)
    r = b.rng
    b.ent("Terrain", terrain={"seed": 4, "chunkSize": 64, "resolution": 40, "viewChunks": 4, "heightScale": 60, "frequency": 0.004, "octaves": 5,
                              "flatCenter": [0, 0], "flatRadius": 60, "flatHeight": 0.0, "grassDensity": 0.7, "treeDensity": 0.45, "rockDensity": 0.6,
                              "fernDensity": 0.3, "bushDensity": 0.4, "grassColorBase": [0.12, 0.14, 0.05], "grassColorTip": [0.42, 0.45, 0.2]})
    C = [0.62, 0.64, 0.66, 1]
    # compound walls with a gate
    for k, (x, z, yaw, w, op) in enumerate([(0, -30, 0, 60, 0), (-30, 0, 90, 60, 0), (30, 0, 90, 60, 0), (-17, 30, 0, 26, 0), (17, 30, 0, 26, 0)]):
        b.shape("Compound Wall", "Wall", (x, 0, z), yaw, {"width": w, "height": 4, "thickness": 0.6, "material": 2, "color": C, "cap": True}, snap=-0.2)
    b.shape("Gate Lintel", "Wall", (0, 3.0, 30), 0, {"width": 8.2, "height": 1.0, "thickness": 0.6, "material": 2, "color": [0.4, 0.42, 0.44, 1]}, snap=3.0)
    # buildings: lab (needs the keycard), barracks, garage
    b.shape("Barracks", "Building", (-17, 0, -18), 0, {"floors": 2, "width": 14, "depth": 8, "roof": 0, "wallMaterial": 2, "wallColor": [0.55, 0.6, 0.5, 1], "windows": 1}, snap=-0.15)
    b.shape("Garage", "Building", (18, 0, -20), 0, {"floors": 1, "width": 12, "depth": 10, "roof": 3, "wallMaterial": 5, "wallColor": [0.35, 0.38, 0.42, 1], "door": False, "windows": 2}, snap=-0.15)
    # the lab: four walls, one with a door that needs the red keycard
    lab = (16, 12)
    for k, (dx, dz, yaw, op) in enumerate([(0, -6, 0, 1), (0, 6, 0, 0), (-6, 0, 90, 2), (6, 0, 90, 2)]):
        b.shape("Lab Wall", "Wall", (lab[0] + dx, 0, lab[1] + dz), yaw, {"width": 12.4, "height": 4, "thickness": 0.4, "material": 0,
                "opening": op, "openingWidth": 2.0 if op == 1 else 1.6, "openingHeight": 2.6 if op == 1 else 1.2, "color": [0.9, 0.9, 0.92, 1]}, snap=-0.1)
    b.ent("Lab Roof", (lab[0], 4.1, lab[1]), 0, (12.6, 0.3, 12.6), meshRenderer={"mesh": "Cube", "color": [0.5, 0.52, 0.55, 1]},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}, snap={"offset": 4.1, "align": False})
    b.ent("Lab Door", (lab[0], 1.3, lab[1] - 6), 0, (2.0, 2.6, 0.2), meshRenderer={"mesh": "Cube", "color": [0.75, 0.15, 0.12, 1], "metallic": 0.6, "roughness": 0.35},
          behaviours=[beh("Door", needsItem="Red keycard", mode=0, opensWhen=1, time=1.2)], snap={"offset": 1.3, "align": False})
    b.ent("Data Core", (lab[0], 1.2, lab[1] + 2), 0, (0.8, 0.8, 0.8), meshRenderer={"mesh": "Sphere", "color": [0.3, 0.8, 1.0, 1], "emissive": [0.8, 2.5, 4.0]},
          pointLight={"color": [0.4, 0.8, 1.0], "intensity": 3, "range": 8},
          behaviours=[beh("Goal", needsCollectibles=0, message="Data secured. Mission complete!")], snap={"offset": 1.2, "align": False})
    b.ent("Red Keycard", (-17, 0, -13), 0, (0.35, 0.05, 0.5), meshRenderer={"mesh": "Cube", "color": [0.9, 0.15, 0.1, 1], "emissive": [1.5, 0.1, 0.05]},
          behaviours=[beh("KeyItem", item="Red keycard", message="Red keycard: opens the lab")], sphereCollider={"radius": 2.5, "offset": [0, 0, 0], "isTrigger": True},
          snap={"offset": 1.0, "align": False})
    # cover, crates and explosive barrels
    for k in range(14):
        x, z = r.uniform(-25, 25), r.uniform(-24, 24)
        if abs(x - lab[0]) < 9 and abs(z - lab[1]) < 9: continue
        if abs(x + 17) < 9 and abs(z + 18) < 6: continue
        if r.random() < 0.65:
            b.shape("Crate", "Crate", (x, 0, z), r.uniform(0, 90), {"size": r.choice([1.0, 1.2, 1.5])}, snap=0.0,
                    destructible={"pieces": 2, "force": 5, "debrisLifetime": 15, "dust": True, "breakOnImpact": False, "impactSpeed": 9, "sound": "sounds/crumble.wav"},
                    health={"hp": 40, "maxHp": 40})
        else:
            b.shape("Explosive Barrel", "Barrel", (x, 0, z), 0, {"hazard": True}, snap=0.0, behaviours=[beh("Explosive", radius=5, damage=90)])
    # defenders
    for k, (x, z) in enumerate([(-8, -10), (8, -4), (-20, 8), (2, 18), (22, 22), (-24, -25)]):
        g = enemy(b, "Guard %d" % (k + 1), (x, 0, z), r.uniform(0, 360), hp=60, tint=(0.35, 0.38, 0.3, 1), sightRange=22, damage=10,
                  chaseSpeed=4.5, attackRange=1.8)
        if k % 2 == 1:   # gunners keep their distance and shoot
            g["name"] = "Gunner %d" % (k // 2 + 1)
            g["abilities"] = abilities(ability("Rifle", "Shot", "", 6, 18, 0.9, effect="Sparks", sound="sounds/jump.wav", anim="Attack",
                                               turnBased=False), player_keys=False)
    for k, (x, z) in enumerate([(-27, -27), (27, -27), (27, 27)]):
        b.ent("Turret %d" % (k + 1), (x, 0, z), 0, (1.0, 1.6, 1.0), meshRenderer={"mesh": "Cylinder", "color": [0.3, 0.32, 0.35, 1], "metallic": 0.8, "roughness": 0.35},
              behaviours=[beh("Turret", setup=False, range=26)], tag="Enemy", boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
              abilities=abilities(ability("Turret shot", "Projectile", "", 8, 26, 1.4, type="Fire", speed=18, size=0.25, color=(1, 0.35, 0.15),
                                          sound="sounds/jump.wav", turnBased=False), player_keys=False),
              health={"hp": 80, "maxHp": 80, "destroyOnDeath": True, "deathEffect": "Smoke", "scoreOnDeath": 25},
              snap={"offset": 0.8, "align": False})
    for x, z in [(-28, 28), (28, 28), (-28, -28), (28, -28), (0, 0)]:
        b.shape("Flood Light", "LampPost", (x * 0.92, 0, z * 0.92), 45, {"height": 7, "arms": 1}, snap=0.0,
                pointLight={"color": [0.9, 0.95, 1.0], "intensity": 4, "range": 22, "nightOnly": True})
    b.ent("Health Pack", (-2, 0, 26), 0, (0.5, 0.5, 0.5), meshRenderer={"mesh": "Cube", "color": [0.9, 0.9, 0.9, 1], "emissive": [0.6, 0.1, 0.1]},
          behaviours=[beh("HealthPickup", amount=50)], snap={"offset": 0.6, "align": False})
    # player
    rifle = ABILITIES["Rifle"]()
    rifle.update(damage=28, cooldown=0.143)
    b.ent("Player", (0, 0, 40), 0, tag="Player", behaviours=[beh("FirstPersonCharacter")], abilities=abilities(rifle, "Grenade"),
          health={"hp": 100, "maxHp": 100}, snap={"offset": 0.05, "align": False})
    camera(b, (0, 1.7, 40), (0, 0, 0), far=1200, fov=70)
    b.ent("Mission", rules=[rule("GameStart", [do("ShowMessage", text="Find the red keycard and secure the data core in the lab.", value=6)])])
    env = {"dayNight": True, "timeOfDay": 17.4, "dayLength": 2400, "weather": 1, "cloudCover": 0.55, "volumetric": True, "shadows": True,
           "shadowDistance": 80, "fogDensity": 0.0025, "fogHeightFalloff": 0.03, "drawSky": True, "clouds": True, "tonemap": 1, "bloom": 0.07,
           "godRays": 0.8, "contrast": 1.06, "saturation": 0.95, "vignette": 0.3, "windStrength": 0.6}
    hud = {"title": "OPERATION NIGHTFALL", "objective": "Get the red keycard, then secure the data core", "compass": True, "minimap": True,
           "health": True, "score": False, "timer": False, "crosshair": True, "classSelect": False}
    b.save("fps", "Operation Nightfall", env, hud, extra={"combat": combat_settings(lock=False, numbers=False)})


# ============================================================ PLATFORMER 2D ===
def platformer():
    b = Builder(8)
    r = b.rng

    def block(name, x, y, w, h=1.0, tex="textures/tile.png", solid=True, **extra):
        e = b.ent(name, (x, y, 0), 0, (w, h, 1), spriteRenderer={"texture": tex, "order": 0, "uvRect": [0, 0, w, h], "pixelArt": True}, **extra)
        if solid:
            e["rigidBody"] = {"type": 0}
            e["boxCollider"] = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
        return e

    for i in range(8):
        b.ent("Cloud", (i * 14 - 20 + r.uniform(-3, 3), r.uniform(7, 11), -5), 0, (r.uniform(5, 8), 2.2, 1),
              spriteRenderer={"texture": "textures/cloud.png", "order": -10, "color": [1, 1, 1, 0.9]})
    block("Ground", -6, -0.5, 24)
    block("Ground", 26, -0.5, 18)
    block("Ground", 58, -0.5, 26)
    for i, (x, y, w) in enumerate([(9, 2.5, 4), (15, 4.5, 3), (36, 3, 4), (42, 5.5, 3), (48, 3.5, 3), (66, 3.5, 5), (72, 6, 3)]):
        block("Platform", x, y, w, 0.6, "textures/brick.png")
    for i, (x, y, dx, dy, per) in enumerate([(5, 2, 0, 3, 3.5), (20.5, 2, 6, 0, 4.0), (54, 2.5, 0, 3.5, 3.0)]):
        e = block("Moving Platform", x, y, 3, 0.6, "textures/brick.png", solid=False)
        e["rigidBody"] = {"type": 2}
        e["boxCollider"] = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
        e["behaviours"] = [beh("MovingPlatform", setup=False, offset=[dx, dy, 0], period=per)]
    coins = [(-10, 1.2), (-6, 1.2), (-2, 1.2), (9, 3.6), (15, 5.6), (21, 4), (26, 1.2), (30, 1.2), (36, 4.1), (42, 6.6), (48, 4.6),
             (58, 1.2), (62, 1.2), (66, 4.6), (72, 7.1)]
    for i, (x, y) in enumerate(coins):
        b.ent("Coin %d" % (i + 1), (x, y, 0), 0, (0.9, 0.9, 1), tag="Collectible", spriteRenderer={"texture": "textures/coin.png", "order": 3},
              boxCollider={"halfExtents": [0.45, 0.45, 0.5], "offset": [0, 0, 0], "isTrigger": True},
              behaviours=[beh("Collectible", setup=False, score=1, spin=0, bob=0.12, effect="Sparks")])
    for i, (x, y) in enumerate([(31, 0.4), (60, 0.4)]):
        b.ent("Jump Pad", (x, y, 0), 0, (1.6, 0.4, 1), spriteRenderer={"texture": "", "color": [1.0, 0.45, 0.2, 1], "order": 1},
              behaviours=[beh("JumpPad", height=7.0)])
    for i, (x, y, dx) in enumerate([(-1, 0.6, 5), (28, 0.6, 5), (63, 0.6, 7)]):
        b.ent("Spike Ball", (x, y, 0), 0, (0.9, 0.9, 1), spriteRenderer={"texture": "", "color": [0.25, 0.25, 0.3, 1], "order": 2},
              boxCollider={"halfExtents": [0.45, 0.45, 0.5], "offset": [0, 0, 0], "isTrigger": True},
              rigidBody={"type": 2}, behaviours=[beh("MovingPlatform", setup=False, offset=[dx, 0, 0], period=4.0),
                                                 beh("DamageZone", setup=False, damage=34, bounce=True)])
    b.ent("Pit", (12, -6, 0), 0, (60, 2, 1), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": True},
          behaviours=[beh("DamageZone", setup=False, instantKill=True)])
    b.ent("Checkpoint", (34, 3.9, 0), 0, (0.6, 1.6, 1), spriteRenderer={"texture": "", "color": [0.3, 0.8, 1.0, 1], "order": 1},
          behaviours=[beh("Checkpoint", setup=False)], boxCollider={"halfExtents": [0.6, 0.6, 0.5], "offset": [0, 0, 0], "isTrigger": True})
    b.ent("Goal Flag", (76, 1.5, 0), 0, (0.8, 3, 1), spriteRenderer={"texture": "", "color": [1.0, 0.85, 0.2, 1], "order": 1},
          behaviours=[beh("Goal", setup=False, needsCollectibles=0, message="Level complete!")],
          boxCollider={"halfExtents": [0.6, 0.6, 0.5], "offset": [0, 0, 0], "isTrigger": True})
    b.ent("Player", (-12, 1.5, 0), 0, (1.4, 1.4, 1), tag="Player", spriteRenderer={"texture": "textures/player.png", "order": 5},
          rigidBody={"type": 1, "lockZ": True, "friction": 0.0}, boxCollider={"halfExtents": [0.35, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
          behaviours=[beh("PlatformerCharacter", setup=False, jumps=2)], health={"hp": 100, "maxHp": 100})
    b.ent("Main Camera", (-12, 3, 10), 0, camera={"primary": True, "orthographic": True, "orthoSize": 12})
    env = {"drawSky": True, "skyTop": [0.35, 0.6, 0.95], "skyHorizon": [0.6, 0.82, 0.98], "shadows": False, "tonemap": 0, "bloom": 0.0, "clouds": False}
    hud = {"title": "SKY HOPPER", "objective": "Reach the golden flag", "compass": False, "minimap": False, "health": True, "score": True,
           "scoreLabel": "Coins", "timer": True, "crosshair": False, "classSelect": False}
    b.save("platformer_2d", "Sky Hopper", env, hud, (0, -38, 0))


# =================================================================== TOP DOWN ===
def topdown():
    b = Builder(9)
    r = b.rng
    b.ent("Arena Floor", (0, -0.25, 0), 0, (70, 0.5, 70), meshRenderer={"mesh": "Cube", "texture": "textures/urban/concrete_albedo.png",
          "normalMap": "textures/urban/concrete_normal.png", "triplanar": True, "triplanarScale": 0.25, "color": [0.75, 0.72, 0.66, 1]},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    for k, (x, z, yaw) in enumerate([(0, -35, 0), (0, 35, 0), (-35, 0, 90), (35, 0, 90)]):
        b.shape("Arena Wall", "Wall", (x, 0, z), yaw, {"width": 70.6, "height": 3, "thickness": 1.0, "material": 1, "color": [0.6, 0.35, 0.28, 1], "cap": True})
    for k in range(16):
        x, z = r.uniform(-28, 28), r.uniform(-28, 28)
        if abs(x) < 6 and abs(z) < 6: continue
        kind = r.random()
        if kind < 0.5:
            b.shape("Crate", "Crate", (x, 0, z), r.uniform(0, 90), {"size": 1.6})
        elif kind < 0.75:
            b.shape("Barrel", "Barrel", (x, 0, z), 0, {"hazard": True}, behaviours=[beh("Explosive", radius=5, damage=120)])
        else:
            b.shape("Low Wall", "Wall", (x, 0, z), r.choice([0, 90]), {"width": 5, "height": 1.2, "thickness": 0.5, "material": 2, "color": [0.7, 0.7, 0.7, 1]})
    # waves: inactive template enemy + spawners in the corners
    t = enemy(b, "Zombie Template", (0, 0, -60), 0, hp=40, tint=(0.4, 0.55, 0.35, 1), sightRange=80, patrolRadius=0, chaseSpeed=3.4, damage=10)
    t["active"] = False
    t["health"]["scoreOnDeath"] = 1
    for k, (x, z) in enumerate([(-30, -30), (30, -30), (-30, 30), (30, 30)]):
        b.ent("Spawner %d" % (k + 1), (x, 0.5, z), 0, behaviours=[beh("Spawner", setup=False, template="Zombie Template", interval=4.0 + k, maxAlive=4, radius=2.5, effect="Smoke")])
    for k, (x, z) in enumerate([(-15, 0), (15, 0), (0, 15)]):
        b.ent("Medkit", (x, 0.5, z), 0, (0.6, 0.6, 0.6), meshRenderer={"mesh": "Cube", "color": [1, 1, 1, 1], "emissive": [0.8, 0.1, 0.1]},
              behaviours=[beh("HealthPickup", amount=40)])
    b.ent("Player", (0, 0.1, 0), 0, meshRenderer={"mesh": "models/explorer.glb"}, animator={"clip": "Idle", "blendTime": 0.15},
          behaviours=[beh("TopDownCharacter", cameraHeight=22, cameraAngle=62)],
          abilities=abilities(ability("Rifle", "Shot", "Mouse Left", 20, 40, 0.125, hold=True, effect="Sparks", sound="sounds/jump.wav",
                                      turnBased=False), "Grenade"),
          health={"hp": 100, "maxHp": 100}, hair={"style": 3, "strands": 120, "length": 0.14, "color": [0.9, 0.3, 0.1]})
    camera(b, (0, 22, 12), (-62, 0, 0), far=400, fov=55)
    b.ent("Survival", rules=[rule("GameStart", [do("ShowMessage", text="Survive! Defeat 30 zombies.", value=4)]),
                             rule("ScoreReaches", [do("Win", text="You survived the horde!")], value=30)])
    env = {"dayNight": True, "timeOfDay": 16.2, "dayLength": 100000, "shadows": True, "shadowDistance": 60, "drawSky": True, "clouds": True,
           "fogDensity": 0.004, "bloom": 0.08, "vignette": 0.35, "contrast": 1.08}
    for k, (x, z) in enumerate([(-20, -20), (20, -20), (-20, 20), (20, 20)]):
        b.shape("Arena Light", "LampPost", (x, 0, z), 45, {"height": 6, "arms": 2}, pointLight={"color": [1, 0.85, 0.6], "intensity": 5, "range": 24})
    hud = {"title": "LAST STAND", "objective": "Defeat 30 zombies", "compass": False, "minimap": False, "health": True, "score": True,
           "scoreLabel": "Kills", "timer": True, "crosshair": True, "classSelect": False}
    b.save("topdown", "Last Stand", env, hud, extra={"combat": combat_settings(lock=False)})


# ==================================================================== RACING ===
def racing():
    b = Builder(12)
    r = b.rng
    b.ent("Terrain", terrain={"seed": 33, "chunkSize": 64, "resolution": 40, "viewChunks": 5, "heightScale": 90, "frequency": 0.0025, "octaves": 5,
                              "flatCenter": [0, 0], "flatRadius": 170, "flatHeight": 2.0, "grassDensity": 0.6, "treeDensity": 0.5, "rockDensity": 0.4,
                              "fernDensity": 0.2, "bushDensity": 0.4, "islandRadius": 650, "islandCenter": [0, 150], "seaLevel": 0, "snowHeight": 0})
    b.ent("Ocean", water={"ocean": True, "waveHeight": 0.5, "waveLength": 16, "shallowColor": [0.1, 0.45, 0.5], "deepColor": [0.02, 0.12, 0.2]})
    Y = 2.0 + 0.14
    W, H = 220.0, 120.0     # rectangle circuit (outer road centre lines)
    S = 3 * 3.5 + 2 * 2.0   # crossing size for 3 lanes, 2 m sidewalks
    road = {"lanes": 3, "sidewalkWidth": 2.0, "markings": 1, "sidewalks": 0}
    cx = [-W / 2, W / 2]
    cz = [-H / 2, H / 2]
    for x in cx:
        for z in cz:
            b.shape("Corner", "Crossing", (x, Y, z), 0, {"lanes": 3, "sidewalkWidth": 2.0, "crosswalks": False})
    b.shape("Straight", "Road", (0, Y, -H / 2), 90, dict(road, length=W - S))
    b.shape("Straight", "Road", (0, Y, H / 2), 90, dict(road, length=W - S, crosswalk=True))
    b.shape("Straight", "Road", (-W / 2, Y, 0), 0, dict(road, length=H - S))
    b.shape("Straight", "Road", (W / 2, Y, 0), 0, dict(road, length=H - S))
    # ramps for jumps and grandstands
    b.shape("Jump Ramp", "Ramp", (-W / 2, Y, 20), 0, {"width": 6, "length": 9, "height": 1.4, "material": 2, "color": [0.8, 0.8, 0.8, 1]})
    for k in range(4):
        b.shape("Grandstand", "Stairs", (-40 + k * 26, Y, H / 2 + 14), 180, {"width": 20, "height": 4, "length": 6, "steps": 6, "material": 2, "railings": True})
    for k in range(10):
        b.shape("Barrier Fence", "Fence", (-W / 2 + 18 + k * 20, Y, H / 2 - 9), 0, {"length": 18, "height": 1.0, "style": 2, "color": [0.85, 0.1, 0.1, 1]})
    # waypoints along the racing line (counter-clockwise)
    pts = []
    for (x0, z0), (x1, z1) in [((-W / 2, H / 2), (W / 2, H / 2)), ((W / 2, H / 2), (W / 2, -H / 2)), ((W / 2, -H / 2), (-W / 2, -H / 2)),
                               ((-W / 2, -H / 2), (-W / 2, H / 2))]:
        for t in (0.0, 0.33, 0.66):
            pts.append((x0 + (x1 - x0) * t, z0 + (z1 - z0) * t))
    for i, (x, z) in enumerate(pts):
        b.ent("Track %d" % (i + 1), (x, Y, z))
    paints = [[0.1, 0.3, 0.8, 1], [0.95, 0.75, 0.1, 1], [0.15, 0.6, 0.3, 1]]
    for k in range(3):
        b.shape("Rival %d" % (k + 1), "Car", (-60 - k * 9, Y, H / 2 + (k % 2) * 3.4 - 1.7), -90, {"body": 2, "paint": paints[k]},
                rigidBody={"type": 2}, behaviours=[beh("FollowRoute", setup=False, route="Track", speed=21 + k * 2.2, turnSpeed=75, reach=9, honk=False)])
    b.shape("Player Car", "Car", (-50, Y + 0.1, H / 2 + 3.4), -90, {"body": 2, "paint": [0.8, 0.07, 0.05, 1]},
            behaviours=[beh("Vehicle", playerStarts=True, maxSpeed=190, acceleration=14, grip=7)])
    # lap logic: halfway gate gives "Halfway", the finish line counts a lap only with it, then takes it back
    b.ent("Halfway Gate", (0, Y + 2, -H / 2), 0, (14, 5, 2), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": True},
          rules=[rule("PlayerTouches", [do("GiveItem", text="Halfway")], once=False)])
    b.ent("Finish Line", (-20, Y + 2, H / 2), 0, (2, 5, 14), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": True},
          rules=[rule("PlayerTouches", [do("AddScore", value=1), do("TakeItem", text="Halfway"), do("ShowMessage", text="Lap complete!", value=2)],
                      once=False, requires="Halfway")])
    b.ent("Finish Banner", (-20, Y + 6, H / 2), 0, (0.4, 1.2, 15), meshRenderer={"mesh": "Cube", "color": [0.95, 0.95, 0.95, 1], "emissive": [0.3, 0.3, 0.3]})
    b.ent("Race", rules=[rule("GameStart", [do("ShowMessage", text="3 laps. W/S throttle, A/D steer, Space drift. Go!", value=4)]),
                         rule("ScoreReaches", [do("Win", text="Checkered flag! You finished the race.")], value=3)])
    camera(b, (-42, Y + 3, H / 2 + 3.4), (-10, -90, 0), far=2500)
    env = {"dayNight": True, "timeOfDay": 17.2, "dayLength": 100000, "shadows": True, "shadowDistance": 120, "drawSky": True, "clouds": True,
           "fogDensity": 0.0012, "fogHeightFalloff": 0.01, "bloom": 0.08, "godRays": 1.0, "contrast": 1.05, "saturation": 1.1, "temperature": 0.2,
           "vignette": 0.2, "volumetric": True}
    hud = {"title": "COASTAL CIRCUIT", "objective": "Finish 3 laps", "compass": False, "minimap": True, "health": False, "score": True,
           "scoreLabel": "Laps", "timer": True, "crosshair": False, "classSelect": False}
    b.save("racing", "Coastal Circuit", env, hud)


# =================================================================== SANDBOX ===
def sandbox():
    b = Builder(14)
    r = b.rng
    b.ent("Ground", (0, -0.5, 0), 0, (240, 1, 240), meshRenderer={"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png",
          "normalMap": "textures/nature/ground_grass_normal.png", "triplanar": True, "triplanarScale": 0.3, "color": [0.9, 0.95, 0.85, 1]},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    # crate pyramid
    for row in range(5):
        for i in range(5 - row):
            b.shape("Crate", "Crate", (-10 + i * 1.05 + row * 0.52, row * 1.02 + 0.5, -12), 0, {"size": 1.0},
                    rigidBody={"type": 1, "mass": 1.0, "friction": 0.6, "freezeRotation": False},
                    boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": False})
    # tower of breakable blocks
    for k in range(6):
        b.ent("Tower Block", (8, 0.75 + k * 1.5, -14), (0, k * 15, 0), (3, 1.5, 3), meshRenderer={"mesh": "Cube", "texture": "textures/urban/brick_albedo.png",
              "normalMap": "textures/urban/brick_normal.png", "triplanar": True, "triplanarScale": 0.5, "color": [0.8, 0.45, 0.35, 1]},
              rigidBody={"type": 1, "mass": 4, "friction": 0.7, "freezeRotation": False}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
              destructible={"pieces": 2, "force": 6, "debrisLifetime": 20, "dust": True, "breakOnImpact": True, "impactSpeed": 8, "sound": "sounds/crumble.wav"})
    # wall to smash
    b.ent("Brick Wall", (-2, 2, -24), 0, (14, 4, 0.8), meshRenderer={"mesh": "Cube", "texture": "textures/urban/brick_albedo.png", "triplanar": True,
          "triplanarScale": 0.5, "color": [0.75, 0.42, 0.32, 1]}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
          destructible={"pieces": 4, "force": 7, "debrisLifetime": 25, "dust": True, "breakOnImpact": True, "impactSpeed": 7, "sound": "sounds/crumble.wav"})
    for k in range(6):
        b.shape("Explosive Barrel", "Barrel", (-16 + k * 2.2, 0, 6), 0, {"hazard": True}, behaviours=[beh("Explosive", radius=6, damage=100)])
    for k in range(10):
        b.ent("Ball", (r.uniform(-8, 8), 2 + k, r.uniform(8, 14)), 0, r.uniform(0.6, 1.4),
              meshRenderer={"mesh": "Sphere", "color": [r.random(), r.random(), r.random(), 1], "roughness": 0.3},
              rigidBody={"type": 1, "mass": 1, "restitution": 0.7, "friction": 0.3, "freezeRotation": False},
              sphereCollider={"radius": 0.5, "offset": [0, 0, 0], "isTrigger": False})
    b.shape("Big Ramp", "Ramp", (20, 0, 5), 0, {"width": 6, "length": 14, "height": 4, "material": 2})
    b.shape("Ramp", "Ramp", (28, 0, 5), 180, {"width": 6, "length": 10, "height": 2.5, "material": 3, "color": [0.9, 0.75, 0.5, 1]})
    b.shape("Stunt Car", "Car", (20, 0.1, 20), 180, {"body": 2, "paint": [0.95, 0.6, 0.05, 1]}, behaviours=[beh("Vehicle", maxSpeed=170)])
    b.shape("Truck", "Car", (12, 0.1, 22), 180, {"body": 3, "paint": [0.2, 0.3, 0.5, 1]}, behaviours=[beh("Vehicle", maxSpeed=110)])
    b.ent("Jump Pad", (-8, 0.1, 18), 0, (3, 0.2, 3), meshRenderer={"mesh": "Cube", "color": [0.2, 0.9, 0.5, 1], "emissive": [0.2, 1.2, 0.5]},
          behaviours=[beh("JumpPad", height=12)])
    b.ent("Spinning Bar", (0, 0.6, 30), 0, (12, 0.4, 0.6), meshRenderer={"mesh": "Cube", "color": [0.9, 0.2, 0.2, 1]}, rigidBody={"type": 2},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}, behaviours=[beh("Spinner", setup=False, axisSpeed=[0, 70, 0])])
    b.ent("Player", (0, 0.1, 30 + 10), 0, tag="Player",
          behaviours=[beh("FirstPersonCharacter")],
          abilities=abilities(ability("Rocket launcher", "Projectile", "Mouse Left", 60, 80, 0.67, radius=4, speed=40, size=0.3, type="Fire",
                                      color=(1, 0.5, 0.2), turnBased=False)),
          health={"hp": 300, "maxHp": 300})
    camera(b, (0, 1.7, 40), (0, 0, 0), far=1000, fov=70)
    b.ent("Info", rules=[rule("GameStart", [do("ShowMessage", text="Sandbox: shoot rockets, drive the cars (F), break everything.", value=6)])])
    env = {"dayNight": False, "sunDirection": [-0.45, -0.75, -0.35], "shadows": True, "shadowDistance": 80, "drawSky": True, "clouds": True,
           "fogDensity": 0.002, "bloom": 0.06, "godRays": 0.6}
    hud = {"title": "SANDBOX", "objective": "Have fun", "compass": False, "minimap": False, "health": True, "score": False, "timer": False,
           "crosshair": True, "classSelect": False}
    b.save("sandbox", "Physics Sandbox", env, hud)


# ===================================================================== EMPTY ===
def empty3d():
    b = Builder(1)
    b.ent("Ground", (0, -0.5, 0), 0, (200, 1, 200), meshRenderer={"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png",
          "normalMap": "textures/nature/ground_grass_normal.png", "triplanar": True, "triplanarScale": 0.3, "color": [0.9, 0.95, 0.85, 1]},
          boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    hero(b, (0, 0.1, 0), 0, class_screen=False)
    camera(b, (0, 2.5, 5), (-12, 0, 0))
    env = {"dayNight": True, "timeOfDay": 10.5, "dayLength": 100000, "shadows": True, "drawSky": True, "clouds": True, "bloom": 0.05}
    hud = {"title": "", "objective": "", "compass": True, "minimap": False, "health": True, "score": False, "timer": False, "crosshair": True,
           "classSelect": False}
    b.save("empty_3d", "Empty 3D world", env, hud)


def empty2d():
    b = Builder(1)
    b.ent("Ground", (0, -0.5, 0), 0, (40, 1, 1), spriteRenderer={"texture": "textures/tile.png", "order": 0, "uvRect": [0, 0, 40, 1], "pixelArt": True},
          rigidBody={"type": 0}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    b.ent("Player", (0, 1.5, 0), 0, (1.4, 1.4, 1), tag="Player", spriteRenderer={"texture": "textures/player.png", "order": 5},
          rigidBody={"type": 1, "lockZ": True, "friction": 0.0}, boxCollider={"halfExtents": [0.35, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
          behaviours=[beh("PlatformerCharacter", setup=False)], health={"hp": 100, "maxHp": 100})
    b.ent("Main Camera", (0, 3, 10), 0, camera={"primary": True, "orthographic": True, "orthoSize": 10})
    env = {"drawSky": True, "skyTop": [0.35, 0.6, 0.95], "skyHorizon": [0.6, 0.82, 0.98], "shadows": False, "tonemap": 0, "bloom": 0.0, "clouds": False}
    hud = {"title": "", "objective": "", "compass": False, "minimap": False, "health": True, "score": False, "timer": False, "crosshair": False,
           "classSelect": False}
    b.save("empty_2d", "Empty 2D level", env, hud, (0, -38, 0))


def blank():
    # truly empty: sky and light, nothing else - for people who want to start from zero
    b = Builder(1)
    env = {"dayNight": True, "timeOfDay": 11.0, "dayLength": 100000, "shadows": True, "drawSky": True, "clouds": True, "bloom": 0.04}
    hud = {"title": "", "objective": "", "compass": False, "minimap": False, "health": False, "score": False, "timer": False, "crosshair": False,
           "classSelect": False}
    b.save("blank", "Blank", env, hud)


# ================================================================== FIGHTING ===
def fighting():
    b = Builder(11)
    r = b.rng
    # the arena: a stone courtyard in an old harbour town at dusk
    b.ent("Courtyard", (0, -0.5, 0), 0, (70, 1, 30), meshRenderer={"mesh": "Cube", "texture": "textures/nature/paving_albedo.png", "triplanar": True,
          "triplanarScale": 0.45, "color": [0.82, 0.78, 0.72, 1]}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False})
    # town behind the fighters
    homes = [{"floors": 2, "width": 8, "depth": 6, "roof": 1, "wallMaterial": 3, "wallColor": [0.75, 0.6, 0.45, 1], "litWindows": 0.8},
             {"floors": 3, "width": 7, "depth": 6, "roof": 2, "wallMaterial": 1, "wallColor": [0.6, 0.62, 0.66, 1], "litWindows": 0.7},
             {"floors": 2, "width": 9, "depth": 7, "roof": 1, "wallMaterial": 2, "wallColor": [0.82, 0.74, 0.62, 1], "litWindows": 0.9}]
    for k in range(-4, 5):
        b.shape("House", "Building", (k * 9.5 + r.uniform(-1, 1), 0, -13 - r.uniform(0, 3)), 0, dict(r.choice(homes)))
    for k in range(-3, 4):
        b.shape("Street Lamp", "LampPost", (k * 7.0 + 3.5, 0, -5.5), 0, {"arms": 1},
                pointLight={"color": [1.0, 0.7, 0.45], "intensity": 4.0, "range": 14})
    # lanterns on strings above the square
    for k in range(-6, 7):
        y = 4.2 - 0.25 * math.cos(k * 0.5)
        b.ent("Lantern", (k * 2.2, y, -3.2), 0, (0.32, 0.42, 0.32), meshRenderer={"mesh": "Sphere", "color": [1.0, 0.45, 0.2, 1],
              "emissive": [3.0, 1.1, 0.4], "castShadows": False},
              pointLight={"color": [1.0, 0.5, 0.25], "intensity": 1.4, "range": 5} if k % 3 == 0 else None)
    # the crowd watching
    for k in range(34):
        x = r.uniform(-14, 14)
        z = -4.6 - r.uniform(0.0, 2.2)
        tint = [round(r.uniform(0.5, 1.1), 2), round(r.uniform(0.5, 1.0), 2), round(r.uniform(0.5, 1.1), 2), 1]
        st = r.choice([0, 1, 2, 3])
        b.ent("Spectator %d" % (k + 1), (x, 0, z), 180 + r.uniform(-30, 30) - x * 2.5, meshRenderer={"mesh": "models/explorer.glb", "color": tint},
              animator={"clip": "Idle", "blendTime": 0.25, "speed": round(r.uniform(0.8, 1.2), 2)},
              hair={"style": st, "strands": 90, "length": 0.28 if st in (1, 2) else 0.14, "color": list(r.choice(HAIR))})
    for x in (-15, 15):
        b.ent("Barrel", (x, 0, -2.5), r.uniform(0, 90), meshRenderer={"mesh": "Barrel"})
        b.ent("Crate", (x + (1.2 if x < 0 else -1.2), 0.5, -2.8), r.uniform(0, 90), meshRenderer={"mesh": "Crate"})
    # the two fighters
    b.ent("Kaito", (-1.8, 0, 0), -90, tag="Player", meshRenderer={"mesh": "models/explorer.glb", "color": [0.55, 0.7, 1.0, 1]},
          animator={"clip": "Idle", "blendTime": 0.1},
          behaviours=[beh("Fighter", setup=False, control=0, name="Kaito", specialColor=[0.3, 0.6, 1.0, 1])],
          hair={"style": 1, "strands": 150, "length": 0.3, "color": [0.06, 0.05, 0.05]})
    b.ent("Rena", (1.8, 0, 0), 90, meshRenderer={"mesh": "models/explorer.glb", "color": [1.0, 0.55, 0.5, 1]},
          animator={"clip": "Idle", "blendTime": 0.1},
          behaviours=[beh("Fighter", setup=False, control=1, name="Rena", difficulty=2, specialColor=[1.0, 0.45, 0.15, 1])],
          hair={"style": 2, "strands": 150, "length": 0.42, "color": [0.55, 0.18, 0.08]})
    b.ent("Fight Match", (0, 0, 0), behaviours=[beh("FightMatch", setup=False, roundsToWin=2, roundTime=60)])
    # stage lights: a warm key light in front of the fighters, a cool rim light behind them
    b.ent("Key Light", (0, 4.0, 5.0), pointLight={"color": [1.0, 0.86, 0.72], "intensity": 7.0, "range": 16, "castShadows": True})
    b.ent("Rim Light", (0, 3.2, -2.4), pointLight={"color": [0.55, 0.7, 1.0], "intensity": 5.0, "range": 9})
    camera(b, (0, 1.8, 7), (-5, 0, 0), far=600, fov=40)
    env = {"dayNight": True, "timeOfDay": 18.6, "dayLength": 0, "weather": 0, "cloudCover": 0.5, "shadows": True, "shadowDistance": 40,
           "drawSky": True, "clouds": True, "bloom": 0.09, "godRays": 0.6, "contrast": 1.08, "saturation": 1.12, "temperature": 0.15,
           "vignette": 0.35, "fogDensity": 0.004, "fogColor": [0.75, 0.55, 0.45], "volumetric": 0.3}
    hud = {"title": "", "objective": "", "compass": False, "minimap": False, "health": False, "score": False, "timer": False, "crosshair": False,
           "classSelect": False}
    menus = {"menus": {"titleScreen": True, "title": "HARBOUR BRAWL", "subtitle": "Two fighters. One street. No rules.", "layout": 0,
                       "buttonStyle": 1, "accent": [1.0, 0.55, 0.2, 1], "dim": 0.35, "titleSize": 110, "slowCamera": True,
                       "titleButtons": [{"label": "Fight", "action": 0, "arg": ""}, {"label": "Settings", "action": 1, "arg": ""},
                                        {"label": "Quit", "action": 2, "arg": ""}],
                       "pauseButtons": [{"label": "Back to the fight", "action": 0, "arg": ""}, {"label": "Rematch", "action": 3, "arg": ""},
                                        {"label": "Settings", "action": 1, "arg": ""}, {"label": "Quit", "action": 2, "arg": ""}]}}
    b.save("fighting", "Harbour Brawl", env, hud, story=menus)


# ===================================================================== HD-2D ===
def hd2d():
    b = Builder(21)
    r = b.rng
    GRASS = {"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png", "normalMap": "textures/nature/ground_grass_normal.png",
             "triplanar": True, "triplanarScale": 0.35, "color": [0.75, 0.9, 0.65, 1]}
    PAVE = {"mesh": "Cube", "texture": "textures/nature/paving_albedo.png", "triplanar": True, "triplanarScale": 0.5, "color": [0.85, 0.8, 0.72, 1]}
    BOX = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
    b.ent("Meadow", (0, -0.5, 0), 0, (90, 1, 90), meshRenderer=GRASS, boxCollider=BOX)
    # stone paths crossing the village
    b.ent("Main Road", (0, 0.02, 0), 0, (3.2, 0.06, 46), meshRenderer=PAVE)
    b.ent("Cross Road", (0, 0.025, -4), 0, (40, 0.06, 3.0), meshRenderer=PAVE)
    b.ent("Plaza", (0, 0.03, -4), 0, (9, 0.06, 8), meshRenderer=PAVE)
    # houses around the plaza
    homes = [{"floors": 1, "width": 6, "depth": 5, "roof": 1, "wallMaterial": 3, "wallColor": [0.85, 0.75, 0.6, 1], "litWindows": 1.0},
             {"floors": 2, "width": 5, "depth": 5, "roof": 1, "wallMaterial": 3, "wallColor": [0.72, 0.6, 0.48, 1], "litWindows": 1.0},
             {"floors": 1, "width": 7, "depth": 5, "roof": 2, "wallMaterial": 2, "wallColor": [0.9, 0.85, 0.75, 1], "litWindows": 1.0}]
    for (x, z, yaw) in [(-9, -12, 0), (8, -12.5, 0), (-10, 3, 90), (10, 4, -90), (-9, 12, 180), (9, 13, 180)]:
        b.shape("Cottage", "Building", (x, 0, z), yaw, dict(r.choice(homes)))
    # the old mill and its pond
    b.shape("Old Mill", "Building", (17, 0, -20), -20, {"floors": 2, "width": 6, "depth": 6, "roof": 1, "wallMaterial": 1,
            "wallColor": [0.6, 0.58, 0.55, 1], "litWindows": 0.6})
    b.ent("Pond", (-14, 0.06, -18), 0, (11, 1, 8), water={"shallowColor": [0.16, 0.3, 0.3], "deepColor": [0.03, 0.08, 0.1], "clarity": 0.5,
          "waveStrength": 0.6})
    b.ent("Lily Pads", (-16, 0.08, -17), 30, meshRenderer={"mesh": "Lily Pads"})
    b.ent("Lily Pads", (-11.5, 0.08, -19.5), 160, meshRenderer={"mesh": "Lily Pads"})
    for k in range(7):
        b.ent("Reeds", (-14 + r.uniform(-5.8, 5.8), 0, -18 + (4.3 if k % 2 else -4.3) + r.uniform(-0.3, 0.3)), r.uniform(0, 360),
              meshRenderer={"mesh": "Seaweed", "color": [0.7, 0.9, 0.5, 1]})
    b.ent("Fireflies", (-14, 1.2, -18), particles={"preset": "Fireflies"})
    b.ent("Fireflies", (14, 1.2, 8), particles={"preset": "Fireflies"})
    # the big tree in the middle of the plaza, trees and bushes around the village
    b.ent("Old Tree", (3.2, 0, -6.5), 40, 1.6, meshRenderer={"mesh": "Tree 2"}, boxCollider={"halfExtents": [0.4, 2, 0.4], "offset": [0, 2, 0], "isTrigger": False})
    for k in range(46):
        a = r.uniform(0, math.tau)
        rr = r.uniform(19, 34)
        x, z = math.cos(a) * rr, math.sin(a) * rr
        if abs(x) < 3 and abs(z) < 30: continue
        b.ent("Tree", (x, 0, z), r.uniform(0, 360), r.uniform(0.8, 1.3), meshRenderer={"mesh": "Tree %d" % r.randint(1, 6)})
    for k in range(30):
        x, z = r.uniform(-24, 24), r.uniform(-24, 24)
        if abs(x) < 3 or (abs(x) < 6 and abs(z + 4) < 5): continue
        b.ent("Bush", (x, 0, z), r.uniform(0, 360), r.uniform(0.6, 1.1), meshRenderer={"mesh": "Bush %d" % r.randint(1, 3)})
    for k in range(10):
        b.ent("Rock", (r.uniform(-25, 25), 0, r.uniform(-25, 25)), r.uniform(0, 360), r.uniform(0.4, 0.9), meshRenderer={"mesh": "Rock %d" % r.randint(1, 6)})
    for (x, z) in [(-4, 6), (4.5, 7), (-5, -10), (5.5, 1)]:
        b.ent("Barrel", (x, 0, z), r.uniform(0, 90), meshRenderer={"mesh": "Barrel"})
        b.ent("Crate", (x + 0.9, 0.5, z + 0.3), r.uniform(0, 90), meshRenderer={"mesh": "Crate"})
    for k in range(6):
        b.ent("Fence", (-3.2, 0, 8 + k * 2.6), 90, meshRenderer={"mesh": "Fence"})
        b.ent("Fence", (3.2, 0, 8 + k * 2.6), 90, meshRenderer={"mesh": "Fence"})
    # the well
    b.ent("Well", (-3.5, 0, -1.5), 0, (1.4, 0.9, 1.4), meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png",
          "triplanar": True, "triplanarScale": 0.6}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": False})
    # campfire on the plaza
    b.ent("Campfire", (1.5, 0, -1.0), 0, meshRenderer={"mesh": "Campfire"}, particles={"preset": "Fire"},
          pointLight={"color": [1.0, 0.55, 0.25], "intensity": 4.0, "range": 9})
    # street lamps (always lit) and the three festival lanterns (dark until lit)
    for (x, z) in [(-2.2, 6), (2.2, -14), (-2.2, -20), (2.2, 16)]:
        b.shape("Lamp", "LampPost", (x, 0, z), 0, {"arms": 0}, pointLight={"color": [1.0, 0.75, 0.45], "intensity": 3.0, "range": 11})
    lanterns = [("by the well", (-5.2, -2.6)), ("by the pond", (-8.0, -16.5)), ("at the old mill", (13.0, -17.0))]
    for i, (where, (x, z)) in enumerate(lanterns):
        b.ent("Festival Lantern %d" % (i + 1), (x, 0, z), 0, (0.2, 2.4, 0.2), meshRenderer={"mesh": "Cylinder", "color": [0.3, 0.2, 0.12, 1]},
              boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": False},
              rules=[rule("PlayerInteracts", [do("Enable", target="name:Lantern Glow %d" % (i + 1)), do("AddScore", value=1),
                                              do("SpawnEffect", target="name:Lantern Glow %d" % (i + 1), text="Sparks", value=0.6),
                                              do("PlaySound", text="sounds/fire.wav", value=0.6)],
                          arg="E   Light the lantern", requires="Fire striker")])
        g = b.ent("Lantern Glow %d" % (i + 1), (x, 2.55, z), 0, (0.5, 0.6, 0.5), meshRenderer={"mesh": "Sphere", "color": [1.0, 0.5, 0.25, 1],
                  "emissive": [5.0, 2.0, 0.6], "castShadows": False}, pointLight={"color": [1.0, 0.55, 0.3], "intensity": 5.0, "range": 10})
        g["active"] = False
    # people (pixel art)
    b.ent("Traveler", (0, 1.0, 4), 0, tag="Player", behaviours=[beh("PixelCharacter", setup=False, control=0, sheet="textures/sprites/traveler.png")])
    b.ent("Elder Mira", (-1.0, 1.0, -7.5), 0, behaviours=[
        beh("PixelCharacter", setup=False, control=2, sheet="textures/sprites/elder.png"),
        beh("NPC", setup=False, name="Elder Mira", lines="Welcome, traveller.", conversation="elder_done|elder_wait|elder_intro",
            lookAtPlayer=False, radius=2.6)])
    for i, (x, z) in enumerate([(5, 3), (-6, -6), (2, 10)]):
        b.ent("Villager %d" % (i + 1), (x, 1.0, z), 0, behaviours=[
            beh("PixelCharacter", setup=False, control=1, sheet="textures/sprites/villager.png", wander=3.5, speed=1.6),
            beh("NPC", setup=False, name="Villager", lookAtPlayer=False, radius=2.0,
                lines=["The elder sits under the old tree.|Tonight is the Festival of Embers!",
                       "Have you seen the fish in the pond? Fat as cats.|The mill has been quiet since the storm.",
                       "Mind the fireflies, they say they are lost spirits.|Light the lanterns and they find their way home."][i])])
    camera(b, (0, 12, 20), (-32, 0, 0), far=400, fov=26, aperture=1.4)
    b.ent("Game Rules", rules=[
        rule("GameStart", [do("ShowMessage", text="Talk to Elder Mira under the old tree (E)", value=6)]),
        rule("ScoreReaches", [do("QuestStep", text="lanterns"), do("ShowMessage", text="All three lanterns are lit! Tell Elder Mira.", value=5)],
             value=3)])
    env = {"dayNight": True, "timeOfDay": 16.3, "dayLength": 0, "weather": 0, "cloudCover": 0.35, "shadows": True, "shadowDistance": 60, "exposure": 1.15,
           "drawSky": True, "clouds": True, "bloom": 0.12, "godRays": 0.8, "contrast": 1.1, "saturation": 1.18, "temperature": 0.2,
           "vignette": 0.45, "fogDensity": 0.0025, "fogColor": [0.75, 0.6, 0.55], "fogHeightFalloff": 0.08, "volumetric": 0.4}
    hud = {"title": "", "objective": "", "compass": False, "minimap": False, "health": False, "score": True, "scoreLabel": "Lanterns",
           "timer": False, "crosshair": False, "classSelect": False}
    K = "keep"
    story = {
        "quests": [{"id": "lanterns", "title": "The Festival of Embers", "main": True, "rewardScore": 0, "rewardItem": "Old silver ring",
                    "description": "The wind blew out the festival lanterns. Elder Mira asked you to light them again before night falls.",
                    "steps": ["Light the three festival lanterns (well, pond, old mill)", "Tell Elder Mira"]}],
        "dialogues": [
            talk("elder_intro", "Elder Mira", [
                line("Ah, a traveller! Tonight is the Festival of Embers, but the wind blew out our lanterns.", camera=K, choices=[
                    choice("I can light them.", 1, [act("StartQuest", "lanterns"), act("GiveItem", "Fire striker")]),
                    choice("What is the festival?", 2), choice("Goodbye.", -1)]),
                line("Bless you. Take this fire striker. One lantern stands by the well, one by the pond and one by the old mill.", next=-1, camera=K),
                line("Once a year we light the lanterns, so the spirits of the forest find their way home.", next=0, camera=K),
            ], when=cond("QuestNotStarted", "lanterns")),
            talk("elder_wait", "Elder Mira", [
                line("The lanterns, dear. The well, the pond and the old mill.", next=-1, camera=K)], when=cond("AtQuestStep", "lanterns", 1)),
            talk("elder_done", "Elder Mira", [
                line("Look at them shine! The spirits will find their way tonight.", camera=K,
                     choices=[choice("Happy festival.", 1, [act("CompleteQuest", "lanterns")])]),
                line("Here, this ring belonged to my husband. It is yours now, traveller.", next=-1, camera=K,
                     actions=[act("Win", "The Festival of Embers is saved!")]),
            ], when=cond("AtQuestStep", "lanterns", 2)),
        ]}
    story["menus"] = {"titleScreen": True, "title": "Village of Embers", "subtitle": "A tale of lanterns and lost spirits", "layout": 1,
                      "buttonStyle": 0, "accent": [1.0, 0.82, 0.5, 1], "dim": 0.25, "titleSize": 84, "slowCamera": True,
                      "titleButtons": [{"label": "New journey", "action": 0, "arg": ""}, {"label": "Settings", "action": 1, "arg": ""},
                                       {"label": "Quit", "action": 2, "arg": ""}]}
    b.save("hd2d", "Village of Embers (HD-2D)", env, hud, story=story)


# ================================================================ TURN-BASED RPG ===
def rpg():
    b = Builder(31)
    r = b.rng
    GRASS = {"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png", "normalMap": "textures/nature/ground_grass_normal.png",
             "triplanar": True, "triplanarScale": 0.3, "color": [0.8, 0.95, 0.7, 1]}
    DIRT = {"mesh": "Cube", "texture": "textures/nature/paving_albedo.png", "triplanar": True, "triplanarScale": 0.4, "color": [0.7, 0.6, 0.48, 1]}
    BOX = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
    b.ent("Forest Floor", (0, -0.5, 0), 0, (140, 1, 140), meshRenderer=GRASS, boxCollider=BOX)
    b.ent("Forest Path", (0, 0.02, -20), 0, (3.4, 0.05, 80), meshRenderer=DIRT)
    # the camp where the journey starts
    b.ent("Campfire", (2.5, 0, 14), 0, meshRenderer={"mesh": "Campfire"}, particles={"preset": "Fire"},
          pointLight={"color": [1.0, 0.55, 0.25], "intensity": 4.0, "range": 9})
    b.ent("Tent", (5.5, 0, 16), -30, meshRenderer={"mesh": "Tent"})
    for k in range(3):
        b.ent("Crate", (-3 + k * 0.9, 0.5, 15.5), r.uniform(0, 90), meshRenderer={"mesh": "Crate"})
    # forest on both sides of the path, rocks, bushes
    for k in range(110):
        x = r.uniform(-60, 60)
        z = r.uniform(-60, 40)
        if abs(x) < 6: continue
        b.ent("Tree", (x, 0, z), r.uniform(0, 360), r.uniform(0.9, 1.5), meshRenderer={"mesh": "Tree %d" % r.randint(1, 6)})
    for k in range(40):
        x, z = r.uniform(-30, 30), r.uniform(-55, 30)
        if abs(x) < 2.5: continue
        b.ent("Bush", (x, 0, z), r.uniform(0, 360), r.uniform(0.6, 1.2), meshRenderer={"mesh": "Bush %d" % r.randint(1, 3)})
    for k in range(18):
        b.ent("Rock", (r.uniform(-25, 25), 0, r.uniform(-55, 25)), r.uniform(0, 360), r.uniform(0.5, 1.4), meshRenderer={"mesh": "Rock %d" % r.randint(1, 6)})
    # old ruins at the end of the path, where the golem waits
    for k in range(9):
        a = k / 9 * math.tau
        b.ent("Ruined Pillar", (math.cos(a) * 7, 0, -48 + math.sin(a) * 7), r.uniform(0, 30), (0.9, r.uniform(1.5, 4.5), 0.9),
              meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png", "triplanar": True, "triplanarScale": 0.5})
    b.ent("Ruins Floor", (0, 0.04, -48), 0, (12, 0.08, 12), meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png",
          "triplanar": True, "triplanarScale": 0.4, "color": [0.8, 0.8, 0.78, 1]})
    b.ent("Fireflies", (0, 1.2, -20), particles={"preset": "Fireflies"})
    # the party
    h = hero(b, (0, 0.1, 12), 180, class_screen=False)
    h["behaviours"].append(beh("Battler", setup=False, side=0, name="Aren", hp=95, mp=22, attack=16, defense=7, magic=8, speed=11))
    h["abilities"] = abilities(battle_skill("powerStrike"), battle_skill("fire", 2), player_keys=False)
    b.ent("Lyra", (1.6, 0, 13.5), 180, meshRenderer={"mesh": "models/explorer.glb", "color": [0.75, 0.6, 1.0, 1]},
          animator={"clip": "Idle", "blendTime": 0.2}, hair={"style": 2, "strands": 150, "length": 0.42, "color": [0.85, 0.75, 0.5]},
          behaviours=[beh("Battler", setup=False, side=0, name="Lyra", hp=70, mp=40, attack=9, defense=5, magic=16, speed=12)],
          abilities=abilities(battle_skill("ice"), battle_skill("heal"), battle_skill("thunder", 3), player_keys=False))
    # monsters along the path
    SLIME = {"mesh": "Sphere", "color": [0.35, 0.9, 0.45, 1], "roughness": 0.15, "emissive": [0.02, 0.12, 0.04]}
    def slime(name, pos, color=None, lvl=1, weak=None):
        mr = dict(SLIME)
        if color: mr["color"] = color
        return b.ent(name, (pos[0], 0.5, pos[1]), 0, 0.9, meshRenderer=mr,
                     behaviours=[beh("Battler", setup=False, side=1, name=name, level=lvl, hp=34, mp=0, attack=10, defense=3, magic=4, speed=7,
                                     xp=9, gold=6, drop="Potion", dropChance=0.35, size=0.9, group=5)],
                     abilities=abilities(player_keys=False), resistances=weak or resist(Fire=2.0))
    slime("Slime", (-1.0, 0))
    slime("Slime", (1.5, -1.5))
    slime("Blue slime", (0.5, -14), [0.3, 0.55, 1.0, 1], 2, resist(Thunder=2.0, Ice=-1.0, Fire=0.5))
    slime("Slime", (-1.8, -15.5))
    slime("Slime", (2.0, -16))
    def goblin(name, pos, lvl=2):
        return b.ent(name, (pos[0], 0, pos[1]), 0, 0.85, meshRenderer={"mesh": "models/explorer.glb", "color": [0.55, 0.85, 0.45, 1]},
                     animator={"clip": "Idle", "blendTime": 0.2},
                     behaviours=[beh("Battler", setup=False, side=1, name=name, level=lvl, hp=55, mp=12, attack=14, defense=5, magic=6, speed=10,
                                     xp=18, gold=14, drop="Ether", dropChance=0.3, group=6)],
                     abilities=abilities(battle_skill("powerStrike"), player_keys=False), resistances=resist(Ice=1.5))
    goblin("Goblin", (-1, -28))
    goblin("Goblin archer", (1.6, -29.5))
    b.ent("Stone Golem", (0, 0, -48), 0, 1.55, meshRenderer={"mesh": "models/explorer.glb", "color": [0.55, 0.55, 0.6, 1]},
          animator={"clip": "Idle", "blendTime": 0.2},
          behaviours=[beh("Battler", setup=False, side=1, name="Stone Golem", level=4, hp=260, mp=40, attack=20, defense=10, magic=12, speed=6,
                          xp=120, gold=200, drop="Phoenix feather", dropChance=1.0, touch=2.6, group=0)],
          abilities=abilities(battle_skill("powerStrike"), battle_skill("thunder"), player_keys=False),
          resistances=resist(Physical=0.6, Thunder=0.5, Ice=2.0),
          rules=[rule("Dies", [do("Win", text="The Stone Golem crumbles. The forest is safe again!")])])
    camera(b, (0, 3, 18), (-12, 180, 0), far=600, fov=58)
    b.ent("Game Rules", rules=[
        rule("GameStart", [do("GiveItem", text="Potion"), do("GiveItem", text="Potion"), do("GiveItem", text="Potion"),
                           do("GiveItem", text="Ether"), do("GiveItem", text="Phoenix feather"),
                           do("ShowMessage", text="Walk into a monster to fight. The Stone Golem waits in the ruins.", value=6)])])
    env = {"dayNight": True, "timeOfDay": 15.5, "dayLength": 0, "weather": 0, "cloudCover": 0.45, "shadows": True, "shadowDistance": 70,
           "drawSky": True, "clouds": True, "bloom": 0.08, "godRays": 0.7, "contrast": 1.05, "saturation": 1.12, "temperature": 0.08,
           "vignette": 0.3, "fogDensity": 0.004, "fogColor": [0.7, 0.75, 0.7], "volumetric": 0.35}
    hud = {"title": "THE WHISPERING WOODS", "objective": "Defeat the Stone Golem in the ruins", "compass": True, "minimap": True, "health": False,
           "score": True, "scoreLabel": "Gold", "timer": False, "crosshair": False, "classSelect": False}
    b.save("rpg", "The Whispering Woods", env, hud, extra={"combat": combat_settings(lock=False)})


# ============================================================ ACTION RPG ===
# 3.4 systems together: abilities on keys, mana, levels that unlock abilities, lock-on, damage types and weaknesses,
# and four teams - your knights, bandits, wolves that attack everyone, peaceful villagers.
def action_rpg():
    b = Builder(44)
    r = b.rng
    GRASS = {"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png", "normalMap": "textures/nature/ground_grass_normal.png",
             "triplanar": True, "triplanarScale": 0.3, "color": [0.85, 0.95, 0.7, 1]}
    BOX = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
    b.ent("Meadow", (0, -0.5, 0), 0, (160, 1, 160), meshRenderer=GRASS, boxCollider=BOX)
    b.ent("Road", (0, 0.02, -10), 0, (3.6, 0.05, 90), meshRenderer={"mesh": "Cube", "texture": "textures/nature/paving_albedo.png",
          "triplanar": True, "triplanarScale": 0.4, "color": [0.72, 0.62, 0.5, 1]})
    for k in range(90):
        x, z = r.uniform(-70, 70), r.uniform(-70, 50)
        if abs(x) < 14 and -50 < z < 30: continue
        b.ent("Tree", (x, 0, z), r.uniform(0, 360), r.uniform(0.9, 1.5), meshRenderer={"mesh": "Tree %d" % r.randint(1, 6)})
    for k in range(16):
        x, z = r.uniform(-24, 24), r.uniform(-45, 25)
        if abs(x) < 3: continue
        b.ent("Rock", (x, 0, z), r.uniform(0, 360), r.uniform(0.5, 1.2), meshRenderer={"mesh": "Rock %d" % r.randint(1, 6)})
    # the village (start) with peaceful villagers
    for k, (x, z, yaw) in enumerate([(-9, 20, 90), (9, 22, -90), (-8, 30, 90)]):
        b.shape("Cottage", "Building", (x, 0, z), yaw, {"floors": 1, "width": 6, "depth": 5, "roof": 1, "wallMaterial": 0,
                "wallColor": [0.9, 0.86, 0.76, 1], "windows": 1}, snap=-0.1)
    for k, (x, z) in enumerate([(-3, 22), (4, 26)]):
        v = person(b, "Villager %d" % (k + 1), (x, 0, z), r.uniform(0, 360), kind="Wanderer", radius=4)
        v["team"] = "Villagers"
        v["health"] = {"hp": 40, "maxHp": 40, "destroyOnDeath": True}
    # the hero
    h = hero(b, (0, 0.1, 16), 0, class_screen=False, cls=0)
    h["tag"] = "Player"
    h["health"] = {"hp": 120, "maxHp": 120}
    h["stats"] = {"list": [{"name": "Mana", "value": 60, "min": 0, "max": 60, "perSecond": 4, "color": [0.4, 0.5, 1.0], "hud": True}],
                  "showMood": False}
    h["abilities"] = abilities("Sword slash", dict(ABILITIES["Fireball"](), status="Burning", statusChance=0.5),
                               dict(ABILITIES["Ground slam"](), minLevel=2, status="Stun", statusChance=0.6), "Heal",
                               dict(ABILITIES["Dash"](), costStat="Mana", cost=10, minLevel=3),
                               dict(ABILITIES["Ice shard"](), minLevel=4, status="Slow", statusChance=1.0))
    h["progression"] = progression(xp_first=60, growth=1.4, per_level=[("Health", 15), ("Mana", 10)])
    # your knights: the same chaser behaviour as the foes, in your team
    SWORD = dict(ABILITIES["Sword slash"](), key="", damage=12, cooldown=0.9)
    for k, x in enumerate([-2.2, 2.2]):
        kn = enemy(b, "Knight %d" % (k + 1), (x, 0.1, 14.5), 0, hp=90, tint=(0.35, 0.5, 0.95, 1), sightRange=16, patrolRadius=2,
                   chaseSpeed=4.2)
        kn["tag"] = "Ally"
        kn["team"] = "Player"
        kn["abilities"] = abilities(SWORD, player_keys=False)
    # bandits along the road
    BANDIT_HIT = dict(SWORD, damage=9, cooldown=1.1)
    BOW = dict(ABILITIES["Bow"](), key="", damage=10, cooldown=1.8, range=22)
    for k, (x, z) in enumerate([(-4, -6), (3, -9), (-2, -22), (4, -25)]):
        bd = enemy(b, "Bandit %d" % (k + 1), (x, 0.1, z), r.uniform(0, 360), hp=55, tint=(0.7, 0.25, 0.2, 1), sightRange=15, patrolRadius=4)
        bd["team"] = "Bandits"
        bd["abilities"] = abilities(BANDIT_HIT, player_keys=False)
        bd["progression"] = progression(gives=25, money=10)
    for k, (x, z) in enumerate([(-7, -14), (7, -18)]):
        ar = enemy(b, "Bandit archer %d" % (k + 1), (x, 0.1, z), 0, hp=40, tint=(0.75, 0.55, 0.25, 1), sightRange=22, patrolRadius=2,
                   chaseSpeed=3.0)
        ar["team"] = "Bandits"
        ar["abilities"] = abilities(BOW, player_keys=False)
        ar["progression"] = progression(gives=30, money=12)
    mage = enemy(b, "Bandit mage", (0, 0.1, -32), 0, hp=70, tint=(0.55, 0.3, 0.75, 1), sightRange=20, patrolRadius=3, chaseSpeed=3.2)
    mage["team"] = "Bandits"
    mage["abilities"] = abilities(dict(ABILITIES["Fireball"](), key="", damage=16, cooldown=2.2, costStat="", status="Burning", statusChance=0.4),
                                  dict(ABILITIES["Heal"](), key="", costStat="", cooldown=8), player_keys=False)
    mage["progression"] = progression(gives=45, money=25)
    mage["resistances"] = resist(Fire=0.5, Ice=1.5)
    # an ember imp: fire heals it, ice hurts it twice as much
    imp = enemy(b, "Ember imp", (10, 0.1, -38), 0, hp=50, tint=(1.0, 0.45, 0.15, 1), sightRange=18, patrolRadius=3)
    imp["team"] = "Bandits"
    imp["meshRenderer"]["emissive"] = [0.6, 0.15, 0.0]
    imp["transform"]["scale"] = [0.75, 0.75, 0.75]
    imp["abilities"] = abilities(dict(ABILITIES["Fireball"](), key="", damage=12, cooldown=2.5, costStat=""), player_keys=False)
    imp["resistances"] = resist(Fire=-1.0, Ice=2.0)
    imp["progression"] = progression(gives=40, money=15)
    # wolves attack everyone: you, the bandits and the knights
    BITE = ability("Bite", "Melee", "", 8, 1.8, 0.9, anim="Attack", status="Poison", statusChance=0.35)
    for k, (x, z) in enumerate([(-16, -12), (-18, -15), (-14, -17)]):
        w = enemy(b, "Wolf %d" % (k + 1), (x, 0.1, z), r.uniform(0, 360), hp=35, tint=(0.45, 0.4, 0.35, 1), sightRange=14, patrolRadius=5,
                  chaseSpeed=5.5, walkSpeed=2)
        w["transform"]["scale"] = [0.7, 0.7, 0.7]
        w["team"] = "Wolves"
        w["abilities"] = abilities(BITE, player_keys=False)
        w["resistances"] = resist(Fire=2.0)
        w["progression"] = progression(gives=15)
    # the bandits' watchtower shoots arrows at anyone who comes close
    b.ent("Watchtower", (-6, 0, -40), 0, (1.6, 4.0, 1.6), tag="Enemy", team="Bandits",
          meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png", "triplanar": True, "triplanarScale": 0.5},
          boxCollider=BOX, behaviours=[beh("Turret", setup=False, range=24, rotate=False)],
          abilities=abilities(dict(BOW, cooldown=2.5, damage=8, range=24), player_keys=False),
          health={"hp": 160, "maxHp": 160, "destroyOnDeath": True, "deathEffect": "Smoke"}, progression=progression(gives=60, money=40),
          resistances=resist(Physical=0.5, Thunder=1.5), snap={"offset": 2.0, "align": False})
    # the captain: beating him wins the game
    cap = enemy(b, "Bandit captain", (0, 0.1, -46), 0, hp=180, tint=(0.35, 0.12, 0.1, 1), sightRange=18, patrolRadius=2, chaseSpeed=3.8)
    cap["transform"]["scale"] = [1.25, 1.25, 1.25]
    cap["team"] = "Bandits"
    cap["abilities"] = abilities(dict(BANDIT_HIT, name="Cleave", damage=18, cooldown=1.3),
                                 dict(ABILITIES["Ground slam"](), key="", damage=20, cooldown=6), player_keys=False)
    cap["progression"] = progression(gives=150, money=100)
    cap["rules"] = [rule("Dies", [do("Win", text="The bandit captain is beaten. Ashford is safe!")])]
    # 3.8: gear in a chest, herbs to pick, an alchemy table and a merchant
    b.ent("Supply chest", (2.5, 0.05, 19), 180, (1.0, 0.7, 0.6), meshRenderer={"mesh": "Cube", "color": [0.55, 0.36, 0.2, 1]},
          boxCollider=BOX, snap={"offset": 0.35, "align": False},
          rules=[rule("PlayerInteracts", [do("GiveItem", text="Iron sword"), do("GiveItem", text="Leather armour"),
                                          do("ShowMessage", text="Iron sword and leather armour! Press I to wear them.", value=4),
                                          do("Disable")], arg="Open the chest")])
    for k, (x, z) in enumerate([(-6, 12), (6, 8), (-11, -2), (10, -12), (-9, -28), (8, -30)]):
        b.ent("Healing herb %d" % (k + 1), (x, 0.15, z), r.uniform(0, 360), 0.35,
              meshRenderer={"mesh": "Sphere", "color": [0.35, 0.85, 0.4, 1], "emissive": [0.05, 0.25, 0.05], "outline": 1.5,
                            "outlineColor": [0.05, 0.2, 0.05]},
              sphereCollider={"radius": 0.5, "offset": [0, 0, 0], "isTrigger": True},
              rules=[rule("PlayerTouches", [do("GiveItem", text="Healing herb"), do("Destroy")])])
    b.ent("Alchemy table", (-4.5, 0, 25), 90, meshRenderer={"mesh": "Counter", "color": [0.45, 0.35, 0.55, 1]},
          boxCollider={"halfExtents": [1.0, 0.45, 0.33], "offset": [0, 0.45, 0], "isTrigger": False},
          rules=[rule("PlayerInteracts", [do("OpenCrafting", text="Alchemy table")], arg="Make potions", once=False)])
    m = person(b, "Merchant", (5.5, 0.05, 24), -90, kind="Wanderer", radius=0.5)
    m["team"] = "Villagers"
    m["shop"] = {"name": "Merchant", "sells": ["Healing potion", "Antidote", "Swift boots", "Ember ring"], "buysEverything": True, "buys": [],
                 "sellPercent": 50, "limitedStock": False}
    m["interactable"] = interactable("Shop counter", "Merchant", reach=2.6)
    camera(b, (0, 3, 22), (-12, 0, 0), far=600, fov=60)
    b.ent("Game Rules", rules=[
        rule("GameStart", [do("ShowMessage", text="Click: sword   Q: fireball   3: heal   Tab: lock onto a foe   I: bag. Open the chest!", value=7)])])
    teams = [{"name": "Player", "color": [0.35, 0.65, 1.0]}, {"name": "Bandits", "color": [1.0, 0.35, 0.3]},
             {"name": "Wolves", "color": [0.7, 0.55, 0.4]}, {"name": "Villagers", "color": [0.7, 0.9, 0.6], "peaceful": True}]
    env = {"dayNight": True, "timeOfDay": 16.0, "dayLength": 0, "weather": 0, "cloudCover": 0.4, "shadows": True, "shadowDistance": 70,
           "drawSky": True, "clouds": True, "bloom": 0.08, "godRays": 0.6, "contrast": 1.05, "saturation": 1.1, "vignette": 0.25,
           "fogDensity": 0.003, "fogColor": [0.75, 0.78, 0.72]}
    hud = {"title": "ASHFORD FIELDS", "objective": "Drive the bandits out: beat their captain at the end of the road", "compass": True,
           "minimap": True, "health": True, "score": True, "scoreLabel": "Gold", "timer": False, "crosshair": False, "classSelect": False}
    items = [
        {"name": "Iron sword", "category": "Weapons", "price": 60, "color": [0.75, 0.78, 0.85], "slot": "Weapon", "damage": 8,
         "description": "Every hit of yours does 8 more."},
        {"name": "Leather armour", "category": "Armour", "price": 45, "color": [0.55, 0.38, 0.22], "slot": "Body", "armor": 3,
         "bonuses": [["Health", 25]], "description": "Takes 3 off every hit and gives 25 more health."},
        {"name": "Swift boots", "category": "Armour", "price": 80, "color": [0.4, 0.7, 0.95], "slot": "Feet", "speed": 0.2,
         "description": "You move 20% faster."},
        {"name": "Ember ring", "category": "Jewels", "price": 120, "color": [1.0, 0.45, 0.15], "slot": "Ring", "immuneTo": "Burning",
         "bonuses": [["Mana", 20]], "description": "Fire can't set you burning, and 20 more mana."},
        {"name": "Healing herb", "category": "Herbs", "price": 4, "color": [0.35, 0.85, 0.4],
         "description": "Make potions with it at the alchemy table."},
        {"name": "Healing potion", "category": "Potions", "price": 25, "usable": True, "consumed": True, "color": [0.95, 0.25, 0.35],
         "stats": [["Health", 50]], "description": "Restores 50 health."},
        {"name": "Antidote", "category": "Potions", "price": 15, "usable": True, "consumed": True, "color": [0.6, 1.0, 0.5],
         "onUse": [do("CureStatus", target="@player", text="Poison")], "description": "Cures poison (wolves bite with it)."},
    ]
    recipes = [{"result": "Healing potion", "count": 1, "needs": [["Healing herb", 2]], "station": "Alchemy table"},
               {"result": "Antidote", "count": 2, "needs": [["Healing herb", 1]], "station": "Alchemy table"}]
    es = {"Ashford Fields": "Campos de Ashford", "ASHFORD FIELDS": "CAMPOS DE ASHFORD",
          "Drive the bandits out: beat their captain at the end of the road": "Echa a los bandidos: vence a su capitán al final del camino",
          "Click: sword   Q: fireball   3: heal   Tab: lock onto a foe   I: bag. Open the chest!":
              "Clic: espada   Q: bola de fuego   3: curar   Tab: fijar un enemigo   I: bolsa. ¡Abre el cofre!",
          "The bandit captain is beaten. Ashford is safe!": "El capitán bandido ha caído. ¡Ashford está a salvo!",
          "Iron sword and leather armour! Press I to wear them.": "¡Espada de hierro y armadura de cuero! Pulsa I para ponértelas.",
          "Open the chest": "Abrir el cofre", "Make potions": "Hacer pociones", "Merchant": "Mercader", "Gold": "Oro",
          "Iron sword": "Espada de hierro", "Every hit of yours does 8 more.": "Cada golpe tuyo hace 8 más.",
          "Leather armour": "Armadura de cuero", "Takes 3 off every hit and gives 25 more health.": "Quita 3 a cada golpe y da 25 de vida más.",
          "Swift boots": "Botas veloces", "You move 20% faster.": "Te mueves un 20% más rápido.",
          "Ember ring": "Anillo de brasa", "Fire can't set you burning, and 20 more mana.": "El fuego no te quema, y 20 de maná más.",
          "Healing herb": "Hierba curativa", "Make potions with it at the alchemy table.": "Haz pociones con ella en la mesa de alquimia.",
          "Healing potion": "Poción curativa", "Restores 50 health.": "Recupera 50 de vida.",
          "Antidote": "Antídoto", "Cures poison (wolves bite with it).": "Cura el veneno (los lobos muerden con él).",
          "Weapons": "Armas", "Armour": "Armaduras", "Jewels": "Joyas", "Herbs": "Hierbas", "Potions": "Pociones",
          "Sword slash": "Tajo", "Fireball": "Bola de fuego", "Ground slam": "Golpe al suelo", "Heal": "Curar", "Dash": "Embestida",
          "Ice shard": "Fragmento de hielo"}
    b.save("action_rpg", "Ashford Fields", env, hud, extra={"combat": combat_settings(teams), "items": items, "recipes": recipes,
                                                            "translations": {"es": es}})


# =========================================================== LIVING VILLAGE ===
# 3.5 systems together: villagers with a daily routine and shy foxes (brains), a dog that follows you and fights,
# apple trees that grow back (growth), a beast form on T (forms), your own HUD pieces, a save stone and an isometric
# camera rig over a third-person hero.
def village(toon=False):
    b = Builder(55)
    r = b.rng
    GRASS = {"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png", "normalMap": "textures/nature/ground_grass_normal.png",
             "triplanar": True, "triplanarScale": 0.3, "color": [0.9, 1.0, 0.75, 1]}
    BOX = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
    b.ent("Meadow", (0, -0.5, 0), 0, (120, 1, 120), meshRenderer=GRASS, boxCollider=BOX)
    b.ent("Square", (0, 0.02, 0), 0, (14, 0.05, 14), meshRenderer={"mesh": "Cube", "texture": "textures/nature/paving_albedo.png",
          "triplanar": True, "triplanarScale": 0.4, "color": [0.8, 0.74, 0.66, 1]})
    for k in range(70):
        x, z = r.uniform(-55, 55), r.uniform(-55, 55)
        if abs(x) < 26 and abs(z) < 26: continue
        if x > -22 and z > -22 and 0 < x + z < 90: continue   # between the isometric camera and the village
        b.ent("Tree", (x, 0, z), r.uniform(0, 360), r.uniform(0.9, 1.5), meshRenderer={"mesh": "Tree %d" % r.randint(1, 6)})
    # homes and the workshop (the villagers' brains walk to the objects named Home and Work)
    for k, (x, z, yaw) in enumerate([(-14, -10, 90), (-14, 4, 90), (14, -10, -90)]):
        b.shape("Cottage %d" % (k + 1), "Building", (x, 0, z), yaw, {"floors": 1, "width": 6, "depth": 5, "roof": 1, "wallMaterial": 0,
                "wallColor": [0.92, 0.86, 0.74, 1], "windows": 1}, snap=-0.1)
    b.shape("Workshop", "Building", (14, 0, 6), -90, {"floors": 1, "width": 7, "depth": 6, "roof": 2, "wallMaterial": 1,
            "wallColor": [0.7, 0.55, 0.4, 1], "windows": 1}, snap=-0.1)
    b.ent("Home", (-10, 0.05, -3), 0, 0.6, meshRenderer={"mesh": "Cylinder", "color": [0.6, 0.5, 0.4, 1]}, snap={"offset": 0.05, "align": False})
    b.ent("Work", (10, 0.05, 6), 0, 0.6, meshRenderer={"mesh": "Cylinder", "color": [0.5, 0.45, 0.4, 1]}, snap={"offset": 0.05, "align": False})
    for k, (x, z) in enumerate([(-6, -6), (-4, 5), (5, -4)]):
        v = person(b, "Villager %d" % (k + 1), (x, 0.05, z), r.uniform(0, 360), kind="Wanderer")
        v["behaviours"] = []
        v["brain"] = BRAINS["Villager with a day"]()
        v["team"] = "Villagers"
        v.update(CHARACTER_BODY)
    # shy foxes in the meadow
    for k, (x, z) in enumerate([(20, 18), (24, 22), (-22, 20)]):
        b.ent("Fox %d" % (k + 1), (x, 0.05, z), r.uniform(0, 360), 0.011, meshRenderer={"mesh": "models/Fox.glb"}, animator={"clip": "Survey"},
              brain=BRAINS["Shy animal"](), snap={"offset": 0.05, "align": False})
    # apple trees: they grow apples every 25 seconds, pick them, they grow back
    for k, (x, z) in enumerate([(-6, -15), (0, -17), (6, -15)]):
        b.ent("Apple tree %d" % (k + 1), (x, 0, z), r.uniform(0, 360), 1.1, meshRenderer={"mesh": "Tree 1"},
              growth={"kind": "Apple tree", "stage": 1, "progress": 0, "watered": False},
              interactable={"name": "Apple tree", "range": 3.0, "spot": 1.2, "oneAtATime": True, "holdsUser": False, "actions": [
                  {"name": "Pick apples", "duration": 1.2, "anim": "Strike", "effects": [{"action": ACT["Harvest"], "target": "", "text": "", "value": 0}]}]},
              snap={"offset": 0.0, "align": False})
    # a stone that saves the game
    b.ent("Save stone", (3, 0.6, -2), 0, (0.8, 1.2, 0.8), meshRenderer={"mesh": "Rock 2", "color": [0.6, 0.75, 1.0, 1], "emissive": [0.2, 0.35, 0.8]},
          boxCollider=BOX, pointLight={"color": [0.5, 0.7, 1.0], "intensity": 1.2, "range": 5},
          interactable={"name": "Save stone", "range": 2.5, "spot": 1.0, "actions": [
              {"name": "Save the game", "duration": 0.6, "effects": [{"action": ACT["SaveGame"], "target": "", "text": "slot1", "value": 0}]},
              {"name": "Load the saved game", "duration": 0.3, "effects": [{"action": ACT["LoadGame"], "target": "", "text": "slot1", "value": 0}]}]})
    # the hero with a beast form, and a dog that follows
    h = hero(b, (0, 0.1, 4), 180, class_screen=False, cls=0)
    h["tag"] = "Player"
    h["health"] = {"hp": 100, "maxHp": 100}
    h["forms"] = {"playerKeys": True, "list": [{"name": "Beast", "key": "T", "scale": 1.25, "speed": 1.5, "duration": 20, "cooldown": 8,
                                                "effect": "Smoke", "color": [0.45, 0.3, 0.22, 1],
                                                "abilities": [ability("Claws", "Melee", "Mouse Left", 30, 2.0, 0.35)]}]}
    dog = b.ent("Dog", (2, 0.05, 6), 180, 0.013, meshRenderer={"mesh": "models/Fox.glb", "color": [0.55, 0.45, 0.35, 1]}, animator={"clip": "Survey"},
                team="Player", brain=BRAINS["Companion"](), abilities=abilities(ability("Bite", "Melee", "", 8, 1.6, 0.8, anim=""), player_keys=False),
                health={"hp": 80, "maxHp": 80, "destroyOnDeath": False}, snap={"offset": 0.05, "align": False})
    # trouble in the woods: two wolves that hunt anyone
    for k, (x, z) in enumerate([(-30, -30), (-34, -26)]):
        w = enemy(b, "Wolf %d" % (k + 1), (x, 0.1, z), 0, hp=40, tint=(0.4, 0.38, 0.35, 1))
        w["behaviours"] = []
        w["transform"]["scale"] = [0.7, 0.7, 0.7]
        w["team"] = "Wolves"
        w["brain"] = brain(bstate("Roam", "Wander", 1.5, 10, rules=[("SeesFoe", "", 0, 1)]),
                           bstate("Hunt", "Fight", 5.0, rules=[("NoFoe", "", 3, 0), ("HealthBelow", "", 20, 2)]),
                           bstate("Flee", "Flee", 6.0, rules=[("InStateFor", "", 5, 0)]), sight=16)
        w["abilities"] = abilities(ability("Bite", "Melee", "", 8, 1.8, 0.9), player_keys=False)
        w["progression"] = progression(gives=20)
        w.update(CHARACTER_BODY)
    # an isometric camera rig: the hero only moves, the view is the camera's
    cam = camera(b, (12, 14, 16), (-35, 45, 0), far=500, fov=50)
    cam["behaviours"] = [beh("CameraView", setup=False, mode=3, distance=20, height=1.5, angle=35, yaw=45, follow=6)]
    b.ent("Game Rules", rules=[rule("GameStart", [do("ShowMessage", text="T: beast form   E: pick apples, use the save stone   Esc: save / load", value=7)])])
    teams = [{"name": "Player", "color": [0.35, 0.65, 1.0]}, {"name": "Villagers", "color": [0.7, 0.9, 0.6], "peaceful": True},
             {"name": "Wolves", "color": [0.6, 0.55, 0.5]}]
    env = {"dayNight": True, "timeOfDay": 9.0, "dayLength": 240, "weather": 0, "cloudCover": 0.35, "shadows": True, "shadowDistance": 60,
           "drawSky": True, "clouds": True, "bloom": 0.08, "godRays": 0.5, "contrast": 1.05, "saturation": 1.1, "vignette": 0.2}
    hud = {"title": "HOLLOW GLEN", "objective": "Live in the village: pick apples, meet the villagers, keep the wolves away", "compass": False,
           "minimap": True, "health": True, "score": False, "timer": False, "crosshair": False, "classSelect": False,
           "elements": [hud_text("Apples  {item:Apple}", 2, (30, 250), 24), hud_text("Day {day}   {time}", 1, (0, 24), 24),
                        hud_text("{form}", 7, (0, 150), 30, (1, 0.7, 0.4, 1), (0.2, 0.05, 0, 0.6), "")]}
    items = [{"name": "Apple", "description": "Crunchy. Restores a little health.", "category": "Food", "price": 5, "usable": True, "consumed": True,
              "color": [0.85, 0.15, 0.1], "stats": [["Health", 10]]}]
    growth = [growth_def("Apple tree", [stage("Tree 1", 0.5), stage("Tree 1", 0.85), stage("Tree 1", 1.0), stage("Tree 1", 1.0, (1.0, 0.6, 0.55, 1))],
                         25, by_time=True, harvest="Apple", count=3, regrow=2)]
    es = {"Hollow Glen": "Valle Hueco", "HOLLOW GLEN": "VALLE HUECO", "Apples  {item:Apple}": "Manzanas  {item:Apple}",
          "Day {day}   {time}": "Día {day}   {time}",
          "Live in the village: pick apples, meet the villagers, keep the wolves away":
              "Vive en la aldea: recoge manzanas, conoce a los aldeanos, mantén lejos a los lobos",
          "Apple": "Manzana", "Crunchy. Restores a little health.": "Crujiente. Recupera un poco de vida.", "Food": "Comida",
          "Apple tree": "Manzano",
          "T: beast form   E: pick apples, use the save stone   Esc: save / load":
              "T: forma de bestia   E: recoger manzanas, usar la piedra de guardado   Esc: guardar / cargar",
          "Bite": "Mordisco", "Beast": "Bestia", "Save stone": "Piedra de guardado", "Save the game": "Guardar la partida",
          "Load the saved game": "Cargar la partida guardada", "Pick apples": "Recoger manzanas"}
    if toon:   # 3.7: the same village drawn as a cartoon - per-object toon shading and outlines, a colour table, fonts
        for e in b.ents:
            mr = e.get("meshRenderer")
            if not mr or e["name"] in ("Meadow", "Square", "Home", "Work"): continue
            mr["shading"] = 1
            mr["toonBands"] = 3
            mr["outline"] = 1.5 if e["name"].startswith("Tree") or e["name"].startswith("Apple tree") else 2.2
            mr["outlineColor"] = [0.08, 0.06, 0.05]
        for e in b.ents:
            if "shape" in e:
                e.setdefault("meshRenderer", {"mesh": "Cube"})
                e["meshRenderer"].update({"shading": 1, "toonBands": 3, "outline": 2.0, "outlineColor": [0.08, 0.06, 0.05]})
        h["meshRenderer"]["rim"] = 0.35
        h["meshRenderer"]["rimColor"] = [1.0, 0.85, 0.55]
        env.update({"saturation": 1.2, "contrast": 1.08, "bloom": 0.06, "godRays": 0.3, "vignette": 0.12, "lut": "luts/vivid.png",
                    "lutAmount": 0.6, "cloudCover": 0.25})
        hud["title"] = "SUNNY HOLLOW"
        hud["font"] = "fonts/Fredoka.ttf"
        hud["titleFont"] = "fonts/Bangers.ttf"
        es.update({"Sunny Hollow": "Valle Soleado", "SUNNY HOLLOW": "VALLE SOLEADO"})
        b.save("cartoon_village", "Sunny Hollow", env, hud, extra={"combat": combat_settings(teams, lock=False), "items": items, "growth": growth,
                                                                   "translations": {"es": es}})
        return
    b.save("village", "Hollow Glen", env, hud, extra={"combat": combat_settings(teams, lock=False), "items": items, "growth": growth,
                                                      "translations": {"es": es}})


# ================================================================ FARM ===
CROPS = {"Turnip": (20, 35, (0.92, 0.85, 0.95)), "Potato": (30, 70, (0.62, 0.45, 0.28)), "Tomato": (50, 45, (0.85, 0.12, 0.08)),
         "Corn": (40, 60, (0.95, 0.8, 0.25)), "Pumpkin": (90, 260, (0.95, 0.5, 0.1))}


def farm():
    b = Builder(41)
    r = b.rng
    GRASS = {"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png", "normalMap": "textures/nature/ground_grass_normal.png",
             "triplanar": True, "triplanarScale": 0.3, "color": [0.85, 1.0, 0.7, 1]}
    DIRT = {"mesh": "Cube", "texture": "textures/nature/ground_dirt_albedo.png", "normalMap": "textures/nature/ground_dirt_normal.png",
            "triplanar": True, "triplanarScale": 0.5, "color": [0.85, 0.7, 0.55, 1]}
    PATH = {"mesh": "Cube", "texture": "textures/nature/paving_albedo.png", "triplanar": True, "triplanarScale": 0.5, "color": [0.8, 0.72, 0.6, 1]}
    BOX = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
    b.ent("Farmland", (0, -0.5, 0), 0, (120, 1, 120), meshRenderer=GRASS, boxCollider=BOX)
    # the fields: one ready to plant, one to till yourself
    b.ent("Field Soil", (-1, 0.01, -6), 0, (9.4, 0.03, 6.4), meshRenderer=DIRT)
    b.ent("Big Field", (-1, 0, -6), 0, behaviours=[beh("FarmField", setup=False, columns=9, rows=6, tile=1.0, startTilled=False)])
    b.ent("Garden Soil", (7.5, 0.01, -6), 0, (4.4, 0.03, 3.4), meshRenderer=DIRT)
    b.ent("Garden Bed", (7.5, 0, -6), 0, behaviours=[beh("FarmField", setup=False, columns=4, rows=3, tile=1.0, startTilled=True)])
    for k in range(10):
        b.ent("Fence", (-6.2 + k * 2.6, 0, -10.2), 0, meshRenderer={"mesh": "Fence"})
    for k in range(3):
        b.ent("Fence", (-7.0, 0, -8.8 + k * 2.6), 90, meshRenderer={"mesh": "Fence"})
    # scarecrow
    b.ent("Scarecrow Post", (2.8, 0.9, -9.4), 0, (0.12, 1.8, 0.12), meshRenderer={"mesh": "Cylinder", "color": [0.45, 0.32, 0.2, 1]})
    b.ent("Scarecrow Arms", (2.8, 1.35, -9.4), 0, (1.4, 0.08, 0.08), meshRenderer={"mesh": "Cylinder", "color": [0.45, 0.32, 0.2, 1]})
    b.ent("Scarecrow Head", (2.8, 1.95, -9.4), 0, 0.42, meshRenderer={"mesh": "Sphere", "color": [0.9, 0.78, 0.5, 1]})
    b.ent("Scarecrow Hat", (2.8, 2.18, -9.4), 0, (0.6, 0.12, 0.6), meshRenderer={"mesh": "Cylinder", "color": [0.35, 0.25, 0.15, 1]})
    b.ent("Scarecrow Shirt", (2.8, 1.25, -9.4), 0, (0.55, 0.6, 0.25), meshRenderer={"mesh": "Cube", "color": [0.7, 0.25, 0.2, 1]})
    # the farmhouse: sleep there to start a new day
    b.shape("Farmhouse", "Building", (-13, 0, 3), 90, {"floors": 1, "width": 7, "depth": 6, "roof": 1, "wallMaterial": 3,
            "wallColor": [0.9, 0.82, 0.68, 1], "litWindows": 1.0}, interactable=interactable("Sleep spot", "Farmhouse", reach=5.0))
    b.ent("House Path", (-7.5, 0.02, 3), 0, (8, 0.05, 1.8), meshRenderer=PATH)
    b.ent("Front Path", (0, 0.02, 3), 0, (7, 0.05, 1.8), meshRenderer=PATH)
    # the general store: buy seeds, sell what you grow
    b.ent("Store Counter", (10, 0, 4), -90, meshRenderer={"mesh": "Counter", "color": [0.75, 0.55, 0.38, 1]},
          boxCollider={"halfExtents": [1.0, 0.45, 0.33], "offset": [0, 0.45, 0], "isTrigger": False},
          shop={"name": "General Store", "sells": [c + " seeds" for c in CROPS], "buysEverything": True, "buys": [], "sellPercent": 100,
                "limitedStock": False},
          interactable=interactable("Shop counter", "General Store", reach=2.8))
    for (dz) in (-1.2, 1.2):
        b.ent("Stall Post", (10.5, 1.3, 4 + dz), 0, (0.12, 2.6, 0.12), meshRenderer={"mesh": "Cylinder", "color": [0.5, 0.35, 0.22, 1]})
        b.ent("Stall Post", (11.9, 1.3, 4 + dz), 0, (0.12, 2.6, 0.12), meshRenderer={"mesh": "Cylinder", "color": [0.5, 0.35, 0.22, 1]})
    b.ent("Stall Canopy", (11.2, 2.65, 4), (0, 0, -8), (2.2, 0.08, 3.0), meshRenderer={"mesh": "Cube", "color": [0.85, 0.25, 0.2, 1]})
    for i, crop in enumerate(["Pumpkin", "Corn", "Tomato"]):
        b.ent("Crate", (12.6, 0.5, 2.6 + i * 1.2), r.uniform(-8, 8), meshRenderer={"mesh": "Crate"})
        b.ent("Crop " + crop, (12.6, 1.0, 2.6 + i * 1.2), r.uniform(0, 360), 0.7, meshRenderer={"mesh": "Crop %s 3" % crop})
    rosa = person(b, "Rosa", (11.2, 0.05, 4), -90, kind="NPC", lookAtPlayer=True, radius=2.0,
                  lines="Seeds for sale! Step up to the counter and press E.|Pumpkins sell for a fortune, but they take their time.")
    rosa["behaviours"][0]["params"]["name"] = "Rosa"
    # well, pond, trees
    b.ent("Well", (4.5, 0, 3.5), 0, (1.4, 0.9, 1.4), meshRenderer={"mesh": "Cylinder", "texture": "textures/nature/stone_albedo.png",
          "triplanar": True, "triplanarScale": 0.6}, boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": False})
    b.ent("Pond", (-4, 0.06, 13), 0, (10, 1, 6), water={"shallowColor": [0.16, 0.32, 0.3], "deepColor": [0.03, 0.08, 0.1], "clarity": 0.5,
          "waveStrength": 0.5})
    b.ent("Lily Pads", (-6, 0.08, 12), 40, meshRenderer={"mesh": "Lily Pads"})
    for k in range(40):
        a = r.uniform(0, math.tau)
        rr = r.uniform(26, 45)
        b.ent("Tree", (math.cos(a) * rr, 0, math.sin(a) * rr), r.uniform(0, 360), r.uniform(0.9, 1.4), meshRenderer={"mesh": "Tree %d" % r.randint(1, 6)})
    for k in range(20):
        x, z = r.uniform(-20, 20), r.uniform(-20, 20)
        if abs(x) < 9 and abs(z + 4) < 8: continue
        if abs(z - 3) < 2: continue
        b.ent("Bush", (x, 0, z), r.uniform(0, 360), r.uniform(0.6, 1.0), meshRenderer={"mesh": "Bush %d" % r.randint(1, 3)})
    b.ent("Butterflies", (-1, 1.0, -6), particles={"preset": "Falling Leaves"})
    # the neighbour's kitchen garden (just to look at)
    b.ent("Kitchen Garden Soil", (-11.5, 0.01, -6), 0, (4.2, 0.03, 3.2), meshRenderer=DIRT)
    for k in range(12):
        crop = ["Pumpkin", "Corn", "Tomato", "Turnip"][k // 3]
        b.ent("Crop " + crop, (-13 + (k % 4) * 1.0, 0.02, -7 + (k // 4) * 1.0), r.uniform(0, 360), meshRenderer={"mesh": "Crop %s %d" % (crop, 3 if k % 3 else 2)})
    for k in range(2):
        b.ent("Fence", (-12.8 + k * 2.6, 0, -7.9), 0, meshRenderer={"mesh": "Fence"})
    # the farmer
    b.ent("Farmer", (0, 0.1, 1.5), 180, meshRenderer={"mesh": "models/explorer.glb", "color": [0.95, 0.85, 0.75, 1]},
          animator={"clip": "Idle", "blendTime": 0.2}, hair={"style": 1, "strands": 150, "length": 0.28, "color": [0.45, 0.25, 0.12]},
          snap={"offset": 0.05, "align": False},
          behaviours=[beh("TopDownCharacter", faceMouse=False, cameraHeight=8.5, cameraAngle=50, speed=4.0, runSpeed=6.5),
                      beh("Farmer", setup=False)])
    camera(b, (0, 9, 8), (-50, 0, 0), far=400, fov=50)
    b.ent("Game Rules", rules=[
        rule("GameStart", [do("AddScore", value=80)] + [do("GiveItem", text="Turnip seeds")] * 8 + [do("GiveItem", text="Potato seeds")] * 4 +
             [do("ShowMessage", text="1 hoe, 2 watering can, 3+ seeds. Click (or F) on the tile in front of you. Sleep at the farmhouse (E). I: your bag.", value=8)])])
    env = {"dayNight": True, "timeOfDay": 10.5, "dayLength": 14, "weather": 0, "cloudCover": 0.3, "shadows": True, "shadowDistance": 60,
           "drawSky": True, "clouds": True, "bloom": 0.08, "godRays": 0.6, "contrast": 1.05, "saturation": 1.15, "temperature": 0.12,
           "vignette": 0.25, "fogDensity": 0.002, "fogColor": [0.75, 0.8, 0.85], "volumetric": 0.3}
    hud = {"title": "", "objective": "Grow crops and sell them at the store", "compass": False, "minimap": False, "health": False,
           "score": True, "scoreLabel": "Gold", "timer": False, "crosshair": False, "classSelect": False}
    items = []
    for crop, (seed_price, sell_price, color) in CROPS.items():   # seeds and crops are items: the shop takes prices from here
        items.append(item_def(crop + " seeds", "Seeds", seed_price, color=color, description="Plant on tilled soil, then water it every day."))
        items.append(item_def(crop, "Crops", sell_price, usable=True, stats=[("Health", 10)], color=color, description="Fresh from the farm."))
    calendar = {"enabled": True, "daysPerSeason": 28, "seasons": ["Spring", "Summer", "Fall", "Winter"], "wakeUpHour": 6.0,
                "passOutHour": 2.0, "passOutCost": 50}
    b.save("farm", "Sunny Acres", env, hud, extra={"items": items, "calendar": calendar, "growth": crop_growth()})


# ================================================================ LIFE SIM ===
def lifesim():
    b = Builder(51)
    r = b.rng
    GRASS = {"mesh": "Cube", "texture": "textures/nature/ground_grass_albedo.png", "normalMap": "textures/nature/ground_grass_normal.png",
             "triplanar": True, "triplanarScale": 0.3, "color": [0.85, 1.0, 0.75, 1]}
    PATH = {"mesh": "Cube", "texture": "textures/nature/paving_albedo.png", "triplanar": True, "triplanarScale": 0.5, "color": [0.85, 0.82, 0.78, 1]}
    BOX = {"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}
    b.ent("Lawn", (0, -0.5, 0), 0, (90, 1, 90), meshRenderer=GRASS, boxCollider=BOX)
    # floors: wood in the living room and bedroom, tiles in the kitchen and bathroom
    # floor textures made with the Texture creator (Textures window)
    WOOD = {"mesh": "Cube", "roughness": 0.45, "texture": "textures/made/wood_floor.png", "normalMap": "textures/made/wood_floor_normal.png",
            "tiling": [5, 3.5]}
    b.ent("Floor", (0, 0.05, 0), 0, (14.3, 0.1, 10.3), meshRenderer=WOOD, boxCollider=BOX)
    b.ent("Kitchen Tiles", (-3.5, 0.101, -2.5), 0, (7, 0.004, 5), meshRenderer={"mesh": "Cube", "roughness": 0.25, "tiling": [3.5, 2.5],
          "texture": "textures/made/checker_floor.png", "normalMap": "textures/made/checker_floor_normal.png"})
    b.ent("Bathroom Tiles", (5, 0.101, 2.5), 0, (4, 0.004, 5), meshRenderer={"mesh": "Cube", "roughness": 0.25, "tiling": [2, 2.5],
          "texture": "textures/made/bath_tiles.png", "normalMap": "textures/made/bath_tiles_normal.png"})
    WALL = {"mesh": "Cube", "color": [0.93, 0.9, 0.84, 1], "roughness": 0.8}
    H = 2.7
    def wall(x1, z1, x2, z2, gaps=(), color=None):
        horizontal = abs(z1 - z2) < 1e-6
        a, c = (x1, x2) if horizontal else (z1, z2)
        cuts = [a] + [v for g in sorted(gaps) for v in g] + [c]
        for i in range(0, len(cuts), 2):
            s, e = cuts[i], cuts[i + 1]
            if e - s < 0.05: continue
            mid, ln = (s + e) / 2, e - s
            pos = (mid, 0.1 + H / 2, z1) if horizontal else (x1, 0.1 + H / 2, mid)
            sc = (ln, H, 0.15) if horizontal else (0.15, H, ln)
            b.ent("Wall", pos, 0, sc, tag="Wall", meshRenderer=dict(WALL, color=color or WALL["color"]), boxCollider=BOX)
        for (g0, g1) in gaps:   # a lintel over each door
            mid = (g0 + g1) / 2
            pos = (mid, 0.1 + H - 0.25, z1) if horizontal else (x1, 0.1 + H - 0.25, mid)
            sc = (g1 - g0, 0.5, 0.15) if horizontal else (0.15, 0.5, g1 - g0)
            b.ent("Wall", pos, 0, sc, tag="Wall", meshRenderer=dict(WALL, color=color or WALL["color"]), boxCollider=BOX)
    wall(-7, -5, 7, -5)                                   # north
    wall(-7, 5, 7, 5, gaps=[(-3.6, -2.4)])                # south, front door
    wall(-7, -5, -7, 5)                                   # west
    wall(7, -5, 7, 5)                                     # east
    wall(-7, 0, 0, 0, gaps=[(-4.6, -2.4)], color=[0.95, 0.88, 0.7, 1])   # kitchen / living room (wide opening)
    wall(0, -5, 0, 0)                                     # kitchen / bedroom
    wall(0, 0, 7, 0, gaps=[(1.0, 2.1)], color=[0.78, 0.84, 0.92, 1])       # bedroom door
    wall(3, 0, 3, 5, gaps=[(0.6, 1.7)], color=[0.8, 0.9, 0.92, 1])         # bathroom door
    def obj(name, mesh, pos, yaw, kind, half, extra=(), color=None, label=""):
        mr = {"mesh": mesh}
        if color: mr["color"] = color
        it = interactable(kind, label)
        it["actions"] += list(extra)
        return b.ent(name, (pos[0], 0.1, pos[1]), yaw, meshRenderer=mr,
                     boxCollider={"halfExtents": list(half), "offset": [0, half[1], 0], "isTrigger": False}, interactable=it)
    K = {k: k for k in PRESETS}
    EAT = iact("Eat at the table", [("Hunger", 25), ("Social", 5)], 5, 4)
    # kitchen
    obj("Fridge", "Fridge", (-6.4, -4.45), 180, K["Fridge"], (0.38, 0.95, 0.36))
    obj("Stove", "Stove", (-5.3, -4.55), 180, K["Stove"], (0.38, 0.46, 0.33))
    obj("Kitchen Sink", "Counter", (-3.6, -4.55), 180, K["Sink"], (1.0, 0.46, 0.34), label="Sink")
    b.ent("Dining Table", (-3.4, 0.1, -2.0), 0, meshRenderer={"mesh": "Table"}, boxCollider={"halfExtents": [0.7, 0.38, 0.45], "offset": [0, 0.38, 0], "isTrigger": False})
    obj("Chair", "Chair", (-4.45, -2.0), -90, K["Chair"], (0.23, 0.45, 0.23), extra=[EAT])
    obj("Chair", "Chair", (-2.35, -2.0), 90, K["Chair"], (0.23, 0.45, 0.23), extra=[EAT])
    # living room
    obj("Sofa", "Sofa", (-6.35, 2.6), -90, K["Sofa"], (1.0, 0.45, 0.45))
    obj("TV", "TV", (-2.4, 2.6), 90, K["TV"], (0.8, 0.6, 0.25))
    obj("Bookshelf", "Bookshelf", (-5.6, 0.32), 180, K["Bookshelf"], (0.5, 1.0, 0.18))
    obj("Plant", "Plant pot", (-6.5, 4.5), 0, K["Plant"], (0.2, 0.3, 0.2))
    # bedroom
    obj("Bed", "Bed", (5.2, -3.85), 180, K["Bed"], (0.75, 0.45, 1.05))
    obj("Computer Desk", "Desk", (1.6, -4.55), 180, K["Computer"], (0.65, 0.4, 0.33), label="Computer")
    obj("Plant", "Plant pot", (6.4, -0.6), 0, K["Plant"], (0.2, 0.3, 0.2))
    b.ent("Bedroom Shelf", (3.4, 0.1, -4.75), 180, meshRenderer={"mesh": "Bookshelf"},
          boxCollider={"halfExtents": [0.5, 1.0, 0.18], "offset": [0, 1.0, 0], "isTrigger": False},
          interactable=interactable("Bookshelf"))
    # bathroom
    obj("Toilet", "Toilet", (3.7, 4.55), 0, K["Toilet"], (0.22, 0.4, 0.3))
    obj("Shower", "Shower", (6.4, 4.4), 0, K["Shower"], (0.5, 0.05, 0.5))
    obj("Bathroom Sink", "Counter", (6.55, 1.6), 90, K["Sink"], (1.0, 0.46, 0.34), label="Sink", color=[0.9, 0.92, 0.95, 1])
    # lights in every room
    for (x, z, c) in [(-3.5, -2.5, [1.0, 0.92, 0.8]), (-3.5, 2.5, [1.0, 0.85, 0.7]), (3.5, -2.5, [1.0, 0.85, 0.7]), (5, 2.5, [0.9, 0.95, 1.0]),
                      (1.5, 2.5, [1.0, 0.9, 0.75])]:
        b.ent("Ceiling Light", (x, 2.5, z), 0, pointLight={"color": c, "intensity": 2.2, "range": 6.5})
    # outside: path, fence, trees, a mailbox
    b.ent("Garden Path", (-3, 0.02, 9), 0, (1.6, 0.05, 8), meshRenderer=PATH)
    b.ent("Sidewalk", (0, 0.02, 13.5), 0, (40, 0.05, 2.4), meshRenderer=PATH)
    for k in range(14):
        x = -17 + k * 2.6
        if abs(x + 3) < 1.6: continue
        b.ent("Fence", (x, 0, 12), 0, meshRenderer={"mesh": "Fence"})
    b.ent("Mailbox", (-1.6, 0.6, 11.6), 0, (0.3, 0.35, 0.5), meshRenderer={"mesh": "Cube", "color": [0.2, 0.35, 0.7, 1]})
    b.ent("Mailbox Post", (-1.6, 0.3, 11.6), 0, (0.08, 0.6, 0.08), meshRenderer={"mesh": "Cylinder", "color": [0.4, 0.3, 0.2, 1]})
    for k in range(24):
        a = r.uniform(0, math.tau)
        rr = r.uniform(14, 30)
        x, z = math.cos(a) * rr, math.sin(a) * rr
        if abs(x) < 9 and z > 10 and z < 16: continue
        b.ent("Tree", (x, 0, z), r.uniform(0, 360), r.uniform(0.9, 1.3), meshRenderer={"mesh": "Tree %d" % r.randint(1, 6)})
    for (x, z) in [(-8.5, 6), (-6, 6.5), (1, 6.4), (5, 6.5), (8.5, 3), (8.4, -2), (-8.6, -3)]:
        b.ent("Bush", (x, 0, z), r.uniform(0, 360), r.uniform(0.6, 0.9), meshRenderer={"mesh": "Bush %d" % r.randint(1, 3)})
    # the people
    b.ent("Alex", (-3.2, 0.15, 3.2), 200, meshRenderer={"mesh": "models/explorer.glb", "color": [0.9, 0.85, 1.0, 1]},
          animator={"clip": "Idle", "blendTime": 0.25}, hair={"style": 1, "strands": 150, "length": 0.26, "color": [0.15, 0.09, 0.05]},
          behaviours=[beh("SimPlayer", money=500, cameraDistance=13)], stats=needs(r, player=True), interactable=interactable("Person", "Alex"))
    b.ent("Mia", (-2.6, 0.15, -1.0), 30, meshRenderer={"mesh": "models/explorer.glb", "color": [1.0, 0.8, 0.75, 1]},
          animator={"clip": "Idle", "blendTime": 0.25}, hair={"style": 2, "strands": 150, "length": 0.45, "color": [0.55, 0.3, 0.15]},
          behaviours=[beh("SimResident")], stats=needs(r), interactable=interactable("Person", "Mia"))
    camera(b, (8, 12, 12), (-48, 45, 0), far=400, fov=45)
    b.ent("Game Rules", rules=[
        rule("GameStart", [do("ShowMessage", text="Click the floor to walk, click furniture or Mia to do things. Q / E turn the camera.", value=7)])])
    env = {"dayNight": True, "timeOfDay": 8.0, "dayLength": 24, "weather": 0, "cloudCover": 0.3, "shadows": True, "shadowDistance": 50,
           "drawSky": True, "clouds": True, "bloom": 0.06, "godRays": 0.3, "contrast": 1.05, "saturation": 1.1, "temperature": 0.08,
           "vignette": 0.2, "fogDensity": 0.002, "fogColor": [0.75, 0.8, 0.85], "volumetric": 0.2, "ssao": True}
    hud = {"title": "", "objective": "", "compass": False, "minimap": False, "health": False,
           "score": True, "scoreLabel": "$", "timer": False, "crosshair": False, "classSelect": False}
    b.save("lifesim", "Maple Street", env, hud, extra={"calendar": {"enabled": True, "daysPerSeason": 7,
                                                                 "seasons": ["Spring", "Summer", "Fall", "Winter"], "wakeUpHour": 7.0,
                                                                 "passOutHour": -1.0, "passOutCost": 0}})


TEMPLATES = [
    ("blank", blank, "Blank", "En blanco", "Nothing at all: just the sky. Start from zero and add everything yourself from the Library.",
     "Nada de nada: solo el cielo. Empieza desde cero y agrega todo tú mismo desde la Biblioteca.", ["3D", "2D"]),
    ("open_world", open_world, "Open world", "Mundo abierto",
     "A whole island: a town with streets, shops and traffic, cars and a horse, people, bandits, day/night, weather, ocean and mountains. "
     "Pick a class and hunt for 5 relics.",
     "Una isla entera: pueblo con calles, tiendas y tráfico, carros y un caballo, gente, bandidos, día/noche, clima, mar y montañas. "
     "Elige una clase y busca 5 reliquias.", ["3D", "Third person"]),
    ("adventure", adventure, "3D adventure", "Aventura 3D",
     "Jungle ruins with a hero who climbs, glides and fights. Collect the relics to open the temple.",
     "Ruinas en la jungla con un héroe que escala, planea y pelea. Junta las reliquias para abrir el templo.", ["3D", "Third person"]),
    ("village", village, "Living village", "Pueblo vivo",
     "Villagers with a daily routine and shy foxes (AI brains), a dog that follows you and fights, apple trees that grow back, a "
     "beast form on T, your own HUD pieces, a stone that saves the game and an isometric camera rig.",
     "Aldeanos con rutina diaria y zorros tímidos (cerebros de IA), un perro que te sigue y pelea, manzanos que vuelven a dar fruto, "
     "una forma de bestia con T, tus propias piezas de HUD, una piedra que guarda la partida y una cámara isométrica.",
     ["3D", "Life sim", "Third person"]),
    ("cartoon_village", lambda: village(toon=True), "Cartoon village", "Pueblo de caricatura",
     "The living village drawn as a cartoon: every character, house and tree has toon shading and an ink outline, the hero a warm "
     "rim light, a vivid colour table and rounded fonts. Shows how to mix styles object by object (World > Art style, Looks > Shading).",
     "El pueblo vivo dibujado como caricatura: cada personaje, casa y árbol tiene sombreado toon y contorno de tinta, el héroe una luz "
     "de borde cálida, una tabla de color viva y letras redondeadas. Muestra cómo mezclar estilos objeto por objeto (Mundo > Estilo artístico, "
     "Apariencia > Sombreado).", ["3D", "Stylized", "Third person"]),
    ("action_rpg", action_rpg, "Action RPG", "RPG de acción",
     "Fight in real time with abilities on keys (sword, fireball, heal...), mana, levels that unlock new abilities, lock-on (Tab), "
     "weaknesses, and four teams: your knights, bandits, wolves that attack everyone and peaceful villagers.",
     "Pelea en tiempo real con habilidades en teclas (espada, bola de fuego, curar...), maná, niveles que desbloquean habilidades, "
     "fijar objetivo (Tab), debilidades y cuatro equipos: tus caballeros, bandidos, lobos que atacan a todos y aldeanos pacíficos.",
     ["3D", "RPG", "Third person"]),
    ("rpg", rpg, "Turn-based RPG", "RPG por turnos",
     "Walk into monsters to fight them in turns, like Final Fantasy: attack, skills, items, defend or run. Win experience, levels, gold "
     "and items, and beat the golem in the ruins.",
     "Choca con monstruos para pelear por turnos, como Final Fantasy: atacar, habilidades, objetos, defender o huir. Gana experiencia, "
     "niveles, oro y objetos, y vence al gólem de las ruinas.", ["3D", "RPG"]),
    ("hd2d", hd2d, "Pixel art in 3D (HD-2D)", "Pixel art en 3D (HD-2D)",
     "Pixel-art characters in a lit 3D diorama with tilt-shift blur, like Octopath Traveler: a village at dusk, people to talk to "
     "and a quest.",
     "Personajes en pixel art en un diorama 3D con desenfoque tilt-shift, como Octopath Traveler: un pueblo al atardecer, gente "
     "con quien hablar y una misión.", ["3D", "2.5D", "Pixel art"]),
    ("farm", farm, "Farm life", "Vida de granja",
     "Till, plant, water and harvest like Stardew Valley: five crops, seasons, a store to buy seeds and sell your harvest, and a bed "
     "to start a new day.",
     "Ara, siembra, riega y cosecha como en Stardew Valley: cinco cultivos, estaciones, una tienda para comprar semillas y vender la "
     "cosecha, y una cama para empezar un nuevo día.", ["3D", "Farming"]),
    ("lifesim", lifesim, "Life sim", "Simulador de vida",
     "A house like The Sims: click to walk and use things, keep your sim's needs up (hunger, energy, fun, social, hygiene, bladder), "
     "work for money and chat with Mia, who lives her own life. Walls cut away.",
     "Una casa como en Los Sims: haz clic para caminar y usar cosas, cuida las necesidades de tu sim (hambre, energía, diversión, "
     "social, higiene, vejiga), trabaja para ganar dinero y habla con Mia, que vive su propia vida. Las paredes se recortan.",
     ["3D", "Life sim"]),
    ("fighting", fighting, "Versus fighting (2.5D)", "Peleas versus (2.5D)",
     "Two fighters seen from the side like Street Fighter or Mortal Kombat: punches, kicks, blocks, a special move, rounds and "
     "a computer opponent (or a second player).",
     "Dos peleadores vistos de lado como Street Fighter o Mortal Kombat: golpes, patadas, bloqueos, un especial, rondas y un rival "
     "de la computadora (o un segundo jugador).", ["3D", "2.5D"]),
    ("fps", fps, "First-person shooter", "Disparos en primera persona",
     "A guarded compound at dusk: guards, turrets, explosive barrels, a keycard and a locked lab.",
     "Un complejo vigilado al atardecer: guardias, torretas, barriles explosivos, una tarjeta y un laboratorio cerrado.", ["3D", "First person"]),
    ("platformer_2d", platformer, "2D platformer", "Plataformas 2D",
     "Jump across platforms, collect coins, dodge spike balls and reach the flag.",
     "Salta entre plataformas, junta monedas, esquiva las bolas de púas y llega a la bandera.", ["2D"]),
    ("topdown", topdown, "Top-down shooter", "Disparos desde arriba",
     "Survive waves of zombies in an arena. The character aims at the mouse.",
     "Sobrevive a oleadas de zombis en una arena. El personaje apunta con el ratón.", ["3D", "Top-down"]),
    ("racing", racing, "Racing", "Carreras",
     "A coastal circuit with rival cars, laps, a finish line and ramps.",
     "Un circuito junto al mar con carros rivales, vueltas, meta y rampas.", ["3D", "Vehicles"]),
    ("sandbox", sandbox, "Physics sandbox", "Sandbox de física",
     "Crates, towers, walls and barrels to blow up, ramps and cars. No goal, just fun.",
     "Cajas, torres, muros y barriles para volar en pedazos, rampas y carros. Sin meta, solo diversión.", ["3D", "Physics"]),
    ("empty_3d", empty3d, "Empty 3D", "3D vacío", "Just ground, sky and a hero. Build anything.",
     "Solo suelo, cielo y un héroe. Construye lo que quieras.", ["3D"]),
    ("empty_2d", empty2d, "Empty 2D", "2D vacío", "A side-view level with a player. Build anything.",
     "Un nivel de vista lateral con un jugador. Construye lo que quieras.", ["2D"]),
]

if __name__ == "__main__":
    os.makedirs(ROOT, exist_ok=True)
    index = []
    for tid, fn, en, es, den, des, tags in TEMPLATES:
        fn()
        index.append({"id": tid, "name": {"en": en, "es": es}, "description": {"en": den, "es": des}, "tags": tags,
                      "scene": "templates/%s/scene.json" % tid, "thumbnail": "templates/%s/thumb.png" % tid})
    with open(os.path.join(ROOT, "templates.json"), "w") as f:
        json.dump(index, f, indent=1, ensure_ascii=False)
    print("wrote", len(index), "templates")
