"""Keeps only some animations of a glTF / glb file and drops the data nothing uses any more.

Character packs often carry 70-100 animations; a game uses a dozen. This cuts the file to what is kept.

    python3 tools/gltf_prune.py in.glb out.glb Idle Walking_A Running_A ...
    python3 tools/gltf_prune.py in.glb out.glb --rename Walking_A=Walk Idle ...   (keep and rename)

As a module: prune(src, dst, keep) where keep is a list of names or a {old: new} dict.
"""
import json
import struct
import sys


def _read(path):
    data = open(path, "rb").read()
    if data[:4] == b"glTF":
        jl = struct.unpack("<I", data[12:16])[0]
        j = json.loads(data[20:20 + jl])
        off = 20 + jl
        bin_ = b""
        if off < len(data):
            bl = struct.unpack("<I", data[off:off + 4])[0]
            bin_ = data[off + 8:off + 8 + bl]
        return j, bin_
    raise ValueError("only .glb files are supported")


def _write(path, j, bin_):
    js = json.dumps(j, separators=(",", ":")).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    bin_ += b"\0" * ((4 - len(bin_) % 4) % 4)
    total = 12 + 8 + len(js) + (8 + len(bin_) if bin_ else 0)
    out = struct.pack("<III", 0x46546C67, 2, total) + struct.pack("<II", len(js), 0x4E4F534A) + js
    if bin_:
        out += struct.pack("<II", len(bin_), 0x004E4942) + bin_
    open(path, "wb").write(out)


def prune(src, dst, keep):
    if isinstance(keep, (list, tuple)):
        keep = {k: k for k in keep}
    j, bin_ = _read(src)
    anims = [a for a in j.get("animations", []) if a.get("name") in keep]
    for a in anims:
        a["name"] = keep[a["name"]]
    j["animations"] = anims
    # accessors still in use
    used = set()
    for m in j.get("meshes", []):
        for p in m["primitives"]:
            used.update(p["attributes"].values())
            if "indices" in p: used.add(p["indices"])
            for t in p.get("targets", []): used.update(t.values())
    for s in j.get("skins", []):
        if "inverseBindMatrices" in s: used.add(s["inverseBindMatrices"])
    for a in anims:
        for s in a["samplers"]:
            used.add(s["input"]); used.add(s["output"])
    acc_map = {}
    accessors = []
    for i, acc in enumerate(j.get("accessors", [])):
        if i in used:
            acc_map[i] = len(accessors)
            accessors.append(acc)
    # buffer views still in use (accessors + embedded images), copied into a new buffer
    views_used = sorted({a["bufferView"] for a in accessors if "bufferView" in a} |
                        {im["bufferView"] for im in j.get("images", []) if "bufferView" in im})
    view_map, views, blob = {}, [], bytearray()
    for vi in views_used:
        v = dict(j["bufferViews"][vi])
        start = v.get("byteOffset", 0)
        chunk = bin_[start:start + v["byteLength"]]
        while len(blob) % 8: blob.append(0)
        v["byteOffset"] = len(blob)
        v["buffer"] = 0
        blob += chunk
        view_map[vi] = len(views)
        views.append(v)
    for a in accessors:
        if "bufferView" in a: a["bufferView"] = view_map[a["bufferView"]]
    for im in j.get("images", []):
        if "bufferView" in im: im["bufferView"] = view_map[im["bufferView"]]
    for m in j.get("meshes", []):
        for p in m["primitives"]:
            p["attributes"] = {k: acc_map[v] for k, v in p["attributes"].items()}
            if "indices" in p: p["indices"] = acc_map[p["indices"]]
            if "targets" in p: p["targets"] = [{k: acc_map[v] for k, v in t.items()} for t in p["targets"]]
    for s in j.get("skins", []):
        if "inverseBindMatrices" in s: s["inverseBindMatrices"] = acc_map[s["inverseBindMatrices"]]
    for a in anims:
        for s in a["samplers"]:
            s["input"] = acc_map[s["input"]]; s["output"] = acc_map[s["output"]]
    j["accessors"] = accessors
    j["bufferViews"] = views
    j["buffers"] = [{"byteLength": len(blob)}]
    _write(dst, j, bytes(blob))
    return [a["name"] for a in anims]


if __name__ == "__main__":
    args = sys.argv[1:]
    if len(args) < 3:
        print(__doc__)
        sys.exit(1)
    keep = {}
    for k in args[2:]:
        if k == "--rename": continue
        if "=" in k:
            a, b = k.split("=", 1)
            keep[a] = b
        else:
            keep[k] = k
    print("kept:", ", ".join(prune(args[0], args[1], keep)))
