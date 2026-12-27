#!/usr/bin/env python3
"""Puts the rooms of PACKMARE together in one level: samples/PACKMARE/levels/planta.scene.json
    python3 tools/build_packmare_level.py <folder with Modelos, Opciones, Ember>  (then run import_packmare.py)
Every object is called "<room>.<Model>" (R01.Bascula, R01.Caja_M.2...) so the scripts can find it."""
import json, struct, sys, math
from pathlib import Path
src = Path(sys.argv[1])
out = Path(__file__).resolve().parent.parent / 'samples/PACKMARE'
ROOMS = {'R00': ('00_Pasillo', 0, 0), 'R01': ('01_Inspeccion', 7.3, -4.6), 'R02': ('02_Oficina', 0.9, -4.6)}   # Ember x, z
SOLID = 'Banco_Trabajo Cinta_Rodillos Chute Estanteria Archivero Pallet Caja_L Valvula_Vapor Caja_Fusibles Puerta_Pesada Puerta_Gris Puerta_Salida Taburete'.split()
SKIP = {'Palanca', 'Tijeras', 'Atomizador', 'Soplete', 'Sello_Lost_in_Transit', 'Sello_Fragile', 'Sello_Aduana', 'Sello_Oculto_1', 'Sello_Oculto_2'}
walls = json.load(open(src / 'Opciones/Salas_opciones.json'))['salas']
files = {f.stem: f for f in (src / 'Modelos').rglob('*.glb')}
bounds = {}
def box(name):
    if name not in bounds:
        b = files[name].read_bytes(); j = json.loads(b[20:20 + struct.unpack('<I', b[12:16])[0]])
        a = [j['accessors'][p['attributes']['POSITION']] for m in j['meshes'] for p in m['primitives']]
        bounds[name] = [min(x['min'][k] for x in a) for k in range(3)], [max(x['max'][k] for x in a) for k in range(3)]
    return bounds[name]
ents, count = [], {}
def add(name, pos, rot=(0, 0, 0), **parts):
    n = count[name] = count.get(name, 0) + 1
    ents.append({'id': str(100 + len(ents)), 'name': name if n == 1 else f'{name}.{n}',
                 'transform': {'position': [round(v, 4) for v in pos], 'rotation': list(rot), 'scale': [1, 1, 1]}, **parts})
    return ents[-1]
for tag, (room, ox, oz) in ROOMS.items():
    d = json.load(open(src / f'Ember/escenas/PACKMARE_Sala_{room}.scene.json'))
    for e in d['entities']:
        t = e['transform']; p = [t['position'][0] + ox, t['position'][1], t['position'][2] + oz]
        if 'camera' in e: continue
        if 'pointLight' in e:
            l = e['pointLight']
            if l['color'][0] == 1: l.update(intensity=0.0)          # red beacons: the script turns them on
            else: l.update(cone=150, down=True, shadows=True, intensity=2.6, range=6.0)
            add(f'{tag}.Luz' if l['color'][0] != 1 else f'{tag}.Baliza', p, pointLight=l, tag=tag); continue
        n = Path(e['meshRenderer']['mesh']).stem
        if n in SKIP or (tag == 'R01' and n == 'Caja_M' and t['position'][1] > .9 and t['position'][0] > -.5) or (n == 'Caja_L' and 'Sala_01' in str(room) and t['position'][1] > .7): continue
        if tag == 'R01' and n == 'Caja_L' and abs(t['position'][1] - .76) < .02: continue     # the belt starts empty
        parts = {k: v for k, v in e.items() if k in ('animator',)}
        parts['meshRenderer'] = {'mesh': f'models/{files[n].parent.name}/{n}.glb', 'front': 1}
        if n in SOLID and p[1] < .3:
            lo, hi = box(n)
            parts['boxCollider'] = {'halfExtents': [(b - a) / 2 for a, b in zip(lo, hi)], 'offset': [(a + b) / 2 for a, b in zip(lo, hi)]}
        add(f'{tag}.{n}', p, t['rotation'], tag=tag, **parts)
    for w in walls[f'Sala_{room}']['choques']:
        (x, y, z), (a, th, h) = w['centro'], w['medida']
        add(f'{tag}.Muro', (x + ox, z, -y + oz), (0, w['giro'], 0), boxCollider={'halfExtents': [a / 2, h / 2, th / 2]}, tag=tag)
add('Suelo', (0, -.25, 0), boxCollider={'halfExtents': [16, .25, 12]})
lo, hi = box('Puerta_Gris')
add('R01.Puerta_Gris', (4.1, 0, -6.2), (0, 90, 0), tag='R01', meshRenderer={'mesh': 'models/26_Salas/Puerta_Gris.glb', 'front': 1})
add('R01.Pistola_Cinta', (7.05, .95, -5.5), (0, 40, 0), tag='R01', meshRenderer={'mesh': 'models/22_Herramientas/Pistola_Cinta.glb', 'front': 1})
add('Jugador', (7.0, .02, -3.2), rigidBody={'type': 1, 'mass': 70, 'friction': 0, 'restitution': 0, 'stepHeight': .3, 'freezeRotation': True},
    boxCollider={'halfExtents': [.24, .85, .24], 'offset': [0, .85, 0]}, tag='Player',
    behaviours=[{'type': 'FirstPersonCharacter', 'params': {'walkSpeed': 1.9, 'runSpeed': 3.4, 'jumpHeight': 0, 'jumps': 0, 'eyeHeight': 1.63, 'canCrouch': 1, 'crouchHeight': .95, 'canSwim': 0}}])
add('Cam', (7.0, 1.63, -3.2), camera={'primary': True, 'fov': 62, 'near': .04, 'far': 60})
add('Brazos', (7.0, 1.63, -3.2), meshRenderer={'mesh': 'models/20_Brazos/Brazos_FPS.glb', 'front': 1, 'hide': ['Brazos_Piel_Mano_Der', 'Brazos_Piel_Mano_Izq'], 'castShadows': False},
    animator={'clip': 'Reposo', 'loop': True, 'inPlace': False}, attach={'to': 'Cam', 'bone': '', 'scale': 1})
add('PACKMARE', (0, 0, 0), behaviours=[{'type': 'LuaScript', 'params': {'file': 'scripts/packmare.lua'}}])
env = {'dayNight': False, 'drawSky': False, 'clouds': False, 'clearColor': [0, 0, 0], 'ambient': [.09, .105, .09], 'ambientIntensity': 1, 'sunIntensity': 0, 'shadows': True,
       'fogDensity': .02, 'fogColor': [.02, .025, .02], 'tonemap': 1, 'exposure': 1.15, 'bloom': .05, 'vignette': .45, 'godRays': 0}
(out / 'levels').mkdir(parents=True, exist_ok=True)
json.dump({'engine': 'Ember', 'version': 1, 'name': 'Planta 04', 'gravity': [0, -9.81, 0], 'environment': env, 'hud': {k: False for k in ('compass', 'minimap', 'health', 'score', 'timer', 'crosshair', 'hints')}, 'menus': {'titleScreen': False}, 'entities': ents},
          open(out / 'levels/planta.scene.json', 'w'), indent=1)
print(len(ents), 'objects')
