#!/usr/bin/env python3
"""Puts the rooms of PACKMARE together in one level: samples/PACKMARE/levels/planta.scene.json
    python3 tools/build_packmare_level.py <folder with Modelos, Opciones, Ember>  (then run import_packmare.py)
Every object is called "<room>.<Model>" (R01.Bascula, R01.Caja_M.2...) so the scripts can find it."""
import json, struct, sys, math
from pathlib import Path
src = Path(sys.argv[1])
out = Path(__file__).resolve().parent.parent / 'samples/PACKMARE'
ROOMS = {'R00': ('00_Pasillo', 0, 0), 'R01': ('01_Inspeccion', 7.3, -4.6)}   # Ember x, z; the office (0.9, -4.6) is locked on day one
LOOPS = {'Chute', 'Lampara_Colgante'}        # what moves by itself; books, folders and machines stay still until somebody uses them
FROM_SCRIPT = {'Cuter', 'Escaner', 'Pistola_Cinta', 'Bascula', 'Taburete', 'Grada_Sellos', 'Sello_Alaska', 'Sello_China', 'Sello_Transiberiano', 'Almohadilla_Tinta', 'Pallet', 'Cubeta_Agua'}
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
            lamp = l['color'][0] != 1; rot = (0, 0, 0)              # scripts/lamps.lua says how strong each one is
            if lamp: l.update(cone=140, down=True, shadows=True, intensity=2, range=8.0, real=True, size=.28, bounce=.4)
            else: l.update(color=[1, .07, .035], cone=158, shadows=True, intensity=2.4, range=7.0, real=True, size=.07, bounce=.6, air=2.6); p[2] = -1.2; rot = (0, 180, 0)      # red beacons: they look out of the wall
            if tag == 'R01' and lamp and 'R01.Luz' not in count: p, l['color'] = [6.65, 2.3, -5.3], [1, .91, .76]      # the work lamp
            add(f'{tag}.Luz' if lamp else f'{tag}.Baliza', p, rot, pointLight=l, tag=tag); continue
        n = Path(e['meshRenderer']['mesh']).stem
        if n in SKIP or (tag == 'R01' and n == 'Caja_M' and t['position'][1] > .9 and t['position'][0] > -.5) or (n == 'Caja_L' and 'Sala_01' in str(room) and t['position'][1] > .7): continue
        if tag == 'R01' and n == 'Caja_L' and abs(t['position'][1] - .76) < .02: continue     # the belt starts empty
        if tag == 'R01' and (n in FROM_SCRIPT or (n.startswith('Caja_') and t['position'][2] > 1)): continue
        parts = {'animator': dict(e.get('animator') or {}, inPlace=False, loop=True)} if n in LOOPS else {}
        parts['meshRenderer'] = {'mesh': f'models/{files[n].parent.name}/{n}.glb', 'front': 1}
        if n in SOLID and p[1] < .3 and not (n == 'Puerta_Pesada' and abs(p[0] - 7.3) < .1):     # the door of room 01 opens: the script has its wall
            lo, hi = box(n)
            parts['boxCollider'] = {'halfExtents': [(b - a) / 2 for a, b in zip(lo, hi)], 'offset': [(a + b) / 2 for a, b in zip(lo, hi)]}
        if n == 'Chute': p[1] = .72          # its floor is as high as the belt
        turn = [0, 180, 0] if n == 'Puerta_Pesada' and abs(p[0] - 7.3) < .1 else t['rotation']          # the wheel of this door is inside the room, and it opens towards the inspector
        add(f'{tag}.{n}', p, turn, tag=tag, **parts)
    for w in walls[f'Sala_{room}']['choques']:
        (x, y, z), (a, th, h) = w['centro'], w['medida']
        add(f'{tag}.Muro', (x + ox, z, -y + oz), (0, w['giro'], 0), boxCollider={'halfExtents': [a / 2, h / 2, th / 2]}, tag=tag)
add('Suelo', (0, -.25, 0), boxCollider={'halfExtents': [16, .25, 12]})
def put(model, x, y, z, rot=(0, 0, 0), name=None, solid=False, scale=None, **parts):   # room 01, from its centre
    e = add(name or f'R01.{model}', (7.3 + x, y, -4.6 + z), rot, tag='R01', meshRenderer={'mesh': f'models/{files[model].parent.name}/{model}.glb', 'front': 1}, **parts)
    if solid:
        lo, hi = box(model); e['boxCollider'] = {'halfExtents': [(q - p) / 2 for p, q in zip(lo, hi)], 'offset': [(p + q) / 2 for p, q in zip(lo, hi)]}
    if scale: e['transform']['scale'] = scale
put('Puerta_Gris', -3.2, 0, -1.6, (0, 90, 0), solid=True)
# the desk across the room: the computer and the tools
put('Banco_Trabajo', -1.975, 0, 2.5, (0, 180, 0), 'Escritorio', True, [.8, 1, 1])     # short enough to stand in front of the wheel of the door
put('Monitor_CRT', -1.2, .915, 2.6, (0, 180, 0), solid=True); put('Teclado', -1.2, .915, 2.2, (0, 180, 0), solid=True); put('Torre_PC', -2.87, 0, 1.55, (0, 90, 0), solid=True)
add('FondoPantalla', (7.3 - 1.2, .915 + .265, -4.6 + 2.535), meshRenderer={'mesh': 'Cube', 'color': [0, 0, 0, 1], 'roughness': 1, 'castShadows': False}, tag='R01')['transform']['scale'] = [.37, .31, .17]     # the inside of the computer
put('Reproductor_Casetes', -1.72, .915, 2.62, (0, 165, 0), solid=True)
put('Escaner', -.9, 1.36, 2.925, (0, 90, 0))
for (x, y, z), s, c in (((-.9, 1.4, 2.978), (.085, .13, .012), .16), ((-.925, 1.385, 2.945), (.012, .012, .075), .3), ((-.875, 1.385, 2.945), (.012, .012, .075), .3), ((-.925, 1.4, 2.905), (.012, .04, .01), .3), ((-.875, 1.4, 2.905), (.012, .04, .01), .3)):     # its hook on the wall
    add('Gancho', (7.3 + x, y, -4.6 + z), meshRenderer={'mesh': 'Cube', 'color': [c, c * .97, c * .88, 1], 'roughness': .45, 'metallic': .85}, tag='R01')['transform']['scale'] = list(s)
put('Cuter', -1.72, .93, 2.2, (90, 65, 0)); put('Pistola_Cinta', -2.02, .995, 2.45, (0, 150, 0))
put('Atomizador', -2.3, 1.025, 2.5, (0, 170, 0)); put('Soplete', -2.6, 1.045, 2.5, (0, 140, 0)); put('Mazo_Goma', -2.75, .975, 2.2, (0, 0, 90))
put('Taburete', -2.52, 0, -.8, solid=True); put('Bascula', -2.52, .67, -.8, name='Bascula', solid=True)
put('Palanca_Desvio', 2.3, 0, -.36, name='Palanca', solid=True, animator={'clip': 'Desviar', 'loop': False, 'playing': False, 'inPlace': False})
put('Pallet', 2.5, 0, 1.9, solid=True); put('Caja_L', 2.28, .17, 2.15, (0, 4, 0), solid=True); put('Caja_L', 2.78, .17, 2.1, (0, 92, 0), solid=True); put('Caja_M', 2.35, .17, 1.6, (0, -6, 0), solid=True); put('Caja_M', 2.5, .63, 2.1, (0, 15, 0))
put('Cubeta_Agua', 2.75, 0, .9, solid=True)
for lx, lz in ((7.3, -4.4), (1.5, 0)): add('LuzAire', (lx, 2.0, lz), pointLight={'color': [.6, .68, .6], 'intensity': .14, 'range': 5.5 if lz else 9, 'air': 0})     # a breath of light so ceilings exist
for lx, ly, lz in ((5.3, 1.75, -4.25), (8.9, 2.25, -4.5), (5.15, 1.95, -2.55)): add('LuzPuesto', (lx, ly, lz), pointLight={'color': [1, .9, .72], 'intensity': .5, 'range': 2.6, 'air': 0})     # the scale and the lever can be read
add('R01.Aviso', (7.3, 2.33, -1.6), (0, 180, 0), meshRenderer={'mesh': f"models/{files['Baliza_Roja'].parent.name}/Baliza_Roja.glb", 'front': 1}, animator={'clip': 'Girar', 'loop': True, 'playing': False, 'inPlace': False}, tag='R01')
add('R01.Aviso_Luz', (7.3, 2.33, -1.83), pointLight={'color': [1, .07, .035], 'intensity': 0, 'range': 7, 'cone': 158, 'shadows': True, 'real': True, 'size': .07, 'bounce': .6, 'air': 2.4}, tag='R01')     # somebody is at the red door
add('LuzPantalla', (7.3 - 1.2, 1.17, -4.6 + 2.0), pointLight={'color': [.35, 1, .5], 'intensity': .2, 'range': 3, 'cone': 150, 'shadows': True, 'real': True, 'size': .2, 'bounce': .3}, tag='R01')
add('LuzSalida', (10.26, 2.46, 0), (0, 90, 0), pointLight={'color': [.16, 1, .32], 'intensity': 1.1, 'range': 5, 'cone': 158, 'shadows': True, 'real': True, 'size': .2, 'bounce': .6, 'air': 1.8}, tag='R00')     # the sign over the way out
add('LuzMia', (7.3 - 1.55, 2.35, -4.6 - 2.1), (-62, 0, 0), pointLight={'color': [1, .86, .6], 'intensity': 0, 'range': 3, 'cone': 50, 'shadows': True}, tag='R01')
add('Jugador', (-8.8, .02, 0), rigidBody={'type': 1, 'mass': 70, 'friction': 0, 'restitution': 0, 'stepHeight': .3, 'freezeRotation': True},
    boxCollider={'halfExtents': [.24, .85, .24], 'offset': [0, .85, 0]}, tag='Player',
    behaviours=[{'type': 'FirstPersonCharacter', 'params': {'walkSpeed': 2.6, 'runSpeed': 4.4, 'jumpHeight': 0, 'jumps': 0, 'eyeHeight': 1.63, 'canCrouch': 1, 'headBob': 0, 'crouchHeight': .95, 'canSwim': 0}}])
add('Cam', (-8.8, 1.63, 0), camera={'primary': True, 'fov': 62, 'near': .02, 'far': 60})
add('Brazos', (0, -20, 0), meshRenderer={'mesh': 'models/20_Brazos/Brazos_FPS.glb', 'front': 1, 'hide': ['Brazos_Piel_Mano_Der', 'Brazos_Piel_Mano_Izq'], 'castShadows': False},
    animator={'clip': 'Reposo', 'loop': True, 'inPlace': False}, )
add('PACKMARE', (0, 0, 0), behaviours=[{'type': 'LuaScript', 'params': {'file': 'scripts/packmare.lua'}}])
env = {'dayNight': False, 'drawSky': False, 'clouds': False, 'clearColor': [0, 0, 0], 'ambient': [.04, .047, .041], 'ambientIntensity': 1, 'sunIntensity': 0, 'shadows': True,
       'fogDensity': .02, 'fogColor': [.02, .025, .02], 'tonemap': 1, 'exposure': 1.08, 'bloom': .1, 'volumetric': .55, 'vignette': .4, 'godRays': 0,
       'skyTop': [.10, .11, .09], 'skyHorizon': [.20, .21, .17]}     # what steel and wet floors reflect indoors
(out / 'levels').mkdir(parents=True, exist_ok=True)
for e in ents:      # the lamps themselves throw no shadow: they sway, and every shadow would have to be drawn again in every frame
    if any(k in e['name'] for k in ('Lampara_Colgante', 'Baliza_Roja', 'R01.Aviso', 'Chute')) and 'meshRenderer' in e: e['meshRenderer']['castShadows'] = False
json.dump({'engine': 'Ember', 'version': 1, 'name': 'Planta 04', 'gravity': [0, -9.81, 0], 'environment': env, 'hud': dict({k: False for k in ('compass', 'minimap', 'health', 'score', 'timer', 'crosshair', 'hints')}, font='fonts/SpecialElite.ttf', titleFont='fonts/SpecialElite.ttf'), 'menus': {'titleScreen': False}, 'entities': ents},
          open(out / 'levels/planta.scene.json', 'w'), indent=1)
print(len(ents), 'objects')
