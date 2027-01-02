#!/usr/bin/env python3
"""Reads from the arms' own clips how the hands hold things: samples/PACKMARE/data/hands.json
    python3 tools/packmare_hands.py <folder with Modelos>
Everything in metres; turns are w, x, y, z. "eye" = seen from the camera bone; "box"/"tool" = seen from what is held."""
import json, struct, sys
from pathlib import Path
src = Path(sys.argv[1]); out = Path(__file__).resolve().parent.parent / 'samples/PACKMARE/data/hands.json'
raw = (src / 'Modelos/20_Brazos/Brazos_FPS.glb').read_bytes(); n = struct.unpack('<I', raw[12:16])[0]
J, B = json.loads(raw[20:20 + n]), raw[20 + n + 8:]
parent = {c: i for i, x in enumerate(J['nodes']) for c in x.get('children', [])}
def acc(i):
    a = J['accessors'][i]; v = J['bufferViews'][a['bufferView']]; k = {'SCALAR': 1, 'VEC3': 3, 'VEC4': 4}[a['type']]
    o = v.get('byteOffset', 0) + a.get('byteOffset', 0); s = v.get('byteStride', 4 * k)
    return [struct.unpack_from('<%df' % k, B, o + e * s) for e in range(a['count'])]
def qmul(a, b): return (a[0]*b[0]-a[1]*b[1]-a[2]*b[2]-a[3]*b[3], a[0]*b[1]+a[1]*b[0]+a[2]*b[3]-a[3]*b[2], a[0]*b[2]-a[1]*b[3]+a[2]*b[0]+a[3]*b[1], a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0])
def inv(q): return (q[0], -q[1], -q[2], -q[3])
def rot(q, v): r = qmul(qmul(q, (0, *v)), inv(q)); return r[1:]
def pose(clip, t, bone):          # place and turn of a bone in the model
    an = next(a for a in J['animations'] if a['name'] == clip); key = {}
    for c in an['channels']:
        S = an['samplers'][c['sampler']]; T = [x[0] for x in acc(S['input'])]; V = acc(S['output'])
        i = max([0] + [q for q in range(len(T)) if T[q] <= t + 1e-4]); key[c['target']['node'], c['target']['path']] = V[i]
    i = next(i for i, x in enumerate(J['nodes']) if x.get('name') == bone); p, q = (0, 0, 0), (1, 0, 0, 0)
    while i is not None:
        x = J['nodes'][i]; r = key.get((i, 'rotation'), x.get('rotation', [0, 0, 0, 1])); r = (r[3], r[0], r[1], r[2]); s = x.get('scale', [1, 1, 1]); tr = key.get((i, 'translation'), x.get('translation', [0, 0, 0]))
        p = tuple(a + b for a, b in zip(rot(r, tuple(a * b for a, b in zip(p, s))), tr)); q = qmul(r, q); i = parent.get(i)
    return p, q
def seen(a, b): d = tuple(y - x for x, y in zip(a[0], b[0])); return {'p': [round(v, 4) for v in rot(inv(a[1]), d)], 'q': [round(v, 4) for v in qmul(inv(a[1]), b[1])]}     # b from a
R, L = 'Mano_Der', 'Mano_Izq'
def eye(clip, t, bone): return seen(pose(clip, t, 'Camara'), pose(clip, t, bone))
D = {'rest': {'R': eye('Reposo', 0, R), 'L': eye('Reposo', 0, L)}, 'box': {k: seen(pose('Caja_Sostener', 0, 'Objeto'), pose('Caja_Sostener', 0, b)) for k, b in (('R', R), ('L', L))}, 'box_eye': eye('Caja_Sostener', 0, 'Objeto'), 'tools': {}, 'eye': {}}
for name, clip in (('Mazo_Goma', 'Mazo'), ('Cuter', 'Cuter'), ('Escaner', 'Escaner'), ('Pistola_Cinta', 'Pistola_Cinta'), ('Atomizador', 'Atomizador'), ('Soplete', 'Soplete')):
    c = clip + '_Sostener'; D['tools'][name] = {'hand': eye(c, 0, R), 'tool': seen(pose(c, 0, R), pose(c, 0, 'Objeto'))}
for key, clip, t in (('squeeze', 'Peluche_Apretar', 1.0), ('lever', 'Palanca', .8), ('pinch', 'Carta_Desdoblar', 1.0), ('fists', 'Palanca_Forzar', 1.0), ('push', 'Puerta_Empujar', 1.1), ('take', 'Tomar', .75), ('up', 'Mazo_Golpear', .3)):
    D['eye'][key] = {'R': eye(clip, t, R), 'L': eye(clip, t, L), 'object': eye(clip, t, 'Objeto')}
D['holds'] = {}
for key, clip, t in (('sides', 'Frasco_Golpear', 0), ('letter', 'Carta_Desdoblar', 1.0), ('photo', 'Foto_Sacudir', 1.0), ('radio', 'Radio_Sintonizar', 2.0), ('book', 'Diario_Abrir', .5), ('plush', 'Peluche_Apretar', 1.0)):
    o = pose(clip, t, 'Objeto'); D['holds'][key] = {'clip': clip, 't': t, 'R': seen(o, pose(clip, t, R)), 'L': seen(o, pose(clip, t, L)), 'object': eye(clip, t, 'Objeto')}
def curve(clip, dt=1 / 24):       # the path of the hand in one of his clips, seen from the eye
    end = max(acc(a['samplers'][0]['input'])[-1][0] for a in J['animations'] if a['name'] == clip); n = int(end / dt)
    return {'dt': round(dt, 5), 'p': [eye(clip, i * dt, R)['p'] for i in range(n)], 'q': [eye(clip, i * dt, R)['q'] for i in range(n)]}
D['curves'] = {c: curve(c) for c in ('Escaner_Leer', 'Atomizador_Rociar', 'Mazo_Golpear')}
# both hands and the thing move together, as he animated them: where each one is, seen from the eye, and when the thing's own clip starts
D['duets'] = {}
options = json.load(open(src / 'Opciones/Brazos_opciones.json'))['acciones']
for thing, clip in (('Peluche_Oso', 'Peluche_Apretar'), ('Peluche_Conejo', 'Peluche_Apretar'), ('Carta_Doblada', 'Carta_Desdoblar'), ('Radio', 'Radio_Sintonizar'), ('Frasco_Ojos', 'Frasco_Golpear')):
    o = options[clip]; dt = 1 / 20; n = int(o['duracion'] / dt)
    D['duets'][thing] = {'clip': clip, 'time': o['duracion'], 'dt': dt, 'object': eye(clip, 0, 'Objeto'), 'own': [[c['clip'], c['empieza_en'], c['velocidad']] for c in o['clip_del_objeto']], **{s: [eye(clip, i * dt, b) for i in range(n)] for s, b in (('R', R), ('L', L))}}
json.dump(D, open(out, 'w'), separators=(',', ':')); print('wrote', out)
