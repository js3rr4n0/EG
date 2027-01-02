#!/usr/bin/env python3
"""Puts a game inside the Android app that GitHub compiled, and signs it.
    python3 tools/make_apk.py shell.apk <exported game folder, or a project folder> out.apk [--key key.pem] [--astc 6] [--max 1024] [--icon icon.png] [--abi arm64-v8a] [--arg=--overlay --arg=2]
The game's files never leave this computer. Pictures become ASTC (.etx), which phones read without opening them; --astc 0 leaves them as they are.
Keep the key: Android only installs a new version on top of the old one if both have the same signature.   pip install cryptography astc-encoder-py pillow numpy"""
import argparse, concurrent.futures as cf, hashlib, io, json, os, shutil, struct, sys, tempfile, zipfile, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
PIC = {'.png', '.jpg', '.jpeg', '.tga', '.bmp'}

# ------------------------------------------------------------------ pictures ---
def etx(job):
    src, dst, block, biggest = job
    import astc_encoder.pil_codec  # noqa: F401 (checks that it is there)
    import astc_encoder as A, numpy as np
    from PIL import Image
    Image.MAX_IMAGE_PIXELS = None
    im = Image.open(src); alpha = im.mode in ('RGBA', 'LA', 'PA') or 'transparency' in im.info; im = im.convert('RGBA')
    if alpha and im.getextrema()[3][0] >= 250: alpha = False
    while max(im.size) > biggest: im = im.resize((max(1, im.width // 2), max(1, im.height // 2)), Image.BOX)
    low = str(src).lower(); normal = any(k in low for k in ('_normal', '_nrm', '_nor.', '_n.', 'normalmap'))
    conf = A.ASTCConfig(A.ASTCProfile.LDR, block, block, quality=60 if max(im.size) <= 2048 else 30); ctx = A.ASTCContext(conf); swz = A.ASTCSwizzle.from_str('RGBA'); levels = []
    px = im
    while True:
        out = ctx.compress(A.ASTCImage(A.ASTCType.U8, px.width, px.height, 1, px.tobytes()), swz); levels.append(out)
        if max(px.size) <= 1 or len(levels) >= 14: break
        px = px.resize((max(1, px.width // 2), max(1, px.height // 2)), Image.BOX)
        if normal: v = np.asarray(px).astype('f4'); n = v[..., :3] / 127.5 - 1; n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-4); v[..., :3] = (n + 1) * 127.5; px = Image.fromarray(v.round().clip(0, 255).astype('u1'))
    with open(dst, 'wb') as f:
        f.write(b'ETX1' + struct.pack('<5I', im.width, im.height, len(levels), alpha, block))
        for l in levels: f.write(struct.pack('<I', len(l)) + l)
    return os.path.getsize(dst)

# ------------------------------------------------------------------ the APK: aligned and signed (scheme v2) ---
def lp(b): return struct.pack('<I', len(b)) + b
def load_key(path):
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization as s
    from cryptography.hazmat.primitives.asymmetric import rsa
    from cryptography.x509.oid import NameOID
    import datetime
    if path and Path(path).exists():
        raw = Path(path).read_bytes(); return s.load_pem_private_key(raw, None), x509.load_pem_x509_certificate(raw)
    key = rsa.generate_private_key(public_exponent=65537, key_size=2048); name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, 'Ember game')]); now = datetime.datetime(2026, 1, 1)
    cert = x509.CertificateBuilder().subject_name(name).issuer_name(name).public_key(key.public_key()).serial_number(x509.random_serial_number()).not_valid_before(now).not_valid_after(now + datetime.timedelta(days=365 * 40)).sign(key, hashes.SHA256())
    if path: Path(path).write_bytes(key.private_bytes(s.Encoding.PEM, s.PrivateFormat.PKCS8, s.NoEncryption()) + cert.public_bytes(s.Encoding.PEM)); print('new key:', path)
    return key, cert
def sign(path, key_file):
    from cryptography.hazmat.primitives import hashes, serialization as s
    from cryptography.hazmat.primitives.asymmetric import padding
    key, cert = load_key(key_file); size = os.path.getsize(path)
    with open(path, 'rb') as f: f.seek(max(0, size - 66000)); tail = f.read(); at = tail.rfind(b'PK\5\6'); eocd = tail[at:]; cd_size, cd_at = struct.unpack('<II', eocd[12:20])
    chunks = []
    def section(read, n):
        while n > 0: d = read(min(n, 1 << 20)); n -= len(d); chunks.append(hashlib.sha256(b'\xa5' + struct.pack('<I', len(d)) + d).digest())
    with open(path, 'rb') as f:
        section(f.read, cd_at); cd = f.read(cd_size); section(io.BytesIO(cd).read, cd_size); section(io.BytesIO(eocd).read, len(eocd))      # the directory begins where the signature will begin, so its place does not change for the sum
    digest = hashlib.sha256(b'\x5a' + struct.pack('<I', len(chunks)) + b''.join(chunks)).digest(); ALG = 0x0103
    data = lp(lp(struct.pack('<I', ALG) + lp(digest))) + lp(lp(cert.public_bytes(s.Encoding.DER))) + lp(b'')
    sig = key.sign(data, padding.PKCS1v15(), hashes.SHA256())
    signer = lp(data) + lp(lp(struct.pack('<I', ALG) + lp(sig))) + lp(key.public_key().public_bytes(s.Encoding.DER, s.PublicFormat.SubjectPublicKeyInfo))
    v2 = lp(lp(signer)); pairs = struct.pack('<QI', len(v2) + 4, 0x7109871A) + v2; n = len(pairs) + 24; block = struct.pack('<Q', n) + pairs + struct.pack('<Q', n) + b'APK Sig Block 42'
    with open(path, 'r+b') as f: f.seek(cd_at); f.truncate(); f.write(block + cd + eocd[:16] + struct.pack('<I', cd_at + len(block)) + eocd[20:])
class Apk:
    """a zip whose stored files begin at a multiple of 4 (16384 for libraries)"""
    def __init__(s, path): s.f = open(path, 'wb'); s.dir = []
    def add(s, name, data, squeeze=True):
        raw = data if isinstance(data, bytes) else Path(data).read_bytes(); body, how = raw, 0
        if squeeze: c = zlib.compressobj(6, zlib.DEFLATED, -15); z = c.compress(raw) + c.flush(); body, how = (z, 8) if len(z) < len(raw) * .97 else (raw, 0)
        at = s.f.tell(); n = name.encode(); pad = 0
        if how == 0: step = 16384 if name.endswith('.so') else 4; pad = -(at + 30 + len(n)) % step
        head = struct.pack('<HHHHHIIIHH', 20, 0x800, how, 0, 0x5A21, zlib.crc32(raw), len(body), len(raw), len(n), 0)
        s.f.write(b'PK\3\4' + head[:-2] + struct.pack('<H', pad) + n + b'\0' * pad + body); s.dir.append((n, head, at))
    def close(s):
        at = s.f.tell()
        for n, head, where in s.dir: s.f.write(b'PK\1\2' + struct.pack('<H', 20) + head + struct.pack('<HHHII', 0, 0, 0, 0, where) + n)
        size = s.f.tell() - at; s.f.write(b'PK\5\6' + struct.pack('<HHHHIIH', 0, 0, len(s.dir), len(s.dir), size, at, 0)); s.f.close()

def main():
    p = argparse.ArgumentParser(); p.add_argument('shell'); p.add_argument('game'); p.add_argument('out'); p.add_argument('--key'); p.add_argument('--astc', type=int, default=6); p.add_argument('--max', type=int, default=2048); p.add_argument('--keep', action='append', default=[], help='folder whose pictures stay as they are'); p.add_argument('--icon'); p.add_argument('--abi', default=''); p.add_argument('--arg', action='append', default=[]); p.add_argument('--cache', default=str(Path(tempfile.gettempdir()) / 'ember_astc'))
    a = p.parse_args(); game = Path(a.game); files = {}
    def take(folder, into):
        for f in sorted(Path(folder).rglob('*')):
            if f.is_file() and f.suffix != '.exe' and '/saves/' not in '/' + str(f.relative_to(folder)) and 'thumbs/' not in str(f): files[into + f.relative_to(folder).as_posix()] = f
    if (game / 'game.json').exists(): take(game, '')
    else:      # a project: what every game needs from the engine, and its own files on top
        for d in ('effects', 'luts', 'fonts', 'textures/fx', 'library'):
            if (ROOT / 'assets' / d).exists(): take(ROOT / 'assets' / d, 'assets/' + d + '/')
        take(game, 'assets/'); pj = json.loads((game / 'project.json').read_text()); files['game.json'] = json.dumps({'name': pj.get('name', game.name), 'scene': pj.get('startLevel', 'levels/main.scene.json')}).encode()
    files = {k: v for k, v in files.items() if k.startswith('assets/') or k == 'game.json'}
    if a.astc:
        jobs = []; cache = Path(a.cache); cache.mkdir(parents=True, exist_ok=True)
        for k, f in list(files.items()):
            if isinstance(f, Path) and f.suffix.lower() in PIC and ('/textures/' in k or '/models/' in k) and '/fx/' not in k and not any('/' + d + '/' in k for d in a.keep):
                st = f.stat(); c = cache / (hashlib.sha1(f'{f}|{st.st_size}|{st.st_mtime_ns}|{a.astc}|{a.max}'.encode()).hexdigest() + '.etx'); del files[k]; files[k + '.etx'] = c
                if not c.exists(): jobs.append((str(f), str(c), a.astc, a.max))
        print(len(jobs), 'pictures to compress')
        with cf.ProcessPoolExecutor() as ex:
            for i, _ in enumerate(ex.map(etx, jobs)):
                if i % 50 == 49: print(i + 1, flush=True)
    if a.arg: files['args.txt'] = '\n'.join(a.arg).encode() + b'\n'
    out = Apk(a.out); z = zipfile.ZipFile(a.shell)
    for n in z.namelist():
        if n.startswith('META-INF/') or (a.abi and n.startswith('lib/') and a.abi not in n): continue
        d = z.read(n)
        if a.icon and n.startswith('res/') and n.endswith('.png'): d = Path(a.icon).read_bytes()
        out.add(n, d, n != 'resources.arsc')
    size = lambda v: len(v) if isinstance(v, bytes) else v.stat().st_size
    sums = hashlib.sha256(); lines = []
    for k in sorted(files): v = files[k]; sums.update(k.encode() + hashlib.sha256(v if isinstance(v, bytes) else v.read_bytes()).digest()); lines.append(f'{size(v)} {k}')
    out.add('assets/files.txt', (sums.hexdigest()[:20] + '\n' + '\n'.join(lines)).encode())
    for k in sorted(files): out.add('assets/game/' + k, files[k], not k.endswith(('.ogg', '.mp3', '.jpg', '.png')))
    out.close(); sign(a.out, a.key); print(a.out, round(os.path.getsize(a.out) / 1e6, 1), 'MB,', len(files), 'files,', round(sum(size(v) for v in files.values()) / 1e6, 1), 'MB on the phone')
if __name__ == '__main__': main()
