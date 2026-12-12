"""Builds the editor's object library (assets/library/library.json).

Every library item is an ordinary object (the same JSON a scene uses), so anything placed from the library
can be edited, duplicated or saved back to the library as your own item. Run:  python3 tools/make_library.py
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(__file__))
from make_templates import beh, rule, do, interactable, needs, stat, ability, abilities, ABILITIES, resist, progression, BRAINS, ACT, CHARACTER_BODY   # noqa: E402
import random

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "library", "library.json")
items = []


def E(name, rot=(0, 0, 0), scale=(1, 1, 1), **comps):
    if isinstance(rot, (int, float)): rot = (0, rot, 0)
    if isinstance(scale, (int, float)): scale = (scale, scale, scale)
    e = {"name": name, "transform": {"position": [0, 0, 0], "rotation": list(rot), "scale": list(scale)}}
    for k, v in comps.items():
        if v is not None: e[k] = v
    return e


def item(iid, en, es, cat, icon, entity, ground=True, mode="3d", tip_en="", tip_es=""):
    items.append({"id": iid, "name": {"en": en, "es": es}, "category": cat, "icon": icon, "entity": entity, "ground": ground,
                  "mode": mode, "tip": {"en": tip_en, "es": tip_es}})


def shape(name, kind, params=None, **comps):
    e = E(name, **comps)
    e["shape"] = {"type": kind, "params": params or {}}
    return e


EXPLORER = {"mesh": "models/explorer.glb"}
ANIM = {"clip": "Idle", "blendTime": 0.2}
STONE = {"texture": "textures/nature/stone_albedo.png", "normalMap": "textures/nature/stone_normal.png", "triplanar": True, "triplanarScale": 0.35}

# ----------------------------------------------------------------- characters ---
item("hero", "Hero (third person)", "Héroe (tercera persona)", "Characters", "person",
     E("Hero", meshRenderer=EXPLORER, animator=ANIM, behaviours=[beh("ThirdPersonCharacter")],
       hair={"style": 1, "strands": 160, "length": 0.3, "color": [0.1, 0.06, 0.035]}),
     tip_en="Walks, runs, climbs, glides, swims, fights, drives and rides.",
     tip_es="Camina, corre, escala, planea, nada, pelea, maneja y monta.")
item("fps_player", "First-person player", "Jugador en primera persona", "Characters", "crosshairs",
     E("Player", tag="Player", behaviours=[beh("FirstPersonCharacter")], health={"hp": 100, "maxHp": 100}, abilities=abilities("Rifle")),
     tip_en="Mouse to look, shoots with the left button.", tip_es="El ratón mira, dispara con el botón izquierdo.")
item("topdown_player", "Top-down player", "Jugador visto desde arriba", "Characters", "arrows-up-down-left-right",
     E("Player", meshRenderer=EXPLORER, animator=ANIM, behaviours=[beh("TopDownCharacter")], abilities=abilities("Rifle")))
item("villager", "Villager (talks)", "Aldeano (habla)", "Characters", "comments",
     E("Villager", meshRenderer={"mesh": "models/explorer.glb", "color": [0.7, 0.8, 1.0, 1]}, animator=ANIM,
       behaviours=[beh("NPC", name="Villager", lines="Hello!|Nice weather today.")],
       hair={"style": 2, "strands": 120, "length": 0.2, "color": [0.55, 0.36, 0.18]}),
     tip_en="Press E nearby to talk. Write the lines in its behaviour.", tip_es="Pulsa E cerca para hablar. Escribe sus frases en su comportamiento.")
item("pedestrian", "Pedestrian", "Peatón", "Characters", "person-walking",
     E("Pedestrian", meshRenderer={"mesh": "models/explorer.glb", "color": [0.9, 0.8, 0.7, 1]}, animator=ANIM, behaviours=[beh("Pedestrian")],
       hair={"style": 0, "strands": 100, "length": 0.14, "color": [0.05, 0.04, 0.035]}))
item("horse", "Horse (ride it)", "Caballo (para montar)", "Characters", "horse",
     E("Horse", meshRenderer={"mesh": "models/horse.glb"}, animator=ANIM, behaviours=[beh("Mount")]),
     tip_en="Walk up and press F to ride.", tip_es="Acércate y pulsa F para montar.")
item("fox", "Wild animal", "Animal salvaje", "Characters", "paw",
     E("Fox", scale=0.011, meshRenderer={"mesh": "models/Fox.glb"}, animator={"clip": "Survey"}, behaviours=[beh("Wanderer", setup=False)]))

# -------------------------------------------------------------------- enemies ---
item("enemy", "Enemy", "Enemigo", "Enemies", "skull",
     E("Enemy", meshRenderer={"mesh": "models/explorer.glb", "color": [0.55, 0.32, 0.28, 1]}, animator=ANIM, behaviours=[beh("Enemy")],
       health={"hp": 60, "maxHp": 60, "destroyOnDeath": True, "deathEffect": "Dust"}),
     tip_en="Patrols, chases and attacks the player.", tip_es="Patrulla, persigue y ataca al jugador.")
item("zombie", "Zombie", "Zombi", "Enemies", "ghost",
     E("Zombie", meshRenderer={"mesh": "models/explorer.glb", "color": [0.45, 0.6, 0.4, 1]}, animator=ANIM,
       behaviours=[beh("Enemy", walkSpeed=0.8, chaseSpeed=2.6, sightRange=25, damage=12)],
       health={"hp": 40, "maxHp": 40, "destroyOnDeath": True, "scoreOnDeath": 1, "deathEffect": "Dust"}))
item("turret", "Turret", "Torreta", "Enemies", "tower-observation",
     E("Turret", scale=(1, 1.6, 1), meshRenderer={"mesh": "Cylinder", "color": [0.3, 0.32, 0.35, 1], "metallic": 0.8, "roughness": 0.35},
       behaviours=[beh("Turret")], health={"hp": 80, "maxHp": 80, "destroyOnDeath": True, "deathEffect": "Smoke"},
       snap={"offset": 0.8, "align": False}))
# -------------------------------------------------------------- 3.5: brains, growth, saving ---
item("villager_day", "Villager (daily routine)", "Aldeano (rutina diaria)", "Characters", "users",
     E("Villager", team="Villagers", meshRenderer={"mesh": "models/explorer.glb", "color": [0.85, 0.75, 0.6, 1]}, animator=ANIM,
       brain=BRAINS["Villager with a day"](), **CHARACTER_BODY),
     tip_en="At Home at night, at Work by day: put objects named Home and Work in the level.",
     tip_es="En Casa de noche, en el Trabajo de día: pon objetos llamados Home y Work en el nivel.")
item("shy_fox", "Shy fox", "Zorro tímido", "Characters", "paw",
     E("Fox", scale=0.011, meshRenderer={"mesh": "models/Fox.glb"}, animator={"clip": "Survey"}, brain=BRAINS["Shy animal"]()),
     tip_en="Grazes and runs away when you come close (a brain).", tip_es="Pasta y escapa cuando te acercas (un cerebro).")
item("companion", "Companion", "Compañero", "Characters", "shield-halved",
     E("Companion", team="Player", meshRenderer={"mesh": "models/explorer.glb", "color": [0.5, 0.7, 0.95, 1]}, animator=ANIM,
       brain=BRAINS["Companion"](), abilities=abilities(dict(ABILITIES["Sword slash"](), key="", damage=12, cooldown=0.9), player_keys=False),
       health={"hp": 90, "maxHp": 90, "destroyOnDeath": False}, **CHARACTER_BODY),
     tip_en="Follows you and fights your foes.", tip_es="Te sigue y pelea con tus enemigos.")
item("save_stone", "Save stone", "Piedra de guardado", "Logic", "floppy-disk",
     E("Save stone", scale=(0.8, 1.2, 0.8), meshRenderer={"mesh": "Rock 2", "color": [0.6, 0.75, 1.0, 1], "emissive": [0.2, 0.35, 0.8]},
       boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
       interactable={"name": "Save stone", "range": 2.5, "spot": 1.0, "actions": [
           {"name": "Save the game", "duration": 0.6, "effects": [{"action": ACT["SaveGame"], "target": "", "text": "slot1", "value": 0}]},
           {"name": "Load the saved game", "duration": 0.3, "effects": [{"action": ACT["LoadGame"], "target": "", "text": "slot1", "value": 0}]}]},
       snap={"offset": 0.6, "align": False}),
     tip_en="E: save or load the game.", tip_es="E: guardar o cargar la partida.")
# 3.8: crafting stations and things to pick up
for iid, en, es, station, col, mesh in [("workbench", "Workbench", "Banco de trabajo", "Workbench", [0.6, 0.45, 0.3, 1], "Counter"),
                                        ("alchemy_table", "Alchemy table", "Mesa de alquimia", "Alchemy table", [0.45, 0.35, 0.55, 1], "Counter"),
                                        ("forge", "Forge", "Forja", "Forge", [0.35, 0.33, 0.32, 1], "Cube")]:
    item(iid, en, es, "Logic", "hammer",
         E(en, scale=(1, 1, 1) if mesh == "Counter" else (1.4, 1.0, 1.0), meshRenderer={"mesh": mesh, "color": col},
           boxCollider={"halfExtents": [0.5, 0.5, 0.5] if mesh == "Cube" else [1.0, 0.45, 0.33], "offset": [0, 0.5 if mesh == "Cube" else 0.45, 0],
                        "isTrigger": False},
           interactable={"name": en, "range": 2.6, "spot": 0.9, "actions": [
               {"name": "Craft", "duration": 0.0, "effects": [{"action": ACT["OpenCrafting"], "target": "", "text": station, "value": 0}]}]},
           snap={"offset": 0.5 if mesh == "Cube" else 0.0, "align": False}),
         tip_en="E: make things with the recipes of this station (Game data > Crafting, station \"%s\")." % station,
         tip_es="E: fabrica cosas con las recetas de esta estación (Datos del juego > Crafteo, estación \"%s\")." % station)
item("herb_pickup", "Herb to pick", "Hierba para recoger", "Logic", "leaf",
     E("Healing herb", scale=(0.35, 0.35, 0.35), meshRenderer={"mesh": "Sphere", "color": [0.35, 0.85, 0.4, 1], "emissive": [0.05, 0.25, 0.05],
                                                             "outline": 1.5, "outlineColor": [0.05, 0.2, 0.05]},
       sphereCollider={"radius": 0.5, "offset": [0, 0, 0], "isTrigger": True},
       rules=[rule("PlayerTouches", [do("GiveItem", text="Healing herb"), do("Destroy")])],
       snap={"offset": 0.15, "align": False}),
     tip_en="Walk into it: one Healing herb in the bag (change the item in its rule).",
     tip_es="Camina hacia ella: una Healing herb en la bolsa (cambia el objeto en su regla).")
item("poison_trap", "Poison cloud", "Nube venenosa", "Logic", "skull",
     E("Poison cloud", scale=(3, 1, 3), particles={"preset": "Mist", "rate": 30, "startColor": [0.5, 1.0, 0.4, 0.5], "endColor": [0.3, 0.8, 0.2, 0.0], "spawnBox": [1.2, 0.3, 1.2]},
       boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": True},
       rules=[rule("PlayerTouches", [do("GiveStatus", target="@player", text="Poison", value=0.0)], once=False)],
       snap={"offset": 0.0, "align": False}),
     tip_en="Poisons whoever walks in (a status effect, Game data > Status effects).",
     tip_es="Envenena a quien entra (un estado alterado, Datos del juego > Estados alterados).")
FOE = {"hp": 50, "maxHp": 50, "destroyOnDeath": True, "deathEffect": "Dust", "invulnerableTime": 0.25}
item("archer", "Archer", "Arquero", "Enemies", "crosshairs",
     E("Archer", meshRenderer={"mesh": "models/explorer.glb", "color": [0.75, 0.55, 0.25, 1]}, animator=ANIM,
       behaviours=[beh("Enemy", sightRange=22, chaseSpeed=3.0)], health=dict(FOE, hp=40, maxHp=40),
       abilities=abilities(dict(ABILITIES["Bow"](), key="", damage=10, cooldown=1.8, range=22), player_keys=False), progression=progression(gives=30, money=10)),
     tip_en="Keeps its distance and shoots arrows. Its bow is in Abilities.", tip_es="Guarda distancia y dispara flechas. Su arco está en Habilidades.")
item("fire_mage", "Fire mage", "Mago de fuego", "Enemies", "fire",
     E("Fire mage", meshRenderer={"mesh": "models/explorer.glb", "color": [0.8, 0.35, 0.2, 1], "emissive": [0.3, 0.06, 0.0]}, animator=ANIM,
       behaviours=[beh("Enemy", sightRange=20, chaseSpeed=3.2)], health=dict(FOE, hp=60, maxHp=60),
       abilities=abilities(dict(ABILITIES["Fireball"](), key="", damage=15, cooldown=2.2, costStat=""), dict(ABILITIES["Heal"](), key="", costStat="", cooldown=8),
                           player_keys=False),
       resistances=resist(Fire=-1.0, Ice=2.0), progression=progression(gives=40, money=15)),
     tip_en="Throws fireballs and heals itself. Fire heals it, ice hurts it twice as much.",
     tip_es="Lanza bolas de fuego y se cura. El fuego lo cura, el hielo le hace el doble.")
item("ally_knight", "Ally knight", "Caballero aliado", "Characters", "shield-halved",
     E("Knight", tag="Ally", team="Player", meshRenderer={"mesh": "models/explorer.glb", "color": [0.35, 0.5, 0.95, 1]}, animator=ANIM,
       behaviours=[beh("Enemy", sightRange=16, chaseSpeed=4.2, patrolRadius=2)], health=dict(FOE, hp=90, maxHp=90),
       abilities=abilities(dict(ABILITIES["Sword slash"](), key="", damage=12, cooldown=0.9), player_keys=False)),
     tip_en="Fights for your team: chases and hits your foes.", tip_es="Pelea por tu equipo: persigue y golpea a tus enemigos.")
item("training_dummy", "Training dummy", "Muñeco de práctica", "Enemies", "hand-fist",
     E("Training dummy", tag="Enemy", scale=(0.6, 1.8, 0.6), meshRenderer={"mesh": "Cylinder", "color": [0.75, 0.6, 0.4, 1]},
       boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
       health={"hp": 9999, "maxHp": 9999, "destroyOnDeath": False, "invulnerableTime": 0.0}, snap={"offset": 0.9, "align": False}),
     tip_en="Takes hits forever: try abilities, weaknesses and damage numbers on it.",
     tip_es="Aguanta golpes para siempre: prueba habilidades, debilidades y números de daño.")
item("spikes", "Damage zone", "Zona de daño", "Enemies", "triangle-exclamation",
     E("Spikes", scale=(3, 0.4, 3), meshRenderer={"mesh": "Cube", "color": [0.6, 0.15, 0.1, 1], "emissive": [0.6, 0.05, 0.0]},
       behaviours=[beh("DamageZone")]),
     tip_en="Lava, spikes, poison: hurts whoever stands in it.", tip_es="Lava, púas, veneno: daña a quien la pise.")

# ------------------------------------------------------------------- vehicles ---
for iid, en, es, body, paint in [("car", "Car (drivable)", "Carro (manejable)", 0, [0.75, 0.08, 0.06, 1]),
                                 ("sports_car", "Sports car", "Carro deportivo", 2, [0.95, 0.65, 0.08, 1]),
                                 ("pickup", "Pickup truck", "Camioneta", 3, [0.2, 0.3, 0.5, 1]),
                                 ("van", "Van", "Furgoneta", 4, [0.9, 0.9, 0.88, 1])]:
    item(iid, en, es, "Vehicles", "car", shape(en.split(" (")[0], "Car", {"body": body, "paint": paint}, behaviours=[beh("Vehicle")]),
         tip_en="Walk up and press F to drive.", tip_es="Acércate y pulsa F para manejar.")
item("traffic_car", "Traffic car (follows a route)", "Carro de tráfico (sigue una ruta)", "Vehicles", "route",
     shape("Traffic Car", "Car", {"body": 1, "paint": [0.1, 0.45, 0.3, 1]}, rigidBody={"type": 2},
           behaviours=[beh("FollowRoute", setup=False, route="Route A", speed=8)]),
     tip_en="Add 'Route point' objects named Route A 1, Route A 2...", tip_es="Agrega objetos 'Punto de ruta' llamados Route A 1, Route A 2...")
item("parked_car", "Parked car", "Carro estacionado", "Vehicles", "car-side" if False else "car",
     shape("Parked Car", "Car", {"body": 0, "paint": [0.15, 0.15, 0.16, 1]}))

# ------------------------------------------------------------------ buildings ---
item("house", "House", "Casa", "Buildings", "house",
     shape("House", "Building", {"floors": 1, "width": 9, "depth": 8, "roof": 1, "wallColor": [0.96, 0.9, 0.72, 1]}),
     tip_en="Change floors, size, walls, roof and windows in Details.", tip_es="Cambia pisos, tamaño, paredes, techo y ventanas en Detalles.")
item("shop", "Shop", "Tienda", "Buildings", "store",
     shape("Shop", "Building", {"floors": 2, "width": 11, "depth": 10, "roof": 3, "shopFront": True, "wallMaterial": 1,
                                "wallColor": [0.75, 0.4, 0.3, 1]}))
item("apartments", "Apartment block", "Edificio de apartamentos", "Buildings", "building",
     shape("Apartments", "Building", {"floors": 6, "width": 14, "depth": 12, "roof": 0, "wallMaterial": 2, "balconies": True,
                                      "wallColor": [0.85, 0.85, 0.82, 1]}))
item("tower", "Tower", "Torre", "Buildings", "city",
     shape("Tower", "Building", {"floors": 14, "width": 16, "depth": 16, "roof": 0, "wallMaterial": 2, "windows": 1,
                                 "wallColor": [0.55, 0.6, 0.66, 1], "glassColor": [0.2, 0.3, 0.4, 1]}))
item("barn", "Barn", "Granero", "Buildings", "warehouse",
     shape("Barn", "Building", {"floors": 2, "width": 12, "depth": 9, "roof": 1, "wallMaterial": 3, "windows": 2,
                                "wallColor": [0.62, 0.2, 0.15, 1], "roofColor": [0.3, 0.3, 0.32, 1]}))
item("wall", "Wall", "Muro", "Buildings", "border-all", shape("Wall", "Wall", {}))
item("wall_door", "Wall with door", "Muro con puerta", "Buildings", "door-open", shape("Wall", "Wall", {"opening": 1}))
item("wall_window", "Wall with window", "Muro con ventana", "Buildings", "table-cells-large",
     shape("Wall", "Wall", {"opening": 2, "openingWidth": 1.4, "openingHeight": 1.3, "material": 0, "color": [0.9, 0.88, 0.82, 1]}))
item("stairs", "Stairs", "Escaleras", "Buildings", "stairs" if False else "arrow-up", shape("Stairs", "Stairs", {"railings": True}))
item("ramp", "Ramp", "Rampa", "Buildings", "mound", shape("Ramp", "Ramp", {}))
item("fence", "Fence", "Cerca", "Buildings", "grip-lines-vertical", shape("Fence", "Fence", {}))
item("stone_wall", "Stone wall", "Muro de piedra", "Buildings", "dungeon", shape("Stone Wall", "Fence", {"style": 3, "length": 6}))
item("door", "Door (opens)", "Puerta (se abre)", "Buildings", "door-closed",
     E("Door", scale=(1.4, 2.4, 0.15), meshRenderer={"mesh": "Cube", "color": [0.5, 0.32, 0.18, 1]}, behaviours=[beh("Door")],
       snap={"offset": 1.2, "align": False}),
     tip_en="Opens when the player comes close (or needs a key).", tip_es="Se abre cuando el jugador se acerca (o necesita llave).")

# --------------------------------------------------------------------- street ---
item("road", "Road", "Calle", "Street", "road", shape("Road", "Road", {}), tip_en="Snap pieces end to end.", tip_es="Une las piezas por los extremos.")
item("crossroads", "Crossroads", "Cruce", "Street", "signs-post", shape("Crossroads", "Crossing", {}))
item("street_lamp", "Street lamp", "Farola", "Street", "lightbulb",
     shape("Street Lamp", "LampPost", {}, pointLight={"color": [1, 0.82, 0.58], "intensity": 3.5, "range": 16, "nightOnly": True}))
item("bench", "Bench", "Banca", "Street", "chair", shape("Bench", "Bench", {}))
item("stall", "Market stall", "Puesto de mercado", "Street", "store", shape("Market Stall", "MarketStall", {}))
item("route_point", "Route point", "Punto de ruta", "Street", "location-dot",
     E("Route A 1"), ground=True, tip_en="Name them Route A 1, Route A 2... for cars and patrols.",
     tip_es="Nómbralos Route A 1, Route A 2... para carros y patrullas.")
item("traffic_light", "Flag pole", "Asta con bandera", "Street", "flag",
     E("Flag Pole", meshRenderer={"mesh": "Flag Pole"}, boxCollider={"halfExtents": [0.1, 3.5, 0.1], "offset": [0, 3.5, 0], "isTrigger": False}))
item("flag", "Waving flag (cloth)", "Bandera (tela)", "Street", "flag-checkered",
     E("Flag", cloth={"width": 2.0, "height": 1.3, "columns": 14, "rows": 10, "pin": 2, "stiffness": 0.9, "wind": 1.3, "color": [0.8, 0.12, 0.1, 1],
                      "collidePlayer": False}, snap={"offset": 6.9, "align": False}),
     tip_en="Real cloth that moves with the wind.", tip_es="Tela real que se mueve con el viento.")

# --------------------------------------------------------------------- nature ---
for i in range(1, 7):
    item("tree_%d" % i, "Tree %d" % i, "Árbol %d" % i, "Nature", "tree",
         E("Tree", scale=0.6, meshRenderer={"mesh": "Tree %d" % i}, boxCollider={"halfExtents": [0.6, 4, 0.6], "offset": [0, 4, 0], "isTrigger": False}))
for i in range(1, 4):
    item("bush_%d" % i, "Bush %d" % i, "Arbusto %d" % i, "Nature", "seedling", E("Bush", meshRenderer={"mesh": "Bush %d" % i}))
for i in range(1, 4):
    item("rock_%d" % i, "Rock %d" % i, "Roca %d" % i, "Nature", "mountain",
         E("Rock", scale=1.5, meshRenderer={"mesh": "Rock %d" % i}, boxCollider={"halfExtents": [0.45, 0.3, 0.45], "offset": [0, 0.1, 0], "isTrigger": False}))
item("fern", "Fern", "Helecho", "Nature", "leaf", E("Fern", meshRenderer={"mesh": "Fern 1"}))
item("terrain", "Endless terrain", "Terreno infinito", "Nature", "mountain-sun",
     E("Terrain", terrain={"seed": 7, "heightScale": 30, "frequency": 0.005, "flatRadius": 30, "treeDensity": 0.6}), ground=False,
     tip_en="Hills, forests and grass to the horizon. Sculpt it with the brush tool.",
     tip_es="Colinas, bosques y pasto hasta el horizonte. Esculpe con la herramienta de pincel.")
item("island", "Island + ocean", "Isla + océano", "Nature", "earth-americas",
     E("Island", terrain={"seed": 21, "heightScale": 120, "frequency": 0.0021, "flatRadius": 60, "flatHeight": 4, "islandRadius": 700,
                          "seaLevel": 0, "snowHeight": 80, "treeDensity": 0.7}), ground=False)
item("ocean", "Ocean", "Océano", "Nature", "water", E("Ocean", water={"ocean": True, "waveHeight": 0.55, "waveLength": 18}), ground=False)
item("lake", "Lake / pool", "Lago / piscina", "Nature", "droplet", E("Water", scale=(20, 1, 20), water={}))
item("fish_school", "Fish school", "Banco de peces", "Nature", "fish",
     E("Fish school", behaviours=[beh("FishSchool")]),
     tip_en="Drop it inside a lake or the sea. They swim around and flee from the player.",
     tip_es="Suéltalo dentro de un lago o el mar. Nadan en grupo y huyen del jugador.")
item("seaweed", "Seaweed", "Algas", "Nature", "leaf",
     E("Seaweed", meshRenderer={"mesh": "Seaweed"}, snap={"offset": 0.0, "align": True}),
     tip_en="Sways under the water. Put several at the bottom of a lake.",
     tip_es="Se mece bajo el agua. Pon varias en el fondo de un lago.")
item("lily_pads", "Lily pads", "Nenúfares", "Nature", "seedling",
     E("Lily pads", meshRenderer={"mesh": "Lily Pads"}, snap={"offset": 0.0, "align": False}),
     tip_en="Floating leaves and flowers. Place them on the water surface.",
     tip_es="Hojas y flores flotantes. Colócalas sobre el agua.")
item("pond", "Muddy pond with life", "Estanque con vida", "Nature", "water",
     E("Pond", scale=(14, 1, 14), water={"shallowColor": [0.2, 0.27, 0.12], "deepColor": [0.05, 0.07, 0.03], "clarity": 0.45},
       behaviours=[beh("FishSchool", count=10, radius=4.5, depth=0.8, color=[0.75, 0.45, 0.2, 1])]),
     tip_en="Murky green water with a school of fish. Add lily pads and seaweed from the library.",
     tip_es="Agua verde y turbia con un banco de peces. Añade nenúfares y algas desde la biblioteca.")

# ---------------------------------------------------------------------- items ---
item("coin", "Collectible", "Coleccionable", "Items", "coins",
     E("Coin", scale=(0.5, 0.5, 0.08), tag="Collectible", meshRenderer={"mesh": "Cylinder", "color": [1, 0.8, 0.2, 1], "metallic": 1, "roughness": 0.25,
                                                                        "emissive": [0.6, 0.4, 0.05]}, rot=(90, 0, 0),
       behaviours=[beh("Collectible")], snap={"offset": 1.0, "align": False}),
     tip_en="Adds points. Rules can react to 'All collected'.", tip_es="Suma puntos. Las reglas pueden reaccionar a 'Todo recogido'.")
item("relic", "Glowing relic", "Reliquia brillante", "Items", "gem",
     E("Relic", scale=0.4, tag="Collectible", meshRenderer={"mesh": "Sphere", "color": [1, 0.82, 0.35, 1], "metallic": 1, "roughness": 0.2, "emissive": [2.6, 1.7, 0.45]},
       pointLight={"color": [1, 0.78, 0.4], "intensity": 2, "range": 6}, sphereCollider={"radius": 2.6, "offset": [0, 0, 0], "isTrigger": True},
       behaviours=[beh("Collectible", setup=False, message="You found a relic!")], snap={"offset": 1.0, "align": False}))
item("health", "Health pickup", "Botiquín", "Items", "heart",
     E("Health", scale=0.5, meshRenderer={"mesh": "Cube", "color": [1, 1, 1, 1], "emissive": [0.8, 0.1, 0.1]}, behaviours=[beh("HealthPickup")],
       snap={"offset": 0.6, "align": False}))
item("key", "Key", "Llave", "Items", "key",
     E("Key", scale=(0.3, 0.6, 0.1), meshRenderer={"mesh": "Cube", "color": [1, 0.8, 0.2, 1], "metallic": 1, "emissive": [0.5, 0.35, 0.05]},
       behaviours=[beh("KeyItem")], snap={"offset": 1.0, "align": False}))
item("checkpoint", "Checkpoint", "Punto de control", "Items", "flag",
     E("Checkpoint", scale=(0.3, 2, 0.3), meshRenderer={"mesh": "Cylinder", "color": [0.3, 0.8, 1.0, 1], "emissive": [0.1, 0.4, 0.6]},
       behaviours=[beh("Checkpoint")], snap={"offset": 1.0, "align": False}))
item("goal", "Goal / finish", "Meta / final", "Items", "trophy",
     E("Goal", scale=(1, 0.2, 1), meshRenderer={"mesh": "Cylinder", "color": [1, 0.85, 0.2, 1], "emissive": [1.2, 0.9, 0.2]},
       behaviours=[beh("Goal")], snap={"offset": 0.1, "align": False}),
     tip_en="Reaching it wins (or loads the next level).", tip_es="Al llegar ganas (o carga el siguiente nivel).")
item("jump_pad", "Jump pad", "Trampolín", "Items", "arrow-up",
     E("Jump Pad", scale=(2, 0.2, 2), meshRenderer={"mesh": "Cube", "color": [0.2, 0.9, 0.5, 1], "emissive": [0.2, 1.2, 0.5]}, behaviours=[beh("JumpPad")],
       snap={"offset": 0.1, "align": False}))
item("teleporter", "Teleporter", "Teletransportador", "Items", "circle-dot" if False else "atom",
     E("Teleporter", scale=(1.5, 0.1, 1.5), meshRenderer={"mesh": "Cylinder", "color": [0.6, 0.3, 1.0, 1], "emissive": [1.2, 0.5, 2.5]},
       behaviours=[beh("Teleporter")], particles={"preset": "Sparks", "rate": 20}, snap={"offset": 0.05, "align": False}))
item("portal", "Portal", "Portal", "Items", "atom",
     E("Portal", meshRenderer={"mesh": "Portal"}, behaviours=[beh("Portal")], snap={"offset": 0.0, "align": False}),
     tip_en="Walk through it to come out of another portal. Put two in the level and press Test: it offers to link them.",
     tip_es="Atraviésalo para salir por otro portal. Pon dos en el nivel y presiona Probar: te ofrece enlazarlos.")
item("platform", "Moving platform", "Plataforma móvil", "Items", "arrows-rotate",
     E("Platform", scale=(3, 0.4, 3), meshRenderer={"mesh": "Cube", "color": [0.7, 0.7, 0.75, 1]}, behaviours=[beh("MovingPlatform")],
       snap={"offset": 1.0, "align": False}))
item("spinner", "Spinning object", "Objeto giratorio", "Items", "rotate-right",
     E("Spinner", scale=(6, 0.4, 0.5), meshRenderer={"mesh": "Cube", "color": [0.9, 0.2, 0.2, 1]}, rigidBody={"type": 2},
       boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False}, behaviours=[beh("Spinner", setup=False)],
       snap={"offset": 0.6, "align": False}))
item("crate", "Crate", "Caja", "Items", "box", shape("Crate", "Crate", {}, rigidBody={"type": 1, "mass": 2, "friction": 0.6, "freezeRotation": False},
                                                    boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": False}))
item("breakable", "Breakable wall", "Muro rompible", "Items", "burst",
     E("Breakable Wall", scale=(4, 3, 0.6), meshRenderer=dict(STONE, mesh="Cube", moss=0.4), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
       destructible={"pieces": 3, "force": 6, "debrisLifetime": 20, "dust": True, "breakOnImpact": True, "impactSpeed": 8, "sound": "sounds/crumble.wav"},
       snap={"offset": 1.5, "align": False}),
     tip_en="Breaks into pieces (E, explosions, fast cars).", tip_es="Se rompe en pedazos (E, explosiones, carros rápidos).")
item("barrel", "Explosive barrel", "Barril explosivo", "Items", "bomb", shape("Explosive Barrel", "Barrel", {"hazard": True}, behaviours=[beh("Explosive")]))
item("campfire", "Campfire", "Fogata", "Items", "fire",
     E("Campfire", meshRenderer={"mesh": "Campfire"}, particles={"preset": "Fire", "spawnBox": [0.4, 0.1, 0.4]},
       pointLight={"color": [1, 0.6, 0.3], "intensity": 4, "range": 12}, behaviours=[beh("Flicker", setup=False)]))
item("tent", "Tent", "Tienda de campaña", "Items", "tent", shape("Tent", "Tent", {}))

# -------------------------------------------------------------------- effects ---
for iid, en, es, preset, icon, extra in [
        ("fx_fire", "Fire", "Fuego", "Fire", "fire", {"pointLight": {"color": [1, 0.6, 0.3], "intensity": 3, "range": 8}}),
        ("fx_bigfire", "Big fire", "Incendio", "Big Fire", "fire-flame-curved", {"pointLight": {"color": [1, 0.55, 0.2], "intensity": 6, "range": 14}}),
        ("fx_smoke", "Smoke", "Humo", "Smoke", "smog", {}),
        ("fx_sparks", "Sparks", "Chispas", "Sparks", "wand-magic-sparkles", {}),
        ("fx_embers", "Embers", "Brasas", "Embers", "fire", {}),
        ("fx_fireflies", "Fireflies", "Luciérnagas", "Fireflies", "lightbulb", {}),
        ("fx_leaves", "Falling leaves", "Hojas cayendo", "Falling Leaves", "leaf", {}),
        ("fx_mist", "Mist", "Neblina", "Mist", "smog", {}),
        ("fx_rain", "Rain (local)", "Lluvia (local)", "Rain", "cloud-rain", {}),
        ("fx_snow", "Snow (local)", "Nieve (local)", "Snow", "snowflake", {}),
        ("fx_dust", "Sun dust", "Polvo en el sol", "Sun Dust", "sun", {}),
        ("fx_waterfall", "Waterfall / fountain", "Cascada / fuente", "Waterfall", "water", {})]:
    item(iid, en, es, "Effects", icon, E(en, particles={"preset": preset}, **extra, snap={"offset": 0.5, "align": False}))

# ------------------------------------------------------------- lights & sound ---
item("light", "Point light", "Luz", "Lights & sound", "lightbulb",
     E("Light", pointLight={"color": [1, 0.85, 0.6], "intensity": 2, "range": 10}, snap={"offset": 2.5, "align": False}))
item("night_light", "Night light", "Luz nocturna", "Lights & sound", "moon",
     E("Night Light", pointLight={"color": [1, 0.8, 0.55], "intensity": 3, "range": 14, "nightOnly": True}, snap={"offset": 3, "align": False}),
     tip_en="Switches on after sunset.", tip_es="Se enciende al anochecer.")
item("sound", "Sound", "Sonido", "Lights & sound", "volume-high",
     E("Sound", audioSource={"clip": "sounds/fire.wav", "volume": 0.6, "loop": True, "playOnStart": True}, snap={"offset": 1, "align": False}))
item("camera", "Camera", "Cámara", "Lights & sound", "camera", E("Camera", camera={"primary": False, "fov": 60}), ground=False)

# ---------------------------------------------------------------------- logic ---
item("trigger", "Trigger zone (rules)", "Zona de activación (reglas)", "Logic", "hand-pointer",
     E("Trigger Zone", scale=(4, 3, 4), boxCollider={"halfExtents": [0.5, 0.5, 0.5], "offset": [0, 0.5, 0], "isTrigger": True},
       rules=[rule("PlayerTouches", [do("ShowMessage", text="You found a secret place!")])]),
     tip_en="When the player enters: do anything (edit its rules).", tip_es="Cuando el jugador entra: haz lo que quieras (edita sus reglas).")
item("timer", "Timer (rules)", "Temporizador (reglas)", "Logic", "stopwatch",
     E("Timer", rules=[rule("EveryNSeconds", [do("ShowMessage", text="Another minute passed...")], value=60, once=False)]), ground=False)
item("spawner", "Spawner", "Generador", "Logic", "layer-group", E("Spawner", behaviours=[beh("Spawner", setup=False)], snap={"offset": 0.5, "align": False}),
     tip_en="Copies an object every few seconds (waves, traffic).", tip_es="Copia un objeto cada pocos segundos (oleadas, tráfico).")
item("cinematic", "Cinematic", "Cinemática", "Logic", "clapperboard", E("Cinematic", cinematic={"duration": 6, "keys": []}), ground=False)
item("empty", "Empty object", "Objeto vacío", "Logic", "circle", E("Object"), ground=False)

# ------------------------------------------------------------------------- 2D ---
item("sprite_player", "2D player", "Jugador 2D", "2D", "gamepad",
     E("Player", scale=(1.4, 1.4, 1), tag="Player", spriteRenderer={"texture": "textures/player.png", "order": 5},
       rigidBody={"type": 1, "lockZ": True, "friction": 0.0}, boxCollider={"halfExtents": [0.35, 0.5, 0.5], "offset": [0, 0, 0], "isTrigger": False},
       behaviours=[beh("PlatformerCharacter", setup=False)], health={"hp": 100, "maxHp": 100}), ground=False, mode="2d")
item("tile_ground", "Ground (2D)", "Suelo (2D)", "2D", "grip-lines", E("Ground", scale=(8, 1, 1), spriteRenderer={"texture": "textures/tile.png", "uvRect": [0, 0, 8, 1], "pixelArt": True},
                                                                rigidBody={"type": 0}, boxCollider={"halfExtents": [0.5, 0.5, 0.5]}), ground=False, mode="2d")
item("brick_platform", "Platform (2D)", "Plataforma (2D)", "2D", "grip-lines", E("Platform", scale=(4, 0.6, 1), spriteRenderer={"texture": "textures/brick.png", "uvRect": [0, 0, 4, 0.6], "pixelArt": True},
                                                                             rigidBody={"type": 0}, boxCollider={"halfExtents": [0.5, 0.5, 0.5]}), ground=False, mode="2d")
item("coin_2d", "Coin (2D)", "Moneda (2D)", "2D", "coins", E("Coin", scale=(0.9, 0.9, 1), tag="Collectible", spriteRenderer={"texture": "textures/coin.png", "order": 3},
                                                       boxCollider={"halfExtents": [0.45, 0.45, 0.5], "isTrigger": True}, behaviours=[beh("Collectible", setup=False, spin=0)]),
     ground=False, mode="2d")
item("cloud_2d", "Cloud (2D)", "Nube (2D)", "2D", "cloud", E("Cloud", scale=(6, 2.2, 1), spriteRenderer={"texture": "textures/cloud.png", "order": -10}), ground=False, mode="2d")

# ----------------------------------------------------------------- farm & home (3.2) ---
DIRT = {"mesh": "Cube", "texture": "textures/nature/ground_dirt_albedo.png", "normalMap": "textures/nature/ground_dirt_normal.png",
        "triplanar": True, "triplanarScale": 0.5, "color": [0.85, 0.7, 0.55, 1]}
item("farm_field", "Farm field", "Campo de cultivo", "Farm & home", "seedling",
     E("Farm field", meshRenderer=dict(DIRT), behaviours=[beh("FarmField", setup=False, columns=8, rows=6)], scale=(8.2, 0.03, 6.2),
       snap={"offset": 0.0, "align": False}),
     tip_en="Till, water, plant and harvest with the Farmer. Crops grow one stage a day.",
     tip_es="Ara, riega, siembra y cosecha con el Granjero. Los cultivos crecen una etapa por día.")
item("farmer", "Farmer (player)", "Granjero (jugador)", "Farm & home", "person-digging",
     E("Farmer", meshRenderer=EXPLORER, animator=ANIM, hair={"style": 1, "strands": 150, "length": 0.28, "color": [0.45, 0.25, 0.12]},
       behaviours=[beh("TopDownCharacter", faceMouse=False, cameraHeight=8.5, cameraAngle=50, speed=4.0), beh("Farmer", setup=False)]),
     tip_en="Seen from above. 1-9 pick a tool, click uses it on the tile in front.",
     tip_es="Visto desde arriba. 1-9 eligen herramienta, clic la usa en la casilla de enfrente.")
item("shop_counter", "Shop counter", "Mostrador de tienda", "Farm & home", "store",
     E("Shop", -90, meshRenderer={"mesh": "Counter", "color": [0.75, 0.55, 0.38, 1]},
       boxCollider={"halfExtents": [1.0, 0.45, 0.33], "offset": [0, 0.45, 0], "isTrigger": False},
       shop={"name": "General Store", "sells": [], "buysEverything": True, "buys": [], "sellPercent": 100, "limitedStock": False},
       interactable=interactable("Shop counter", "General Store")),
     tip_en="E nearby: buy seeds, sell your crops.", tip_es="E cerca: compra semillas, vende tu cosecha.")
item("bed_sleep", "Bed (sleep, new day)", "Cama (dormir, nuevo día)", "Farm & home", "bed",
     E("Bed", meshRenderer={"mesh": "Bed"}, boxCollider={"halfExtents": [0.75, 0.45, 1.05], "offset": [0, 0.45, 0], "isTrigger": False},
       interactable=interactable("Bed")),
     tip_en="E nearby: sleep until morning. For farming games.", tip_es="E cerca: dormir hasta la mañana. Para juegos de granja.")
item("sim_player", "Sim (player)", "Sim (jugador)", "Farm & home", "house",
     E("Sim", meshRenderer={"mesh": "models/explorer.glb", "color": [0.9, 0.85, 1.0, 1]}, animator=ANIM,
       hair={"style": 1, "strands": 150, "length": 0.26, "color": [0.15, 0.09, 0.05]}, behaviours=[beh("SimPlayer")],
       stats=needs(random.Random(1), player=True), interactable=interactable("Person")),
     tip_en="Life sim: click to walk and use furniture. Has needs.", tip_es="Simulador de vida: clic para caminar y usar muebles. Tiene necesidades.")
item("sim_resident", "Sim (resident)", "Sim (residente)", "Farm & home", "users",
     E("Resident", meshRenderer={"mesh": "models/explorer.glb", "color": [1.0, 0.8, 0.75, 1]}, animator=ANIM,
       hair={"style": 2, "strands": 150, "length": 0.45, "color": [0.55, 0.3, 0.15]}, behaviours=[beh("SimResident")],
       stats=needs(random.Random(2)), interactable=interactable("Person")),
     tip_en="Lives on their own: eats, sleeps, watches TV, comes to chat.", tip_es="Vive solo: come, duerme, ve TV, viene a platicar.")
FURN = [("fridge", "Fridge", "Refrigeradora", "Fridge", "Fridge", (0.38, 0.95, 0.36)),
        ("stove", "Stove", "Cocina", "Stove", "Stove", (0.38, 0.46, 0.33)),
        ("home_bed", "Bed (sim)", "Cama (sim)", "Bed", "Bed", (0.75, 0.45, 1.05)),
        ("sofa", "Sofa", "Sofá", "Sofa", "Sofa", (1.0, 0.45, 0.45)),
        ("chair", "Chair", "Silla", "Chair", "Chair", (0.23, 0.45, 0.23)),
        ("tv", "TV", "TV", "TV", "TV", (0.8, 0.6, 0.25)),
        ("shower", "Shower", "Ducha", "Shower", "Shower", (0.5, 0.05, 0.5)),
        ("toilet", "Toilet", "Inodoro", "Toilet", "Toilet", (0.22, 0.4, 0.3)),
        ("computer", "Computer desk", "Escritorio con computadora", "Desk", "Computer", (0.65, 0.4, 0.33)),
        ("bookshelf", "Bookshelf", "Librero", "Bookshelf", "Bookshelf", (0.5, 1.0, 0.18)),
        ("plant_pot", "Plant pot", "Maceta", "Plant pot", "Plant", (0.2, 0.3, 0.2)),
        ("sink", "Kitchen sink", "Lavaplatos", "Counter", "Sink", (1.0, 0.46, 0.34))]
for iid, en, es, mesh, preset, half in FURN:
    item(iid, en, es, "Farm & home", "couch",
         E(en, meshRenderer={"mesh": mesh}, boxCollider={"halfExtents": list(half), "offset": [0, half[1], 0], "isTrigger": False},
           interactable=interactable(preset)),
         tip_en="Interactions: anyone can use it (E, or a click for sims).", tip_es="Interacciones: cualquiera puede usarlo (E, o clic para los sims).")
item("table", "Table", "Mesa", "Farm & home", "table-cells",
     E("Table", meshRenderer={"mesh": "Table"}, boxCollider={"halfExtents": [0.7, 0.38, 0.45], "offset": [0, 0.38, 0], "isTrigger": False}))
item("house_wall", "House wall (cuts away)", "Pared de casa (se recorta)", "Farm & home", "border-all",
     E("Wall", tag="Wall", scale=(4, 2.7, 0.15), meshRenderer={"mesh": "Cube", "color": [0.93, 0.9, 0.84, 1], "roughness": 0.8},
       boxCollider={"halfExtents": [0.5, 0.5, 0.5]}, snap={"offset": 1.35, "align": False}),
     tip_en="Walls tagged Wall go down when they hide your sim.", tip_es="Las paredes con etiqueta Wall se bajan cuando tapan a tu sim.")

# ----------------------------------------------------------------- primitives ---
for iid, en, es, mesh, icon in [("cube", "Cube", "Cubo", "Cube", "cube"), ("sphere", "Sphere", "Esfera", "Sphere", "circle"),
                                ("cylinder", "Cylinder", "Cilindro", "Cylinder", "database" if False else "circle"),
                                ("plane", "Floor", "Piso", "Plane", "square"), ("arch", "Arch", "Arco", "Arch", "archway")]:
    comps = {"meshRenderer": {"mesh": mesh}}
    if mesh == "Sphere": comps["sphereCollider"] = {"radius": 0.5}
    elif mesh == "Plane": comps["boxCollider"] = {"halfExtents": [0.5, 0.01, 0.5]}
    else: comps["boxCollider"] = {"halfExtents": [0.5, 0.5, 0.5]}
    e = E(en, scale=(10, 1, 10) if mesh == "Plane" else (4, 4, 1.2) if mesh == "Arch" else 1, **comps)
    if mesh in ("Cube", "Sphere", "Cylinder"): e["snap"] = {"offset": 0.5, "align": False}
    if mesh == "Arch": e["meshRenderer"].update(STONE)
    item(iid, en, es, "Shapes", icon, e)

if __name__ == "__main__":
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        json.dump(items, f, indent=1, ensure_ascii=False)
    print("wrote", len(items), "library items")
