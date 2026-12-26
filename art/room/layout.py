"""The laboratory: geometry, collision boxes and named places.

X runs along the windows (-4.5 to 4.5), Y towards the windows (-3.5 to 3.5), Z up.
"""
import math

import numpy as np

from kit import Kit

W, D, H = 4.5, 3.5, 3.0
BENCH = 0.90          # height of every worktop
TOP = 0.03            # thickness of a worktop
WINDOWS = [(-3.75, -1.95), (-1.35, 0.45), (1.05, 2.85)]
SILL, HEAD, REVEAL = 1.18, 2.62, 0.24
DOOR = (2.55, 3.55, 2.12)
PANELS = [(x, y) for y in (1.5, -1.5) for x in (-3.6, -1.2, 1.2, 3.6)]
HOOD_Y, HOOD_W, HOOD_D, HOOD_H = 1.62, 1.80, 0.88, 2.42
SASH_TOP = 2.41        # the sash is tall enough to close, and hides behind the fascia when open

# Colours are linear.
WHITE = (0.80, 0.80, 0.78)
FRAME = (0.72, 0.73, 0.73)
LIGHT_GREY = (0.52, 0.53, 0.53)
MID_GREY = (0.20, 0.21, 0.22)
DARK = (0.030, 0.031, 0.033)
RUBBER = (0.018, 0.018, 0.019)
YELLOW = (0.75, 0.46, 0.03)
GREEN = (0.02, 0.26, 0.10)
RED = (0.50, 0.022, 0.018)

# Where each picture sits in the print sheet, in texels from the top left.
SHEET = (2048, 1536)
PRINTS = {
    "periodic_table": (0, 0, 1536, 930), "rules": (1548, 0, 480, 680), "eyewash": (0, 942, 400, 500),
    "extinguisher": (412, 942, 400, 500), "goggles": (824, 942, 400, 500), "exit": (1236, 942, 600, 240),
    "clock": (1548, 692, 238, 238), "hood_label": (1236, 1194, 600, 110), "hood_panel": (1236, 1316, 300, 180),
    "ghs": (1548, 1316, 480, 180), "gauge": (1798, 692, 238, 238),
}


def print_uv(name):
    x, y, w, h = PRINTS[name]
    return (x / SHEET[0], 1 - (y + h) / SHEET[1], (x + w) / SHEET[0], 1 - y / SHEET[1])


class Room(Kit):
    def __init__(self):
        super().__init__()
        self.colliders, self.markers, self.areas = [], [], []

    # --- data for the game -----------------------------------------------------------
    def solid(self, name, lo, hi):
        a, b = self.world(lo), self.world(hi)
        self.colliders.append((name, np.minimum(a, b).tolist(), np.maximum(a, b).tolist()))

    def mark(self, group, name, p, facing=(0, -1, 0)):
        """`facing` is the direction from the place towards the person using it."""
        d = self.frame[:3, :3] @ np.asarray(facing, float)
        self.markers.append((group, name, self.world(p).tolist(), d.tolist()))

    # --- furniture -------------------------------------------------------------------
    def wood(self):
        r = self.random
        k = 1 + r.uniform(-0.055, 0.055)
        return dict(color=(k, k * (1 + r.uniform(-0.012, 0.012)), k * (1 + r.uniform(-0.03, 0.02))),
                    uv_shift=(r.uniform(0, 5), r.uniform(0, 5)))

    def handle(self, x, z, y=0.0, length=0.13, upright=False):
        h = length / 2
        a, b = ((x, y, z - h), (x, y, z + h)) if upright else ((x - h, y, z), (x + h, y, z))
        out = np.array((0, -0.030, 0))
        self.tube("steel", [a, a + out, b + out, b], 0.005, 6, round_corners=0.012, density=0.6)

    def cabinet(self, x, width, kind, front=0.0, height=BENCH - TOP, material="wood"):
        """One cabinet front. The carcass behind it is drawn by `bench`."""
        gap, thick, base = 0.0018, 0.019, 0.105
        look = self.wood if material == "wood" else (lambda: dict(color=WHITE))

        def slab(x0, z0, x1, z1):
            self.box(material, (x0 + gap, front, z0 + gap), (x1 - gap, front + thick, z1 - gap),
                     "xXyzZ", bevel=0.0022, **look())
        rows = {"drawers": [0.16, 0.19, 0.19, None], "door": [0.16, None], "doors": [0.16, None],
                "tall": [None], "talls": [None]}[kind]
        z = height - 0.004
        for i, h in enumerate(rows):
            low = base if h is None else z - h
            if kind == "drawers" or (kind in ("door", "doors") and i == 0):
                slab(x, low, x + width, z)
                self.handle(x + width / 2, z - min(0.075, (z - low) / 2), front)
            elif kind in ("door", "tall"):
                slab(x, low, x + width, z)
                self.handle(x + width - 0.05, z - 0.12 if height < 1.5 else 1.1, front, upright=True)
            else:
                m = x + width / 2
                slab(x, low, m, z), slab(m, low, x + width, z)
                for hx in (m - 0.045, m + 0.045):
                    self.handle(hx, z - 0.12 if height < 1.5 else 1.1, front, upright=True)
            z = low

    def bench(self, units, depth=0.75, top=True, holes=(), top_ends="", material="wood"):
        """A run of cabinets along x with its front at y = 0."""
        x = 0.0
        body = BENCH - TOP
        for width, kind in units:
            if kind == "knee":
                back = depth - 0.06
                self.box(material, (x, back, 0.0), (x + width, back + 0.02, body), "y", **self.wood())
                self.box("paint", (x, 0.03, body - 0.09), (x + width, 0.05, body), "yzY", color=MID_GREY)
            else:
                sides = "yxX"
                look = self.wood() if material == "wood" else dict(color=WHITE)
                self.box(material, (x, 0.0195, 0.10), (x + width, depth, body), sides + "z", **look)
                self.box("paint", (x, 0.07, 0.0), (x + width, depth, 0.10), sides, color=DARK)
                self.cabinet(x, width, kind, material=material)
            x += width
        if top:
            self.worktop(0.0, x, depth, holes, top_ends)
        return x

    def worktop(self, x0, x1, depth, holes=(), ends="", front=-0.028, back=""):
        lo, hi = (x0, front, BENCH - TOP), (x1, depth, BENCH)
        if "x" in ends:
            lo = (x0 - 0.02, front, BENCH - TOP)
        if "X" in ends:
            hi = (x1 + 0.02, depth, BENCH)
        self.box("epoxy", lo, hi, "y" + ends + back, bevel=0.004)
        self.box("epoxy", lo, (hi[0], 0.06, hi[2]), "z")
        shifted = [(a - lo[0], b - lo[1], c - lo[0], d - lo[1]) for a, b, c, d in holes]
        self.face("epoxy", (lo[0], lo[1], hi[2]), (1, 0, 0), (0, 1, 0), hi[0] - lo[0], hi[1] - lo[1],
                  bevel=0.004, holes=shifted, density=1.25)

    def sink(self, x0, y0, x1, y1, depth=0.22):
        """A drop-in basin that fills the hole x0..x1, y0..y1 of a worktop."""
        def ring(inset, z, r):
            pts = []
            for cx, cy, a0 in ((x1 - inset - r, y1 - inset - r, 0), (x0 + inset + r, y1 - inset - r, 90),
                               (x0 + inset + r, y0 + inset + r, 180), (x1 - inset - r, y0 + inset + r, 270)):
                for a in np.linspace(a0, a0 + 90, 6):
                    pts.append((cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a)), z))
            return pts
        z = BENCH
        self.loft("steel", [ring(-0.022, z + 0.0005, 0.035), ring(-0.018, z + 0.004, 0.035),
                            ring(-0.002, z + 0.004, 0.04), ring(0.004, z - 0.002, 0.045)], up=1)
        self.loft("steel", [ring(0.004, z - 0.002, 0.045), ring(0.008, z - 0.03, 0.05), ring(0.014, z - depth + 0.04, 0.05),
                            ring(0.024, z - depth + 0.012, 0.055), ring(0.05, z - depth, 0.06)], inside=True)
        self.disc("steel", ring(0.05, z - depth, 0.06), (0, 0, 1))
        c = ((x0 + x1) / 2, (y0 + y1) / 2, z - depth + 0.001)
        self.lathe("paint", c, [(0.032, 0.0), (0.030, 0.002), (0.004, 0.002)], 14, color=DARK, up=1)

    def tap(self, x, y, reach=0.20, height=0.36):
        """Swan-neck laboratory tap with a serrated nozzle, reaching towards -y."""
        z = BENCH
        self.lathe("steel", (x, y, z), [(0.030, 0), (0.030, 0.008), (0.020, 0.014), (0.0165, 0.02), (0.0165, 0.075),
                                       (0.012, 0.082)], 14)
        arc = [(x, y, z + 0.07), (x, y, z + height - reach / 2)]
        for a in np.linspace(0, 180, 11)[1:]:
            r = reach / 2
            arc.append((x, y - r + r * math.cos(math.radians(a)), z + height - r + r * math.sin(math.radians(a))))
        end = arc[-1][2]
        arc.append((x, y - reach, end - 0.03))
        self.tube("steel", arc, 0.0085, 10)
        self.lathe("steel", (x, y - reach, end - 0.095), [(0.0045, 0), (0.006, 0.008), (0.005, 0.012), (0.007, 0.02),
                   (0.0058, 0.024), (0.0085, 0.034), (0.0115, 0.040), (0.0115, 0.068)], 12, cap_low=True)
        for s, c in ((-1, (0.02, 0.10, 0.45)), (1, (0.45, 0.02, 0.02))):
            self.tube("steel", [(x, y, z + 0.045), (x + s * 0.045, y, z + 0.045)], 0.009, 10, caps=True)
            self.tube("paint", [(x + s * 0.045, y, z + 0.045), (x + s * 0.058, y, z + 0.045)], 0.013, 12, caps=True, color=c)
            self.box("steel", (x + s * 0.052 - 0.005, y - 0.055, z + 0.041), (x + s * 0.052 + 0.005, y, z + 0.049), bevel=0.002)

    def gas_tap(self, x, y, z=BENCH, turn=0.0):
        """Twin gas tap turret with yellow lever handles."""
        with self.at(x, y, z, turn):
            self.lathe("steel", (0, 0, 0), [(0.028, 0), (0.028, 0.006), (0.017, 0.012), (0.017, 0.06), (0.012, 0.068),
                                           (0.001, 0.070)], 14)
            for s in (-1, 1):
                self.tube("steel", [(0, 0, 0.042), (s * 0.05, 0, 0.042)], 0.0095, 10, caps=True)
                self.tube("steel", [(s * 0.045, 0, 0.042), (s * 0.055, -0.03, 0.042), (s * 0.055, -0.075, 0.042)],
                          [0.0075, 0.0065, 0.0048], 10, caps=True)
                self.lathe("paint", (s * 0.038, 0, 0.050), [(0.008, 0), (0.008, 0.010)], 10, cap_high=True, color=YELLOW)
                self.box("paint", (s * 0.038 - 0.006, -0.012, 0.059), (s * 0.038 + 0.006, 0.040, 0.067), bevel=0.002, color=YELLOW)

    def socket(self, x, z, y):
        """Twin mains socket on a surface facing -y."""
        self.box("paint", (x - 0.073, y - 0.009, z - 0.043), (x + 0.073, y, z + 0.043), "xXyzZ", bevel=0.003, color=WHITE)
        for c in (x - 0.036, x + 0.036):
            f = y - 0.0094
            for dx, dz, w, h in ((0, 0.006, 0.0035, 0.008), (-0.011, -0.012, 0.006, 0.0035), (0.011, -0.012, 0.006, 0.0035)):
                self.face("paint", (c + dx - w / 2, f, z + dz - h / 2), (1, 0, 0), (0, 0, 1), w, h, color=RUBBER)
            self.box("paint", (c - 0.007 + 0.016 * (1 if c > x else -1), f - 0.003, z + 0.019),
                     (c + 0.007 + 0.016 * (1 if c > x else -1), f + 0.001, z + 0.035), "xXyzZ", color=WHITE)

    def trunking(self, x0, x1, y, sockets, z=1.02):
        """Service trunking along the wall behind a bench."""
        self.box("paint", (x0, y - 0.05, z - 0.06), (x1, y, z + 0.06), "xXyzZ", bevel=0.004, color=FRAME)
        for x in sockets:
            self.socket(x, z, y - 0.05)

    def shelf_run(self, x0, x1, y, heights, name, depth=0.26, step=0.21, taken={}):
        """Wall shelves for Reagents, with a steel lip so that bottles cannot slide off.

        `taken` gives, by level, the x from which a shelf is already full."""
        for level, z in enumerate(heights):
            self.box("wood", (x0, y - depth, z - 0.022), (x1, y, z), "xXyzZ", bevel=0.002, turn_uv=True, **self.wood())
            self.solid(f"{name}_{level + 1}", (x0, y - depth, z - 0.022), (x1, y, z))
            self.tube("steel", [(x0 + 0.012, y - 0.01, z + 0.035), (x0 + 0.012, y - depth + 0.012, z + 0.035),
                                (x1 - 0.012, y - depth + 0.012, z + 0.035), (x1 - 0.012, y - 0.01, z + 0.035)], 0.004, 6,
                      round_corners=0.02, density=0.6)
            n = int((x1 - x0 - 0.10) / step)
            for i in range(n):
                if level in taken and taken[level] <= x0 + (x1 - x0) * (i + 0.5) / n:
                    continue
                self.mark("shelf_place", f"{name}_{level + 1}_{i + 1}", (x0 + (x1 - x0) * (i + 0.5) / n, y - depth * 0.52, z))
        n = max(2, round((x1 - x0) / 0.9) + 1)
        for x in np.linspace(x0 + 0.08, x1 - 0.08, n):
            self.box("steel", (x - 0.012, y - 0.012, heights[0] - 0.12), (x + 0.012, y, heights[-1] + 0.10), "xXyZz", density=0.6)
            for z in heights:
                self.box("steel", (x - 0.003, y - depth + 0.03, z - 0.045), (x + 0.003, y - 0.012, z - 0.022), "xXyz", density=0.6)

    def stool(self, x, y, turn=0.0):
        with self.at(x, y, 0, turn):
            s = 0.62
            self.lathe("paint", (0, 0, s), [(0.150, 0.0), (0.163, 0.006), (0.168, 0.018), (0.163, 0.032), (0.145, 0.037),
                                           (0.08, 0.041), (0.0, 0.042)], 28, color=(0.035, 0.05, 0.075))
            self.lathe("paint", (0, 0, s), [(0.150, 0.0), (0.0, -0.001)], 28, color=RUBBER, density=0.6, up=-1)
            for a in (45, 135, 225, 315):
                c, t = math.cos(math.radians(a)), math.sin(math.radians(a))
                self.tube("steel", [(c * 0.10, t * 0.10, s - 0.006), (c * 0.135, t * 0.135, s - 0.03), (c * 0.20, t * 0.20, 0.02)],
                          0.0105, 8, density=0.7)
                self.lathe("paint", (c * 0.202, t * 0.202, 0), [(0.015, 0), (0.015, 0.02), (0.011, 0.028)], 8, color=RUBBER, density=0.6)
            for z, r in ((0.22, 0.176), (0.50, 0.146)):
                ring = [(r * math.cos(a), r * math.sin(a), z) for a in np.linspace(0, 2 * math.pi, 29)]
                self.tube("steel", ring, 0.007, 7, density=0.7)
            self.solid("Stool", (-0.18, -0.18, 0), (0.18, 0.18, s + 0.04))

    def sign(self, name, x, y, z, width, height):
        """A printed board on a wall that faces -y."""
        self.box("paint", (x - width / 2, y - 0.005, z - height / 2), (x + width / 2, y, z + height / 2), "xXzZ", color=WHITE)
        self.face("print", (x - width / 2, y - 0.005, z - height / 2), (1, 0, 0), (0, 0, 1), width, height,
                  uv_rect=print_uv(name), density=1.2)

    def bin(self, x, y, color, radius=0.15, height=0.42):
        self.lathe("paint", (x, y, 0), [(radius * 0.80, 0.0), (radius, height), (radius + 0.008, height),
                                       (radius + 0.008, height - 0.018)], 24, color=color)
        self.lathe("paint", (x, y, 0), [(radius * 0.97, height), (radius * 0.80, 0.03)], 24, inside=True, color=color)
        self.lathe("paint", (x, y, 0.03), [(radius * 0.8, 0.0), (0.0, 0.001)], 24, color=color, up=1)
        self.solid("Bin", (x - radius, y - radius, 0), (x + radius, y + radius, height))

    # --- the shell -------------------------------------------------------------------
    def shell(self):
        self.face("floor", (-W, -D, 0), (1, 0, 0), (0, 1, 0), 2 * W, 2 * D)
        openings = [(W - x - 0.6, y - 0.3 + D, W - x + 0.6, y + 0.3 + D) for x, y in PANELS]
        self.face("ceiling", (W, -D, H), (-1, 0, 0), (0, 1, 0), 2 * W, 2 * D, holes=openings, density=0.6)
        # Window wall (faces -y), west wall (+x), east wall (-x), door wall (+y).
        self.face("wall", (-W, D, 0), (1, 0, 0), (0, 0, 1), 2 * W, H,
                  holes=[(a + W, SILL, b + W, HEAD) for a, b in WINDOWS])
        self.face("wall", (-W, -D, 0), (0, 1, 0), (0, 0, 1), 2 * D, H)
        self.face("wall", (W, D, 0), (0, -1, 0), (0, 0, 1), 2 * D, H)
        self.face("wall", (W, -D, 0), (-1, 0, 0), (0, 0, 1), 2 * W, H, holes=[(W - DOOR[1], 0, W - DOOR[0], DOOR[2])])
        for name, lo, hi in (("Floor", (-W, -D, -0.2), (W, D, 0)), ("Ceiling", (-W, -D, H), (W, D, H + 0.2)),
                             ("WallNorth", (-W, D, 0), (W, D + 0.25, H)), ("WallSouth", (-W, -D - 0.25, 0), (W, -D, H)),
                             ("WallWest", (-W - 0.25, -D, 0), (-W, D, H)), ("WallEast", (W, -D, 0), (W + 0.25, D, H))):
            self.solid(name, lo, hi)
        # Skirting where the wall reaches the floor.
        skirt = dict(color=(0.10, 0.105, 0.11))
        self.box("paint", (W - 0.012, -D, 0), (W, D, 0.10), "xZ", **skirt)
        self.box("paint", (-W, -D, 0), (DOOR[0] - 0.06, -D + 0.012, 0.10), "YZX", **skirt)
        self.box("paint", (DOOR[1] + 0.06, -D, 0), (W, -D + 0.012, 0.10), "YZx", **skirt)
        for x, y in PANELS:
            lo, hi = (x - 0.6, y - 0.3), (x + 0.6, y + 0.3)
            for o, u, w in (((lo[0], lo[1], H), (1, 0, 0), 1.2), ((hi[0], hi[1], H), (-1, 0, 0), 1.2),
                            ((lo[0], hi[1], H), (0, -1, 0), 0.6), ((hi[0], lo[1], H), (0, 1, 0), 0.6)):
                side = np.cross(u, (0, 0, 1))
                self.face("paint", np.array(o, float), u, (0, 0, 1), w, 0.02, color=WHITE)
                self.face("paint", np.array(o, float), u, -side, w, 0.022, color=WHITE)
            self.face("panel", (hi[0], lo[1], H + 0.012), (-1, 0, 0), (0, 1, 0), 1.2, 0.6)
        for x, y in ((0.0, 0.3), (0.0, -2.7)):
            self.diffuser(x, y)
        for x, y in ((-2.4, 0.3), (2.4, 0.3)):
            self.lathe("paint", (x, y, H - 0.045), [(0.0, 0.0), (0.030, 0.002), (0.040, 0.012), (0.052, 0.028), (0.055, 0.045)], 20, color=WHITE)
        self.windows()
        self.door()

    def diffuser(self, x, y):
        """Square ventilation diffuser in one ceiling tile."""
        for i in range(5):
            r = 0.285 - i * 0.055
            ring = [[(x + sx * q, y + sy * q, z) for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
                    for q, z in ((r, H - 0.002), (r - 0.045, H - 0.016))]
            for k in range(4):
                a, b = ring[0][k], ring[0][(k + 1) % 4]
                c, d = ring[1][(k + 1) % 4], ring[1][k]
                normal = np.cross(np.subtract(b, a), np.subtract(d, a))
                normal = normal if normal[2] < 0 else -normal
                L = 2 * r
                self.patch("paint", [a, b, c, d], [normal] * 4, [(0, 0), (L, 0), (L, .05), (0, .05)],
                           [(0, 0), (L, 0), (L, .05), (0, .05)], [(0, 1, 2), (0, 2, 3)], WHITE)
        self.face("paint", (x + 0.285, y - 0.285, H - 0.001), (-1, 0, 0), (0, 1, 0), 0.57, 0.57, color=(0.07, 0.07, 0.07))

    def windows(self):
        for a, b in WINDOWS:
            y0, y1 = D, D + REVEAL
            self.face("wall", (a, y1, SILL), (0, -1, 0), (0, 0, 1), REVEAL, HEAD - SILL)
            self.face("wall", (b, y0, SILL), (0, 1, 0), (0, 0, 1), REVEAL, HEAD - SILL)
            self.face("wall", (a, y1, HEAD), (1, 0, 0), (0, -1, 0), b - a, REVEAL)
            self.box("paint", (a - 0.03, y0 - 0.035, SILL - 0.028), (b + 0.03, y1, SILL), "xXyzZ", bevel=0.004, color=WHITE)
            # Frame: outer bars, one mullion, and a transom that carries an opening light.
            f, y = 0.055, y1 - 0.075
            m = (a + b) / 2
            bars = [((a, SILL), (a + f, HEAD)), ((b - f, SILL), (b, HEAD)), ((a + f, SILL), (b - f, SILL + f)),
                    ((a + f, HEAD - f), (b - f, HEAD)), ((m - f / 2, SILL + f), (m + f / 2, HEAD - f))]
            for (x0, z0), (x1, z1) in bars:
                self.box("paint", (x0, y, z0), (x1, y1, z1), "xXyzZ", bevel=0.004, color=WHITE)
            for x0, x1 in ((a + f, m - f / 2), (m + f / 2, b - f)):
                t = 2.18
                self.box("paint", (x0, y + 0.01, t), (x1, y1, t + 0.05), "yzZ", bevel=0.004, color=WHITE)
                self.box("paint", ((x0 + x1) / 2 - 0.012, y - 0.022, t + 0.052), ((x0 + x1) / 2 + 0.012, y + 0.01, t + 0.10), bevel=0.003, color=FRAME)
            # Roller blind, wound up to different heights.
            drop = {0: 0.34, 1: 0.20, 2: 0.52}[WINDOWS.index((a, b))]
            self.tube("paint", [(a + 0.02, y0 + 0.06, HEAD - 0.035), (b - 0.02, y0 + 0.06, HEAD - 0.035)], 0.027, 14, color=WHITE)
            self.box("blind", (a + 0.03, y0 + 0.034, HEAD - drop), (b - 0.03, y0 + 0.036, HEAD - 0.03), "yY")
            self.box("paint", (a + 0.03, y0 + 0.028, HEAD - drop - 0.018), (b - 0.03, y0 + 0.042, HEAD - drop), bevel=0.003, color=FRAME)
        with self.into("Backdrop"):
            self.face("backdrop", (-12, D + 5.5, -3.2), (1, 0, 0), (0, 0, 1), 24, 12, uv_rect=(0, 0, 1, 1))

    def door(self):
        x0, x1, top = DOOR
        wall = -D
        f = 0.05
        for lo, hi, s in (((x0 - f, wall - 0.10, 0), (x0 + 0.012, wall + 0.014, top + f), "xXY"),
                          ((x1 - 0.012, wall - 0.10, 0), (x1 + f, wall + 0.014, top + f), "xXY"),
                          ((x0 + 0.012, wall - 0.10, top - 0.012), (x1 - 0.012, wall + 0.014, top + f), "zZY")):
            self.box("paint", lo, hi, s, bevel=0.004, color=MID_GREY)
        # Threshold, and a dark corridor behind the gap under the door.
        self.box("steel", (x0, wall - 0.09, 0), (x1, wall + 0.01, 0.005), "YZ")
        self.face("paint", (x1 + f, wall - 0.095, 0), (-1, 0, 0), (0, 0, 1), x1 - x0 + 2 * f, top + f, color=DARK, density=0.3)
        with self.into("Door"):
            a, b, face = x0 + 0.015, x1 - 0.015, wall - 0.025
            hole = (0.62, 1.05, 0.80, 1.85)          # vision panel, measured from the left seen from inside
            width = b - a
            with self.at(b, face, 0, 180):
                # In this frame the room is on the -y side and x runs left to right.
                self.face("wood", (0, 0, 0.008), (1, 0, 0), (0, 0, 1), width, top - 0.022,
                          holes=[hole], **self.wood())
                hx0, hz0, hx1, hz1 = hole
                hz0, hz1 = hz0 + 0.008, hz1 + 0.008
                for lo, hi in (((hx0 - .02, -.006, hz0 - .02), (hx1 + .02, .04, hz0)), ((hx0 - .02, -.006, hz1), (hx1 + .02, .04, hz1 + .02)),
                               ((hx0 - .02, -.006, hz0), (hx0, .04, hz1)), ((hx1, -.006, hz0), (hx1 + .02, .04, hz1))):
                    self.box("steel", lo, hi, "xXyzZ", density=0.7)
                self.face("panel", (hx0, 0.035, hz0), (1, 0, 0), (0, 0, 1), hx1 - hx0, hz1 - hz0, color=(0.13, 0.125, 0.115))
                self.box("steel", (0.03, -0.002, 0.03), (width - 0.03, 0, 0.23), "xXyzZ")
                self.box("steel", (width - 0.095, -0.004, 0.94), (width - 0.045, 0, 1.12), "xXyzZ")
                self.tube("steel", [(width - 0.07, 0, 1.04), (width - 0.07, -0.05, 1.04), (width - 0.20, -0.05, 1.04)], 0.0095, 10,
                          round_corners=0.02, caps=True)
                self.box("steel", (0.10, -0.05, top - 0.12), (0.36, 0, top - 0.055), "xXyzZ", bevel=0.004)
                self.tube("steel", [(0.23, -0.055, top - 0.05), (0.50, -0.10, top - 0.045), (0.60, -0.015, top + 0.005)], 0.007, 6)
        with self.at(0, wall, 0, 180):
            self.sign("exit", -(x0 + x1) / 2, 0, top + 0.20, 0.42, 0.168)
            self.box("paint", (-x0 + 0.13, -0.012, 1.06), (-x0 + 0.21, 0, 1.14), "xXyzZ", bevel=0.003, color=WHITE)
            self.box("paint", (-x0 + 0.155, -0.017, 1.08), (-x0 + 0.185, -0.012, 1.12), "xXyzZ", bevel=0.001, color=WHITE)

    # --- fixed furniture ---------------------------------------------------------------
    def island(self):
        length, half = 3.60, 0.75
        with self.at(-0.35, 0, 0):
            units = [(0.60, "drawers"), (0.60, "knee"), (0.60, "doors"), (0.60, "knee"), (0.60, "drawers"), (0.60, "doors")]
            hole = (1.26, -0.22, 1.74, 0.22)
            for turn in (0, 180):
                with self.at(0, 0, 0, turn), self.at(-length / 2, -half, 0):
                    self.bench(units if turn == 0 else units[::-1], depth=half - 0.001, top=False)
            lo, hi = (-length / 2 - 0.02, -half - 0.028, BENCH - TOP), (length / 2 + 0.02, half + 0.028, BENCH)
            self.box("epoxy", lo, hi, "xXyY", bevel=0.004)
            # The underside shows in the knee spaces. The basin hangs through it.
            self.face("epoxy", (lo[0], hi[1], lo[2]), (1, 0, 0), (0, -1, 0), hi[0] - lo[0], hi[1] - lo[1], bevel=0.004, density=0.5,
                      holes=[(hole[0] - lo[0], hi[1] - hole[3], hole[2] - lo[0], hi[1] - hole[1])])
            self.face("epoxy", (lo[0], lo[1], BENCH), (1, 0, 0), (0, 1, 0), hi[0] - lo[0], hi[1] - lo[1], bevel=0.004, density=1.25,
                      holes=[(hole[0] - lo[0], hole[1] - lo[1], hole[2] - lo[0], hole[3] - lo[1])])
            self.solid("Island", (lo[0], lo[1], 0), hi)
            self.sink(*hole)
            with self.at(1.17, 0, 0, 90):
                self.tap(0, 0, reach=0.22)
            # Service spine: sockets below, one Reagent shelf above.
            x0, x1 = -1.62, 0.78
            self.box("paint", (x0, -0.06, BENCH), (x1, 0.06, BENCH + 0.13), "xXyYZ", bevel=0.004, color=FRAME)
            for turn in (0, 180):
                with self.at(0, 0, 0, turn):
                    for x in (-0.95, 0.15) if turn == 0 else (-0.15, 0.95):
                        self.socket(x, BENCH + 0.066, -0.06)
            for x in (x0 + 0.05, (x0 + x1) / 2, x1 - 0.05):
                self.box("steel", (x - 0.016, -0.016, BENCH + 0.13), (x + 0.016, 0.016, 1.345), "xXyY")
                self.box("steel", (x - 0.012, -0.13, 1.33), (x + 0.012, 0.13, 1.345), "xXyYz")
            z = 1.367
            self.box("wood", (x0, -0.15, z - 0.022), (x1, 0.15, z), bevel=0.002, turn_uv=True, **self.wood())
            for s in (-1, 1):
                self.tube("steel", [(x0 + 0.01, 0, z + 0.035), (x0 + 0.01, s * 0.14, z + 0.035), (x1 - 0.01, s * 0.14, z + 0.035),
                                    (x1 - 0.01, 0, z + 0.035)], 0.004, 6, round_corners=0.02, density=0.6)
            self.solid("IslandShelf", (x0, -0.15, z - 0.03), (x1, 0.15, z))
            self.solid("IslandSpine", (x0, -0.06, BENCH), (x1, 0.06, BENCH + 0.13))
            for i in range(10):
                self.mark("shelf_place", f"IslandShelf_{i + 1}", (x0 + (x1 - x0) * (i + 0.5) / 10, 0, z))
            for turn, side in ((0, "South"), (180, "North")):
                with self.at(0, 0, 0, turn):
                    s = 1 if turn == 0 else -1
                    for x in (-1.35, -0.55, 0.30):
                        self.gas_tap(s * x, -0.13)
                    for i, x in enumerate((-1.50, -1.15, -0.78, -0.36, 0.08, 0.55)):
                        self.mark("bench_place", f"Island{side}_{i + 1}", (s * x, -0.42, BENCH))
        # Stools stand half under the knee spaces.
        for x, y, t in ((-1.24, -0.80, 12), (-0.06, -0.86, -20), (-1.22, 0.84, 33), (-0.04, 0.80, 5)):
            self.stool(x, y, t)

    def wall_benches(self):
        # Under the windows, from the west wall to the tall cabinet.
        depth = 0.75
        with self.at(-W, D - depth, 0):
            units = [(0.74, "door"), (0.9, "doors"), (0.6, "drawers"), (0.9, "doors"), (0.6, "knee"), (0.6, "drawers"),
                     (0.9, "doors"), (0.9, "doors"), (0.6, "drawers"), (0.6, "drawers"), (0.66, "door")]
            holes = [(1.02, 0.16, 1.50, 0.56), (5.62, 0.16, 6.10, 0.56)]
            end = self.bench(units, depth, holes=holes, top_ends="X")
            self.solid("BenchNorth", (0, -0.028, 0), (end + 0.02, depth, BENCH))
            for h in holes:
                self.sink(*h)
                self.tap((h[0] + h[2]) / 2, 0.635)
            self.trunking(0.0, end, depth, (0.55, 2.0, 2.9, 3.7, 4.6, 6.6, 7.4))
            for x in (2.45, 3.45, 5.05, 6.95):
                self.gas_tap(x, 0.60)
            for i, x in enumerate((1.95, 2.45, 2.95, 3.45, 3.95, 4.50, 5.05, 6.45, 6.95, 7.45)):
                self.mark("bench_place", f"North_{i + 1}", (x, 0.30, BENCH))
            self.stool(3.40, -0.10, 15)
            for x, c in ((1.70, (0.75, 0.75, 0.72)), (6.24, (0.75, 0.75, 0.72))):
                self.soap(x, 0.64, c)
        # Tall storage cabinet in the north-east corner.
        x0, x1 = 3.62, 4.46
        with self.at(x0, D - 0.62, 0):
            w = x1 - x0
            self.box("wood", (0, 0.02, 0.10), (w, 0.62, 2.10), "xXyZ", **self.wood())
            self.box("paint", (0, 0.07, 0), (w, 0.62, 0.10), "xXy", color=DARK)
            self.cabinet(0, w, "talls", height=2.10)
            self.sign("ghs", w / 2, -0.0005, 1.72, 0.32, 0.12)
            self.solid("TallCabinet", (0, 0, 0), (w, 0.62, 2.10))
        # West wall: from the fume hood to the balance table. The run's x axis points south to north.
        front = -W + depth
        south, north = -2.05, HOOD_Y - HOOD_W / 2 - 0.001
        with self.at(front, south, 0, 90):
            length = north - south
            units = [(0.6, "drawers"), (0.9, "doors"), (0.6, "drawers"), (length - 2.1, "door")]
            self.bench(units, depth, top_ends="x")
            self.box("paint", (0, 0.0195, 0.0), (0.001, depth, 0.1), "x", color=DARK)
            self.solid("BenchWest", (-0.02, -0.028, 0), (length, depth, BENCH))
            self.trunking(0.02, length, depth, (0.45, 1.3, 2.3))
            self.shelf_run(0.02, length - 0.02, depth, (1.42, 1.80), "ReagentWest", taken={1: 1.95})
            for i, x in enumerate((0.30, 0.80, 1.30, 1.80, 2.30)):
                self.mark("bench_place", f"West_{i + 1}", (x, 0.28, BENCH))
            for i, (h, c) in enumerate(((0.27, (.05, .10, .22)), (0.30, (.30, .04, .03)), (0.27, (.05, .10, .22)), (0.285, (.07, .20, .12)),
                                        (0.30, (.45, .42, .36)), (0.27, (.05, .10, .22)))):
                x = 2.06 + i * 0.062
                self.box("paint", (x, 0.52, 1.80 + 0.0), (x + 0.058, 0.735, 1.80 + h), "xXyZ", bevel=0.003, color=c)
                self.face("paint", (x + 0.012, 0.5195, 1.80 + h * 0.52), (1, 0, 0), (0, 0, 1), 0.034, 0.10, color=(0.8, 0.8, 0.76))
        # South wall: balance table in the corner, then the bench with the oven place.
        with self.at(1.05, -D + depth, 0, 180):
            units = [(0.6, "drawers"), (0.9, "doors"), (0.6, "drawers"), (0.9, "doors"), (0.75, "door")]
            end = self.bench(units, depth, top_ends="xX")
            self.solid("BenchSouth", (-0.02, -0.028, 0), (end + 0.02, depth, BENCH))
            self.trunking(0.0, end, depth, (0.5, 1.5, 2.7, 3.4))
            self.shelf_run(0.05, 2.35, depth, (1.42, 1.80), "ReagentSouth")
            for i, x in enumerate((0.30, 0.80, 1.30, 1.80, 2.25)):
                self.mark("bench_place", f"South_{i + 1}", (x, 0.28, BENCH))
            self.mark("oven_place", "DryingOven", (3.12, 0.36, BENCH))
            self.gloves(2.62, depth, 1.52)
        self.balance_table()

    def soap(self, x, y, c):
        self.lathe("paint", (x, y, BENCH), [(0.030, 0), (0.032, 0.006), (0.032, 0.10), (0.026, 0.125), (0.012, 0.135), (0.012, 0.155)], 16, color=c)
        self.tube("paint", [(x, y, BENCH + 0.15), (x, y, BENCH + 0.185), (x, y - 0.045, BENCH + 0.18)], 0.005, 8, round_corners=0.01, caps=True, color=MID_GREY)

    def gloves(self, x, wall, z):
        """Three glove boxes in a steel rack on the wall."""
        for i, c in enumerate(((0.10, 0.30, 0.52), (0.42, 0.52, 0.62), (0.24, 0.12, 0.36))):
            b = z + i * 0.105
            self.box("paint", (x - 0.12, wall - 0.085, b), (x + 0.12, wall - 0.004, b + 0.092), "xXyzZ", bevel=0.002, color=c)
            ring = [(x + 0.055 * math.cos(a), wall - 0.0855, b + 0.046 + 0.022 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 17)[:-1]]
            self.disc("paint", ring, (0, -1, 0), color=DARK)
            self.box("steel", (x - 0.127, wall - 0.09, b - 0.006), (x + 0.127, wall, b - 0.001), "xXyzZ", density=0.7)
            self.box("steel", (x - 0.127, wall - 0.092, b - 0.006), (x + 0.127, wall - 0.089, b + 0.016), "xXyYZ", density=0.7)

    def balance_table(self):
        """A heavy slab on two piers, apart from the benches so that vibration does not reach it."""
        x0, x1, y0, y1 = -4.44, -3.24, -3.44, -2.74
        z = 0.80
        for a in (x0 + 0.06, x1 - 0.22):
            self.box("paint", (a, y0 + 0.05, 0), (a + 0.16, y1 - 0.05, z - 0.11), "xXyY", bevel=0.006, color=LIGHT_GREY)
        self.box("paint", (x0 + 0.02, y0 + 0.02, z - 0.11), (x1 - 0.02, y1 - 0.02, z - 0.07), "xXyYz", color=MID_GREY)
        self.box("terrazzo", (x0, y0, z - 0.07), (x1, y1, z), bevel=0.006, density=1.25)
        self.solid("BalanceTable", (x0, y0, 0), (x1, y1, z))
        self.mark("balance_place", "Balance_1", (-4.10, -3.12, z), (0, 1, 0))
        self.mark("balance_place", "Balance_2", (-3.55, -3.12, z), (0, 1, 0))
        with self.at(0, -D, 0, 180):
            self.box("paint", (3.30, -0.05, 0.96), (4.45, 0, 1.08), "xXyzZ", bevel=0.004, color=FRAME)
            for x in (3.6, 4.1):
                self.socket(x, 1.02, -0.05)
            self.sign("goggles", 3.85, 0, 1.62, 0.30, 0.375)

    def fume_hood(self):
        w, d, h = HOOD_W, HOOD_D, HOOD_H
        side, inner_top, sill = 0.09, 2.10, BENCH
        paint = dict(color=WHITE)
        with self.into("FumeHood"), self.at(-W + d, HOOD_Y - w / 2, 0, 90):
            self.box("paint", (0, 0.0195, 0.10), (w, d, sill - TOP), "xXyz", **paint)
            self.box("paint", (0, 0.07, 0), (w, d, 0.10), "xXy", color=DARK)
            for a in (0, w / 2):
                self.cabinet(a, w / 2, "doors", material="paint")
            self.box("epoxy", (0, -0.028, sill - TOP), (w, d, sill), "xXyz", bevel=0.004)
            # The work surface is dished: a raised rim keeps spills inside.
            self.face("epoxy", (0, -0.028, sill), (1, 0, 0), (0, 1, 0), w, d + 0.028, bevel=0.004, density=1.25)
            ix0, ix1, back = side, w - side, d - 0.14
            # Outer casing.
            self.box("paint", (0, 0.03, sill), (side, d, h), "xy", bevel=0.004, **paint)
            self.box("paint", (ix1, 0.03, sill), (w, d, h), "Xy", bevel=0.004, **paint)
            self.box("paint", (0, 0.03, 2.02), (w, d, h), "Z", **paint)
            self.box("paint", (ix0, 0.03, 1.98), (ix1, 0.06, h), "yz", bevel=0.004, **paint)
            # Liner.
            liner = dict(color=(0.66, 0.67, 0.67))
            self.face("paint", (ix0, 0.03, sill), (0, 1, 0), (0, 0, 1), back - 0.03, inner_top - sill, **liner)
            self.face("paint", (ix1, back, sill), (0, -1, 0), (0, 0, 1), back - 0.03, inner_top - sill, **liner)
            self.face("paint", (ix0, back, inner_top), (1, 0, 0), (0, -1, 0), ix1 - ix0, back - 0.12, **liner)
            self.face("paint", (ix0, 0.12, inner_top), (1, 0, 0), (0, 0, 1), ix1 - ix0, 0.10, color=MID_GREY)
            self.face("paint", (ix0, back + 0.03, sill), (1, 0, 0), (0, 0, 1), ix1 - ix0, inner_top - sill, color=DARK)
            for z0, z1 in ((sill + 0.05, 1.42), (1.46, 1.86), (1.90, inner_top - 0.03)):
                self.box("paint", (ix0 + 0.004, back - 0.008, z0), (ix1 - 0.004, back, z1), "xXyzZ", bevel=0.002, **liner)
            # Lamp in the roof of the work area.
            self.box("paint", (w / 2 - 0.42, 0.28, inner_top - 0.03), (w / 2 + 0.42, 0.44, inner_top), "xXyY", **paint)
            self.face("panel", (w / 2 - 0.41, 0.43, inner_top - 0.028), (1, 0, 0), (0, -1, 0), 0.82, 0.14)
            # Airfoil sill and posts.
            self.box("steel", (ix0 - 0.03, -0.012, sill + 0.022), (ix1 + 0.03, 0.055, sill + 0.030), bevel=0.003)
            for x in (ix0 + 0.02, w / 2, ix1 - 0.02):
                self.box("steel", (x - 0.012, 0.01, sill), (x + 0.012, 0.045, sill + 0.022), "xXyY")
            # Remote controls for gas and water on the posts, sockets and the airflow monitor.
            for x, c in ((0.045, YELLOW), (w - 0.045, (0.02, 0.16, 0.42))):
                for z in (1.16, 1.27):
                    self.tube("paint", [(x, 0.03, z), (x, 0.004, z)], 0.021, 16, caps=True, color=c)
                    self.box("paint", (x - 0.005, -0.010, z - 0.021), (x + 0.005, 0.005, z + 0.021), bevel=0.002, color=c)
            self.face("print", (w - 0.42, 0.0295, 2.12), (1, 0, 0), (0, 0, 1), 0.25, 0.15, uv_rect=print_uv("hood_panel"), density=1.3)
            self.face("print", (0.15, 0.0295, 2.17), (1, 0, 0), (0, 0, 1), 0.48, 0.088, uv_rect=print_uv("hood_label"), density=1.3)
            # Spouts and a cup sink inside.
            for x in (ix0 + 0.10,):
                self.gas_tap(x + 0.02, back - 0.07)
            cup = (ix1 - 0.17, back - 0.10)
            self.lathe("paint", (*cup, sill), [(0.065, 0.0), (0.065, 0.006), (0.055, 0.006)], 20, color=LIGHT_GREY)
            self.lathe("paint", (*cup, sill), [(0.055, 0.006), (0.0, 0.0015)], 20, color=RUBBER, up=1)
            self.tube("steel", [(cup[0], back - 0.008, 1.22), (cup[0], cup[1] + 0.01, 1.22), (cup[0], cup[1] + 0.01, 1.15)], 0.007, 10,
                      round_corners=0.03, caps=True)
            # Duct to the ceiling.
            self.lathe("paint", (w / 2, d * 0.55, h), [(0.19, 0), (0.19, 0.03), (0.16, 0.05), (0.16, H - h)], 28, color=LIGHT_GREY)
            self.lathe("paint", (w / 2, d * 0.55, H - 0.012), [(0.185, 0.0), (0.185, 0.012)], 28, color=WHITE)
            self.lathe("paint", (w / 2, d * 0.55, H - 0.012), [(0.185, 0.0), (0.16, 0.0)], 28, color=WHITE, up=-1)
            self.solid("HoodBase", (0, -0.028, 0), (w, d, sill))
            self.solid("HoodSideSouth", (0, 0.03, sill), (side, d, h))
            self.solid("HoodSideNorth", (ix1, 0.03, sill), (w, d, h))
            self.solid("HoodBack", (side, back - 0.01, sill), (ix1, d, h))
            self.solid("HoodTop", (side, 0.03, 1.98), (ix1, back, h))
            a, b = self.world((ix0, 0.06, sill)), self.world((ix1, back - 0.01, 1.98))
            self.areas.append(("FumeHoodArea", np.minimum(a, b).tolist(), np.maximum(a, b).tolist()))
            for i, x in enumerate((0.36, 0.70, 1.04, 1.38)):
                self.mark("hood_place", f"Hood_{i + 1}", (x, 0.33, sill))
            # The sash slides up behind the fascia. It is a node of its own.
            with self.into("Sash"):
                z0, z1, y = 1.36, 2.04, 0.066
                self.box("steel", (ix0, y, z0), (ix1, y + 0.022, z0 + 0.035), "yYzZ", bevel=0.003)
                self.tube("steel", [(w / 2 - 0.45, y, z0 + 0.018), (w / 2 - 0.45, y - 0.034, z0 + 0.018), (w / 2 + 0.45, y - 0.034, z0 + 0.018),
                                    (w / 2 + 0.45, y, z0 + 0.018)], 0.008, 8, round_corners=0.02)
                for x in (ix0, ix1 - 0.028):
                    self.box("steel", (x, y, z0 + 0.035), (x + 0.028, y + 0.022, z1), "xXyY")
            with self.into("SashGlass"):
                self.face("glass", (ix0 + 0.028, y + 0.011, z0 + 0.035), (1, 0, 0), (0, 0, 1), ix1 - ix0 - 0.056, SASH_TOP - z0 - 0.035)
        self.solid("HoodGap", (-W, HOOD_Y + HOOD_W / 2, 0), (-W + 0.75, D - 0.75, BENCH))
        # A filler panel closes the gap between the hood and the window bench.
        y0, y1 = HOOD_Y + HOOD_W / 2, D - 0.75 - 0.03
        self.box("wood", (-W, y0, 0.0), (-W + 0.70, y1 + 0.03, BENCH - TOP), "X", **self.wood())
        self.box("epoxy", (-W, y0, BENCH - TOP), (-W + 0.75, y1 + 0.002, BENCH), "XZ", bevel=0.002)

    def teaching_wall(self):
        """East wall: whiteboard, periodic table and clock."""
        with self.at(W, 0, 0, 270):
            # The frame's x axis runs from north to south, the wall is at y = 0 and the room at -y.
            def board(x0, x1, z0, z1, rim=0.022):
                for lo, hi in (((x0 - rim, -0.022, z0 - rim), (x1 + rim, 0, z0)), ((x0 - rim, -0.022, z1), (x1 + rim, 0, z1 + rim)),
                               ((x0 - rim, -0.022, z0), (x0, 0, z1)), ((x1, -0.022, z0), (x1 + rim, 0, z1))):
                    self.box("steel", lo, hi, "xXyzZ", bevel=0.003, density=0.8)
            x0, x1, z0, z1 = -1.98, 0.02, 0.98, 2.18
            board(x0, x1, z0, z1)
            self.face("whiteboard", (x0, -0.012, z0), (1, 0, 0), (0, 0, 1), x1 - x0, z1 - z0)
            self.box("steel", (x0 + 0.4, -0.085, z0 - 0.034), (x1 - 0.4, -0.02, z0 - 0.026), bevel=0.002)
            self.box("steel", (x0 + 0.4, -0.087, z0 - 0.034), (x1 - 0.4, -0.084, z0 - 0.014), "yYZxX")
            for i, c in enumerate(((0.02, 0.02, 0.02), (0.02, 0.06, 0.45), (0.5, 0.02, 0.02), (0.02, 0.25, 0.06))):
                x = -1.35 + i * 0.17 + 0.03 * (i % 2)
                y = -0.050 - 0.008 * (i % 3)
                self.tube("paint", [(x, y, z0 - 0.017), (x + 0.085, y + 0.004, z0 - 0.017)], 0.0085, 10, caps=True, color=WHITE)
                self.tube("paint", [(x + 0.085, y + 0.004, z0 - 0.017), (x + 0.125, y + 0.006, z0 - 0.017)], 0.0092, 10, caps=True, color=c)
            self.box("paint", (-0.62, -0.075, z0 - 0.026), (-0.50, -0.028, z0 + 0.008), bevel=0.004, color=(0.04, 0.05, 0.09))
            a, b = 0.24, 2.09
            t0 = 1.02
            t1 = t0 + (b - a) * 930 / 1536
            board(a, b, t0, t1)
            self.face("print", (a, -0.012, t0), (1, 0, 0), (0, 0, 1), b - a, t1 - t0, uv_rect=print_uv("periodic_table"))
            self.mark("periodic_table", "PeriodicTable", ((a + b) / 2, -0.013, (t0 + t1) / 2))
            self.mark("whiteboard", "Whiteboard", ((x0 + x1) / 2, -0.013, (z0 + z1) / 2))
            # Clock.
            cx, cz, r = 0.13, 2.52, 0.15
            t = np.arange(32) * 2 * math.pi / 32

            def ring(q, y):
                return [(cx + q * math.cos(s), y, cz + q * math.sin(s)) for s in t]
            self.loft("paint", [ring(r, 0), ring(r, -0.03), ring(r - 0.004, -0.036), ring(r - 0.012, -0.034), ring(r - 0.012, -0.024)], color=DARK)
            self.face("print", (cx - r + 0.012, -0.025, cz - r + 0.012), (1, 0, 0), (0, 0, 1), 2 * r - 0.024, 2 * r - 0.024, uv_rect=print_uv("clock"))

    def safety_corner(self):
        # Eyewash on the east wall beside the door.
        with self.at(W, -2.62, 0, 270):
            z = 0.98
            self.box("steel", (-0.06, -0.012, z - 0.16), (0.06, 0, z + 0.06), "xXyzZ", bevel=0.003)
            self.tube("steel", [(0, 0, z - 0.095), (0, -0.24, z - 0.095)], 0.015, 12)
            self.lathe("paint", (0, -0.24, z), [(0.030, -0.075), (0.07, -0.062), (0.115, -0.03), (0.135, 0.0), (0.139, 0.0), (0.139, -0.008)], 28,
                       color=(0.03, 0.42, 0.16))
            self.lathe("paint", (0, -0.24, z), [(0.133, 0.0), (0.112, -0.028), (0.068, -0.057), (0.0, -0.062)], 28, inside=True, color=(0.03, 0.42, 0.16))
            self.tube("steel", [(0, -0.24, z - 0.075), (0, -0.24, z - 0.30), (0, -0.02, z - 0.30), (0, 0.0, z - 0.30)], 0.019, 12, round_corners=0.05)
            for s in (-1, 1):
                self.tube("steel", [(0, -0.24, z - 0.055), (s * 0.052, -0.24, z - 0.045), (s * 0.058, -0.24, z + 0.012)], 0.008, 8, round_corners=0.02)
                self.lathe("paint", (s * 0.058, -0.24, z + 0.01), [(0.012, 0.0), (0.021, 0.010), (0.022, 0.026), (0.017, 0.032), (0.0, 0.034)], 14, color=YELLOW)
            self.tube("steel", [(0.09, -0.075, z - 0.095), (0.165, -0.075, z - 0.095), (0.165, -0.30, z - 0.045)], 0.006, 8, round_corners=0.02)
            self.tube("steel", [(0, -0.075, z - 0.095), (0.10, -0.075, z - 0.095)], 0.011, 10, caps=True)
            self.box("paint", (0.125, -0.40, z - 0.052), (0.205, -0.295, z - 0.040), bevel=0.003, color=(0.03, 0.42, 0.16))
            self.sign("eyewash", 0, 0, 1.62, 0.28, 0.35)
            self.solid("Eyewash", (-0.15, -0.39, 0.6), (0.21, 0, z + 0.05))
            self.mark("safety_place", "Eyewash", (0, -0.24, z))
        with self.at(0, -D, 0, 180):
            # Extinguisher between the door and the east wall.
            x = -(DOOR[1] + W) / 2 - 0.05
            with self.into("Extinguisher"):
                b = 0.52
                self.lathe("paint", (x, -0.10, b), [(0.060, 0.0), (0.074, 0.006), (0.078, 0.02), (0.078, 0.36), (0.070, 0.40), (0.048, 0.435),
                                                   (0.024, 0.452), (0.022, 0.475)], 24, cap_low=True, color=RED)
                self.lathe("steel", (x, -0.10, b + 0.475), [(0.020, 0), (0.020, 0.035), (0.014, 0.04)], 12, cap_high=True)
                self.box("paint", (x - 0.011, -0.20, b + 0.505), (x + 0.011, -0.085, b + 0.514), bevel=0.003, color=DARK)
                self.box("paint", (x - 0.011, -0.215, b + 0.545), (x + 0.011, -0.085, b + 0.553), bevel=0.003, color=DARK)
                self.box("paint", (x - 0.009, -0.112, b + 0.505), (x + 0.009, -0.088, b + 0.552), bevel=0.003, color=DARK)
                self.tube("paint", [(x + 0.015, -0.10, b + 0.495), (x + 0.075, -0.115, b + 0.49), (x + 0.098, -0.13, b + 0.36), (x + 0.092, -0.13, b + 0.16)],
                          0.0085, 8, round_corners=0.06, color=RUBBER)
                self.lathe("paint", (x + 0.092, -0.13, b + 0.06), [(0.017, 0), (0.011, 0.07), (0.010, 0.11)], 10, cap_low=True, color=RUBBER)
                label = []
                for a in np.linspace(-150, -30, 13):
                    label.append((x + 0.0786 * math.cos(math.radians(a)), -0.10 + 0.0786 * math.sin(math.radians(a))))
                self.loft("paint", [[(p, q, b + z) for p, q in label] for z in (0.12, 0.31)], closed=False, color=(0.82, 0.82, 0.78))
                self.loft("paint", [[(p, q - 0.0004, b + z) for p, q in label] for z in (0.255, 0.285)], closed=False, color=RED)
            self.box("steel", (x - 0.03, -0.022, 0.62), (x + 0.03, 0, 0.92), "xXyzZ")
            self.sign("extinguisher", x, 0, 1.50, 0.24, 0.30)
            self.solid("Extinguisher", (x - 0.08, -0.18, 0.5), (x + 0.1, 0, 1.08))
            self.mark("safety_place", "Extinguisher", (x, -0.10, 0.52))
            # Hooks for coats and goggles between the bench and the door.
            a, c = -2.32, -1.28
            self.box("wood", (a, -0.020, 1.66), (c, 0, 1.76), "xXyzZ", bevel=0.003, turn_uv=True, **self.wood())
            for i in range(6):
                hx = a + (c - a) * (i + 0.5) / 6
                self.lathe_y(hx, -0.020, 1.715)
                self.tube("steel", [(hx, -0.02, 1.715), (hx, -0.075, 1.712), (hx, -0.090, 1.745)], 0.0052, 8, round_corners=0.02, caps=True)
                self.tube("steel", [(hx, -0.02, 1.700), (hx, -0.045, 1.675), (hx, -0.060, 1.690)], 0.0045, 8, round_corners=0.015, caps=True)
                self.mark("hook_place", ("Coat" if i < 4 else "Goggles") + f"Hook_{i + 1 if i < 4 else i - 3}", (hx, -0.085, 1.72))
            self.sign("rules", (a + c) / 2, 0, 2.18, 0.42, 0.595)
        self.bin(2.12, -3.24, (0.09, 0.10, 0.11))
        self.bin(1.72, -3.26, (0.60, 0.42, 0.04), 0.13, 0.36)

    def lathe_y(self, x, y, z):
        t = np.arange(12) * 2 * math.pi / 12
        ring = [[(x + r * math.cos(a), y - d, z + r * math.sin(a)) for a in t] for r, d in ((0.016, 0), (0.016, 0.003), (0.010, 0.005))]
        self.loft("steel", ring)
        self.disc("steel", ring[-1], (0, -1, 0))


def build():
    room = Room()
    with room.into("Shell", "shell"):
        room.shell()
    room.island()
    room.wall_benches()
    room.fume_hood()
    room.teaching_wall()
    room.safety_corner()
    room.mark("player_start", "PlayerStart", (3.05, -2.45, 0), (-0.62, 0.78, 0))
    return room


if __name__ == "__main__":
    r = build()
    print(len(r.patches), "patches", sum(len(q.tris) for q in r.patches), "triangles")
