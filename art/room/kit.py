"""Mesh building kit for the room: every patch carries its own light map chart.

Lengths are metres, Z is up. A patch is a piece of surface that unrolls flat without
overlap. Charts are packed into atlases on whole texels, so neighbouring patches never
bleed into each other.
"""
import math

import numpy as np

ATLASES = ("shell", "furniture")


class Patch:
    __slots__ = ("node", "atlas", "material", "p", "n", "uv", "chart", "tris", "color", "density", "lm")


class Kit:
    def __init__(self):
        self.patches = []
        self.frame = np.eye(4)
        self.stack = []
        self.node = "Furniture"
        self.atlas = "furniture"
        self.random = np.random.default_rng(7)

    # --- placement -----------------------------------------------------------------
    def at(self, x=0.0, y=0.0, z=0.0, turn=0.0):
        """Context manager: build in a local frame turned about Z by `turn` degrees."""
        kit = self

        class Frame:
            def __enter__(self):
                kit.stack.append(kit.frame)
                c, s = round(math.cos(math.radians(turn)), 9), round(math.sin(math.radians(turn)), 9)
                kit.frame = kit.frame @ np.array([[c, -s, 0, x], [s, c, 0, y], [0, 0, 1, z], [0, 0, 0, 1.0]])

            def __exit__(self, *_):
                kit.frame = kit.stack.pop()
        return Frame()

    def into(self, node, atlas=None):
        kit = self

        class Target:
            def __enter__(self):
                self.old = kit.node, kit.atlas
                kit.node, kit.atlas = node, atlas or kit.atlas

            def __exit__(self, *_):
                kit.node, kit.atlas = self.old
        return Target()

    def world(self, p):
        return (self.frame @ np.append(np.asarray(p, float), 1.0))[:3]

    # --- patches -------------------------------------------------------------------
    def patch(self, material, p, n, uv, chart, tris, color=(1, 1, 1), density=1.0):
        q = Patch()
        r = self.frame[:3, :3]
        q.node, q.atlas, q.material = self.node, self.atlas, material
        q.p = np.asarray(p, float) @ r.T + self.frame[:3, 3]
        n = np.asarray(n, float) @ r.T
        q.n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        q.uv, q.chart = np.asarray(uv, float), np.asarray(chart, float)
        q.tris = np.asarray(tris, int).reshape(-1, 3)
        # Make the winding agree with the normals, so callers never have to think about it.
        a, b, c = (q.p[q.tris[:, i]] for i in range(3))
        g = np.cross(b - a, c - a)
        keep = np.linalg.norm(g, axis=1) > 1e-10
        flip = (g * q.n[q.tris].sum(axis=1)).sum(axis=1) < 0
        q.tris[flip] = q.tris[flip][:, ::-1]
        q.tris = q.tris[keep]
        q.color, q.density = tuple(color), density
        self.patches.append(q)
        return q

    def face(self, material, o, u, v, width, height, bevel=0.0, holes=(), color=(1, 1, 1),
             density=1.0, uv_rect=None, uv_shift=None, turn_uv=False):
        """A flat rectangle from corner o along unit vectors u and v, facing u x v."""
        o, u, v = (np.asarray(a, float) for a in (o, u, v))
        normal = np.cross(u, v)
        xs, ys = {0.0, width}, {0.0, height}
        if bevel:
            xs |= {bevel, width - bevel}
            ys |= {bevel, height - bevel}
        for x0, y0, x1, y1 in holes:
            xs |= {x0, x1}
            ys |= {y0, y1}
        xs, ys = np.array(sorted(xs)), np.array(sorted(ys))
        gx, gy = np.meshgrid(xs, ys)
        gx, gy = gx.ravel(), gy.ravel()
        # The outer ring of a bevelled face is the middle of the rounded edge.
        pull = bevel * 0.293
        left, right, low, high = gx == 0, gx == width, gy == 0, gy == height
        px = gx + pull * (left * 1.0 - right * 1.0)
        py = gy + pull * (low * 1.0 - high * 1.0)
        rim = (left | right | low | high) * 1.0
        n = np.tile(normal, (len(gx), 1))
        if bevel:
            n = n + np.outer(right * 1.0 - left * 1.0, u) + np.outer(high * 1.0 - low * 1.0, v)
        p = o + np.outer(px, u) + np.outer(py, v) - np.outer(rim * pull, normal)
        if uv_rect is not None:
            a, b, c, d = uv_rect
            uv = np.stack([a + (c - a) * gx / width, b + (d - b) * gy / height], 1)
        else:
            w = p @ self.frame[:3, :3].T + self.frame[:3, 3]
            uw, vw = self.frame[:3, :3] @ u, self.frame[:3, :3] @ v
            uv = np.stack([w @ uw, w @ vw], 1)
            if turn_uv:
                uv = uv[:, ::-1]
            if uv_shift is not None:
                uv = uv + np.asarray(uv_shift)
        tris, k = [], len(xs)
        for j in range(len(ys) - 1):
            for i in range(k - 1):
                cx, cy = (xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2
                if any(x0 < cx < x1 and y0 < cy < y1 for x0, y0, x1, y1 in holes):
                    continue
                a = j * k + i
                tris += [(a, a + 1, a + k + 1), (a, a + k + 1, a + k)]
        return self.patch(material, p, n, uv, np.stack([gx, gy], 1), tris, color, density)

    SIDES = {
        "X": lambda a, b: ((b[0], a[1], a[2]), (0, 1, 0), (0, 0, 1), b[1] - a[1], b[2] - a[2]),
        "x": lambda a, b: ((a[0], b[1], a[2]), (0, -1, 0), (0, 0, 1), b[1] - a[1], b[2] - a[2]),
        "y": lambda a, b: ((a[0], a[1], a[2]), (1, 0, 0), (0, 0, 1), b[0] - a[0], b[2] - a[2]),
        "Y": lambda a, b: ((b[0], b[1], a[2]), (-1, 0, 0), (0, 0, 1), b[0] - a[0], b[2] - a[2]),
        "Z": lambda a, b: ((a[0], a[1], b[2]), (1, 0, 0), (0, 1, 0), b[0] - a[0], b[1] - a[1]),
        "z": lambda a, b: ((a[0], b[1], a[2]), (1, 0, 0), (0, -1, 0), b[0] - a[0], b[1] - a[1]),
    }

    def box(self, material, lo, hi, sides="xXyYzZ", bevel=0.0, **options):
        """Faces named by direction: lower case is the negative side. Leave out hidden ones."""
        for side in sides:
            o, u, v, w, h = self.SIDES[side](lo, hi)
            extra = dict(options)
            if side in "z":
                extra["density"] = options.get("density", 1.0) * 0.5
            self.face(material, o, u, v, w, h, bevel=min(bevel, w * 0.45, h * 0.45), **extra)

    def loft(self, material, rings, color=(1, 1, 1), density=1.0, inside=False, closed=True, up=0):
        """A smooth skin through rings of points, all with the same number of points.

        It faces away from its middle, or towards it with `inside`. For nearly flat rings that
        says nothing, so `up` states it: 1 to face upwards and -1 to face downwards.
        """
        rings = np.asarray(rings, float)
        if closed:
            rings = np.concatenate([rings, rings[:, :1]], 1)
        m, k = rings.shape[:2]
        along = np.linalg.norm(np.diff(rings, axis=1), axis=2)
        girth = along.sum(1).max()
        widest = np.argmax(along.sum(1))
        us = np.concatenate([[0], np.cumsum(along[widest])])
        step = np.linalg.norm(np.diff(rings, axis=0), axis=2).max(1)
        vs = np.concatenate([[0], np.cumsum(step)])
        du = np.empty_like(rings)
        du[:, 1:-1] = rings[:, 2:] - rings[:, :-2]
        if closed:
            du[:, 0] = du[:, -1] = rings[:, 1] - rings[:, -2]
        else:
            du[:, 0], du[:, -1] = rings[:, 1] - rings[:, 0], rings[:, -1] - rings[:, -2]
        dv = np.gradient(rings, axis=0) if m > 2 else np.repeat((rings[1] - rings[0])[None], 2, 0)
        n = np.cross(du, dv)
        middle = rings.mean(axis=1, keepdims=True)
        if ((rings - middle) * n).sum() < 0:
            n = -n
        if inside:
            n = -n
        if up and n[..., 2].sum() * up < 0:
            n = -n
        # A ring that closes to a point has no direction of its own: use its neighbours' mean.
        for j in range(m):
            if np.linalg.norm(rings[j] - middle[j], axis=1).max() < 1e-6:
                n[j] = n[1 if j == 0 else j - 1].mean(0)
        gu, gv = np.meshgrid(us, vs)
        tris = []
        for j in range(m - 1):
            for i in range(k - 1):
                a = j * k + i
                tris += [(a, a + 1, a + k + 1), (a, a + k + 1, a + k)]
        chart = np.stack([gu.ravel(), gv.ravel()], 1)
        assert girth > 0
        return self.patch(material, rings.reshape(-1, 3), n.reshape(-1, 3), chart, chart, tris, color, density)

    def disc(self, material, ring, normal, color=(1, 1, 1), density=1.0):
        """A flat cap over a ring of points."""
        ring = np.asarray(ring, float)
        normal = np.asarray(normal, float)
        middle = ring.mean(0)
        u = ring[0] - middle
        u /= np.linalg.norm(u)
        v = np.cross(normal, u)
        p = np.vstack([ring, middle])
        chart = np.stack([(p - middle) @ u, (p - middle) @ v], 1)
        k = len(ring)
        tris = [(i, (i + 1) % k, k) for i in range(k)]
        self.patch(material, p, np.tile(normal, (k + 1, 1)), chart, chart - chart.min(0), tris, color, density)

    def lathe(self, material, center, profile, segments=16, cap_low=False, cap_high=False, **options):
        """Turn a profile of (radius, height) pairs about a vertical axis."""
        t = np.arange(segments) * 2 * math.pi / segments
        rings = [np.stack([center[0] + r * np.cos(t), center[1] + r * np.sin(t),
                           np.full(segments, center[2] + h)], 1) for r, h in profile]
        self.loft(material, rings, **options)
        caps = {k: v for k, v in options.items() if k in ("color", "density")}
        if cap_low:
            self.disc(material, rings[0], (0, 0, -1), **caps)
        if cap_high:
            self.disc(material, rings[-1], (0, 0, 1), **caps)

    def tube(self, material, points, radius, segments=8, caps=False, round_corners=0.0, **options):
        """A round bar along a path. Corners can be rounded with a radius."""
        pts = [np.asarray(p, float) for p in points]
        if round_corners:
            path = [pts[0]]
            for a, b, c in zip(pts, pts[1:], pts[2:]):
                d0, d1 = (a - b), (c - b)
                r = min(round_corners, np.linalg.norm(d0) * 0.49, np.linalg.norm(d1) * 0.49)
                s, e = b + d0 / np.linalg.norm(d0) * r, b + d1 / np.linalg.norm(d1) * r
                for t in np.linspace(0, 1, 6):
                    path.append((1 - t) ** 2 * s + 2 * t * (1 - t) * b + t * t * e)
            pts = path + [pts[-1]]
        pts = np.array(pts)
        tangent = np.gradient(pts, axis=0)
        tangent /= np.linalg.norm(tangent, axis=1, keepdims=True)
        side = np.cross(tangent[0], (0, 0, 1) if abs(tangent[0][2]) < 0.9 else (1, 0, 0))
        t = np.arange(segments) * 2 * math.pi / segments
        rings = []
        radii = np.broadcast_to(np.asarray(radius, float), (len(pts),))
        for p, d, r in zip(pts, tangent, radii):
            side = side - d * (side @ d)
            side /= np.linalg.norm(side)
            other = np.cross(d, side)
            rings.append(p + r * (np.outer(np.cos(t), side) + np.outer(np.sin(t), other)))
        self.loft(material, rings, **options)
        if caps:
            flat = {k: v for k, v in options.items() if k in ("color", "density")}
            self.disc(material, rings[0], -tangent[0], **flat)
            self.disc(material, rings[-1], tangent[-1], **flat)

    # --- light map packing -----------------------------------------------------------
    def pack(self, sizes, pad=2):
        """Give every patch its light map coordinates. Returns texels per metre by atlas."""
        report = {}
        for atlas, size in sizes.items():
            group = [q for q in self.patches if q.atlas == atlas and q.material not in UNLIT]
            spans = []
            for q in group:
                q.chart = q.chart - q.chart.min(0)
                spans.append(np.maximum(q.chart.max(0), 1e-4) * q.density)
            low, high = 5.0, 2000.0
            for _ in range(24):
                middle = (low + high) / 2
                if self._shelves(spans, middle, size, pad) is None:
                    high = middle
                else:
                    low = middle
            for q, span, (x, y, w, h, turned) in zip(group, spans, self._shelves(spans, low, size, pad)):
                unit = q.chart * q.density / span
                if turned:
                    unit = unit[:, ::-1]
                q.lm = np.stack([(x + unit[:, 0] * w) / size, (y + unit[:, 1] * h) / size], 1)
            report[atlas] = low
        for q in self.patches:
            if q.material in UNLIT:
                q.lm = np.zeros((len(q.p), 2))
        return report

    @staticmethod
    def _shelves(spans, scale, size, pad):
        boxes = []
        for i, (w, h) in enumerate(spans):
            w, h = max(2, math.ceil(w * scale)), max(2, math.ceil(h * scale))
            boxes.append((max(w, h), min(w, h), i, h > w))
        places = [None] * len(boxes)
        x = y = pad
        row = 0
        for w, h, i, turned in sorted(boxes, key=lambda b: (-b[1], -b[0])):
            if w + 2 * pad > size:
                return None
            if x + w + pad > size:
                x, y, row = pad, y + row + 2 * pad, 0
            if y + h + pad > size:
                return None
            places[i] = (x, y, w, h, turned)
            x += w + 2 * pad
            row = max(row, h)
        return places

    # --- merged arrays ---------------------------------------------------------------
    def merged(self, patches):
        """Join patches into arrays: positions, normals, uv, light map uv, colours, triangles."""
        p, n, uv, lm, c, t, base = [], [], [], [], [], [], 0
        for q in patches:
            p.append(q.p), n.append(q.n), uv.append(q.uv), lm.append(q.lm)
            c.append(np.tile(np.append(q.color, 1.0), (len(q.p), 1)))
            t.append(q.tris + base)
            base += len(q.p)
        return tuple(np.concatenate(a) for a in (p, n, uv, lm, c, t))


# Materials that give or pass light instead of receiving it.
UNLIT = {"panel", "backdrop", "glass", "led"}
