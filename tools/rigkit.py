"""Tiny toolkit to build stylised rigged + animated glTF characters out of rounded boxes.
Used by make_horse.py (make_explorer.py predates it and has its own copy)."""
import json, math, struct
import numpy as np

X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


def quat(axis, deg):
    a = math.radians(deg) / 2
    ax = np.array(axis, float); ax /= np.linalg.norm(ax)
    return (*(ax * math.sin(a)), math.cos(a))


def qmul(a, b):
    x1, y1, z1, w1 = a; x2, y2, z2, w2 = b
    return (w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2, w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
            w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2, w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2)


class Rig:
    def __init__(self, bones, mats):
        self.bones = bones                       # (name, parent, offset) built facing -Z
        self.idx = {b[0]: i for i, b in enumerate(bones)}
        self.glob = {}
        for name, parent, off in bones:
            self.glob[name] = np.array(off, float) + (self.glob[parent] if parent else 0)
        self.mats = mats
        self.prims = {k: {"p": [], "n": [], "j": [], "i": []} for k in mats}
        self.clips = []

    def g(self, name, dy=0.0, dx=0.0, dz=0.0):
        return self.glob[name] + np.array([dx, dy, dz])

    def box(self, mat, bone, center, size, round_=0.35, seg=3):
        P = self.prims[mat]
        base = len(P["p"])
        c = np.array(center, float); s = np.array(size, float) / 2
        verts, idx = [], []
        faces = [((1, 0, 0), (0, 1, 0), (0, 0, 1)), ((-1, 0, 0), (0, 0, 1), (0, 1, 0)), ((0, 1, 0), (0, 0, 1), (1, 0, 0)),
                 ((0, -1, 0), (1, 0, 0), (0, 0, 1)), ((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (0, 1, 0), (1, 0, 0))]
        for n, u, v in faces:
            n, u, v = map(np.array, (n, u, v))
            start = len(verts)
            for a in range(seg + 1):
                for b in range(seg + 1):
                    q = n + u * (a / seg * 2 - 1) + v * (b / seg * 2 - 1)
                    sph = q / np.linalg.norm(q)
                    verts.append(q * (1 - round_) + sph * round_ * np.sqrt(3) * 0.75)
            for a in range(seg):
                for b in range(seg):
                    i0 = start + a * (seg + 1) + b
                    idx += [i0, i0 + seg + 1, i0 + seg + 2, i0, i0 + seg + 2, i0 + 1]
        verts = np.array(verts)
        verts = verts / np.abs(verts).max(axis=0) * s
        norms = np.zeros_like(verts)
        for k in range(0, len(idx), 3):
            a, b, cc = verts[idx[k]], verts[idx[k + 1]], verts[idx[k + 2]]
            fn = np.cross(b - a, cc - a)
            if np.dot(fn, a + b + cc) < 0:
                idx[k + 1], idx[k + 2] = idx[k + 2], idx[k + 1]
                fn = -fn
            for t in (idx[k], idx[k + 1], idx[k + 2]): norms[t] += fn
        norms /= np.linalg.norm(norms, axis=1, keepdims=True) + 1e-9
        for p, nn in zip(verts, norms):
            P["p"].append(tuple(p + c)); P["n"].append(tuple(nn)); P["j"].append(self.idx[bone])
        P["i"] += [base + i for i in idx]

    def clip(self, name, duration, fps, pose_fn, root="Body"):
        frames = int(duration * fps) + 1
        times = [i / fps for i in range(frames)]
        rot = {b[0]: [] for b in self.bones}
        root_t = []
        r0 = np.array(self.bones[self.idx[root]][2], float)
        for t in times:
            ph = t / duration * 2 * math.pi
            rots, dy = pose_fn(ph, t)
            for b in self.bones:
                rot[b[0]].append(rots.get(b[0], (0, 0, 0, 1)))
            root_t.append(tuple(r0 + np.array([0, dy, 0])))
        self.clips.append((name, times, rot, root_t, self.idx[root]))

    def write(self, path, mesh_name="Mesh"):
        FLIP = np.array([-1.0, 1.0, -1.0], np.float32)   # written facing +Z like other glTF characters
        flip_q = lambda q: (-q[0], q[1], -q[2], q[3])
        blob = bytearray(); views, accessors = [], []

        def push(data, target=None):
            while len(blob) % 4: blob.append(0)
            off = len(blob); blob.extend(data)
            v = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
            if target: v["target"] = target
            views.append(v); return len(views) - 1

        def accessor(arr, ctype, typ, target=None, minmax=False):
            v = push(arr.tobytes(), target)
            a = {"bufferView": v, "componentType": ctype, "count": arr.shape[0], "type": typ}
            if minmax:
                a["min"] = arr.min(axis=0).tolist() if arr.ndim > 1 else [float(arr.min())]
                a["max"] = arr.max(axis=0).tolist() if arr.ndim > 1 else [float(arr.max())]
            accessors.append(a); return len(accessors) - 1

        materials, primitives = [], []
        for mat, (col, rough, metal) in self.mats.items():
            P = self.prims[mat]
            if not P["i"]: continue
            materials.append({"name": mat, "pbrMetallicRoughness": {"baseColorFactor": [*col, 1.0], "metallicFactor": metal, "roughnessFactor": rough}})
            pos = np.array(P["p"], np.float32) * FLIP
            nrm = np.array(P["n"], np.float32) * FLIP
            jnt = np.zeros((len(P["j"]), 4), np.uint16); jnt[:, 0] = P["j"]
            wgt = np.zeros((len(P["j"]), 4), np.float32); wgt[:, 0] = 1.0
            primitives.append({"attributes": {"POSITION": accessor(pos, 5126, "VEC3", 34962, True), "NORMAL": accessor(nrm, 5126, "VEC3", 34962),
                                              "JOINTS_0": accessor(jnt, 5123, "VEC4", 34962), "WEIGHTS_0": accessor(wgt, 5126, "VEC4", 34962)},
                               "indices": accessor(np.array(P["i"], np.uint32), 5125, "SCALAR", 34963), "material": len(materials) - 1})
        nodes = [{"name": n, "translation": list(map(float, np.array(o) * FLIP))} for n, p, o in self.bones]
        for i, (name, parent, off) in enumerate(self.bones):
            kids = [j for j, b in enumerate(self.bones) if b[1] == name]
            if kids: nodes[i]["children"] = kids
        inv = []
        for name, parent, off in self.bones:
            m = np.eye(4, dtype=np.float32); m[:3, 3] = -self.glob[name] * FLIP
            inv.append(m.T.flatten())
        ibm = accessor(np.array(inv, np.float32), 5126, "MAT4")
        mesh_node = len(nodes)
        nodes.append({"name": mesh_name, "mesh": 0, "skin": 0})
        anims = []
        for name, times, rot, root_t, root_i in self.clips:
            tacc = accessor(np.array(times, np.float32), 5126, "SCALAR", None, True)
            samplers, channels = [], []
            for b in self.bones:
                vals = np.array([flip_q(q) for q in rot[b[0]]], np.float32)
                samplers.append({"input": tacc, "output": accessor(vals, 5126, "VEC4"), "interpolation": "LINEAR"})
                channels.append({"sampler": len(samplers) - 1, "target": {"node": self.idx[b[0]], "path": "rotation"}})
            samplers.append({"input": tacc, "output": accessor(np.array(root_t, np.float32) * FLIP, 5126, "VEC3"), "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": root_i, "path": "translation"}})
            anims.append({"name": name, "samplers": samplers, "channels": channels})
        roots = [i for i, b in enumerate(self.bones) if b[1] is None]
        gltf = {"asset": {"version": "2.0", "generator": "Ember rigkit.py"}, "scene": 0, "scenes": [{"nodes": roots + [mesh_node]}],
                "nodes": nodes, "meshes": [{"name": mesh_name, "primitives": primitives}],
                "skins": [{"joints": list(range(len(self.bones))), "inverseBindMatrices": ibm, "skeleton": roots[0]}],
                "materials": materials, "animations": anims, "accessors": accessors, "bufferViews": views,
                "buffers": [{"byteLength": len(blob)}]}
        js = json.dumps(gltf, separators=(",", ":")).encode()
        while len(js) % 4: js += b" "
        while len(blob) % 4: blob.append(0)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(blob)))
            f.write(struct.pack("<II", len(js), 0x4E4F534A)); f.write(js)
            f.write(struct.pack("<II", len(blob), 0x004E4942)); f.write(bytes(blob))
        tris = sum(len(P["i"]) for P in self.prims.values()) // 3
        print("wrote", path, tris, "triangles,", len(self.clips), "clips")
