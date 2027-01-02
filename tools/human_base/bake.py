#!/usr/bin/env python3
"""Bakes assets/human/base_human.glb from the CC0 assets of MakeHuman.

Only data files released as CC0 are read (base mesh, targets, rig, weights); no program code of
MakeHuman is used. Usage: bake.py <makehuman checkout> <output.glb>

Result: one fixed vertex order with fixed UVs and one fixed skeleton. Every level of detail is an
index list into the same vertices, so morphs, weights and texture masks fit all levels.
Adults only: the baby and child targets are never read.
"""
import heapq, io, json, struct, sys
from collections import defaultdict
from pathlib import Path
import numpy as np
from PIL import Image

REVISION = "a8bc2d54ff0ac92e78ff71431b1023eda42bf482"
BUDGET = {"high": 60000, "medium": 25000, "low": 10000, "far": 3000, "distant": 1000}
RACES = ("african", "asian", "caucasian")
# Expressions of the lowest quality level (15), in order of importance; the rest comes with the face work.
EXPRESSIONS = {
    "JawOpen": ["mouth-open"], "BlinkL": ["eye-left-closure"], "BlinkR": ["eye-right-closure"],
    "EyeWideL": ["eye-left-opened-up"], "EyeWideR": ["eye-right-opened-up"],
    "BrowUpL": ["eyebrows-left-up"], "BrowUpR": ["eyebrows-right-up"],
    "BrowDownL": ["eyebrows-left-down"], "BrowDownR": ["eyebrows-right-down"],
    "Smile": ["mouth-corner-puller"], "MouthFrown": ["mouth-depression"], "MouthPucker": ["mouth-pursing"],
    "MouthStretch": ["mouth-retraction"], "LipsPressed": ["mouth-compression"],
    "NoseWrinkle": ["nose-left-elevation", "nose-right-elevation"],
}


def read_obj(path):
    pos, uv, faces, group = [], [], [], ""
    for line in open(path):
        p = line.split()
        if not p: continue
        if p[0] == "v": pos.append([float(x) for x in p[1:4]])
        elif p[0] == "vt": uv.append([float(x) for x in p[1:3]])
        elif p[0] == "g": group = p[1]
        elif p[0] == "f":
            c = [tuple(int(i) - 1 for i in x.split("/")[:2]) for x in p[1:]]
            faces.append((group, c))
    return np.array(pos), np.array(uv), faces


def read_target(path, n):
    assert "baby" not in path.name and "child" not in path.name, "adults only"
    out = np.zeros((n, 3))
    for line in open(path):
        if line.startswith("#") or not line.strip(): continue
        i, x, y, z = line.split()
        out[int(i)] = float(x), float(y), float(z)
    return out


def simplified_bone(name):
    """Bones the expressions or a game do not need are folded into their carrier."""
    stem = name.split(".")[0]
    side = name[len(stem):]
    if stem.startswith(("tongue",)) or stem in ("special04",): return "jaw"
    if stem.startswith(("levator", "oculi", "orbicularis", "oris", "risorius", "temporalis", "special")): return "head"
    if stem == "breast": return "spine02"
    if stem.startswith("metacarpal"): return "wrist" + side
    if stem.startswith("toe"): return "toe1-1" + side
    return name


def clip(polygon, field):
    """Part of a polygon where `field` >= 0. Corners are {source point: share} mixtures, so the cut edge follows
    every shape and bone like the vertices it lies between."""
    out = []
    for k, (a, ua) in enumerate(polygon):
        b, ub = polygon[(k + 1) % len(polygon)]
        fa, fb = (sum(w * field[i] for i, w in m.items()) for m in (a, b))
        if fa >= 0: out.append((a, ua))
        if (fa >= 0) != (fb >= 0):
            t = fa / (fa - fb)
            m = defaultdict(float)
            for src, share in ((a, 1 - t), (b, t)):
                for i, w in src.items(): m[i] += w * share
            out.append((dict(m), ua * (1 - t) + ub * t))
    return out if len(out) > 2 else []


def normals(pos, tris):
    n = np.zeros_like(pos)
    f = np.cross(pos[tris[:, 1]] - pos[tris[:, 0]], pos[tris[:, 2]] - pos[tris[:, 0]])
    for k in range(3): np.add.at(n, tris[:, k], f)
    l = np.linalg.norm(n, axis=1, keepdims=True)
    return n / np.where(l > 1e-12, l, 1)


class Mesh:
    """Wedges (position, uv) with attributes; `wp` maps a wedge to its position."""
    def __init__(self): self.key, self.wp, self.uv = {}, [], []
    def wedge(self, p, uv):
        k = (p, round(float(uv[0]), 6), round(float(uv[1]), 6))
        if k not in self.key:
            self.key[k] = len(self.wp); self.wp.append(p); self.uv.append((float(uv[0]), float(uv[1])))
        return self.key[k]


def subdivide(pos_all, weights, quads, chosen, mesh):
    """Splits the chosen quads (Catmull-Clark positions inside the chosen area); neighbours get the edge
    midpoints too, so there are no cracks. pos_all: (shapes, points, 3), all shapes go through the same rule."""
    edges, edge_faces = {}, defaultdict(list)
    P = [pos_all[:, i] for i in range(pos_all.shape[1])]
    W = [weights[i] for i in range(len(weights))]
    def add(p, w): P.append(p); W.append(w); return len(P) - 1
    ek = lambda a, b: (a, b) if a < b else (b, a)
    for f, q in enumerate(quads):
        ids = [mesh.wp[w] for w in q]
        for k in range(4): edge_faces[ek(ids[k], ids[(k + 1) % 4])].append(f)
    chosen = set(chosen)
    center = {}
    for f in sorted(chosen):
        ids = [mesh.wp[w] for w in quads[f]]
        center[f] = add(sum(pos_all[:, i] for i in ids) / 4, sum(weights[i] for i in ids) / 4)
    for f in sorted(chosen):
        ids = [mesh.wp[w] for w in quads[f]]
        for k in range(4):
            e = ek(ids[k], ids[(k + 1) % 4])
            if e in edges: continue
            near = edge_faces[e]
            p = (pos_all[:, e[0]] + pos_all[:, e[1]]) / 2
            if len(near) == 2 and all(g in chosen for g in near): p = (p + (P[center[near[0]]] + P[center[near[1]]]) / 2) / 2
            edges[e] = add(p, (weights[e[0]] + weights[e[1]]) / 2)
    tris = []
    for f, q in enumerate(quads):
        ids = [mesh.wp[w] for w in q]
        uv = [np.array(mesh.uv[w]) for w in q]
        mids = [edges.get(ek(ids[k], ids[(k + 1) % 4])) for k in range(4)]
        mw = [None if m is None else mesh.wedge(m, (uv[k] + uv[(k + 1) % 4]) / 2) for k, m in enumerate(mids)]
        if f in chosen:
            c = mesh.wedge(center[f], sum(uv) / 4)
            for k in range(4):
                tris += [(q[k], mw[k], c), (q[k], c, mw[k - 1])]
        elif any(m is not None for m in mw):
            ring = []
            for k in range(4):
                ring.append(q[k])
                if mw[k] is not None: ring.append(mw[k])
            start = next(k for k, w in enumerate(ring) if w in mw) # fan from a midpoint: no flat triangle
            ring = ring[start:] + ring[:start]
            tris += [(ring[0], ring[k], ring[k + 1]) for k in range(1, len(ring) - 1)]
        else:
            tris += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
    return np.stack(P, axis=1), np.array(W), np.array(tris)


def simplify(pos, wedge_pos, tris, parts, weights, budgets, importance):
    """Half-edge collapse with quadric errors. Vertices are only dropped, never moved, so the result
    is an index list into the same vertices. UV seams and open borders keep their line."""
    tris = [tuple(t) for t in tris]
    wp = wedge_pos
    alive = [True] * len(tris)
    around = defaultdict(set)
    for i, t in enumerate(tris):
        for w in t: around[wp[w]].add(i)
    Q = np.zeros((len(pos), 4, 4))
    def plane(t):
        a, b, c = (pos[wp[w]] for w in t)
        n = np.cross(b - a, c - a); l = np.linalg.norm(n)
        return (n / l, l / 2) if l > 1e-14 else (n * 0, 0.0)
    edge_count = defaultdict(int)
    for t in tris:
        n, area = plane(t)
        q = np.append(n, -n @ pos[wp[t[0]]])
        for w in t: Q[wp[w]] += area * np.outer(q, q)
        for k in range(3): edge_count[tuple(sorted((wp[t[k]], wp[t[(k + 1) % 3]])))] += 1
    border = {p for e, c in edge_count.items() if c == 1 for p in e}
    def neighbours(p): return {wp[w] for i in around[p] for w in tris[i]} - {p}
    def plan(u, v):
        """Wedge map u -> v, or None when the collapse would tear the UVs, a part or the surface."""
        shared = around[u] & around[v]
        if not shared: return None
        if u in border and (v not in border or len(shared) != 1): return None
        if len(neighbours(u) & neighbours(v)) != len(shared): return None
        to = {}
        for i in shared:
            a = next(w for w in tris[i] if wp[w] == u); b = next(w for w in tris[i] if wp[w] == v)
            if to.setdefault(a, b) != b: return None
        for i in around[u] - shared:
            old = tris[i]
            a = next(w for w in old if wp[w] == u)
            if a not in to: return None
            new = tuple(to.get(w, w) for w in old)
            n0, _ = plane(old); n1, area = plane(new)
            if area <= 1e-12 or n0 @ n1 < 0.25: return None
        return to
    def cost(u, v):
        h = np.append(pos[v], 1.0)
        bend = np.abs(weights[u] - weights[v]).sum()
        d = np.linalg.norm(pos[u] - pos[v])
        return (float(h @ (Q[u] + Q[v]) @ h) + 1e-7 * d * d + 2e-6 * bend * d) * importance[u]
    version = [0] * len(pos)
    heap = []
    def push(u):
        for v in neighbours(u):
            heapq.heappush(heap, (cost(u, v), u, v, version[u], version[v]))
    for p in sorted(around): push(p)
    count, out = len(tris), []
    for budget in budgets:
        while count > budget and heap:
            _, u, v, a, b = heapq.heappop(heap)
            if version[u] != a or version[v] != b or not around[u]: continue
            to = plan(u, v)
            if to is None: continue
            touched = neighbours(u)
            for i in list(around[u]):
                t = tris[i]
                if any(wp[w] == v for w in t):
                    alive[i] = False; count -= 1
                    for w in t: around[wp[w]].discard(i)
                else:
                    tris[i] = tuple(to.get(w, w) for w in t); around[v].add(i)
            around[u].clear(); Q[v] += Q[u]; version[u] += 1
            for p in touched: version[p] += 1
            for p in sorted(touched):
                push(p)
                for q in neighbours(p):
                    if q not in touched: heapq.heappush(heap, (cost(q, p), q, p, version[q], version[p]))
        keep = [i for i in range(len(tris)) if alive[i]]
        out.append((np.array([tris[i] for i in keep]), np.array([parts[i] for i in keep])))
        if count > budget: print(f"warning: stopped at {count} triangles, budget {budget}")
    return out


class Glb:
    def __init__(self): self.bin, self.views, self.acc = bytearray(), [], []
    def image(self, png): return {"mimeType": "image/png", "bufferView": self.view(png)}
    def view(self, data, target=None):
        while len(self.bin) % 4: self.bin.append(0)
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(data)}
        if target: v["target"] = target
        self.bin += data; self.views.append(v); return len(self.views) - 1
    def accessor(self, a, kind, target=None, bounds=False, normalized=False):
        ct = {np.dtype("f4"): 5126, np.dtype("u2"): 5123, np.dtype("u1"): 5121, np.dtype("u4"): 5125}[a.dtype]
        d = {"bufferView": self.view(a.tobytes(), target), "componentType": ct, "count": len(a), "type": kind}
        if normalized: d["normalized"] = True
        if bounds: d["min"], d["max"] = a.min(0).tolist(), a.max(0).tolist()
        self.acc.append(d); return len(self.acc) - 1
    def sparse(self, a, eps):
        idx = np.nonzero(np.abs(a).max(1) > eps)[0]
        if not len(idx): idx = np.array([0])
        full = np.zeros_like(a); full[idx] = a[idx]
        d = {"componentType": 5126, "count": len(a), "type": "VEC3", "min": full.min(0).tolist(), "max": full.max(0).tolist(),
             "sparse": {"count": len(idx), "indices": {"bufferView": self.view(idx.astype("u2").tobytes()), "componentType": 5123},
                        "values": {"bufferView": self.view(a[idx].astype("f4").tobytes())}}}
        self.acc.append(d); return len(self.acc) - 1
    def write(self, path, doc):
        while len(self.bin) % 4: self.bin.append(0)
        doc |= {"buffers": [{"byteLength": len(self.bin)}], "bufferViews": self.views, "accessors": self.acc}
        js = json.dumps(doc, separators=(",", ":")).encode()
        js += b" " * (-len(js) % 4)
        total = 12 + 8 + len(js) + 8 + len(self.bin)
        Path(path).write_bytes(struct.pack("<III", 0x46546C67, 2, total) + struct.pack("<II", len(js), 0x4E4F534A) + js +
                               struct.pack("<II", len(self.bin), 0x004E4942) + bytes(self.bin))


def main():
    root, output = Path(sys.argv[1]) / "makehuman/data", sys.argv[2]
    pos, uv, faces = read_obj(root / "3dobjs/base.obj")
    n = len(pos)
    T = lambda rel: read_target(root / "targets" / rel, n)
    macro = "macrodetails/"
    race = {(s, a): sum(T(f"{macro}{r}-{s}-{a}.target") for r in RACES) / 3 for s in ("female", "male") for a in ("young", "old")}
    build = lambda s, a, m, w: T(f"{macro}universal-{s}-{a}-{m}muscle-{w}weight.target")
    avg = {(s, a): race[s, a] + build(s, a, "average", "average") for s in ("female", "male") for a in ("young", "old")}
    both = lambda f: (f("female") + f("male")) / 2
    base = pos + both(lambda s: avg[s, "young"])
    shapes = {
        "Female": avg["female", "young"] - both(lambda s: avg[s, "young"]),
        "Male": avg["male", "young"] - both(lambda s: avg[s, "young"]),
        "Old": both(lambda s: avg[s, "old"] - avg[s, "young"]),
        "MuscleLow": both(lambda s: build(s, "young", "min", "average") - build(s, "young", "average", "average")),
        "MuscleHigh": both(lambda s: build(s, "young", "max", "average") - build(s, "young", "average", "average")),
        "WeightLow": both(lambda s: build(s, "young", "average", "min") - build(s, "young", "average", "average")),
        "WeightHigh": both(lambda s: build(s, "young", "average", "max") - build(s, "young", "average", "average")),
        "HeightLow": both(lambda s: T(f"{macro}height/{s}-young-averagemuscle-averageweight-minheight.target")),
        "HeightHigh": both(lambda s: T(f"{macro}height/{s}-young-averagemuscle-averageweight-maxheight.target")),
    }
    body_shapes = len(shapes)
    for name, files in EXPRESSIONS.items():
        shapes[name] = sum(T(f"expression/units/{r}/{f}.target") for r in RACES for f in files) / 3
    names = list(shapes)
    all_pos = np.stack([base] + [base + shapes[k] for k in names]) * 0.1 # decimetres -> metres

    # --- skeleton: joints are the centres of marker vertices, in every shape ---
    rig = json.load(open(root / "rigs/default.mhskel"))
    weights = json.load(open(root / "rigs/default_weights.mhw"))["weights"]
    kept = [b for b in rig["bones"] if simplified_bone(b) == b]
    def kept_parent(b):
        p = rig["bones"][b]["parent"]
        while p and simplified_bone(p) != p: p = rig["bones"][p]["parent"]
        return p
    parent = {b: kept_parent(b) for b in kept}
    order = []
    def visit(p):
        for b in sorted(kept):
            if parent[b] == p: order.append(b); visit(b)
    visit(None)
    joints = np.stack([all_pos[:, rig["joints"][rig["bones"][b]["head"]]].mean(1) for b in order], axis=1)
    W = np.zeros((n, len(order)))
    for b, lst in weights.items():
        j = order.index(simplified_bone(b))
        for i, w in lst: W[i, j] += w
    for side, group in (("L", "helper-l-eye"), ("R", "helper-r-eye")): # eyeballs are rigid
        ids = {p for g, c in faces if g == group for p, _ in c}
        for i in ids: W[i] = 0; W[i, order.index("eye." + side)] = 1
    W /= np.maximum(W.sum(1, keepdims=True), 1e-9)

    # --- parts ---
    PARTS = ["skin", "eyes", "mouth", "underwear"]
    y = all_pos[0, :, 1]
    crotch = y[[p for g, c in faces if g == "helper-genital" for p, _ in c]].min()
    waist = joints[0, order.index("spine04"), 1] - 0.03
    breast = all_pos[0, rig["joints"]["breast.L____tail"]].mean(0)[1]
    limbs = [j for j, b in enumerate(order) if b.startswith(("upperarm", "lowerarm", "wrist", "finger", "shoulder"))]
    torso = 0.35 - W[:, limbs].sum(1)
    bands = [(crotch - 0.055, waist), (breast - 0.085, breast + 0.06)] # shorts and top, metres
    inside = lambda margin: np.any([(y > lo + margin) & (y < hi - margin) for lo, hi in bands], axis=0) & (torso > 0.1)
    covered = inside(0.03) # skin that never shows; without it nothing can poke through the cloth
    mesh, quads, quad_part, used, remap = Mesh(), [], [], [], {}
    def point(p):
        if p not in remap: remap[p] = len(used); used.append(p)
        return remap[p]
    for g, c in faces:
        ids = [p for p, _ in c]
        if g == "body" and not covered[ids].all(): part = 0
        elif g in ("helper-upper-teeth", "helper-lower-teeth", "helper-tongue"): part = 2
        else: continue
        quads.append([mesh.wedge(point(p), uv[t]) for p, t in c]); quad_part.append(part)
    # eyeballs: a model whose corners sit on marker vertices of the base mesh, with the iris in its texture
    eye_pos, eye_uv, eye_faces = read_obj(root / "eyes/low-poly/low-poly.obj")
    lines = (root / "eyes/low-poly/low-poly.mhclo").read_text().split("verts 0")[1].split()
    on = [int(i) for i in lines[:len(eye_pos)]]
    for _, c in eye_faces:
        quads.append([mesh.wedge(point(on[p]), eye_uv[t]) for p, t in c]); quad_part.append(1)
    # underwear: the body-hugging helper surface, cut to clean edges; loose triangles, not part of `quads`
    cloth, cuts = [], {}
    def corner(m):
        m = {i: w for i, w in m.items() if w > 1e-9}
        if len(m) == 1: return point(next(iter(m)))
        key = tuple(sorted((i, round(w, 9)) for i, w in m.items()))
        if key not in cuts: cuts[key] = len(cuts)
        return -1 - cuts[key]
    for g, c in faces:
        if g != "helper-tights": continue
        for lo, hi in bands:
            poly = [({p: 1.0}, uv[t]) for p, t in c]
            for field in (y - lo, hi - y, torso): poly = clip(poly, field) if poly else poly
            if poly: cloth.append([(corner(m), t) for m, t in poly])
    plain_points = len(used)
    P = np.concatenate([all_pos[:, used]] + ([np.stack([sum(w * all_pos[:, i] for i, w in k) for k in cuts], axis=1)] if cuts else []), axis=1)
    W = np.concatenate([W[used]] + ([np.stack([sum(w * W[i] for i, w in k) for k in cuts])] if cuts else []))
    cloth_tris = []
    for poly in cloth:
        q = [mesh.wedge(p if p >= 0 else plain_points - 1 - p, t) for p, t in poly]
        cloth_tris += [(q[0], q[k], q[k + 1]) for k in range(1, len(q) - 1)]
    cloth_tris = [t for t in cloth_tris if np.linalg.norm(np.cross(*(P[0, mesh.wp[t[k]]] - P[0, mesh.wp[t[0]]] for k in (1, 2)))) > 1e-9]

    # --- high: refine face, then hands, until the budget is full ---
    head, hand = order.index("head"), [j for j, b in enumerate(order) if b.startswith(("finger", "wrist"))]
    jaw = order.index("jaw")
    def rank(f):
        ids = [mesh.wp[w] for w in quads[f]]
        face = W[ids][:, [head, jaw]].sum(1).mean() * (P[0, ids, 2].mean() - joints[0, head, 2] > -0.02)
        return max(face * 2, W[ids][:, hand].sum(1).mean(), W[ids][:, [head, jaw]].sum(1).mean() * 0.9)
    skin = [f for f in range(len(quads)) if quad_part[f] == 0]
    ranked = sorted((f for f in skin if rank(f) > 0.5), key=lambda f: -rank(f))
    plain = len(quads) * 2 + len(cloth_tris)
    chosen = ranked[: max(0, (BUDGET["high"] - plain - 900) // 6)]
    base_tris = np.array([t for q in quads for t in ((q[0], q[1], q[2]), (q[0], q[2], q[3])) if len(set(t)) == 3] + cloth_tris)
    cloth_points = {mesh.wp[w] for t in cloth_tris for w in t}
    first = {mesh.wp[w]: k for q, k in zip(quads, quad_part) for w in q}
    part_of = lambda t: next((first[mesh.wp[w]] for w in t if mesh.wp[w] in first and mesh.wp[w] not in cloth_points), 3 if all(mesh.wp[w] in cloth_points for w in t) else 0)
    base_part = np.array([part_of(t) for t in base_tris])
    P, W, high = subdivide(P, W, quads, chosen, mesh)
    high = np.array([t for t in high if len(set(t)) == 3] + cloth_tris)
    high_part = np.array([part_of(t) for t in high])
    wp = np.array(mesh.wp)
    # --- lower levels: drop vertices of the plain mesh, face last ---
    importance = 1 + 5 * W[:, [head, jaw]].sum(1) + 1.5 * W[:, hand].sum(1)
    levels = [(high, high_part)] + simplify(P[0], mesh.wp, base_tris, base_part, W,
                                            [BUDGET[k] for k in ("medium", "low", "far", "distant")], importance)

    # --- attributes per wedge ---
    idx = np.argsort(-W, axis=1)[:, :4]
    w4 = np.take_along_axis(W, idx, 1); w4 /= w4.sum(1, keepdims=True)
    u8 = np.floor(w4 * 255 + 1e-9).astype(int); u8[:, 0] += 255 - u8.sum(1)
    idx[u8 == 0] = 0
    pt = wp[high]
    N = np.stack([normals(p, pt) for p in P])
    assert len(wp) < 65536
    g = Glb()
    attrs = {"POSITION": g.accessor(P[0][wp].astype("f4"), "VEC3", 34962, bounds=True),
             "NORMAL": g.accessor(N[0][wp].astype("f4"), "VEC3", 34962),
             "TEXCOORD_0": g.accessor((np.array(mesh.uv) * [1, -1] + [0, 1]).astype("f4"), "VEC2", 34962),
             "JOINTS_0": g.accessor(idx[wp].astype("u1"), "VEC4", 34962),
             "WEIGHTS_0": g.accessor(u8[wp].astype("u1"), "VEC4", 34962, normalized=True)}
    targets = [{"POSITION": g.sparse((P[i + 1] - P[0])[wp], 2e-5), "NORMAL": g.sparse((N[i + 1] - N[0])[wp], 4e-3)}
               for i in range(len(names))]
    meshes = []
    for name, (tris, parts) in zip(BUDGET, levels):
        prims = [{"attributes": attrs, "targets": targets, "material": k,
                  "indices": g.accessor(tris[parts == k].astype("u2").ravel(), "SCALAR", 34963)}
                 for k in range(len(PARTS)) if (parts == k).any()]
        meshes.append({"name": "human_" + name, "primitives": prims, "weights": [0] * len(names), "extras": {"targetNames": names}})
        print(name, len(tris), "triangles", {PARTS[k]: int((parts == k).sum()) for k in range(len(PARTS))})
    nodes = []
    for j, b in enumerate(order):
        p = parent[b]
        at = joints[0, j] - (joints[0, order.index(p)] if p else 0)
        nodes.append({"name": b, "translation": at.tolist()})
        kids = [order.index(c) for c in order if parent[c] == b]
        if kids: nodes[-1]["children"] = kids
    ibm = np.tile(np.eye(4), (len(order), 1, 1)); ibm[:, 3, :3] = -joints[0]
    skin_acc = g.accessor(ibm.reshape(-1, 16).astype("f4"), "MAT4")
    nodes.append({"name": "human", "mesh": 0, "skin": 0})
    shapes_rest = {n_: (joints[i + 1] - joints[0]).round(5).tolist() for i, n_ in enumerate(names[:body_shapes])}
    iris = io.BytesIO()
    Image.open(root / "eyes/materials/brown_eye.png").convert("RGB").resize((512, 512), Image.LANCZOS).save(iris, "PNG", optimize=True)
    image = g.image(iris.getvalue())
    mat = lambda n_, c, r: {"name": n_, "pbrMetallicRoughness": {"baseColorFactor": c + [1], "metallicFactor": 0, "roughnessFactor": r}}
    materials = [mat("skin", [0.60, 0.36, 0.26], 0.5), mat("eyes", [1, 1, 1], 0.12), mat("mouth", [0.5, 0.25, 0.22], 0.4),
                 mat("underwear", [0.09, 0.1, 0.13], 0.85)]
    materials[1]["pbrMetallicRoughness"]["baseColorTexture"] = {"index": 0}
    g.write(output, {
        "asset": {"version": "2.0", "generator": "FuhGameEngine tools/human_base/bake.py", "copyright": "CC0 1.0, based on MakeHuman assets",
                  "extras": {"source": "https://github.com/makehumancommunity/makehuman", "revision": REVISION, "license": "CC0-1.0",
                             "bodyShapes": body_shapes, "levels": list(BUDGET), "jointShapes": shapes_rest}},
        "scene": 0, "scenes": [{"nodes": [0, len(nodes) - 1]}], "nodes": nodes, "meshes": meshes,
        "materials": materials,
        "images": [image], "textures": [{"source": 0}],
        "skins": [{"name": "human", "joints": list(range(len(order))), "inverseBindMatrices": skin_acc, "skeleton": 0}]})
    print(len(wp), "vertices", len(order), "joints", "height", round(float(np.ptp(P[0][:, 1])), 3), "m,", Path(output).stat().st_size, "bytes")


main()
