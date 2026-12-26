"""Containers, generated from inner_profile_mm and wall_mm in data/apparatus.json.

Heights in a profile start at the inside bottom. `base` is the height of the inside bottom
above the bench, so a mark for height h sits at base + h on the outside of the glass.
"""
import math

import numpy as np

from common import Profile, fillet, offset, rounded_rect

FRONT = -90.0
LEFT = 180.0


def lip(height, reach, side, width=24, dip=.12):
    """Pull the top `reach` mm of the rim outward around the angle `side` to make a pouring lip."""
    def warp(t, r, h):
        k = min(max((h - (height - reach)) / reach, 0), 1) ** 1.8
        off = (math.degrees(t) - side + 180) % 360 - 180
        pull = k * math.exp(-(off / width) ** 2)
        return r + pull * reach * .34, h - pull * reach * dip
    return warp


def shell(m, points, wall, base, seg, bead=0.0, warp=None, round_by=0.0, outer=None, open_end=False, body="glass", steps=3):
    """Glass with real walls. Returns (inner line, outer radius as a function of height above the
    bench). points: (height, radius) inside."""
    steps = steps if m.near else 0
    line = [tuple(p) for p in points]
    if not open_end and line[0][1] > 0:
        line = [(line[0][0], 0.0)] + line
    out = outer or offset(line, wall)
    if open_end:
        out[0] = (line[0][0], out[0][1])
    else:
        out[0] = (out[0][0], 0.0)
    if round_by:
        line, out = fillet(line, round_by, steps), fillet(out, round_by, steps)
    top = line[-1][0]
    ri, ro = line[-1][1], out[-1][1]
    out = [q for q in out if q[0] < top - 2.4 * max(wall, bead)]
    c = max(wall, bead)
    if m.near:
        rim = [(top - 2.2 * c, ro), (top - 1.4 * c, ro + .75 * bead), (top - .8 * c, ro + bead),
               (top - .22 * c, ro + .55 * bead), (top, (ri + ro + .4 * bead) / 2), (top - .45 * c, ri)]
    else:
        rim = [(top - 1.2 * c, ro + .5 * bead), (top, ro + .5 * bead)]
    up = lambda pts: [(h + base, r) for h, r in pts]
    outside = up(out + rim)
    n = m.seg(seg)
    if m.near:
        if open_end:
            m.lathe(body, up([line[0]]) + outside, n, warp, smooth=65, cap0=False, cap1=False)
        else:
            # No lid: the mouth is open.
            m.lathe(body, outside, n, warp, smooth=65, cap1=False)
        inside = [q for q in line if q[0] < top - 1.0 * c] + [(top - .45 * c, ri)]
        m.lathe("glass_inner" if body == "glass" else body, up(inside)[::-1], n, warp, smooth=65, cap0=False, cap1=False)
    else:
        m.lathe(body, outside, n, warp, smooth=65, cap1=False)
        if body != "glass":
            m.lathe(body, up([line[0], line[-1]] if len(line) < 4 else line)[::-1], n, warp, smooth=65, cap0=False, cap1=False)
    hs, rs = [q[0] for q in outside], [q[1] for q in outside]
    keep = int(np.argmax(hs)) + 1
    m.empty("mouth", (0, 0, base + top))
    return line, lambda z: float(np.interp(z, hs[:keep], rs[:keep]))


def liquid(m, line, base, seg, turned=False):
    """Closed mesh just inside the glass. Its own origin is the inside bottom, so the height in
    the mesh is `top_m` from the library."""
    gap = lambda r: min(.12, .04 * r)
    top = line[-1][0]
    inner = [(h, max(r - gap(r), 0)) for h, r in line]
    inner[0] = (.05, inner[0][1])
    inner = [q for i, q in enumerate(inner) if i == 0 or q[0] > .05 or q[1] > inner[0][1]]
    inner = [(max(h, .05), r) for h, r in inner]
    inner[-1] = (top - .3, inner[-1][1])
    with m.part("liquid", (0, 0, base)):
        m.lathe("liquid", [(h + base, r) for h, r in inner], m.seg(seg), smooth=65)
    return top


class Marks:
    """Printed lines and numbers. Every height comes from the volume of the profile."""

    def __init__(self, m, surface, base, seg, material):
        self.m, self.surface, self.base, self.seg, self.material = m, surface, base, m.seg(seg), material
        self.profile = Profile(m.spec["inner_profile_mm"])
        self.placed = {}
        g = m.spec["graduations"]
        self.tolerance = g["tolerance_mL"]
        capacity = m.spec["capacity_mL"]
        self.z = (lambda v: base + self.profile.height(capacity - v)) if g["reads_from"] == "top" \
            else (lambda v: base + self.profile.height(v))
        for v, h in g["marks_mm"]:
            if abs(self.z(v) - base - h) > .03:
                raise SystemExit(f"{m.spec['id']}: the {v} mL mark is at {h} mm in the data, but its profile puts it at {self.z(v) - base:.2f} mm")

    def line(self, volume, a0, a1, thick):
        z = self.z(volume)
        self.placed[volume] = z - self.base
        self.m.wrap(self.material, "line", self.surface, z - thick, z + thick, a0, a1, self.seg)

    def ticks(self, cell, first, last, block, a0, a1):
        """One printed block for every numbered division, ten or five steps tall."""
        n = 10 if cell == "ticks10" else 5
        for v in np.arange(first, last - 1e-9, block):
            z0, z1 = self.z(v - block / n / 2), self.z(v + block - block / n / 2)
            middle = self.z(v + block * (.5 - .5 / n))
            assert abs((z0 + z1) / 2 - middle) < .02, "a printed block needs an even bore"
            self.m.wrap(self.material, cell, self.surface, z0, z1, a0, a1, self.seg)
            self.placed[round(float(v), 3)] = self.z(v) - self.base

    def word(self, text, z, cap, start=None, middle=FRONT, turned=False):
        self.m.wrap_word(self.material, text, self.surface, z, cap, self.seg, start, middle, turned)


def beaker(m):
    s, g = m.spec, m.spec["graduations"]
    wall, points, seg = s["wall_mm"], s["inner_profile_mm"], 40
    top = points[-1][0]
    reach = 5 + top * .07
    line, surface = shell(m, points, wall, wall, seg, bead=.5 + wall * .35, warp=lip(top + wall, reach, LEFT))
    liquid(m, line, wall, seg)
    m.empty("spout", (-(points[-1][1] + wall + reach * .34), 0, wall + top - reach * .12))
    k = points[-1][1] / 34
    marks = Marks(m, surface, wall, seg, "marks")
    step = g["step_mL"]
    for i, v in enumerate(range(g["from_mL"], g["to_mL"] + 1, step)):
        r = points[-1][1] + wall
        deg = math.degrees(1 / r)
        marks.line(v, -90 - 15 * k * deg, -90 + 1 * k * deg, .45 + .15 * k)
        marks.word(str(v), marks.z(v), 3.1 * k + .6, start=3 * k)
    free0, free1 = marks.z(g["to_mL"]) + 4 * k, wall + top - reach
    marks.word(f"{s['capacity_mL']} mL", free0 + (free1 - free0) * .72, 4.6 * k, middle=FRONT)
    if m.near:
        marks.word("BORO 3.3   ± 5 %", free0 + (free1 - free0) * .3, 2.0 * k + .2, middle=FRONT)
        w = 11 * k
        a = math.degrees(w / (points[-1][1] + wall))
        z = marks.z(g["from_mL"])
        m.wrap("marks", "spot", surface, z, z + 1.35 * w, 90 - a, 90 + a, m.seg(seg))
    return marks


def erlenmeyer(m):
    s, g = m.spec, m.spec["graduations"]
    wall, points, seg = s["wall_mm"], s["inner_profile_mm"], 32
    line, surface = shell(m, points, wall, wall, seg, bead=1.6, round_by=9, steps=2)
    liquid(m, line, wall, seg)
    marks = Marks(m, surface, wall, seg, "marks")
    k = s["outer_diameter_mm"] / 82
    for v in range(g["from_mL"], g["to_mL"] + 1, g["step_mL"]):
        deg = math.degrees(1 / surface(marks.z(v)))
        marks.line(v, -90 - 13 * k * deg, -90 + 1 * k * deg, .6)
        marks.word(str(v), marks.z(v), 3.6 * k, start=3 * k)
    marks.word(f"{s['capacity_mL']} mL", marks.z(g["to_mL"]) + 13 * k, 4.4 * k)
    if m.near:
        marks.word("BORO 3.3", marks.z(g["to_mL"]) + 23 * k, 2.4 * k)
        z = marks.z(g["from_mL"]) + 2
        m.wrap("marks", "spot", surface, z, z + 20 * k, 72, 108, m.seg(seg))
    return marks


def test_tube(m):
    s = m.spec
    wall, points, seg = s["wall_mm"], s["inner_profile_mm"], 24
    line, surface = shell(m, points, wall, wall, seg, bead=.8)
    liquid(m, line, wall, seg)
    if m.near:
        m.wrap("marks", "spot", surface, 118, 138, -125, -55, m.seg(seg))


def burette(m):
    s, g = m.spec, m.spec["graduations"]
    wall, points, seg = s["wall_mm"], [tuple(p) for p in s["inner_profile_mm"]], 16
    line, surface = shell(m, points, wall, 0, seg, bead=.7, round_by=5, open_end=True)
    liquid(m, line, 0, seg)
    marks = Marks(m, surface, 0, seg, "marks_dark")
    if m.near:
        marks.ticks("ticks10", g["from_mL"], g["to_mL"], 1, -157.5, -22.5)
        marks.line(g["to_mL"], -157.5, -22.5, .2)
        for v in range(g["from_mL"], g["to_mL"] + 1):
            marks.word(str(v), marks.z(v) + 1.75, 2.6, start=2.2)
    else:
        for v in range(0, 51, 5):
            marks.line(v, -160, -20, .3)
            if v % 10 == 0:
                marks.word(str(v), marks.z(v) + 2.2, 3.2, start=1.5)
    top = marks.z(0)
    marks.word("50 mL", top + 27, 3.6)
    if m.near:
        marks.word(f"± {g['tolerance_mL']} mL", top + 19, 2.4)
        marks.word("TD 20 °C", top + 13, 2.4)
    # Stopcock across the narrow part: a glass barrel with a PTFE plug through it.
    z = (points[1][0] + points[2][0]) / 2
    m.rod("glass", (-11, 0, z), (11, 0, z), 7, m.seg(16), 1.2)
    if not m.near:
        m.tube("light_plastic", [(-6, -18, z), (-6, 14, z)], 2.5, 5)
        return marks
    with m.part("stopcock_handle", (0, 0, z)):
        m.rod("ceramic", (-15, 0, z), (13, 0, z), 4.4, 10, .8)
        m.rod("ceramic", (13, 0, z), (15.5, 0, z), 7.4, 10, .7)
        m.rod("ceramic", (-17, 0, z), (-13, 0, z), 7, 10, .8)
        m.rod("red_paint", (15.5, 0, z), (17.5, 0, z), 5.2, 6, .5)
        # The grip lies along the bore: upright means open. It is drawn closed, lying across.
        with m.at(-19.5, 0, z):
            m.slab("ceramic", (6, 34, 7), (0, 0, -3.5), r=2.8, b=1.4, n=2)
    m.empty("stopcock", (0, 0, z))
    m.empty("tip", (0, 0, 0))
    return marks


def pipette(m):
    s, g = m.spec, m.spec["graduations"]
    wall, points, seg = s["wall_mm"], [tuple(p) for p in s["inner_profile_mm"]], 20
    line, surface = shell(m, points, wall, 0, seg, bead=.35, round_by=5, open_end=True)
    liquid(m, line, 0, seg)
    marks = Marks(m, surface, 0, seg, "marks_dark")
    v = g["to_mL"]
    marks.line(v, 0, 360, .3)
    bulb = [p for p in points if p[1] == max(q[1] for q in points)]
    middle = sum(p[0] for p in bulb) / 2
    marks.word(f"{v} mL", middle + 8, 4.2)
    if m.near:
        marks.word("TD 20 °C", middle, 2.4)
        marks.word(f"± {g['tolerance_mL']} mL", middle - 6, 2.4)
        a, b = points[-1][0] - 52, points[-1][0] - 44      # colour code band near the top
        ring = "orange_plastic" if v == 10 else "blue_plastic"
        r = surface(a) + .05
        m.lathe(ring, [(a, r), (b, r)], m.seg(seg), cap0=False, cap1=False)
    m.empty("tip", (0, 0, 0))
    return marks


def cylinder(m):
    s, g = m.spec, m.spec["graduations"]
    wall, points, seg = s["wall_mm"], [tuple(p) for p in s["inner_profile_mm"]], 28
    foot = s["foot_diameter_mm"] / 2
    ro, top = points[-1][1] + wall, points[-1][0]
    thick = foot * .13 + 2
    base = thick + foot * .22
    pour = lip(top + base, 4 + ro * .5, LEFT, 30)

    def warp(t, r, h):                              # six-sided foot, so that it cannot roll away
        if h < base:
            r *= 1 - .055 * min(max((r - ro) / (foot - ro), 0), 1) * (1 - math.cos(6 * t))
        return pour(t, r, h)

    outer = [(-base, 0), (-base, foot - 1.2), (-base + 1.2, foot), (-base + thick * .7, foot), (-base + thick, foot - 1.4),
             (-base + thick + foot * .06, ro + (foot - ro) * .35), (-base * .02, ro + .6), (base * .5, ro), (top, ro)]
    line, surface = shell(m, points, wall, base, seg, bead=.7, warp=warp, outer=outer)
    liquid(m, line, base, seg)
    m.empty("spout", (-(ro + (4 + ro * .5) * .34), 0, base + top))
    marks = Marks(m, surface, base, seg, "marks_dark")
    a, b = g["from_mL"], g["to_mL"]
    big = b >= 50
    block = 10 if big else 1
    if m.near:
        marks.ticks("ticks10" if big else "ticks5", a, b, block, -160, -20)
        marks.line(b, -160, -20, .35)
    cap = 3.6 if big else 2.7
    for v in range(a, b + 1, block):
        if not m.near:
            marks.line(v, -160, -20, .4)
        if m.near or v % (2 * block) == 0:
            marks.word(str(v), marks.z(v) + cap * .72, cap, start=ro * .36)
    z = marks.z(b)
    marks.word(f"{b} mL", z + (24 if big else 17), cap * 1.25)
    if m.near:
        marks.word(f"± {g['tolerance_mL']} mL", z + (17 if big else 11.5), cap * .7)
        marks.word("TD 20 °C", z + (11.5 if big else 7), cap * .7)
    return marks


def gas_tube(m):
    s, g = m.spec, m.spec["graduations"]
    wall, points, seg = s["wall_mm"], [tuple(p) for p in s["inner_profile_mm"]], 16
    line, surface = shell(m, points, wall, wall, seg, bead=.9)
    liquid(m, line, wall, seg)
    marks = Marks(m, surface, wall, seg, "marks_dark")
    # In use the closed end is on top, so everything is printed upside down here.
    if m.near:
        marks.ticks("ticks10", g["from_mL"], g["to_mL"], 1, -157.5, -22.5)
        marks.line(g["to_mL"], -157.5, -22.5, .2)
        for v in range(g["from_mL"], g["to_mL"] + 1):
            marks.word(str(v), marks.z(v) - 1.75, 2.6, start=-6.6 if v > 9 else -4.6, turned=True)
        marks.word("50 mL", marks.z(50) + 16, 3.4, turned=True)
    else:
        for v in range(5, 51, 5):
            marks.line(v, -160, -20, .3)
            if v % 10 == 0:
                marks.word(str(v), marks.z(v) - 2.2, 3.2, turned=True)
    return marks


def funnel(m):
    s = m.spec
    wall, points, seg = s["wall_mm"], [tuple(p) for p in s["inner_profile_mm"]], 40
    outer = offset(points, wall)
    outer = [(0, 2.6), (6, outer[0][1]), *outer[1:]]
    line, _ = shell(m, points, wall, 0, seg, bead=.8, round_by=5, outer=outer, open_end=True)
    liquid(m, line, 0, seg)
    m.empty("tip", (0, 0, 0))
    m.empty("paper", (0, 0, points[1][0] + 2))        # the point of the folded paper


def filter_paper(m):
    s = m.spec
    (_, _), (top, r) = s["inner_profile_mm"]
    t, n = s["wall_mm"], m.seg(36)
    # A folded circle: one layer on one half of the cone and three on the other.
    out = lambda a: t * (3 if 0 <= a < math.pi else 1)
    ring = lambda h, rr, extra: [((rr + extra(a)) * math.cos(a), (rr + extra(a)) * math.sin(a), h)
                                 for a in (2 * math.pi * (j + .001) / n for j in range(n))]
    zero = lambda a: 0
    m.loft("paper", [[(0, 0, 0)] * n, ring(top * .06, r * .06, out), ring(top, r, out), ring(top, r, zero), ring(top * .06, r * .06, zero),
                     [(0, 0, top * .012)] * n], smooth=70)
    liquid(m, [(0, 0), (top, r)], t, 36)
    m.empty("mouth", (0, 0, top))


def boat(m):
    """Square, with the same area at every height as the circles in the profile."""
    s = m.spec
    (_, r0), (top, r1) = s["inner_profile_mm"]
    t, n = s["wall_mm"], 5 if m.near else 2
    corner = lambda h: 9 + 5 * h / top

    def ring(h, grow=0.0):
        r, c = r0 + (r1 - r0) * h / top, corner(h)
        side = math.sqrt(math.pi * r * r + (4 - math.pi) * c * c) + 2 * grow
        return [(x, y, h + t) for x, y in rounded_rect(side, side, c + grow, n)]
    flat = lambda pts, z: [(x, y, z) for x, y, _ in pts]
    m.loft("light_plastic", [flat(ring(0, -1), 0), flat(ring(.8, t), .9), ring(top - .3, t), ring(top, t + 1.1), ring(top + .25, t + 1.0),
                             ring(top, -.02), ring(.8), flat(ring(0, -1), t)], True, True, smooth=60)
    with m.part("liquid", (0, 0, t)):
        m.loft("liquid", [flat(ring(0, -1.1), t + .05), ring(.8, -.1), ring(top - .3, -.1)], True, True, smooth=60)
    m.empty("mouth", (0, 0, top + t))
    m.empty("spout", (-ring(top)[0][0], 0, top + t))


def trough(m):
    s = m.spec
    (_, r), (top, _) = s["inner_profile_mm"]
    w, d, h = s["outer_size_mm"]
    t, n, c = s["wall_mm"], 5 if m.near else 2, 22
    # The box holds the area of the circle in the profile.
    d_in = d - 2 * t
    w_in = (math.pi * r * r + (4 - math.pi) * c * c) / d_in
    rr = lambda grow, z: [(x, y, z) for x, y in rounded_rect(w_in + 2 * grow, d_in + 2 * grow, c + grow, n)]
    m.loft("light_plastic", [rr(t - 5, 0), rr(t - 1.5, 1.2), rr(t, 5), rr(t, h - 9), rr(t + 2, h - 8), rr(t + 3, h - 7), rr(t + 3, h - 1), rr(t + 2, h),
                             rr(1, h), rr(0, h - 1.5), rr(0, t + 4), rr(-1.5, t + 1), rr(-5, t)], True, True, smooth=60)
    with m.part("liquid", (0, 0, t)):
        m.loft("liquid", [rr(-5.1, t + .05), rr(-1.6, t + 1), rr(-.15, t + 4), rr(-.15, h - 1)], True, True, smooth=60)
    m.empty("mouth", (0, 0, h))


def calorimeter(m):
    s = m.spec
    (_, r0), (top, r1) = s["inner_profile_mm"]
    ro, h = s["outer_diameter_mm"] / 2, s["outer_height_mm"]
    base, n = h - top, m.seg(40)
    foot = r0 + (ro - r1)
    # Two nested foam cups: the rim of the inner one stands a little above the outer one.
    if m.near:
        side = lambda z: foot + (ro - 1.5 - foot) * z / h
        m.lathe("foam", [(2.2, 0), (2.2, foot - 4), (0, foot - 3.5), (0, foot - 1), (1.2, side(1)), (h - 14, side(h - 14)), (h - 12, ro - .4), (h - 9.5, ro),
                         (h - 7.8, ro - .8), (h - 7, side(h) - .4), (h - 5.5, ro - .6), (h - 3, ro), (h - .8, ro - .4), (h, ro - 1.4), (h - .3, r1 + .1), (h - 1.5, r1 - .15)], n)
        m.lathe("foam", [(base, 0), (base, r0 - 1.5), (base + 1.5, r0), (h - 1.5, r1 - .15)][::-1], n, cap0=False)
    else:
        m.lathe("foam", [(0, foot), (h, ro)], n, cap1=False)
        m.lathe("foam", [(base, r0), (h, r1)][::-1], n, cap0=False)
    liquid(m, [(0, 0), (0, r0 - 1.5), (1.5, r0), (top, r1)], base, 40)
    m.empty("mouth", (0, 0, h))
    with m.part("lid", (0, 0, h)):
        m.lathe("light_plastic", [(h - 5, r1 - 3), (h + .3, r1 - 1.6), (h + .3, ro + .6), (h + 2.2, ro + .4), (h + 3, ro - 1), (h + 3, ro - 5), (h + 1.6, ro - 7), (h + 1.6, 0)], 20)
        for x in (-12, 12):                         # holes for the thermometer and the stirrer
            with m.at(x, 0, h + 1.6):
                m.lathe("light_plastic", [(0, 6), (1.2, 5.6), (1.2, 4.2)], 12, cap0=False, cap1=False)
                m.lathe("dark_plastic", [(.15, 4.3), (.15, 0)], 12, cap0=False, cap1=False)
        m.empty("probe", (-12, 0, h + 3), "lid")
        m.empty("stirrer", (12, 0, h + 3), "lid")


def bottle(m):
    s = m.spec
    wall, points, seg = s["wall_mm"], [tuple(p) for p in s["inner_profile_mm"]], 28
    line, surface = shell(m, points, wall, wall, seg, bead=1.0, round_by=8, steps=2)
    liquid(m, line, wall, seg)
    top = points[-1][0] + wall
    neck = points[-1][1] + wall
    if m.near:                                       # pouring ring under the cap
        m.lathe("blue_plastic", [(top - 24, neck), (top - 24, neck + 2.6), (top - 21, neck + 3), (top - 20, neck + 2.2), (top - 20, neck)], 20, cap0=False, cap1=False)
    cap = [(top - 19, neck + 2.6), (top - 18.4, neck + 3.2), (top + 2, neck + 3), (top + 3.2, neck + 1.8), (top + 3.2, neck - 2), (top + 2.6, neck - 3), (top + 2.6, 0)]
    ribs = lambda t, r, h: (r * (1 + .022 * (math.cos(15 * t) if h < top + 2.5 and r > neck else 0)), h)
    if m.near:
        with m.part("stopper", (0, 0, top - 19)):
            m.lathe("blue_plastic", [cap[0]] + cap[1:], 30, ribs, smooth=40, cap0=False)
    else:
        m.lathe("blue_plastic", [cap[0], cap[3], (top + 3.2, 0)], 8, cap0=False)
    # Paper label: its own surface with plain 0 to 1 coordinates, so the game can print on it.
    z0, z1, n = points[2][0] * .2 + wall, points[2][0] * .86 + wall, m.seg(seg)
    r = surface((z0 + z1) / 2) + .12
    if not m.near:
        r *= 1.03                                    # clear of the coarser glass
    half = 77.142857                                 # whole flats of the glass
    count = 12 if m.near else 6
    p, f, uv = [], [], []
    for k in range(count + 1):
        a = math.radians(-90 - half + 2 * half * k / count)
        p += [(r * math.cos(a), r * math.sin(a), z0), (r * math.cos(a), r * math.sin(a), z1)]
    for k in range(count):
        f.append((2 * k, 2 * k + 2, 2 * k + 3, 2 * k + 1))
        uv.append([(k / count, 0), ((k + 1) / count, 0), ((k + 1) / count, 1), (k / count, 1)])
    if m.near:
        with m.part("label_surface", (0, 0, 0)):
            m.mesh("label", p, f, uv, smooth=60)
        m.empty("label", (0, -r, (z0 + z1) / 2))
    else:
        m.mesh("label", p, f, uv, smooth=60)


def wash_bottle(m):
    s = m.spec
    wall, points, seg = s["wall_mm"], [tuple(p) for p in s["inner_profile_mm"]], 28
    line, surface = shell(m, points, wall, wall, seg, bead=.6, round_by=9, body="clear_plastic", steps=2)
    liquid(m, line, wall, seg // 2 if m.near else seg)          # every second corner of the glass
    top, neck = points[-1][0] + wall, points[-1][1] + wall
    ribs = lambda t, r, h: (r * (1 + (.025 * math.cos(15 * t) if r > neck + 1 else 0)), h)
    m.lathe("blue_plastic", [(top - 14, neck + 2.4), (top - 13, neck + 3), (top + 1, neck + 2.8), (top + 2.4, neck + 1), (top + 5, 6), (top + 12, 4.2), (top + 12, 0)],
            30 if m.near else 8, ribs if m.near else None, smooth=40, cap0=False)
    # Dip tube up through the cap, then the bent spout.
    bend = [(0, 0, top + 11), (0, 0, top + 26), (-4, 0, top + 36), (-13, 0, top + 41), (-30, 0, top + 36), (-62, 0, top + 22)]
    m.tube("light_plastic", bend if m.near else [bend[i] for i in (0, 1, 3, 5)], [3, 3, 3, 2.8, 2.4, 1.3] if m.near else [3, 3, 2.8, 1.3], 10 if m.near else 5, smooth=60)
    if m.near:
        m.tube("light_plastic", [(0, 0, top - 2), (0, 0, 30), (6, 0, 8)], 2.6, 8, smooth=60)
        with m.at(0, 0, 0):
            m.wrap_word("marks_dark", "Distilled water", surface, 88, 5, m.seg(seg))
            m.wrap_word("marks_dark", "H₂O", surface, 72, 9, m.seg(seg))
    m.empty("tip", bend[-1])


BUILD = {"beaker": beaker, "erlenmeyer": erlenmeyer, "test_tube": test_tube, "burette": burette, "pipette": pipette, "cylinder": cylinder,
         "gas_tube": gas_tube, "funnel": funnel, "filter_paper": filter_paper, "weighing_boat": boat, "trough": trough, "calorimeter": calorimeter,
         "bottle": bottle, "wash_bottle": wash_bottle}
