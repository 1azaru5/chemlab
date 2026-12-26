"""Mesh building kit for Apparatus models. Runs inside Blender (tools/blender.sh).

Shapes are written in millimetres with X to the right, Y to the back and Z up, so the front
of a model faces -Y. The exported glTF is in metres with Y up and the front facing +Z.
"""
import math
import os

import bpy
import numpy as np
from mathutils import Matrix

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "game", "assets", "apparatus")

# Every material is a role shared by all models. Colours are sRGB. The same table makes the
# Godot materials (write_materials) and the ones in our Blender pictures.
# priority orders see-through surfaces: far wall of the glass, liquid, near wall, print.
MATERIALS = {
    "glass_inner": dict(color=(.90, .96, .95), alpha=.05, rough=.03, spec=.6, priority=-1,
                        glass=dict(mirror=.5, edge_from=.7, edge_share=.45, haze=.02)),
    "liquid": dict(color=(.62, .80, .92), alpha=.45, rough=.02, spec=.5, priority=0),
    "glass": dict(color=(.88, .95, .94), alpha=.13, rough=.03, spec=.8, priority=1,
                  glass=dict(mirror=1, edge_from=.62, edge_share=.8, haze=.03)),
    "marks": dict(color=(.97, .97, .95), alpha=1, rough=.5, priority=2, atlas=True),
    "marks_dark": dict(color=(.05, .11, .27), alpha=1, rough=.5, priority=2, atlas=True),
    "clear_plastic": dict(color=(.93, .95, .95), alpha=.42, rough=.35, priority=1,
                          glass=dict(mirror=.6, edge_from=.5, edge_share=.4, haze=.38, milk=1)),
    "metal": dict(color=(.74, .75, .76), metal=1, rough=.28),
    "dark_metal": dict(color=(.17, .175, .18), metal=.6, rough=.5),
    "brass": dict(color=(.80, .63, .33), metal=1, rough=.3),
    "dark_plastic": dict(color=(.085, .09, .10), rough=.42),
    "light_plastic": dict(color=(.86, .87, .86), rough=.42),
    "blue_plastic": dict(color=(.09, .30, .58), rough=.4),
    "white_paint": dict(color=(.90, .91, .90), rough=.38),
    "red_paint": dict(color=(.68, .035, .035), rough=.25),
    "green_plastic": dict(color=(.02, .42, .19), rough=.35),
    "orange_plastic": dict(color=(.93, .48, .06), rough=.45),
    "ceramic": dict(color=(.95, .95, .94), rough=.16),
    "rubber": dict(color=(.13, .125, .12), rough=.8),
    "foam": dict(color=(.96, .96, .95), rough=.85),
    "paper": dict(color=(.96, .955, .93), rough=.95),
    "fabric": dict(color=(.93, .94, .95), rough=.95),
    "nitrile": dict(color=(.30, .46, .78), rough=.55),
    "label": dict(color=(.96, .96, .94), rough=.7),
    "screen": dict(color=(.60, .68, .62), rough=.2),
    "led": dict(color=(.95, .30, .08), rough=.3, glow=1.5),
}


def linear(c):
    return tuple(v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in c)


# --- profiles: lists of (height, radius) from the inside bottom to the rim --------------------
class Profile:
    """Volume and height of a stack of cone slices, as the chemistry library works it out."""

    def __init__(self, points):
        self.p = [tuple(map(float, q)) for q in points]
        self.v = [0.0]
        for (h0, r0), (h1, r1) in zip(self.p, self.p[1:]):
            self.v.append(self.v[-1] + math.pi * (h1 - h0) * (r0 * r0 + r0 * r1 + r1 * r1) / 3000)

    def radius(self, h):
        return float(np.interp(h, [q[0] for q in self.p], [q[1] for q in self.p]))

    def volume(self, h):
        total = 0.0
        for (h0, r0), (h1, r1) in zip(self.p, self.p[1:]):
            top = min(h, h1)
            if top <= h0:
                break
            r = r0 + (r1 - r0) * (top - h0) / (h1 - h0)
            total += math.pi * (top - h0) * (r0 * r0 + r0 * r + r * r) / 3000
        return total

    def height(self, volume):
        lo, hi = 0.0, self.p[-1][0]
        for _ in range(60):
            mid = (lo + hi) / 2
            lo, hi = (mid, hi) if self.volume(mid) < volume else (lo, mid)
        return (lo + hi) / 2


def offset(points, wall):
    """The same line moved outward by the wall thickness, with sharp corners kept."""
    p = np.array(points, float)
    d = np.diff(p, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    n = np.stack([-d[:, 1], d[:, 0]], 1)              # (height, radius): outward is right of up
    out = [p[0] + wall * n[0]]
    for i in range(1, len(p) - 1):
        out.append(p[i] + wall * (n[i - 1] + n[i]) / max(1 + n[i - 1] @ n[i], .3))
    out.append(p[-1] + wall * n[-1])
    return [tuple(q) for q in out]


def fillet(points, size, steps=3):
    """Round the corners of a line. `size` is how far each curve reaches along the line."""
    p = [np.array(q, float) for q in points]
    out = [p[0]]
    for a, b, c in zip(p, p[1:], p[2:]):
        la, lc = np.linalg.norm(a - b), np.linalg.norm(c - b)
        turn = math.acos(np.clip((b - a) @ (c - b) / (la * lc), -1, 1))
        if turn < .12 or steps < 1:
            out.append(b)
            continue
        s = min(size, la * .45, lc * .45)
        p0, p2 = b + (a - b) / la * s, b + (c - b) / lc * s
        for t in np.linspace(0, 1, steps + 1):
            out.append((1 - t) ** 2 * p0 + 2 * t * (1 - t) * b + t * t * p2)
    out.append(p[-1])
    return [tuple(q) for q in out]


def rounded_rect(w, d, r, n):
    """Outline seen from above, counterclockwise, centred on the origin."""
    r = min(r, w / 2 - 1e-6, d / 2 - 1e-6)
    if n < 1 or r <= 0:
        return [(w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2), (-w / 2, -d / 2)]
    out = []
    for cx, cy, a in ((1, -1, -90), (1, 1, 0), (-1, 1, 90), (-1, -1, 180)):
        for k in range(n + 1):
            t = math.radians(a + 90 * k / n)
            out.append((cx * (w / 2 - r) + r * math.cos(t), cy * (d / 2 - r) + r * math.sin(t)))
    return out


# --- printed marks ------------------------------------------------------------------------
class Atlas:
    """One shared picture with every printed line, number and word. White, shape in alpha."""
    SIZE, EM, ROW, BASE = 1024, 38, 50, 13        # pixels: page, letter size, row height, baseline
    CAP = .727                                    # height of a capital in the Inter font
    SHAPES = {"line": (32, 32), "ticks10": (64, 320), "ticks5": (64, 200), "spot": (96, 64),
              "gauze": (128, 128), "disc": (32, 32)}

    def __init__(self):
        self.words, self.cells, self.ready = {}, {}, False

    def uv(self, name):
        """(u0, v0, u1, v1) of a shape or a word."""
        if not self.ready:
            if name not in self.SHAPES:
                self.words[name] = 0
            return 0, 0, 1, 1
        return self.cells[name][0]

    def aspect(self, name):
        return self.cells[name][1] if self.ready else 2.0

    def draw(self, path):
        """Lay out everything the models asked for, draw it and save it."""
        clear()
        scene, s = bpy.context.scene, self.SIZE
        flat = bpy.data.materials.new("flat")
        flat.use_nodes = True
        tree = flat.node_tree
        tree.nodes.clear()
        glow, out = tree.nodes.new("ShaderNodeEmission"), tree.nodes.new("ShaderNodeOutputMaterial")
        tree.links.new(glow.outputs[0], out.inputs[0])
        font = bpy.data.fonts.load(os.path.join(bpy.utils.system_resource("DATAFILES"), "fonts", "Inter.woff2"))

        def add(data, x=0, y=0):
            data.materials.append(flat)
            ob = bpy.data.objects.new("d", data)
            ob.location = (x, y, 0)
            scene.collection.objects.link(ob)
            return ob

        def poly(points):
            me = bpy.data.meshes.new("p")
            me.from_pydata([(x, y, 0) for x, y in points], [], [range(len(points))])
            add(me)

        def rect(x0, y0, x1, y1):
            poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)])

        texts = {}
        for word in sorted(self.words):
            c = bpy.data.curves.new("t", "FONT")
            c.body, c.size, c.font, c.offset = word, self.EM, font, .35
            texts[word] = add(c)
        bpy.context.view_layer.update()
        items = [(n, w, h) for n, (w, h) in self.SHAPES.items()]
        items += [(w, math.ceil(o.bound_box[4][0]) + 4, self.ROW) for w, o in texts.items()]
        items.sort(key=lambda i: (-i[2], -i[1]))
        x = y = row = 0
        for name, w, h in items:
            if x + w > s:
                x, y, row = 0, y + row + 4, 0
            row = max(row, h)
            assert y + h <= s, "the atlas is full"
            self.cells[name] = ((x / s, y / s, (x + w) / s, (y + h) / s), w / h)
            if name in texts:
                texts[name].location = (x + 2, y + self.BASE, 0)
            elif name == "line":
                rect(x - 0, y + 8, x + w, y + 24)
            elif name == "spot":
                poly([(x + 48 + px, y + 32 + py) for px, py in rounded_rect(90, 58, 8, 4)])
            elif name == "disc":
                poly([(x + 16 + 14 * math.cos(t), y + 16 + 14 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 33)[:-1]])
            elif name == "gauze":
                for k in range(12):
                    at = 128 * (k + .5) / 12
                    rect(x, y + at - 1.8, x + w, y + at + 1.8)
                    rect(x + at - 1.8, y, x + at + 1.8, y + h)
            else:                                   # one numbered division: a long line, then short ones
                n = 10 if name == "ticks10" else 5
                for k in range(n):
                    at = y + h * (k + .5) / n
                    a, b = (0, 1) if k == 0 else (.20, .62) if k == 5 else (.29, .54)
                    rect(x + a * w, at - 3.1, x + b * w, at + 3.1)
            x += w + 4
        camera = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
        camera.data.type, camera.data.ortho_scale, camera.location = "ORTHO", s, (s / 2, s / 2, 10)
        scene.collection.objects.link(camera)
        scene.camera, scene.world = camera, None
        r = scene.render
        r.engine = "CYCLES"
        scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.max_bounces = 24, False, 0
        r.resolution_x = r.resolution_y = s
        scene.view_settings.view_transform = "Raw"
        r.image_settings.file_format, r.filepath = "PNG", path
        bpy.ops.render.render(write_still=True)
        image = bpy.data.images.load(path)
        image.colorspace_settings.name = "Non-Color"
        px = np.array(image.pixels[:], np.float32).reshape(-1, 4)
        px[:, 3] = px[:, 0]
        px[:, :3] = 1
        image.alpha_mode = "STRAIGHT"
        final = bpy.data.images.new("marks", s, s, alpha=True)
        final.pixels[:] = px.ravel()
        final.filepath_raw, final.file_format = path, "PNG"
        final.save()
        self.ready = True


# --- models -------------------------------------------------------------------------------
class Part:
    def __init__(self, origin, parent):
        self.origin, self.parent = origin, parent
        self.v, self.f, self.m, self.uv, self.n = [], [], [], [], []

    def triangles(self):
        return sum(len(f) - 2 for f in self.f)


class Model:
    """Collects shapes. Built twice: once in full (near) and once simplified (far)."""

    def __init__(self, spec, atlas, near):
        self.spec, self.atlas, self.near = spec, atlas, near
        self.frame = np.eye(4)
        self.body = "near" if near else "far"
        self.parts = {self.body: Part(np.zeros(3), None)}
        self.into = self.parts[self.body]
        self.empties = {}

    # Placement. `with m.at(...)` nests; angles are degrees about X, then Y, then Z.
    def at(self, x=0.0, y=0.0, z=0.0, rx=0.0, ry=0.0, rz=0.0):
        model = self
        move = (Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
                @ Matrix.Rotation(math.radians(ry), 4, "Y") @ Matrix.Rotation(math.radians(rx), 4, "X"))

        class Frame:
            def __enter__(self):
                self.old = model.frame
                model.frame = self.old @ np.array(move)

            def __exit__(self, *_):
                model.frame = self.old
        return Frame()

    def part(self, name, origin=(0, 0, 0), parent=None):
        """Shapes made inside belong to a node of their own, which the game can move or hide.
        `origin` is its pivot in the current frame. Skipped in the far version."""
        model = self

        class Target:
            def __enter__(self):
                self.old = model.into
                model.into = Part(model.point(origin), parent)
                if model.near:
                    model.parts[name] = model.into
                elif name == "liquid":               # the one part that has a simple version too
                    model.parts["liquid_far"] = model.into

            def __exit__(self, *_):
                model.into = self.old
        return Target()

    def point(self, p):
        return (self.frame @ np.append(np.asarray(p, float), 1))[:3]

    def empty(self, name, p, parent=None):
        """A place where something attaches. Its axes are those of the current frame."""
        f = self.frame.copy()
        f[:3, 3] = self.point(p)
        self.empties[name] = (f, parent)

    def seg(self, n):
        return n if self.near else max(6, round(n * .4))

    # Shapes ---------------------------------------------------------------------------------
    def mesh(self, material, points, faces, uvs=None, smooth=50):
        """Corner normals are averages weighted by face size over edges flatter than `smooth`
        degrees, so big flat faces stay flat and narrow bevels carry the highlight."""
        part = self.into
        p = np.array([self.point(q) for q in points])
        normals, around = [], {}
        for i, f in enumerate(faces):
            q = p[list(f)]
            normals.append(np.cross(q, np.roll(q, -1, axis=0)).sum(axis=0) / 2)
            for v in f:
                around.setdefault(v, []).append(i)
        length = [max(np.linalg.norm(n), 1e-12) for n in normals]
        limit = math.cos(math.radians(smooth))
        base = len(part.v)
        part.v += [tuple(q) for q in p]
        for i, f in enumerate(faces):
            part.f.append(tuple(base + v for v in f))
            part.m.append(material)
            part.uv.append(uvs[i] if uvs else None)
            corner = []
            for v in f:
                n = sum(normals[j] for j in around[v] if normals[i] @ normals[j] >= limit * length[i] * length[j])
                corner.append(tuple(n / max(np.linalg.norm(n), 1e-12)))
            part.n.append(corner)

    def loft(self, material, rings, cap0=False, cap1=False, smooth=50, closed=True, loop=False):
        """Skin over rings of equal length. Rings turn counterclockwise seen from the end."""
        points, index = [], []
        for ring in rings:
            ring = [tuple(map(float, q)) for q in ring]
            if max(math.dist(ring[0], q) for q in ring) < 1e-5:
                index.append([len(points)] * len(ring))
                points.append(ring[0])
            else:
                index.append(list(range(len(points), len(points) + len(ring))))
                points += ring
        faces, n = [], len(rings[0])
        pairs = list(zip(index, index[1:])) + ([(index[-1], index[0])] if loop else [])
        for a, b in pairs:
            for j in range(n if closed else n - 1):
                k = (j + 1) % n
                f = []
                for v in (a[j], a[k], b[k], b[j]):
                    if v not in f:
                        f.append(v)
                if len(f) > 2:
                    faces.append(tuple(f))
        if cap0 and len(set(index[0])) > 2:
            faces.append(tuple(reversed(index[0])))
        if cap1 and len(set(index[-1])) > 2:
            faces.append(tuple(index[-1]))
        self.mesh(material, points, faces, smooth=smooth)

    def lathe(self, material, profile, seg, warp=None, smooth=50, cap0=True, cap1=True):
        """Turn a line of (height, radius) about Z. Runs upward for an outside surface."""
        rings = []
        for h, r in profile:
            ring = []
            for j in range(seg):
                t = 2 * math.pi * j / seg
                rr, hh = warp(t, r, h) if warp and r > 0 else (r, h)
                ring.append((rr * math.cos(t), rr * math.sin(t), hh))
            rings.append(ring)
        self.loft(material, rings, cap0, cap1, smooth)

    def slab(self, material, size, at=(0, 0, 0), r=3.0, b=1.0, n=2, smooth=50):
        """Box with rounded upright edges (r) and softened top and bottom edges (b).
        `at` is the centre of its base."""
        w, d, h = size
        x, y, z = at
        if not self.near:
            n = 1 if r > .15 * min(w, d) else 0
            b = 0
        b = min(b, w / 4, d / 4, h / 2.01)
        if n and r < b:
            r = b
        full = rounded_rect(w, d, r, n)
        if b:
            small = rounded_rect(w - 2 * b, d - 2 * b, max(r - b, .01), n)
            rows = [(small, 0), (full, b), (full, h - b), (small, h)]
        else:
            rows = [(full, 0), (full, h)]
        self.loft(material, [[(x + px, y + py, z + q) for px, py in o] for o, q in rows], True, True, smooth)

    def tube(self, material, path, radius, seg=10, closed=False, caps=True, flat=1.0, smooth=50):
        """Sweep a circle along a path. `radius` may be a list. `flat` squashes it along Z."""
        p = [np.array(q, float) for q in path]
        count = len(p)
        radii = radius if isinstance(radius, (list, tuple)) else [radius] * count
        rings, side = [], None
        for i in range(count):
            before = p[i - 1] if i or closed else p[i]
            after = p[(i + 1) % count] if i < count - 1 or closed else p[i]
            t = after - before
            t /= np.linalg.norm(t)
            if side is None:
                side = np.cross((0, 0, 1) if abs(t[2]) < .9 else (0, 1, 0), t)
            side = side - t * (side @ t)
            side /= np.linalg.norm(side)
            up = np.cross(t, side)
            rings.append([p[i] + radii[i] * (math.cos(a) * side + flat * math.sin(a) * up)
                          for a in np.linspace(0, 2 * math.pi, seg + 1)[:-1]])
        self.loft(material, rings, caps and not closed, caps and not closed, smooth, loop=closed)

    def rod(self, material, a, b, r, seg=12, bevel=None, r1=None):
        """Straight round bar with softened ends."""
        a, b, r1 = np.array(a, float), np.array(b, float), r if r1 is None else r1
        length = np.linalg.norm(b - a)
        c = min(r, r1) * .25 if bevel is None else bevel
        if not self.near or not c:
            return self.tube(material, [a, b], [r, r1], seg)
        d = (b - a) / length * min(c, length / 3)
        self.tube(material, [a, a + d, b - d, b], [r - c, r, r1, r1 - c], seg)

    def ball(self, material, at, r, seg=12, rows=6):
        with self.at(*at):
            self.lathe(material, [(-r * math.cos(t), r * math.sin(t) if 0 < i < rows else 0)
                                  for i, t in enumerate(np.linspace(0, math.pi, rows + 1))], seg)

    def quad(self, material, w, h, at=(0, 0, 0), uv=(0, 0, 1, 1), both=False):
        """Upright rectangle facing the front, centred on `at`."""
        x, y, z = at
        p = [(x - w / 2, y, z - h / 2), (x + w / 2, y, z - h / 2), (x + w / 2, y, z + h / 2), (x - w / 2, y, z + h / 2)]
        a, b, c, d = uv
        corners = [(a, b), (c, b), (c, d), (a, d)]
        faces, uvs = [(0, 1, 2, 3)], [corners]
        if both:
            self.mesh(material, p[::-1], faces, [corners[::-1]])
        self.mesh(material, p, faces, uvs)

    def word(self, text, cap, at=(0, 0, 0), material="marks_dark", align=0):
        """Print a word on a flat front. `cap` is the height of its capitals in mm, `at` their
        middle. align: -1 starts there, 0 is centred, 1 ends there."""
        uv = self.atlas.uv(text)
        em = cap / Atlas.CAP
        h = em * Atlas.ROW / Atlas.EM
        w = h * self.atlas.aspect(text)
        low = em * Atlas.BASE / Atlas.EM + cap / 2     # from the bottom of the cell to mid-capital
        x, y, z = at
        self.quad(material, w, h, (x - align * w / 2, y, z + h / 2 - low), uv)

    def wrap(self, material, cell, surface, z0, z1, a0, a1, seg, turned=False, lift=.06):
        """Lay a cell of the atlas on a turned surface with `seg` flat sides, so that it follows
        the flats exactly. surface(z) is the radius, a0 to a1 the angle in degrees. z0 is where
        the bottom of the cell goes, even when it is the higher end."""
        u0, v0, u1, v1 = self.atlas.uv(cell)
        if turned:
            u0, v0, u1, v1 = u1, v1, u0, v0
        if z0 > z1:
            z0, z1, v0, v1 = z1, z0, v1, v0
        step = 360 / seg
        angles = [a0] + [k * step for k in range(math.ceil(a0 / step + 1e-6), math.ceil(a1 / step - 1e-6))] + [a1]
        points, faces, uvs = [], [], []
        for a in angles:
            mid = (math.floor(a / step + 1e-9) + .5) * step
            flat = math.cos(math.radians(step / 2)) / math.cos(math.radians(a - mid))
            t = math.radians(a)
            for z in (z0, z1):
                r = surface(z) * flat + lift
                points.append((r * math.cos(t), r * math.sin(t), z))
        for k in range(len(angles) - 1):
            ua, ub = (u0 + (u1 - u0) * (angles[k + i] - a0) / (a1 - a0) for i in (0, 1))
            faces.append((2 * k, 2 * k + 2, 2 * k + 3, 2 * k + 1))
            uvs.append([(ua, v0), (ub, v0), (ub, v1), (ua, v1)])
        self.mesh(material, points, faces, uvs, smooth=80)

    def wrap_word(self, material, text, surface, z, cap, seg, start=None, middle=-90.0, turned=False, lift=.06):
        """A word around a turned surface. z is the middle of its capitals. `start` in mm to the
        right of the front, or centred on the angle `middle`."""
        em = cap / Atlas.CAP
        h = em * Atlas.ROW / Atlas.EM
        w = h * self.atlas.aspect(text)
        low = em * Atlas.BASE / Atlas.EM + cap / 2
        z0 = z - (h - low if turned else low)
        r = surface(z)
        a = math.degrees(start / r) - 90 if start is not None else middle - math.degrees(w / r) / 2
        self.wrap(material, text, surface, z0, z0 + h, a, a + math.degrees(w / r), seg, turned, lift)


# --- Blender side -------------------------------------------------------------------------
def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def to_object(name, part, materials):
    used = [m for m in MATERIALS if m in part.m]
    me = bpy.data.meshes.new(name)
    origin = part.origin
    me.from_pydata([tuple((np.array(v) - origin) / 1000) for v in part.v], [], part.f)
    for m in used:
        me.materials.append(materials[m])
    me.polygons.foreach_set("material_index", [used.index(m) for m in part.m])
    me.polygons.foreach_set("use_smooth", [True] * len(part.f))
    if any(part.uv):
        layer = me.uv_layers.new(name="uv")
        flat = [c for f, uv in zip(part.f, part.uv) for q in (uv or [(0, 0)] * len(f)) for c in q]
        layer.data.foreach_set("uv", flat)
    me.normals_split_custom_set([n for corner in part.n for n in corner])
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def export(near, far, path):
    """Write one model: root, near, far, movable parts and attachment points."""
    clear()
    scene = bpy.context.scene
    materials = {m: bpy.data.materials.new(m) for m in MATERIALS}
    root = bpy.data.objects.new(near.spec["id"], None)
    scene.collection.objects.link(root)
    parts = {**near.parts, **far.parts}
    objects = {}
    for name, part in parts.items():
        if part.f:
            objects[name] = to_object(name, part, materials)
    frames = {None: np.zeros(3), **{n: p.origin for n, p in parts.items()}}
    for name, ob in objects.items():
        parent = parts[name].parent
        ob.parent = objects[parent] if parent else root
        ob.location = (parts[name].origin - frames[parent]) / 1000
    for name, (frame, parent) in near.empties.items():
        ob = bpy.data.objects.new(name, None)
        scene.collection.objects.link(ob)
        ob.parent = objects[parent] if parent else root
        f = frame.copy()
        f[:3, 3] = (f[:3, 3] - frames[parent]) / 1000
        ob.matrix_local = Matrix(f.tolist())
    assert all("." not in o.name for o in scene.objects), "two nodes share a name"
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_animations=False,
                              export_normals=True, export_tangents=False, export_texcoords=True,
                              export_materials="EXPORT", export_cameras=False, export_lights=False)


def blender_material(name, marks=None):
    """The role as a Cycles material, for our pictures."""
    s = MATERIALS[name]
    m = bpy.data.materials.new("show_" + name)
    m.use_nodes = True
    tree = m.node_tree
    b = next(n for n in tree.nodes if n.type == "BSDF_PRINCIPLED")
    color = (*linear(s["color"]), 1)
    b.inputs["Base Color"].default_value = color
    b.inputs["Roughness"].default_value = s["rough"]
    b.inputs["Metallic"].default_value = s.get("metal", 0)
    if name in ("glass", "glass_inner", "liquid"):
        b.inputs["Transmission Weight"].default_value = 1
        b.inputs["IOR"].default_value = 1.33 if name == "liquid" else 1.47
        b.inputs["Base Color"].default_value = (.55, .78, .95, 1) if name == "liquid" else (.97, .99, .985, 1)
    elif s.get("alpha", 1) < 1:
        b.inputs["Alpha"].default_value = s["alpha"]
    if s.get("glow"):
        b.inputs["Emission Color"].default_value = color
        b.inputs["Emission Strength"].default_value = s["glow"]
    if s.get("atlas") and marks:
        t = tree.nodes.new("ShaderNodeTexImage")
        t.image = marks
        tree.links.new(t.outputs["Alpha"], b.inputs["Alpha"])
    return m


def write_materials(folder):
    """The roles as shared Godot materials. Their shaders are in game/visuals/shaders."""
    os.makedirs(folder, exist_ok=True)
    for name, s in MATERIALS.items():
        a = s.get("alpha", 1)
        head = ["[gd_resource type=\"ShaderMaterial\" format=3]", ""]
        body = [f"resource_name = \"{name}\"", f"render_priority = {s.get('priority', 0)}", "shader = ExtResource(\"1\")",
                "shader_parameter/room_panorama = ExtResource(\"2\")"]
        values = {"color": "Vector3(%g, %g, %g)" % s["color"]}
        if s.get("atlas"):
            shader = "marks"
        elif a < 1:
            shader = "glass"
            values.update(s.get("glass", {}))
        else:
            shader = "solid"
            values.update(metal=s.get("metal", 0), rough=s["rough"], glow=s.get("glow", 0))
        head += [f"[ext_resource type=\"Shader\" path=\"res://visuals/shaders/{shader}.gdshader\" id=\"1\"]",
                 "[ext_resource type=\"Texture2D\" path=\"res://assets/room/pano.res\" id=\"2\"]"]
        if shader == "marks":
            head.append("[ext_resource type=\"Texture2D\" path=\"res://assets/apparatus/marks.png\" id=\"3\"]")
            values["print"] = "ExtResource(\"3\")"
        body += [f"shader_parameter/{k} = {v if isinstance(v, str) else float(v)}" for k, v in values.items()]
        with open(os.path.join(folder, name + ".tres"), "w") as f:
            f.write("\n".join(head) + "\n\n[resource]\n" + "\n".join(body) + "\n")
