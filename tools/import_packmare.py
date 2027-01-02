#!/usr/bin/env python3
"""Copies the PACKMARE models, textures and sounds into samples/PACKMARE in the form the game reads.
    python3 tools/import_packmare.py <folder with Modelos, Texturas, Audio, Ember> 
Only what the level, scripts and data mention is copied (run it again after using a new model or sound).
Pictures without transparency become .jpg, sounds become .ogg, and data/models.json says where each model is."""
import json, os, re, shutil, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from PIL import Image

src = Path(sys.argv[1])
out = Path(__file__).resolve().parent.parent / 'samples' / 'PACKMARE'
words = set()
for f in [*out.glob('scripts/*.lua'), *out.glob('data/*.json'), *out.glob('levels/*.json')]:
    if f.name != 'models.json': words |= set(re.findall(r'\w+', f.read_text(encoding='utf-8')))
tex, models = {}, {}
def new_top(j, rest):
    """The planks on top of the bench get a wood picture of their own (one metre per picture): close to the eye all day, they need it."""
    bin_ = bytearray(rest[8:]); size = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4}; form = {5126: 'f', 5123: 'H', 5125: 'I', 5121: 'B'}
    def read(i):
        a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; f = '<' + str(size[a['type']]) + form[a['componentType']]
        o = v.get('byteOffset', 0) + a.get('byteOffset', 0); step = v.get('byteStride') or struct.calcsize(f)
        return [struct.unpack_from(f, bin_, o + k * step) for k in range(a['count'])], a
    def write(rows, like, kind=None, target=34962):
        kind = kind or like['type']; comp = like['componentType'] if kind != 'SCALAR' else 5125
        bin_.extend(b'\0' * (-len(bin_) % 4)); o = len(bin_); f = '<' + str(size[kind]) + form[comp]
        for r in rows: bin_.extend(struct.pack(f, *r))
        j['bufferViews'].append({'buffer': 0, 'byteOffset': o, 'byteLength': len(bin_) - o, 'target': target})
        a = {'bufferView': len(j['bufferViews']) - 1, 'componentType': comp, 'count': len(rows), 'type': kind}
        if like.get('normalized') and kind != 'SCALAR': a['normalized'] = True
        if kind == 'VEC3': a['min'] = [min(r[k] for r in rows) for k in range(3)]; a['max'] = [max(r[k] for r in rows) for k in range(3)]
        j['accessors'].append(a); return len(j['accessors']) - 1
    mesh = next(j['meshes'][n['mesh']] for n in j['nodes'] if n.get('name') == 'Banco_Trabajo_Malla'); p = mesh['primitives'][0]
    data = {k: read(i) for k, i in p['attributes'].items()}; idx = [r[0] for r in read(p['indices'])[0]]; P, N = data['POSITION'][0], data['NORMAL'][0]
    high = max(v[1] for v in P) - .06; keep, top = [], []
    for k in range(0, len(idx), 3):
        t = idx[k:k + 3]; (top if all(N[q][1] > .9 and P[q][1] > high for q in t) else keep).extend(t)
    used = sorted(set(top)); place = {q: k for k, q in enumerate(used)}; attrs = {}
    for name, (rows, like) in data.items():
        new = [rows[q] for q in used]
        if name == 'TEXCOORD_0': new = [(P[q][0] + .37 * int((P[q][2] + .525) / .173), P[q][2] + .21 * int((P[q][2] + .525) / .173)) for q in used]
        attrs[name] = write(new, like)
    first = len(j['images'])
    for kind in ('Albedo', 'ORM', 'Normal'): j['images'].append({'uri': f'../../Texturas/Superficies/T_Sup_Madera_Vieja_C_{kind}.png'}); j['textures'].append({'source': len(j['images']) - 1, 'sampler': 0})
    t = len(j['textures']) - 3
    j['materials'].append({'name': 'M_Banco_Tablas', 'normalTexture': {'index': t + 2}, 'pbrMetallicRoughness': {'baseColorFactor': [.78, .73, .68, 1], 'baseColorTexture': {'index': t}, 'metallicRoughnessTexture': {'index': t + 1}, 'metallicFactor': 0, 'roughnessFactor': 1}})
    mesh['primitives'].append({'attributes': attrs, 'indices': write([(place[q],) for q in top], {'componentType': 5125}, 'SCALAR', 34963), 'material': len(j['materials']) - 1})
    p['indices'] = write([(q,) for q in keep], {'componentType': 5125}, 'SCALAR', 34963)
    bin_.extend(b'\0' * (-len(bin_) % 4)); j['buffers'][0]['byteLength'] = len(bin_)
    return struct.pack('<II', len(bin_), 0x004E4942) + bytes(bin_)
for f in sorted((src / 'Modelos').rglob('*.glb')):
    if f.stem not in words: continue
    b = f.read_bytes(); n = struct.unpack('<I', b[12:16])[0]
    j, rest = json.loads(b[20:20 + n]), b[20 + n:]
    if f.stem == 'Banco_Trabajo': rest = new_top(j, rest)
    for im in j.get('images', []):
        if 'uri' not in im: continue
        key = (f.parent / im['uri']).resolve()
        if (src / 'Brazos_2K' / key.name).exists(): key = src / 'Brazos_2K' / key.name
        elif (src / 'Para_2K' / key.parent.name / key.name).exists(): key = src / 'Para_2K' / key.parent.name / key.name      # close to the eye: twice the size
        if key not in tex:
            with Image.open(key) as i:
                alpha = i.mode in ('RGBA', 'LA') and i.getchannel('A').getextrema()[0] < 250
            tex[key] = f'{key.parent.name}/{key.stem}' + ('.png' if alpha else '.jpg')
        im['uri'] = '../../textures/' + tex[key]; im.pop('mimeType', None)
    t = json.dumps(j, separators=(',', ':')).encode(); t += b' ' * (-len(t) % 4)
    dst = out / 'models' / f.parent.name / f.name
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_bytes(struct.pack('<IIIII', 0x46546C67, 2, 20 + len(t) + len(rest), len(t), 0x4E4F534A) + t + rest)
    models[f.stem] = f'models/{f.parent.name}/{f.name}'
    if (f.parent / 'ranuras.json').exists(): shutil.copy(f.parent / 'ranuras.json', dst.parent)

def picture(kv):
    key, dst = kv[0], out / 'textures' / kv[1]
    if dst.exists() and dst.stat().st_mtime > key.stat().st_mtime: return
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.suffix == '.png': shutil.copy(key, dst); return
    with Image.open(key) as i: i.convert('RGB').save(dst, quality=92)

def sound(f):
    music = f.parent.name == 'Musica'
    dst = out / ('music' if music else 'sounds') / (f.stem + '.ogg')
    if f.stem not in words or dst.exists(): return
    dst.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', str(f), '-ac', '2' if music else '1', '-c:a', 'libvorbis', '-q:a', '4', str(dst)], check=True)

for p in [*(src / 'Texturas').rglob('D_*.png'), *(src / 'Texturas').rglob('T_Calco_*_Albedo.png')]:
    if p.stem in words: tex[p] = f'{p.parent.name}/{p.name}'
with ThreadPoolExecutor(os.cpu_count()) as pool:
    list(pool.map(picture, tex.items())); list(pool.map(sound, (src / 'Audio').rglob('*.wav')))
(out / 'data' / 'models.json').write_text(json.dumps(models, indent=0, sort_keys=True))
(out / 'fonts').mkdir(exist_ok=True)
for f in (src / 'Ember' / 'fuentes').iterdir(): shutil.copy(f, out / 'fonts')
print(len(models), 'models,', len(tex), 'pictures')
