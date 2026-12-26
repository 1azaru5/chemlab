#!/usr/bin/env python3
"""Check the exported models without Blender: python3 art/apparatus/check.py

Reads each .glb by itself, so a mistake in the generator cannot hide a mistake in the result.
"""
import json
import math
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "game", "assets", "apparatus")
ROLES = {f[:-5] for f in os.listdir(os.path.join(OUT, "materials")) if f.endswith(".tres")}
NEEDS = {"beaker": "mouth spout", "erlenmeyer": "mouth", "test_tube": "mouth", "burette": "mouth tip stopcock", "pipette": "mouth tip", "cylinder": "mouth spout",
         "weighing_boat": "mouth", "calorimeter": "mouth probe stirrer", "funnel": "mouth tip paper", "filter_paper": "mouth", "gas_tube": "mouth", "trough": "mouth",
         "bottle": "mouth label", "wash_bottle": "mouth tip", "stopper_tube": "inlet outlet", "balance": "pan screen", "ph_meter": "screen probe cable", "thermometer": "screen probe",
         "barometer": "screen wall", "bunsen_burner": "flame gas_inlet", "hot_plate": "plate", "drying_oven": "shelf shelf_lower screen", "burette_stand": "clamp burette flask",
         "tripod": "support", "spatula": "scoop", "stirring_rod": "tip", "fume_hood": "screen work_surface", "fire_extinguisher": "nozzle", "eyewash": "water", "lab_coat": "hook"}
OUTSIDE = {"electrode", "door_left", "door_right"}   # parts that may stand outside the given size
problems = []


class Glb:
    def __init__(self, path):
        with open(path, "rb") as f:
            data = f.read()
        size = struct.unpack_from("<I", data, 12)[0]
        self.j = json.loads(data[20:20 + size])
        self.b = data[20 + size + 8:]
        self.at = {}
        self.walk(self.j["scenes"][0]["nodes"][0], (0, 0, 0), "")

    def walk(self, i, origin, _):
        n = self.j["nodes"][i]
        t = n.get("translation", (0, 0, 0))
        here = tuple(a + b for a, b in zip(origin, t))
        self.at[n["name"]] = (here, n)
        for c in n.get("children", []):
            self.walk(c, here, n["name"])

    def read(self, i):
        a = self.j["accessors"][i]
        v = self.j["bufferViews"][a["bufferView"]]
        code, width = {5126: ("f", 4), 5123: ("H", 2), 5125: ("I", 4), 5121: ("B", 1)}[a["componentType"]]
        k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        flat = struct.unpack_from(f"<{a['count'] * k}{code}", self.b, v.get("byteOffset", 0) + a.get("byteOffset", 0))
        return [flat[j:j + k] for j in range(0, len(flat), k)] if k > 1 else list(flat)

    def surfaces(self, name):
        """(material, points relative to the model, uvs, triangles) of a node."""
        origin, node = self.at[name]
        for p in self.j["meshes"][node["mesh"]]["primitives"]:
            points = [tuple((a + b) * 1000 for a, b in zip(origin, q)) for q in self.read(p["attributes"]["POSITION"])]
            uv = self.read(p["attributes"]["TEXCOORD_0"]) if "TEXCOORD_0" in p["attributes"] else None
            idx = self.read(p["indices"])
            yield self.j["materials"][p["material"]]["name"], points, uv, [idx[k:k + 3] for k in range(0, len(idx), 3)]


def volume(points, tris):
    return sum(a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0])
               for a, b, c in ([points[i] for i in t] for t in tris)) / 6


def open_edges(points, tris):
    key = {}
    ids = [key.setdefault(tuple(round(c, 3) for c in p), len(key)) for p in points]
    count = {}
    for t in tris:
        t = [ids[i] for i in t]
        if len(set(t)) == 3:
            for a, b in ((0, 1), (1, 2), (2, 0)):
                count[(t[a], t[b])] = count.get((t[a], t[b]), 0) + 1
    return sum(1 for (a, b), n in count.items() if count.get((b, a), 0) != n)


def check(spec):
    name = spec["id"]
    bad = lambda text: problems.append(f"{name}: {text}")
    g = Glb(os.path.join(OUT, name + ".glb"))
    nodes = g.at
    for needed in ["near", "far"] + NEEDS.get(spec["shape"], "").split():
        if needed not in nodes:
            bad(f"no node {needed}")
    count, box = {}, [[1e9] * 3, [-1e9] * 3]
    for n, (_, node) in nodes.items():
        if n not in ("near", "far") and node.get("scale", [1, 1, 1]) != [1, 1, 1]:
            bad(f"{n} is scaled")
        if "mesh" not in node:
            continue
        for role, points, _, tris in g.surfaces(n):
            if role not in ROLES:
                bad(f"unknown material {role}")
            count[n] = count.get(n, 0) + len(tris)
            if n not in OUTSIDE | {"far", "liquid", "liquid_far"}:
                box = [[min(a, *(p[k] for p in points)) for k, a in enumerate(box[0])], [max(a, *(p[k] for p in points)) for k, a in enumerate(box[1])]]
    glass = "inner_profile_mm" in spec
    near, far = sum(v for k, v in count.items() if not k.endswith("far")), sum(count.get(k, 0) for k in ("far", "liquid_far", "lid", "electrode"))   # the last two stay visible
    if near > (3000 if glass else 5000):
        bad(f"{near} triangles near")
    if far > (600 if glass else 1200):
        bad(f"{far} triangles far")
    size = [b - a for a, b in zip(*box)]
    if spec["shape"] not in ("stopper_tube",) and (abs(box[0][1]) > 1.3 or (spec["shape"] not in ("ph_meter", "fire_extinguisher", "wash_bottle") and abs(box[0][0] + box[1][0]) > .12 * size[0] + 2)):
        bad(f"the origin is not at the centre of the base: {box}")
    want = spec.get("size_mm") or spec.get("outer_size_mm")
    if not want and "outer_height_mm" in spec:
        want = [None, spec["outer_height_mm"], spec["outer_diameter_mm"]]
    note = ""
    if want:
        off = [None if w is None else s - w for s, w in zip(size, want)]
        if any(o is not None and abs(o) > max(6, .04 * w) for o, w in zip(off, want)):
            note = f"size {[round(s) for s in size]} instead of {want}"
    fit = ""
    if "liquid" in nodes:
        origin = nodes["liquid"][0][1] * 1000
        if "liquid_far" not in nodes or nodes["liquid_far"][0] != nodes["liquid"][0] or open_edges(*next(g.surfaces("liquid_far"))[1::2]):
            bad("liquid_far is missing, open or not where liquid is")
        role, points, _, tris = next(g.surfaces("liquid"))
        v = volume(points, tris) / 1000
        holes = open_edges(points, tris)
        full = spec["capacity_mL"]
        total = 0
        for (h0, r0), (h1, r1) in zip(spec["inner_profile_mm"], spec["inner_profile_mm"][1:]):
            total += math.pi * (h1 - h0) * (r0 * r0 + r0 * r1 + r1 * r1) / 3000
        if holes:
            bad(f"the liquid mesh has {holes} open edges")
        if not .92 < v / total < 1.001:
            bad(f"the liquid mesh holds {v:.1f} mL of {total:.1f}")
        fit = f"liquid {v / total:.1%}"
        # Printed lines: a line sits in the middle of its picture cell, so its height is the
        # middle of the patch. Compare with the heights in the data.
        if spec.get("graduations"):
            lines = printed_lines(g, origin)
            for value, h in spec["graduations"]["marks_mm"]:
                miss = min(abs(h - z) for z in lines)
                if miss > .05:
                    bad(f"no printed line at {h} mm for {value} mL (nearest is {miss:.2f} mm away)")
            fit += f", {len(lines)} lines"
    print(f"{name:18} near {near:5}  far {far:4}  {fit} {note}")


def printed_lines(g, origin):
    """Heights of all long printed lines, worked out from the picture itself."""
    from PIL import Image
    image = printed_lines.image = getattr(printed_lines, "image", None) or Image.open(os.path.join(OUT, "marks.png")).getchannel("A")
    heights = set()
    for role, points, uv, tris in g.surfaces("near"):
        if not role.startswith("marks"):
            continue
        for t in tris:
            p, q = [points[i] for i in t], [uv[i] for i in t]
            for a, b in ((0, 1), (1, 2), (2, 0)):
                # An upright edge of a patch: walk along it just inside the cell.
                if abs(q[a][0] - q[b][0]) < 1e-7 and abs(p[a][1] - p[b][1]) > .05:
                    c = 3 - a - b
                    x = (q[a][0] + (q[c][0] - q[a][0]) * .12) * image.width
                    y0, y1 = q[a][1] * image.height, q[b][1] * image.height
                    n = int(abs(y1 - y0) * 2)
                    on = [k for k in range(n) if image.getpixel((int(x), min(int(y0 + (y1 - y0) * (k + .5) / n), image.height - 1))) > 127]
                    if on and len(on) < .6 * n:
                        run = [on[0]]
                        for k in on[1:] + [None]:
                            if k is not None and k == run[-1] + 1:
                                run.append(k)
                                continue
                            share = (run[0] + run[-1] + 1) / 2 / n
                            heights.add(round(p[a][1] + (p[b][1] - p[a][1]) * share - origin, 2))
                            run = [k]
    return heights or {1e9}


with open(os.path.join(ROOT, "data", "apparatus.json")) as f:
    for entry in json.load(f)["apparatus"]:
        check(entry)
print("\n".join(problems) if problems else "all models pass")
sys.exit(1 if problems else 0)
