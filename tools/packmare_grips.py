#!/usr/bin/env python3
"""Works out how each hand holds each thing of PACKMARE, finger by finger: samples/PACKMARE/data/grips.json
    python3 tools/packmare_grips.py <folder with Modelos> [thing ...]
tools/packmare_grips.json says where the palm goes and how the hand is turned (the idea of the grip). Here every joint closes, from
the open hand to the fist of the arms' own clips, until that part of the finger touches the thing. Metres; turns are w, x, y, z.
The space of a grip: its origin is the middle of the thing, x to the right, y up, z towards whoever holds it."""
import json, math, os, struct, sys
from pathlib import Path
import numpy as np
from scipy.interpolate import RegularGridInterpolator
from scipy.spatial import cKDTree
src = Path(sys.argv[1]); root = Path(__file__).resolve().parent.parent; only = sys.argv[2:]
out = Path(os.environ.get('GRIPS_OUT', root / 'samples/PACKMARE/data/grips.json'))      # to try something without touching the game
design = json.load(open(os.environ.get('GRIPS_DESIGN', root / 'tools/packmare_grips.json')))

class Glb:
    def __init__(s, path):
        raw = Path(path).read_bytes(); n = struct.unpack('<I', raw[12:16])[0]; s.j, s.b = json.loads(raw[20:20 + n]), raw[20 + n + 8:]
        s.nodes = s.j['nodes']; s.parent = {c: i for i, x in enumerate(s.nodes) for c in x.get('children', [])}
    def acc(s, i):
        a = s.j['accessors'][i]; v = s.j['bufferViews'][a['bufferView']]; k = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[a['type']]
        t = {5126: '<f4', 5123: '<u2', 5125: '<u4', 5121: 'u1'}[a['componentType']]; w = np.dtype(t).itemsize; o = v.get('byteOffset', 0) + a.get('byteOffset', 0); st = v.get('byteStride') or w * k
        if st == w * k: return np.frombuffer(s.b, t, a['count'] * k, o).reshape(-1, k)
        return np.stack([np.frombuffer(s.b, t, k, o + e * st) for e in range(a['count'])])
    def local(s, i):
        x = s.nodes[i]; m = np.eye(4); q = x.get('rotation', [0, 0, 0, 1]); m[:3, :3] = mat((q[3], q[0], q[1], q[2])) * np.array(x.get('scale', [1, 1, 1])); m[:3, 3] = x.get('translation', [0, 0, 0]); return m
    def world(s, i):
        m = s.local(i)
        while i in s.parent: i = s.parent[i]; m = s.local(i) @ m
        return m
    def clip(s, name, t):
        an = next(a for a in s.j['animations'] if a['name'] == name); r = {}
        for c in an['channels']:
            if c['target']['path'] != 'rotation': continue
            S = an['samplers'][c['sampler']]; T = s.acc(S['input'])[:, 0]; V = s.acc(S['output']); k = max(0, int(np.searchsorted(T, t + 1e-4)) - 1); q = V[k]; r[s.nodes[c['target']['node']]['name']] = np.array([q[3], q[0], q[1], q[2]], float)
        return r
def qmul(a, b): return np.array([a[0]*b[0]-a[1]*b[1]-a[2]*b[2]-a[3]*b[3], a[0]*b[1]+a[1]*b[0]+a[2]*b[3]-a[3]*b[2], a[0]*b[2]-a[1]*b[3]+a[2]*b[0]+a[3]*b[1], a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0]])
def mat(q):
    w, x, y, z = q; n = w*w + x*x + y*y + z*z; s = 2 / n
    return np.array([[1 - s*(y*y+z*z), s*(x*y-z*w), s*(x*z+y*w)], [s*(x*y+z*w), 1 - s*(x*x+z*z), s*(y*z-x*w)], [s*(x*z-y*w), s*(y*z+x*w), 1 - s*(x*x+y*y)]])
def quat(m):
    t = np.trace(m)
    if t > 0: s = math.sqrt(t + 1) * 2; return np.array([s / 4, (m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s])
    i = int(np.argmax(np.diag(m))); j, k = (i + 1) % 3, (i + 2) % 3; s = math.sqrt(1 + m[i, i] - m[j, j] - m[k, k]) * 2; q = np.zeros(4)
    q[0] = (m[k, j] - m[j, k]) / s; q[1 + i] = s / 4; q[1 + j] = (m[j, i] + m[i, j]) / s; q[1 + k] = (m[k, i] + m[i, k]) / s; return q
def slerp(a, b, k):       # k may go a little past 1: a finger that closes more than in the clip
    d = float(np.dot(a, b)); b = b if d >= 0 else -b; d = min(1.0, abs(d)); t = math.acos(d)
    if t < 1e-3: return a
    q = (math.sin((1 - k) * t) * a + math.sin(k * t) * b) / math.sin(t); return q / np.linalg.norm(q)

A = Glb(src / 'Modelos/20_Brazos/Brazos_FPS.glb'); id_ = {n.get('name'): i for i, n in enumerate(A.nodes)}
FINGERS = ['Pulgar', 'Indice', 'Medio', 'Anular', 'Menique']; SIDES = {'R': 'Der', 'L': 'Izq'}
OPEN = {'R': ('Puerta_Empujar', 1.1), 'L': ('Puerta_Empujar', 1.1)}; FIST = {'R': ('Mazo_Sostener', 0), 'L': ('Palanca_Forzar', 1.0)}
open_ = {s: A.clip(*OPEN[s]) for s in SIDES}; fist = {s: A.clip(*FIST[s]) for s in SIDES}
ID = np.array([1., 0, 0, 0])
def bones(side, f): return [n for n in id_ if n and n.startswith(f + '_') and n.endswith('_' + SIDES[side])]
# how long and how thick each finger is: from the points of the glove that follow it
def measure():
    m = {}
    for side, S in SIDES.items():
        i = id_['Brazos_Guante_' + S]; prim = A.j['meshes'][A.nodes[i]['mesh']]['primitives'][0]; skin = A.j['skins'][A.nodes[i]['skin']]
        P = A.acc(prim['attributes']['POSITION']).astype(float); J = A.acc(prim['attributes']['JOINTS_0']); W = A.acc(prim['attributes']['WEIGHTS_0']).astype(float); names = [A.nodes[k]['name'] for k in skin['joints']]
        main = np.array([names[J[v][int(np.argmax(W[v]))]] for v in range(len(P))])
        for f in FINGERS:
            j = [A.world(id_[f'{f}_{k}_{S}'])[:3, 3] for k in (1, 2, 3)]; d = (j[2] - j[1]) / np.linalg.norm(j[2] - j[1])
            tip = P[main == f'{f}_3_{S}']; far = (tip - j[2]) @ d; end = float(np.max(far)) if len(tip) else .024; r = []
            for k, (a, e) in enumerate(((j[0], j[1]), (j[1], j[2]), (j[2], j[2] + d * end))):
                v = P[np.isin(main, [f'{f}_{k + 1}_{S}', f'{f}_{k + 1}n_{S}'])]; u = (e - a) / np.linalg.norm(e - a); x = (v - a) @ u; w = np.linalg.norm(v - a - np.outer(x, u), axis=1); r.append(float(np.median(w)) if len(v) else .009)
            m[side, f] = (end, r)
    return m
SIZE = measure()
def chain(side, f, k):    # the joints of a finger in the space of the hand, for how closed each joint is
    S = SIDES[side]; m = np.eye(4)[:3, :3]; p = np.zeros(3); pts = []
    path = []; i = id_[f'{f}_1_{S}']
    while A.nodes[i]['name'] != f'Mano_{S}': path.append(i); i = A.parent[i]
    for i in reversed(path):
        n = A.nodes[i]['name']; p = p + m @ np.array(A.nodes[i].get('translation', [0, 0, 0])); q = ID if n.startswith('Palma') else slerp(open_[side].get(n, ID), fist[side].get(n, ID), k[0])
        m = m @ mat(q)
    pts.append(p)
    for j in (2, 3):
        n = f'{f}_{j}_{S}'; p = p + m @ np.array(A.nodes[id_[n]].get('translation', [0, 0, 0])); pts.append(p); m = m @ mat(slerp(open_[side].get(n, ID), fist[side].get(n, ID), k[j - 1]))
    last = np.array(A.nodes[id_[f'{f}_3_{S}']].get('translation')); u = last / np.linalg.norm(last); pts.append(p + m @ u * (SIZE[side, f][0] - SIZE[side, f][1][2] * .6)); return pts

# ------------------------------------------------------------------ the things ---
files = {f.stem: f for f in (src / 'Modelos').rglob('*.glb')}
SOLID = {}
class Shape:              # how far a point is from the skin of the thing (less than 0: inside)
    def __init__(s, name, d, spin):
        s.kind, s.soft = d.get('shape', 'mesh'), d.get('soft', 0); g = Glb(files[name]); P, N, F, L = [], [], [], []
        for i, n in enumerate(g.nodes):
            if 'mesh' not in n or n.get('name', '') in d.get('without', []): continue
            M = g.world(i) if 'skin' not in n else np.eye(4)
            for p in g.j['meshes'][n['mesh']]['primitives']:
                v = g.acc(p['attributes']['POSITION']).astype(float); k = g.acc(p['attributes']['NORMAL']).astype(float); base = sum(len(x) for x in P)
                P.append(v @ M[:3, :3].T + M[:3, 3]); N.append(k @ np.linalg.inv(M[:3, :3])); F.append(g.acc(p['indices'])[:, 0].astype(int).reshape(-1, 3) + base); L.append(np.full(len(F[-1]), n.get('name') in d.get('loose', [])))      # "loose": hair and the like, that closes nothing
        P, N, F = np.concatenate(P), np.concatenate(N), np.concatenate(F); lo, hi = P.min(0), P.max(0)
        if 'size' in d: lo, hi = np.array([-d['size'][0] / 2, lo[1], -d['size'][2] / 2]), np.array([d['size'][0] / 2, lo[1] + d['size'][1], d['size'][2] / 2])
        s.mid = (lo + hi) / 2; a = math.radians(spin); R = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]); s.size = np.abs(R @ (hi - lo)); s.R = R
        if s.kind in ('mesh', 'solid'):
            T = P[F]; area = np.linalg.norm(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]), axis=1) / 2; rng = np.random.default_rng(1); pick = rng.choice(len(F), 60000, p=area / area.sum()); w = rng.dirichlet((1, 1, 1), 60000)
            q = (P[F[pick]] * w[:, :, None]).sum(1); k = (N[F[pick]] * w[:, :, None]).sum(1); k /= np.linalg.norm(k, axis=1)[:, None] + 1e-9
            q = q - s.mid
            if s.kind == 'solid':      # a thing made of parts that go into each other, or open below: how much of the thing is seen around a point says if it is inside (1) or outside (0)
                if name not in SOLID:
                    lo, hi = q.min(0) - .012, q.max(0) + .012; n = np.ceil((hi - lo) / .006).astype(int) + 1; at = np.stack(np.meshgrid(*[lo[i] + .006 * np.arange(n[i]) for i in range(3)], indexing='ij'), -1).reshape(-1, 3).astype('f4'); a, b = q[:7000].astype('f4'), (k * ~np.concatenate(L)[pick][:, None])[:7000].astype('f4'); W = np.zeros(len(at), 'f4')
                    for i in range(0, len(at), 2000): v = a[None] - at[i:i + 2000, None]; l = np.maximum((v * v).sum(2), .004 ** 2); W[i:i + 2000] = (v * b[None]).sum(2).__truediv__(l * np.sqrt(l)).sum(1) * area.sum() / 7000 / 4 / math.pi
                    SOLID[name] = RegularGridInterpolator([lo[i] + .006 * np.arange(n[i]) for i in range(3)], W.reshape(n), bounds_error=False, fill_value=0)
                s.full = SOLID[name]; out_ = s.full(q + k * .007) < .5; q, k = q[out_], k[out_]      # only the skin that can be touched
            s.p = q @ R.T; s.n = k @ R.T; s.tree = cKDTree(s.p)
    def far(s, x): return s.skin(x) + s.soft      # a soft thing gives way: the hand sinks "soft" metres in it
    def skin(s, x):
        x = np.atleast_2d(x); h = s.size / 2
        if s.kind == 'box': q = np.abs(x) - h; return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0)
        if s.kind == 'ball': r = np.linalg.norm(x / h, axis=1); return (r - 1) * np.linalg.norm(x, axis=1) / np.maximum(r, 1e-6)
        if s.kind == 'can': q = np.stack([np.hypot(x[:, 0], x[:, 2]) - h[0], np.abs(x[:, 1]) - h[1]], 1); return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0)
        d, i = s.tree.query(x, k=5); v = x[:, None] - s.p[i]; side = (v * s.n[i]).sum(2).mean(1)
        if s.kind == 'solid': side = np.where(d[:, 0] > .004, .5 - s.full(x @ s.R), side)
        return np.where(side < 0, -d[:, 0], d[:, 0])

def unit(v): v = np.array(v, float); return v / np.linalg.norm(v)
def turn(back, fingers): y = unit(back); f = unit(fingers); z = unit(y * (f @ y) - f); return np.stack([np.cross(y, z), y, z], 1)
def solve(name, d, side, spin, phase, sh):
    H = d[phase]; g = H.get(side) or dict(H['R'], mirror=True); s = -1 if g.get('mirror') else 1; flip = np.array([s, 1, 1]); h = sh.size / 2
    if g.get('none'): return None
    M = turn(np.array(g['back']) * flip, np.array(g['fingers']) * flip); at = np.array(g['at'], float) * h * flip + np.array(g.get('plus', [0, 0, 0])) * flip
    palm = np.array(g.get('palm', [0, -.035, -.075])) * np.array([s, 1, 1]); pos = at - M @ palm; out_ = M[:, 1]
    pads = np.array([[x, -.032, z] for x in (-.022, 0, .022) for z in (-.045, -.07, -.09)])       # the skin of the palm
    for _ in range(60):                     # the palm rests on it: not inside, not away
        deep = sh.far(pos + pads @ M.T).min() - .002
        if abs(deep) < .0008: break
        pos = pos - out_ * np.clip(deep, -.006, .006) * (1 if deep < 0 or g.get('touch', True) else 0)
    res, info = [], {}
    for f in FINGERS:
        def of(key, other): v = g.get(key, other); v = v.get(f, v.get('*', other)) if isinstance(v, dict) else v; return list(v) if isinstance(v, list) else [v] * 3      # for all the fingers, for one, or for each joint of one
        end, rad = SIZE[side, f]; lo_, hi_, couple = of('least', 0), of('most', 1.12), of('couple', 1); k = lo_; stop = 0
        def gap(k, seg):
            p = [pos + M @ q for q in chain(side, f, k)]; a, b = p[seg], p[seg + 1]; x = np.array([a + (b - a) * t for t in (.25, .5, .75, 1)]); return (sh.far(x) - rad[seg]).min()
        while stop < 3:
            touched = [q for q in range(stop, 3) if gap(k, q) < .0012]
            if touched: stop = max(touched) + 1; continue
            for q in range(stop, 3): k[q] = min(hi_[q], k[q] + .02 * couple[q])
            if all(k[q] >= hi_[q] or not couple[q] for q in range(stop, 3)): break
        if g.get('fixed', {}).get(f) is not None: k = [float(v) for v in g['fixed'][f]]
        info[f] = [round(v, 2) for v in k] + [round(1000 * min(gap(k, q) for q in range(3)), 1)]
        res += [round(v, 2) for v in k]
    if spin == 0 or '-v' in sys.argv: print(f'{name:17s} {phase:5s} {spin:3d} {side}', '  '.join(f"{f[:3]} {v[0]:.2f} {v[1]:.2f} {v[2]:.2f} ({float(v[3]):+.0f}mm)" for f, v in info.items()))
    return {'p': [round(float(v), 4) for v in pos], 'q': [round(float(v), 4) for v in quat(M)], 'f': res}
def merged(a, b): return {k: merged(a[k], b[k]) if isinstance(a.get(k), dict) and isinstance(b.get(k), dict) else b.get(k, a.get(k)) for k in {**a, **b}}
def main():
    D = json.load(open(out)) if only and out.exists() else {'things': {}}
    for name, d in design['things'].items():
        if only and name not in only: continue
        d = merged(design['kinds'][d['kind']], d); D['things'][name] = {'eye': d['eye'], 'spin': {}}
        for spin in (0, 90, 180, 270):
            t = merged(d, d.get('turned', {}).get(str(spin), {})); sh = Shape(name, t, spin)      # "turned": what changes when the thing is turned so
            D['things'][name]['spin'][str(spin)] = {ph: {s: r for s in SIDES if (r := solve(name, t, s, spin, ph, sh))} for ph in ('hold', 'above')}
    # the bones of each finger, open and closed: the scripts mix them
    D['bones'] = {s: [[n, 3 * i + int(n.split('_')[1][0]), [round(float(v), 4) for v in open_[s].get(n, ID)], [round(float(v), 4) for v in fist[s].get(n, ID)]] for i, f in enumerate(FINGERS) for n in bones(s, f)] for s in SIDES}
    json.dump(D, open(out, 'w'), separators=(',', ':')); print('wrote', out, out.stat().st_size // 1024, 'KB')
only = [a for a in only if a != '-v']
if __name__ == '__main__': main()
