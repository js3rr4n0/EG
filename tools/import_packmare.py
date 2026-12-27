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
for f in sorted((src / 'Modelos').rglob('*.glb')):
    if f.stem not in words: continue
    b = f.read_bytes(); n = struct.unpack('<I', b[12:16])[0]
    j, rest = json.loads(b[20:20 + n]), b[20 + n:]
    for im in j.get('images', []):
        if 'uri' not in im: continue
        key = (f.parent / im['uri']).resolve()
        if (src / 'Brazos_2K' / key.name).exists(): key = src / 'Brazos_2K' / key.name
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
    if dst.exists(): return
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.suffix == '.png': shutil.copy(key, dst); return
    with Image.open(key) as i: i.convert('RGB').save(dst, quality=90)

def sound(f):
    music = f.parent.name == 'Musica'
    dst = out / ('music' if music else 'sounds') / (f.stem + '.ogg')
    if f.stem not in words or dst.exists(): return
    dst.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', str(f), '-ac', '2' if music else '1', '-c:a', 'libvorbis', '-q:a', '4', str(dst)], check=True)

for p in (src / 'Texturas').rglob('D_*.png'):
    if p.stem in words: tex[p] = f'{p.parent.name}/{p.name}'
with ThreadPoolExecutor(os.cpu_count()) as pool:
    list(pool.map(picture, tex.items())); list(pool.map(sound, (src / 'Audio').rglob('*.wav')))
(out / 'data' / 'models.json').write_text(json.dumps(models, indent=0, sort_keys=True))
(out / 'fonts').mkdir(exist_ok=True)
for f in (src / 'Ember' / 'fuentes').iterdir(): shutil.copy(f, out / 'fonts')
print(len(models), 'models,', len(tex), 'pictures')
