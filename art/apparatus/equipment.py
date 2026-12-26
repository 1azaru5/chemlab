"""Instruments, heat sources, supports and safety equipment, sized from size_mm [width, height, depth]."""
import math

import numpy as np

from common import rounded_rect


def screen(m, w, h, at, bezel=3.0, name="screen"):
    """Display in the current frame, facing its front. Its surface is a node of its own with plain
    0 to 1 coordinates, for the game to draw on."""
    x, y, z = at
    with m.at(x, y, z, rx=90):
        m.slab("dark_plastic", (w + 2 * bezel, h + 2 * bezel, 1.6), (0, 0, -.6), r=bezel, b=.7, n=2)
    if m.near:
        with m.part(name + "_surface", (x, y - 1.15, z)):
            m.quad("screen", w, h, (x, y - 1.15, z))
        m.empty(name, (x, y - 1.2, z))
    else:
        m.quad("screen", w, h, (x, y - 1.2, z))


def key(m, text, w, h, at, material="light_plastic", ink="marks_dark", cap=2.6):
    """Flat button on the front of the current frame."""
    x, y, z = at
    with m.at(x, y, z, rx=90):
        m.slab(material, (w, h, 1.6), (0, 0, -.3), r=min(w, h) * .3, b=.5, n=2)
    if text and m.near:
        m.word(text, cap, (x, y - 1.4, z), ink)


def feet(m, w, d, r=8, h=4, material="rubber"):
    if m.near:
        for x in (-w / 2, w / 2):
            for y in (-d / 2, d / 2):
                m.rod(material, (x, y, 0), (x, y, h + 1), r, 10, 1)


def knob(m, name, at, r, depth):
    """Round knob on the front of the current frame, a node that turns about its own Z axis in Godot."""
    x, y, z = at
    with m.part(name, (x, y, z)):
        with m.at(x, y, z, rx=90):
            grip = lambda t, q, h: (q * (1 + (.05 * math.cos(9 * t) if q > r * .7 and h > 1 else 0)), h)
            m.lathe("dark_plastic", [(0, r * 1.12), (1.2, r * 1.12), (2.2, r), (depth - 1.5, r * .9), (depth, r * .78), (depth, 0)], 27, grip, cap0=False)
            m.slab("light_plastic", (1.6, r * .62, .5), (0, r * .45, depth - .2), r=.3, b=.1, n=1)


def balance(m):
    w, h, d = m.spec["size_mm"]
    front = -d / 2
    foot = 5
    feet(m, w - 40, d - 50, 11, foot)
    # Housing: the outline from the side, swept across the width.
    side = [(front, foot), (front, 24), (front + 4, 30), (front + 82, 58), (front + 90, 60), (d / 2 - 2, 60), (d / 2, 58), (d / 2, foot)]
    body(m, "light_plastic", side, w, 3)
    if m.near:
        body(m, "dark_plastic", [(front + 3, foot - 2), (front + 3, foot + 3), (d / 2 - 3, foot + 3), (d / 2 - 3, foot - 2)], w - 8, 1)
    slope = math.degrees(math.atan2(28, 78))
    with m.at(0, front + 43, 44.2, rx=slope - 90):
        screen(m, 118, 40, (0, 0, 8), 4)
        for text, x in (("ON", -94), ("CAL", -76), ("UNIT", 76), ("PRINT", 94)):
            key(m, text, 17, 12, (x, 0, 8), "dark_plastic", "marks", 3.2 if len(text) < 5 else 2.8)
        key(m, "TARE", 56, 11, (0, 0, -28), "blue_plastic", "marks", 4)
    # Draft shield: rear column, posts, glass front, sliding side doors and top door.
    y0, y1, z0, z1 = front + 98, d / 2 - 92, 60, h - 14
    ym, dy = (y0 + y1) / 2, y1 - y0
    m.slab("light_plastic", (w - 4, d / 2 - y1, h - 60), (0, (d / 2 + y1) / 2, 60), r=6, b=3, n=3)
    m.slab("dark_plastic", (w - 14, 2, h - 90), (0, y1 - .5, 68), r=1, b=.5, n=1)
    post = 9
    for x in (-1, 1):
        m.slab("metal", (post, post, z1 - z0), (x * (w / 2 - post / 2 - 2), y0 + post / 2, z0), r=2, b=.5, n=2)
        m.slab("dark_plastic", (post, dy, 4), (x * (w / 2 - post / 2 - 2), ym, z0), r=1, b=.5, n=1)
        m.slab("dark_plastic", (post, dy + 4, 14), (x * (w / 2 - post / 2 - 2), ym, z1), r=2, b=1, n=1)
    m.slab("dark_plastic", (w - 4, post + 2, 14), (0, y0 + post / 2, z1), r=2, b=1, n=1)
    m.slab("glass", (w - 2 * post - 4, 3, z1 - z0), (0, y0 + 4, z0), r=.2, b=0, n=0)
    for side_name, x in (("left", -1), ("right", 1)):
        xx = x * (w / 2 - 5.5)
        if m.near:
            with m.part("door_" + side_name, (xx, ym, z0)):
                m.slab("glass", (3, dy - post, z1 - z0 - 5), (xx, ym + post / 2, z0 + 4), r=.2, b=0, n=0)
                m.slab("dark_plastic", (7, 9, 74), (xx + x * 3.5, y0 + 20, 150), r=2.5, b=1.5, n=2)
        else:
            m.slab("glass", (3, dy - post, z1 - z0 - 5), (xx, ym + post / 2, z0 + 4), r=.2, b=0, n=0)
    if m.near:
        with m.part("door_top", (0, ym, z1 + 9)):
            m.slab("glass", (w - 2 * post - 4, dy - 6, 3), (0, ym + 4, z1 + 9), r=.2, b=0, n=0)
            m.slab("dark_plastic", (60, 8, 5), (0, y0 + 24, z1 + 9), r=2.5, b=1.5, n=2)
    # Pan on its hub, with a ring around it against drafts.
    r = m.spec["pan_diameter_mm"] / 2
    m.lathe("dark_plastic", [(60, r * .5), (62, r * .46), (62, r * .2), (68, r * .18)], m.seg(32), cap0=False) if m.near else None
    with m.at(0, ym + 2, 0):
        m.lathe("metal", [(66, r - 3), (66.5, r - 1), (68, r), (69.6, r), (70.2, r - .8), (70, r - 2.5), (69.6, r - 4), (69.6, 0)], m.seg(48), cap0=True)
        m.empty("pan", (0, 0, 69.6))
        if m.near:
            m.lathe("metal", [(60, 16), (66.4, 13)], 16, cap0=False, cap1=False)
    if m.near:
        # Level bubble and the capacity printed on the column.
        with m.at(-w / 2 + 22, front + 94, 60):
            m.lathe("metal", [(0, 7), (1.6, 7), (2.2, 6)], 16, cap0=False, cap1=False)
            m.lathe("green_plastic", [(1.8, 6), (2.3, 0)], 16, cap0=False)
        i = m.spec["instrument"]
        m.word(f"Max {i['max']} g    d = {i['resolution']} g", 3.6, (0, y0 - .3, z1 + 7), "marks")


def body(m, material, outline, width, bevel):
    """Housing with one side view (y, z), seen from the right, and softened left and right edges."""
    n = len(outline)
    p = np.array(outline, float)
    area = sum(p[i, 0] * p[(i + 1) % n, 1] - p[(i + 1) % n, 0] * p[i, 1] for i in range(n))
    if area < 0:
        p = p[::-1]
    if not m.near:
        bevel = 0
    small = []
    for i in range(n):
        a, b, c = p[i - 1], p[i], p[(i + 1) % n]
        u, v = (b - a) / np.linalg.norm(b - a), (c - b) / np.linalg.norm(c - b)
        nu, nv = np.array((-u[1], u[0])), np.array((-v[1], v[0]))
        small.append(b + bevel * (nu + nv) / max(1 + nu @ nv, .4))
    x = width / 2
    ring = lambda pts, at: [(at, a, b) for a, b in pts]
    rows = [(small, -x), (p, -x + bevel), (p, x - bevel), (small, x)] if bevel else [(p, -x), (p, x)]
    m.loft(material, [ring(q, a) for q, a in rows], True, True)


def ph_meter(m):
    w, h, d = m.spec["size_mm"]
    front = -d / 2
    feet(m, w - 34, d - 34, 7, 4)
    back = h - 3
    side = [(front, 4), (front, 17), (front + 3, 21), (d / 2 - 22, back), (d / 2 - 16, h), (d / 2 - 5, h), (d / 2, h - 5), (d / 2, 4)]
    body(m, "light_plastic", side, w, 4)
    slope = math.degrees(math.atan2(back - 21, d - 25))
    middle = (front + 3 + d / 2 - 22) / 2
    length = math.hypot(back - 21, d - 25)
    with m.at(0, middle, (21 + back) / 2, rx=slope - 90):
        with m.at(0, 0, 0, rx=90):
            m.slab("dark_plastic", (w - 14, length - 10, 1.2), (0, 0, -.4), r=6, b=.5, n=3)
        screen(m, 132, 62, (-16, -.8, 26), 4)
        words = (("CAL", "blue_plastic", "marks"), ("READ", "light_plastic", "marks_dark"), ("MODE", "light_plastic", "marks_dark"), ("SETUP", "light_plastic", "marks_dark"))
        for i, (text, color, ink) in enumerate(words):
            key(m, text, 30, 13, (-w / 2 + 34 + i * 35, -.8, -35), color, ink, 3.4)
        with m.at(w / 2 - 25, -.8, 26, rx=90):
            m.lathe("light_plastic", [(0, 11), (1.4, 10.4), (1.8, 9), (1.8, 0)], m.seg(20), cap0=False)
        if m.near:
            m.word("ON", 3.2, (w / 2 - 25, -2.8, 26))
            m.word("pH / mV", 3.6, (-w / 2 + 32, -1.1, -55), "marks")
    # Sockets on the back: electrode and power.
    if m.near:
        m.rod("metal", (55, d / 2 - 2, 34), (55, d / 2 + 9, 34), 6.5, 14, 1)
        m.rod("dark_plastic", (-55, d / 2 - 2, 30), (-55, d / 2 + 2, 30), 6, 12, .6)
    m.empty("cable", (55, d / 2 + 9, 34))
    # The electrode is separate, because the game dips it into a Container. Pivot: the glass bulb.
    if not m.near:
        return
    x, r = w / 2 + 28, 6
    with m.part("electrode", (x, 0, 0)), m.at(x, 0, 0):
        ball = [(5.4 - 5.4 * math.cos(t), 5.4 * math.sin(t)) for t in np.linspace(0, math.pi * .62, 6)]
        m.lathe("glass", [(h0 + 1, 0 if i == 0 else q) for i, (h0, q) in enumerate(ball)] + [(12, 4.6), (16, 5.6)], 16, cap1=False)
        m.lathe("dark_plastic", [(16, 5.6), (16.4, r), (112, r), (113, r + 2), (114, r + 2.4), (138, r + 2.2), (141, r + .5), (152, 3.6), (154, 2.6), (154, 0)], 20)
        for a in (45, 135, 225, 315):               # guard that keeps the bulb from touching the bottom
            c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
            m.tube("dark_plastic", [(c * 5.6, s * 5.6, 17), (c * 5.6, s * 5.6, 0)], 1.1, 6)
        m.lathe("blue_plastic", [(118, r + 2.5), (118.5, r + 2.9), (123.5, r + 2.9), (124, r + 2.5)], 20, cap0=False, cap1=False)
    with m.at(x, 0, 0):
        m.empty("probe", (0, 0, 0), "electrode")
        m.empty("electrode_cable", (0, 0, 154), "electrode")


def thermometer(m):
    w, h, d = m.spec["size_mm"]
    head = 86
    z = h - head
    m.lathe("metal", [(0, 0), (.4, .9), (1.6, 1.25), (24, 1.25), (30, 1.8), (z + 2, 1.8)], m.seg(12), cap1=False)
    m.lathe("dark_plastic", [(z - 6, 2.6), (z - 5, 3.6), (z + .5, 5)], m.seg(16), cap1=False)
    m.slab("light_plastic", (w, d, head), (0, 0, z), r=5, b=1.6, n=3)
    with m.at(0, -d / 2, 0):
        screen(m, 11, 24, (0, 0, h - 26), 1.3)
        key(m, "", 8, 6, (0, 0, h - 53), "blue_plastic")
        if m.near:
            m.word("ON", 1.7, (0, -.1, h - 60))
            m.word("°C", 3, (0, -.1, z + 12))
    m.empty("probe", (0, 0, 0))


def barometer(m):
    w, h, d = m.spec["size_mm"]
    with m.at(0, 0, h / 2, rx=90):
        m.slab("light_plastic", (w, h, d), (0, 0, -d / 2), r=16, b=4, n=4)
    with m.at(0, -d / 2, h / 2):
        screen(m, 112, 58, (0, 0, 18), 5)
        m.word("BAROMETER", 5, (0, -.3, 60))
        for i, text in enumerate(("MODE", "MIN", "MAX")):
            key(m, text, 28, 11, (-36 + 36 * i, 0, -32), "dark_plastic", "marks", 3.2)
        if m.near:
            for x in range(-5, 6):                   # slots that let the air in
                m.quad("dark_plastic", 3, 9, (x * 7, -.12, -56))
    m.empty("wall", (0, d / 2, h / 2))


def bunsen_burner(m):
    w, h, d = m.spec["size_mm"]
    r = w / 2
    m.lathe("dark_metal", [(0, r - 1), (1.2, r), (6, r), (8.5, r - 2), (11, r - 12), (13, 15), (22, 11.5), (26, 10), (26, 0)], m.seg(40))
    m.lathe("brass", [(25, 9.4), (26, 10.4), (33, 10.4), (34, 9.4), (34, 0)], 6, smooth=30)
    m.lathe("metal", [(33, 8.6), (44, 8.6), (45, 8.2), (45, 0)], m.seg(24), cap0=False)
    # Air collar: turning it opens and closes the holes.
    if m.near:
        with m.part("collar", (0, 0, 42)):
            grip = lambda t, q, z: (q * (1 + (.03 * math.cos(24 * t) if 58 < z < 67 and q > 9.5 else 0)), z)
            m.lathe("brass", [(42, 8.4), (42, 9.8), (57, 9.8), (58, 10.6), (59, 11), (66, 11), (67, 10.4), (67, 8.4)], 48, grip, cap0=False, cap1=False)
            for a in (-90, 30, 150):                  # air holes
                c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
                m.rod("rubber", (c * 9.2, s * 9.2, 50), (c * 9.95, s * 9.95, 50), 3.7, 14, 0)
                m.rod("brass", (c * 9.3, s * 9.3, 50), (c * 9.9, s * 9.9, 50), 4.4, 14, 0)
    else:
        m.lathe("brass", [(42, 9.8), (67, 10.8)], 8, cap0=False)
    m.lathe("metal", [(44, 7), (h - 15, 7), (h - 13, 8.4), (h - 1, 8.4), (h, 7.8), (h, 6.6), (h - 12, 5.8), (h - 40, 5.8), (h - 40, 0)], m.seg(28), cap0=False)
    # Gas inlet with a barbed hose end, and the needle valve opposite.
    if m.near:
        barb = [((-8 - x, 0, 17), q) for x, q in ((0, 5.5), (10, 5.5), (10.5, 3.6), (14, 3.6), (14.2, 4.9), (19, 3.9), (19.2, 4.9), (24, 3.9), (24.2, 4.9), (30, 3.4))]
        m.tube("brass", [p for p, _ in barb], [q for _, q in barb], 12)
        with m.part("gas_valve", (10, 0, 17)):
            m.rod("brass", (9, 0, 17), (22, 0, 17), 3, 10, .4)
            m.rod("dark_plastic", (20, 0, 17), (29, 0, 17), 7.5, 14, 1.3)
    else:
        m.tube("brass", [(-8, 0, 17), (-38, 0, 17)], 4.5, 5)
        m.tube("dark_plastic", [(9, 0, 17), (29, 0, 17)], 6, 5)
    m.empty("gas_inlet", (-38, 0, 17))
    m.empty("flame", (0, 0, h))


def hot_plate(m):
    w, h, d = m.spec["size_mm"]
    front = -d / 2
    feet(m, w - 34, d - 40, 9, 8)
    side = [(front, 8), (front, 22), (front + 4, 28), (front + 54, 70), (front + 60, 72), (d / 2 - 2, 72), (d / 2, 70), (d / 2, 8)]
    body(m, "white_paint", side, w, 5)
    # Ceramic top on a dark skirt, so that the heat stays away from the housing.
    ym = (front + 62 + d / 2) / 2
    size = d / 2 - (front + 62) - 6
    m.slab("dark_metal", (w - 26, size - 10, 14), (0, ym, 71), r=8, b=1, n=2)
    m.slab("ceramic", (w - 6, size + 4, h - 84), (0, ym, 84), r=9, b=1.6, n=4)
    m.empty("plate", (0, ym, h))
    slope = math.degrees(math.atan2(42, 50))
    with m.at(0, front + 29, 49, rx=slope - 90):
        with m.at(0, 0, 0, rx=90):
            m.slab("dark_plastic", (w - 18, 56, .8), (0, 0, -.3), r=5, b=.3, n=3)
        if m.near:
            for name, x, text in (("knob_heat", -46, "HEAT"), ("knob_stir", 46, "STIR")):
                knob(m, name, (x, -.4, -2), 13, 15)
                m.word(text, 3.6, (x, -.7, 21.5), "marks")
                for k in range(11):                   # scale around the knob
                    a = math.radians(225 - 27 * k)
                    m.word(str(k), 2.3, (x + 19.5 * math.cos(a), -.7, -2 + 19.5 * math.sin(a)), "marks")
            for name, x, text in (("light_hot", -9, "HOT"), ("light_on", 9, "ON")):
                with m.part(name, (x, -.5, 6)), m.at(x, -.5, 6, rx=90):
                    m.lathe("led", [(0, 2.6), (1.2, 2.2), (1.8, 0)], 12, cap0=False)
                m.word(text, 2.4, (x, -.7, -1), "marks")
        else:
            for x in (-46, 46):
                m.tube("dark_metal", [(x, 0, -2), (x, -15, -2)], 13, 7)


def drying_oven(m):
    w, h, d = m.spec["size_mm"]
    front, foot, panel = -d / 2, 18, 110
    wall, skin = 48, 34                               # insulation, thickness of the door
    y0 = front + skin
    feet(m, w - 90, d - 90, 20, foot)
    z0, z1 = foot + wall, h - panel - 10              # chamber
    xi = w / 2 - wall
    yb = d / 2 - wall
    mid_y, depth = (y0 + d / 2) / 2, d / 2 - y0
    # Shell around an open chamber.
    m.slab("white_paint", (w, depth, wall), (0, mid_y, foot), r=8, b=3, n=2)
    m.slab("white_paint", (w, depth, h - z1), (0, mid_y, z1), r=8, b=3, n=2)
    for x in (-1, 1):
        m.slab("white_paint", (wall, depth, z1 - z0 + 8), (x * (w / 2 - wall / 2), mid_y, z0 - 4), r=8, b=0, n=2)
    m.slab("white_paint", (w - 20, wall, z1 - z0 + 8), (0, d / 2 - wall / 2 - 1, z0 - 4), r=1, b=0, n=0)
    inside = [((-xi, y0, z0), (xi, y0, z0), (xi, yb, z0), (-xi, yb, z0)), ((-xi, yb, z1), (xi, yb, z1), (xi, y0, z1), (-xi, y0, z1)),
              ((-xi, y0, z0), (-xi, yb, z0), (-xi, yb, z1), (-xi, y0, z1)), ((xi, yb, z0), (xi, y0, z0), (xi, y0, z1), (xi, yb, z1)),
              ((-xi, yb, z0), (xi, yb, z0), (xi, yb, z1), (-xi, yb, z1))]
    for f in inside:
        q = np.array(f, float)
        q += .6 * np.cross(q[1] - q[0], q[2] - q[1]) / np.linalg.norm(np.cross(q[1] - q[0], q[2] - q[1]))
        m.mesh("metal", q, [(0, 1, 2, 3)])
    # Two wire shelves.
    for name, z in (("shelf_lower", z0 + 70), ("shelf", z0 + (z1 - z0) * .52)):
        if m.near:
            for y in np.linspace(y0 + 14, yb - 12, 3):
                m.tube("metal", [(-xi + 3, y, z - 4), (xi - 3, y, z - 4)], 3, 5)
            for x in np.linspace(-xi + 12, xi - 12, 19):
                m.tube("metal", [(x, y0 + 10, z - 1.5), (x, yb - 8, z - 1.5)], 1.5, 4, smooth=95)
        else:
            m.slab("metal", (2 * xi - 6, yb - y0 - 20, 3), (0, (y0 + yb) / 2, z - 3), r=0, b=0, n=0)
        m.empty(name, (0, (y0 + yb) / 2, z))
    # Door with a window, hinged on the left. It turns about the pivot's Y axis in Godot.
    dz0, dz1, win = foot + 10, h - panel, 105
    hinge = (-w / 2 + 6, y0 - 2, 0)

    def door():
        y, t = front + skin / 2 - 1, skin - 4
        dw = w - 6
        for x in (-1, 1):
            m.slab("white_paint", (win, t, dz1 - dz0), (x * (dw / 2 - win / 2), y, dz0), r=5, b=2, n=2)
        for a, b in ((dz0, dz0 + win), (dz1 - win, dz1)):
            m.slab("white_paint", (dw - 2 * win + 12, t - .6, b - a), (0, y, a), r=1, b=2 if m.near else 0, n=1)
        ww, wh = dw - 2 * win, dz1 - dz0 - 2 * win
        with m.at(0, y, (dz0 + dz1) / 2, rx=90):
            m.slab("glass", (ww + 8, wh + 8, 5), (0, 0, -2), r=2, b=0, n=0)
        if m.near:
            for x in (-1, 1):
                m.slab("rubber", (5, 6, wh), (x * (ww / 2 - 2), front + 6, dz0 + win), r=1, b=.5, n=1)
            for z in (dz0 + win - 1, dz1 - win - 4):
                m.slab("rubber", (ww, 6, 5), (0, front + 6, z), r=1, b=.5, n=1)
        x = w / 2 - 34
        a, b = h * .36, h * .56
        m.tube("metal", [(x, front + 2, a), (x, front - 26, a), (x, front - 34, a + 12), (x, front - 34, b - 12), (x, front - 26, b), (x, front + 2, b)] if m.near
               else [(x, front - 30, a), (x, front - 30, b)], 6.5, m.seg(12) if m.near else 5, smooth=60)
    if m.near:
        with m.part("door", hinge):
            door()
    else:
        door()
    # Control panel.
    with m.at(0, front, h - panel / 2 + 2):
        with m.at(0, 0, 0, rx=90):
            m.slab("light_plastic", (w - 6, panel - 8, skin), (0, 0, -skin), r=7, b=2.5, n=3)
        screen(m, 120, 46, (40, 0, 6), 6)
        for i, text in enumerate(("SET", "−", "+")):
            key(m, text, 30, 20, (142 + 38 * i, 0, 6), "dark_plastic", "marks", 6)
        if m.near:
            m.word("DRYING OVEN", 9, (-w / 2 + 34, -.3, 16), align=-1)
            i = m.spec["heat"]
            m.word(f"max {i['max_temperature_C']} °C", 6, (-w / 2 + 34, -.3, -6), align=-1)
            with m.part("light_heat", (-w / 2 + 40, -.3, -26)), m.at(-w / 2 + 40, -.3, -26, rx=90):
                m.lathe("led", [(0, 5), (2, 4.4), (3, 0)], 14, cap0=False)
            m.word("HEATING", 4.5, (-w / 2 + 52, -.3, -26), align=-1)
    if m.near:                                       # vent on the roof
        m.lathe("dark_plastic", [(h - 1, 26), (h + 3, 25), (h + 4, 22), (h + 4, 0)], 20, cap0=False)


def bosshead(m, x, y, z):
    """Clamp that holds a bar to the upright rod, with its two screws."""
    m.slab("dark_metal", (26, 26, 34), (x, y, z - 17), r=5, b=2, n=2)
    if m.near:
        m.rod("metal", (x, y - 12, z + 5), (x, y - 30, z + 5), 3, 8, .5)
        m.slab("metal", (18, 4, 9), (x, y - 32, z + .5), r=1.8, b=1, n=2)


def burette_stand(m):
    w, h, d = m.spec["size_mm"]
    plate = 14
    m.slab("ceramic", (w, d, plate - 2), (0, 0, 2), r=9, b=2.5, n=4)
    feet(m, w - 30, d - 30, 8, 2)
    rod_x, y = -w / 2 + 22, 18
    axis = (22, -8)                                  # where the burette hangs
    m.rod("metal", (rod_x, y, plate - 1), (rod_x, y, h), 6, m.seg(16), 1.5)
    m.rod("metal", (rod_x, y, plate - 1), (rod_x, y, plate + 6), 10, m.seg(16), 1.5)
    tip = plate + 145                                 # above the mouth of a 250 mL flask
    grip = tip + 400
    bosshead(m, rod_x, y, grip)
    # Sprung jaws: two fingers with soft pads around the tube, above and below the arm.
    ax, ay = axis
    m.tube("dark_metal", [(rod_x + 10, y, grip), (ax - 34, y, grip), (ax - 26, ay + 6, grip)], 5, m.seg(10) if m.near else 5)
    if m.near:
        for z in (grip - 26, grip + 26):
            for s in (-1, 1):
                m.tube("dark_metal", [(ax - 30, ay + 3 * s, z), (ax - 16, ay + 11 * s, z), (ax + 2, ay + 11.5 * s, z), (ax + 14, ay + 9 * s, z)], 2.6, 8, flat=1.6, smooth=60)
                m.slab("rubber", (13, 4, 13), (ax, ay + 8.8 * s, z - 6.5), r=1.5, b=1, n=1)
        m.slab("dark_metal", (12, 16, 66), (ax - 30, ay, grip - 33), r=3, b=1.5, n=2)
        m.rod("metal", (ax - 30, ay - 7, grip), (ax - 30, ay - 22, grip), 3, 8, .5)
        m.rod("metal", (ax - 30, ay - 20, grip), (ax - 30, ay - 27, grip), 9, 14, 1)
    else:
        for s in (-1, 1):
            m.slab("dark_metal", (46, 4, 54), (ax - 8, ay + 10 * s, grip - 27), r=0, b=0, n=0)
    m.empty("clamp", (ax, ay, grip))
    m.empty("burette", (ax, ay, tip))
    m.empty("flask", (ax, ay, plate))


def tripod(m):
    w, h, d = m.spec["size_mm"]
    ring_r, z = 56, h - 8
    t = 4
    ring = [(ring_r * math.cos(a), ring_r * math.sin(a), z) for a in np.linspace(0, 2 * math.pi, m.seg(32) + 1)[:-1]]
    m.tube("dark_metal", ring, t, 8 if m.near else 4, closed=True, smooth=60)
    spread = (w / 2 - t) / math.cos(math.radians(30))   # so that the feet span the given width
    spread = min(spread, 82)
    for a in (-90, 30, 150):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        m.rod("dark_metal", (c * (ring_r - 1), s * (ring_r - 1), z), (c * spread, s * spread, 0 if not m.near else 1), t, m.seg(12), 1)
        if m.near:
            m.rod("rubber", (c * (spread - .6), s * (spread - .6), 7), (c * spread, s * spread, .5), t + 1.4, 10, 1)
    # Wire gauze with its ceramic centre.
    top = h
    g = 125
    with m.at(0, 0, top - 2, rx=-90):
        m.quad("marks_dark", g, g, uv=m.atlas.uv("gauze"), both=True)
    edge = [(x, y, top - 2) for x, y in rounded_rect(g, g, 4, 2 if m.near else 0)]
    m.tube("metal", edge, 1.1, 5 if m.near else 3, closed=True, smooth=95)
    m.lathe("ceramic", [(top - 3.4, 0), (top - 3.4, 42), (top - 2.4, 45), (top - .8, 44), (top, 40), (top, 0)], m.seg(28))
    m.empty("support", (0, 0, top))


def holed_plate(m, material, nx, ny, w, d, z, thick, r, seg, outline=2):
    """Flat plate with a grid of round holes."""
    points, faces = [], []

    def add(*p):
        points.append(p)
        return len(points) - 1
    cw, cd = w / nx, d / ny
    for i in range(nx):
        for j in range(ny):
            cx, cy = -w / 2 + cw * (i + .5), -d / 2 + cd * (j + .5)
            rows = []
            for zz in (z + thick, z):
                inner, outer = [], []
                for k in range(seg):
                    a = 2 * math.pi * (k + .5) / seg
                    c, s = math.cos(a), math.sin(a)
                    q = 1 / max(abs(c) / (cw / 2), abs(s) / (cd / 2))
                    inner.append(add(cx + r * c, cy + r * s, zz))
                    outer.append(add(cx + q * c, cy + q * s, zz))
                corners = [add(cx + sx * cw / 2, cy + sy * cd / 2, zz) for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
                rows.append((inner, outer, corners))
            for top, (inner, outer, corners) in zip((True, False), rows):
                for k in range(seg):
                    n = (k + 1) % seg
                    f = [inner[k], outer[k], outer[n], inner[n]]
                    pa, pb = points[outer[k]], points[outer[n]]
                    if abs(pa[0] - pb[0]) > 1e-6 and abs(pa[1] - pb[1]) > 1e-6:      # the corner of the cell lies between
                        f = [inner[k], outer[k], min(corners, key=lambda q: math.dist(points[q], pa) + math.dist(points[q], pb)), outer[n], inner[n]]
                    faces.append(tuple(f if top else f[::-1]))
            for k in range(seg):
                n = (k + 1) % seg
                faces.append((rows[0][0][k], rows[0][0][n], rows[1][0][n], rows[1][0][k]))
    m.mesh(material, points, faces)
    ring = lambda q: [(x, y, q) for x, y in ((w / 2, -d / 2), (w / 2, d / 2), (-w / 2, d / 2), (-w / 2, -d / 2))]
    m.loft(material, [ring(z), ring(z + thick)])


def test_tube_rack(m):
    w, h, d = m.spec["size_mm"]
    count = m.spec["places"]
    nx, ny, r = count // 2, 2, m.spec["fits_diameter_mm"] / 2
    end, inner = 8, w - 16
    for x in (-1, 1):
        with m.at(x * (w / 2 - end / 2), 0, h / 2, ry=90):
            m.slab("blue_plastic", (h, d, end), (0, 0, -end / 2), r=9, b=1.5, n=3)
    m.slab("blue_plastic", (inner, d - 14, 6), (0, 0, 5), r=1, b=0, n=0)
    for z in (30, h - 9):
        holed_plate(m, "blue_plastic", nx, ny, inner, d - 14, z, 5, r, 14 if m.near else 6)
    cw, cd = inner / nx, (d - 14) / ny
    for k in range(count):
        i, j = k % nx, k // nx                       # 1 to 6 in the front row, then the back row
        x, y = -inner / 2 + cw * (i + .5), -(d - 14) / 2 + cd * (j + .5)
        m.empty(f"place_{k + 1}", (x, y, 11))
    if m.near:
        with m.at(0, 0, h - 4, rx=-90):
            for k in range(count):
                i, j = k % nx, k // nx
                m.word(str(k + 1), 3.4, (-inner / 2 + cw * (i + .5) + 13.5, -.15, -(d - 14) / 2 + cd * (j + .5) - cd * .36), "marks")


def spatula(m):
    w, t, length = m.spec["size_mm"]
    # Half width, thickness, rise and hollow along the length: spoon, handle, flat blade.
    n = 13 if m.near else 5
    stations = [(0, .3, 0, 0), (.012, .62, 0, .3), (.04, .95, 0, .7), (.09, 1, 0, .9), (.15, .9, 0, .75), (.2, .55, .5, .2), (.24, .42, .9, 0), (.5, .40, 1.2, 0),
                (.72, .42, .9, 0), (.78, .7, .4, 0), (.82, .92, .1, 0), (.97, .98, 0, 0), (1, .8, 0, 0)]
    if not m.near:
        stations = [stations[i] for i in (0, 2, 4, 6, 8, 10, 12)]
    rings = []
    for at, half, rise, hollow in stations:
        x_half, y = w / 2 * half, -length / 2 + length * at
        top = [(x, y, rise + t - hollow * t * .8 * (1 - (x / x_half) ** 2)) for x in np.linspace(x_half, -x_half, n)]
        low = [(x, y, rise + (0 if abs(x) < x_half * .99 else .3 * t) - 0) for x in np.linspace(-x_half, x_half, n)]
        rings.append((low + top)[::-1])
    m.loft("metal", rings, True, True, smooth=60)
    m.empty("scoop", (0, -length / 2 + length * .09, t * .4))


def stirring_rod(m):
    w, h, _ = m.spec["size_mm"]
    r = w / 2
    dome = [(r - r * math.cos(t), r * math.sin(t) if i else 0) for i, t in enumerate(np.linspace(0, math.pi / 2, 5))]
    m.lathe("glass", dome + [(h - a, b) for a, b in dome[::-1]], m.seg(16), smooth=60)
    m.empty("tip", (0, 0, 0))


def stopper_tube(m):
    """The origin is where the stopper meets the rim of the flask. The tube runs to the right."""
    w = m.spec["size_mm"][2]  # the stopper is the widest part from front to back
    bore = m.spec["bore_mm"] / 2
    glass = bore + 1.2
    m.lathe("rubber", [(-17, w / 2 - 3.4), (-16, w / 2 - 2.6), (11, w / 2), (12, w / 2 - .8), (12, 0)], m.seg(32))
    up, across, down = 58, 172, -106
    arc = lambda cx, cz, r, a0, a1, n: [(cx + r * math.cos(math.radians(a)), 0, cz + r * math.sin(math.radians(a))) for a in np.linspace(a0, a1, n)]
    k = 6 if m.near else 3
    n = 12 if m.near else 5
    bend = 16
    first = [(0, 0, -26), (0, 0, up - bend)] + arc(bend, up - bend, bend, 180, 90, k)[1:] + [(46, 0, up)]
    last = [(128, 0, up)] + arc(across - bend, up - bend, bend, 90, 0, k) + [(across, 0, down + 14)] + arc(across + 12, down + 12, 12, 180, 360, k + 2)[1:] + [(across + 24, 0, down + 22)]
    m.tube("glass", first, glass, n, smooth=60)
    m.tube("glass", last, glass, n, smooth=60)
    if m.near:                                       # dark ends show the bore
        for p, s in ((first[0], -1), (last[-1], 1)):
            m.rod("dark_plastic", p, (p[0], 0, p[2] + .12 * s), bore, 10, 0)
    m.tube("rubber", [(34, 0, up), (36, 0, up), (138, 0, up), (140, 0, up)], [glass + 1.4, glass + 1.9, glass + 1.9, glass + 1.4], n)
    m.empty("outlet", (across + 24, 0, down + 22))
    m.empty("inlet", (0, 0, -26))


def fume_hood(m):
    w, h, d = m.spec["size_mm"]
    front, bench = -d / 2, 900
    # Base cabinet with doors and a recessed plinth.
    m.slab("dark_plastic", (w - 20, d - 80, 100), (0, 30, 0), r=0, b=0, n=0)
    m.slab("white_paint", (w - 8, d - 46, bench - 140), (0, 20, 100), r=0, b=0, n=0)
    for i in range(4):
        x = -w / 2 + 4 + (w - 8) / 4 * (i + .5)
        m.slab("white_paint", ((w - 8) / 4 - 5, 20, bench - 155), (x, front + 34, 108), r=2, b=2, n=1)
        s = 1 if i % 2 == 0 else -1
        hx = x + s * ((w - 8) / 8 - 40)
        if m.near:
            m.tube("metal", [(hx, front + 26, 690), (hx, front + 2, 696), (hx, front + 2, 804), (hx, front + 26, 810)], 5, 8)
    # Black worktop with a raised, rounded front edge.
    m.slab("dark_plastic", (w, d, 40), (0, 0, bench - 40), r=3, b=4, n=2)
    m.slab("metal", (w - 200, 46, 7), (0, front + 32, bench + 8), r=3, b=2, n=2)
    side, roof = 100, 2330
    xi = w / 2 - side
    for x in (-1, 1):                                 # side walls, rounded where the air enters
        m.slab("white_paint", (side, d - 20, roof - bench), (x * (w / 2 - side / 2), 10, bench), r=26, b=0, n=4)
    m.slab("light_plastic", (2 * xi + 4, 12, roof - bench), (0, d / 2 - 12, bench), r=0, b=0, n=0)
    # Baffles with gaps at the bottom, middle and top, where the air leaves.
    for z0, z1 in ((bench + 45, bench + 380), (bench + 405, bench + 800), (bench + 825, bench + 1130)):
        m.slab("light_plastic", (2 * xi, 6, z1 - z0), (0, d / 2 - 75, z0), r=0, b=0, n=0)
    m.slab("dark_plastic", (2 * xi, 2, 1200), (0, d / 2 - 22, bench), r=0, b=0, n=0)
    m.slab("light_plastic", (2 * xi, d - 60, 10), (0, 10, bench + 1160), r=0, b=0, n=0)
    if m.near:                                       # lamp in the roof of the chamber
        m.slab("ceramic", (700, 130, 14), (0, -120, bench + 1146), r=12, b=3, n=2)
    # Front above the opening, with sign and air flow monitor.
    low = 1650
    m.slab("white_paint", (w, 60, h - low), (0, front + 40, low), r=8, b=4, n=2)
    m.slab("white_paint", (w - 16, d - 60, h - roof), (0, 20, roof), r=8, b=4, n=2)
    with m.at(0, front + 10, 0):
        m.word("FUME HOOD", 34, (-w / 2 + 90, -.4, 2130), align=-1)
        if m.near:
            m.word("Keep things 15 cm behind the sash", 14, (-w / 2 + 90, -.4, 2070), align=-1)
        screen(m, 110, 70, (w / 2 - 170, 0, 2110), 9)
        for i in range(3 if m.near else 0):
            key(m, "", 26, 14, (w / 2 - 210 + 40 * i, 0, 2045), "dark_plastic")
    # Service valves on the right post.
    if m.near:
        for z, color, text in ((1240, "orange_plastic", "GAS"), (1130, "blue_plastic", "WATER")):
            with m.at(w / 2 - side / 2, front + 20, z, rx=90):
                m.lathe("metal", [(0, 20), (4, 19), (5, 10), (20, 9), (20, 0)], 16, cap0=False)
                m.lathe(color, [(18, 19), (20, 22), (34, 20), (36, 17), (36, 0)], 6, smooth=40)
            m.word(text, 9, (w / 2 - side / 2, front + 19.6, z - 36))
    # Sliding sash, drawn closed. The game may raise it by 600 mm.
    sz, sh = bench + 16, 760

    def sash():
        y = front + 84
        bar = 34
        for x in (-1, 1):
            m.slab("metal", (bar, 18, sh), (x * (xi - bar / 2), y, sz), r=2, b=1.5, n=1)
        for z in (sz, sz + sh - bar):
            m.slab("metal", (2 * xi - 2 * bar + 4, 17, bar), (0, y, z), r=2, b=1.5, n=1)
        m.slab("glass", (2 * xi - 2 * bar + 4, 5, sh - 2 * bar + 4), (0, y, sz + bar - 2), r=0, b=0, n=0)
        if m.near:
            m.slab("metal", (520, 22, 9), (0, y - 18, sz + 12), r=4, b=2, n=2)
    if m.near:
        with m.part("sash", (0, front + 84, sz)):
            sash()
    else:
        sash()
    # The exhaust duct ends flush with the given height.
    m.lathe("metal", [(h - 5, 128), (h, 126), (h, 0)], m.seg(28), cap0=False)
    m.empty("work_surface", (0, 0, bench))


def goggles(m):
    w, h, d = m.spec["size_mm"]
    n = 40 if m.near else 14
    front = -d / 2

    def contour(scale, y, wrap):
        """The mask seen from the front, bent back around the face, with room for the nose."""
        ring = []
        for k in range(n):
            t = 2 * math.pi * (k + .5) / n
            c, s = math.cos(t), math.sin(t)
            x = (w / 2 / 1.02) * math.copysign(abs(c) ** .62, c)
            z = (h / 2 / 1.02) * math.copysign(abs(s) ** .72, s)
            if s < 0:
                z += 24 * math.exp(-(x / 25) ** 2)
            ring.append((x * scale, y + wrap * (x / (w / 2)) ** 2, h / 2 - 2.2 + z * scale))
        return ring
    out = [contour(.86, front + 2, 26), contour(.90, front, 26), contour(.94, front + 3, 26), contour(.95, front + 20, 27), contour(1.0, front + 38, 28), contour(1.02, front + 41, 28)]
    back = [contour(.97, front + 41, 28), contour(.90, front + 20, 27), contour(.86, front + 2, 26)]
    if not m.near:
        out, back = [out[0], out[3], out[5]], [back[0], back[2]]
    # A coloured frame, because clear ones disappear on a pale wall.
    m.loft("blue_plastic", out + back, smooth=60)
    # Lens: strips between the upper and the lower edge.
    p = [*contour(.87, front + 1.6, 26)]
    half = n // 2
    faces = [(k, n - 1 - k, n - 2 - k, k + 1) for k in range(half - 1)]
    m.mesh("glass", p, [f[::-1] for f in faces], smooth=80)
    if m.near:
        for x in (-34, -18, 18, 34):                 # covered vents, so that splashes cannot get in
            for s in (1, -1):
                if s < 0 and abs(x) < 30:
                    continue
                z = h / 2 + s * (h / 2 - 8)
                m.rod("light_plastic", (x * 1.1, front + 24, z), (x * 1.1, front + 24, z + s * 5), 5, 10, 1)
        for x in (-1, 1):                            # strap clips
            m.slab("dark_plastic", (6, 13, 26), (x * (w / 2 - 4), front + 56, h / 2 - 13), r=2, b=1, n=1)
    # Elastic strap around the back of the head.
    ends = 23 if m.near else 9
    a = np.linspace(0, math.pi, ends)
    path = [((w / 2 - 3) * math.cos(t), front + 58 + (d - 60) * math.sin(t) ** .8) for t in a]
    rings = []
    for i, (x, y) in enumerate(path):
        q, r = path[max(i - 1, 0)], path[min(i + 1, ends - 1)]
        t = np.array((r[0] - q[0], r[1] - q[1]))
        t /= np.linalg.norm(t)
        o = np.array((t[1], -t[0])) * .8
        rings.append([(x + o[0], y + o[1], h / 2 - 10), (x + o[0], y + o[1], h / 2 + 10), (x - o[0], y - o[1], h / 2 + 10), (x - o[0], y - o[1], h / 2 - 10)])
    m.loft("dark_plastic", rings, True, True, smooth=40)


def gloves(m):
    w, h, _ = m.spec["size_mm"]
    # Right hand seen from the front: down the thumb side, cuff, up the other side, over the fingers.
    fingers = [(-33, 172, -40, 214, 8.5), (-13, 180, -15, 234, 9), (8, 180, 11, 230, 9), (27, 172, 34, 212, 8)]    # root, tip, half width
    tip_n = 4 if m.near else 2
    line = [(-36, 0), (-37, 12), (-31, 52), (-34, 84), (-41, 118), (-43, 150)]
    for i, (x0, z0, x1, z1, r) in enumerate(fingers):
        t = np.array((x1 - x0, z1 - z0), float)
        t /= np.linalg.norm(t)
        o = np.array((-t[1], t[0]))
        if i:
            line.append((x0 - 10, z0 - 9))
        c = np.array((x1, z1)) - t * r
        line += [tuple(np.array((x0, z0)) + o * r)] if i else []
        line += [tuple(c + r * (math.cos(a) * o + math.sin(a) * t)) for a in np.linspace(0, math.pi, tip_n + 2)]
        line += [tuple(np.array((x0, z0)) - o * r)] if i < 3 else []
    line += [(36, 150), (39, 122)]
    line += [(47, 141), (51, 147), (57, 149), (62, 145), (63, 138), (57, 108), (48, 86), (37, 66), (32, 50), (37, 12), (36, 0)]     # thumb
    p = np.array(line, float)
    p[:, 0] -= (p[:, 0].max() + p[:, 0].min()) / 2
    p *= (w / np.ptp(p[:, 0]), h / np.ptp(p[:, 1]))
    if sum(p[i, 0] * p[(i + 1) % len(p), 1] - p[(i + 1) % len(p), 0] * p[i, 1] for i in range(len(p))) < 0:
        p = p[::-1]

    def shrink(amount):
        q = []
        for i in range(len(p)):
            a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
            u, v = (b - a) / np.linalg.norm(b - a), (c - b) / np.linalg.norm(c - b)
            s = np.array((-u[1], u[0])) + np.array((-v[1], v[0]))
            q.append(b + amount * s / max(np.linalg.norm(s), .3))
        return q

    def one(mirror):
        rows = [(5, -2.2), (2.2, -1.7), (0, 0), (2.2, 1.7), (5, 2.2)] if m.near else [(0, -1), (0, 1)]
        rings = [[(mirror * x, y, z) for x, z in shrink(a)][::1 if mirror > 0 else -1] for a, y in rows]
        m.loft("nitrile", rings[::-1], True, True, smooth=75)
        if m.near:                                   # rolled cuff
            m.tube("nitrile", [(-35, -1.2, 1.6), (35, -1.2, 1.6), (35, 1.2, 1.6), (-35, 1.2, 1.6)], 1.3, 6, closed=True, smooth=70)
    with m.at(0, -2.2, 0):
        one(1)
    with m.at(3, 2.2, 2.5, ry=-4):
        one(-1)


def lab_coat(m):
    w, h, d = m.spec["size_mm"]
    n = 48 if m.near else 14
    # Height, half width, half depth, how strong the folds are.
    rows = [(0, 222, 23, 1), (4, 224, 24, 1), (250, 214, 22, .9), (520, 202, 21, .6), (720, 200, 22, .3), (850, 202, 22, .1), (915, 196, 21, 0), (955, 168, 19, 0),
            (985, 112, 17, 0), (1003, 70, 17, 0)]
    if not m.near:
        rows = [rows[i] for i in (0, 3, 5, 6, 9)]

    def ring(z, a, b, fold):
        out = []
        for k in range(n):
            t = 2 * math.pi * k / n
            c, s = math.cos(t), math.sin(t)
            x = a * math.copysign(abs(c) ** .8, c)
            y = b * math.copysign(abs(s) ** .6, s)
            y += fold * 4.5 * math.sin(x * .068 + (0 if s < 0 else 1.7)) * abs(s) * (1 + .3 * math.sin(z * .01))
            out.append((x, y, z * h / 1050))
        return out
    m.loft("fabric", [ring(*r) for r in rows], True, True, smooth=75)
    for s in (-1, 1):                                # sleeves
        path = [(140, 938), (186, 906), (216, 840), (238, 700), (243, 560), (246, 420), (247, 352), (247, 346)]
        half = [17, 33, 36, 32, 27, 25, 25, 23]
        if not m.near:
            path, half = path[::2], half[::2]
        k = 14 if m.near else 6
        rings = []
        for i, ((x, z), r) in enumerate(zip(path, half)):
            q, e = np.array(path[max(i - 1, 0)], float), np.array(path[min(i + 1, len(path) - 1)], float)
            t = (e - q) / np.linalg.norm(e - q)
            rings.append([(s * (x + r * math.cos(a) * -t[1]), -2 + r * .74 * math.sin(a) + (1.4 * math.sin(z * .06) if 1 < i < 6 else 0), (z + r * math.cos(a) * t[0]) * h / 1050)
                          for a in np.linspace(0, 2 * math.pi, k + 1)[:-1]][::s])
        m.loft("fabric", rings, True, True, smooth=70)
    m.empty("hook", (0, 14, 1040 * h / 1050))
    if not m.near:
        return
    y = -d / 2

    def patch(points, lift, thick=1.6):
        """Flat piece of cloth lying on the front; points (x, z) counterclockwise from the front."""
        a = np.array(points, float)
        c = a.mean(axis=0)
        small = c + (a - c) * (1 - 2 / np.linalg.norm(a - c, axis=1, keepdims=True))
        m.loft("fabric", [[(x, lift, z) for x, z in a], [(x, lift - thick * .6, z) for x, z in a], [(x, lift - thick, z) for x, z in small]], False, True, smooth=30)
    front_y = y - .5
    patch([(-3, 6), (19, 6), (19, 700), (-3, 700)], front_y + 3.4, 3)
    for z in (180, 310, 440, 570, 680):               # buttons
        with m.at(8, front_y + .6, z, rx=90):
            m.lathe("light_plastic", [(0, 6.4), (1.2, 6.4), (1.8, 5.4), (1.2, 4), (1.2, 0)], 12, cap0=False)
    for x in (-118, 118):                            # lower pockets
        patch([(x - 62, 300), (x + 62, 300), (x + 62, 452), (x - 62, 452)], front_y + 4, 3)
        patch([(x - 62, 432), (x + 62, 432), (x + 62, 454), (x - 62, 454)], front_y + 1.4, 1.6)
    patch([(66, 700), (150, 700), (150, 800), (66, 800)], front_y + 3.4, 2.6)       # chest pocket
    patch([(66, 785), (150, 785), (150, 802), (66, 802)], front_y + 1.2, 1.6)
    for s in (-1, 1):                                # lapels and collar
        flip = lambda q: q if s > 0 else [(-x, z) for x, z in q][::-1]
        patch(flip([(3, 705), (72, 868), (60, 900), (74, 912), (44, 1000), (26, 1000)]), front_y + (2.6 if s > 0 else 1.6), 3)
        patch(flip([(50, 925), (78, 905), (92, 955), (62, 1018), (32, 1018)]), front_y - .6, 2.4)
    collar = [[(a * math.cos(t), 2 + b * math.sin(t), z) for t in np.linspace(0, 2 * math.pi, 25)[:-1]] for z, a, b in
              ((985, 66, 19), (1022, 58, 19), (1030, 56, 18), (1028, 52, 14), (1004, 52, 13))]
    m.loft("fabric", collar, smooth=60)
    dark = [(50 * math.cos(t), 2 + 13 * math.sin(t), 1006) for t in np.linspace(0, 2 * math.pi, 25)[:-1]]
    m.loft("fabric", [dark, [(0, 2, 1000)] * 24], smooth=60)
    m.tube("fabric", [(-16, 14, 1024), (-12, 15, 1046), (12, 15, 1046), (16, 14, 1024)], 1.8, 6)


def fire_extinguisher(m):
    w, h, d = m.spec["size_mm"]
    r, top = 54, h - 92
    with m.at(-24, 0, 0):
        n = m.seg(36)
        dome = [(top - 52 + 52 * math.sin(t), 16 + (r - 16) * math.cos(t)) for t in np.linspace(0, math.pi / 2, 6 if m.near else 3)]
        m.lathe("red_paint", [(3, 0), (3, r - 9), (0, r - 7), (0, r - 3), (3, r), (6, r)][0 if m.near else 1:] + dome + [(top + 6, 15)], n, smooth=60)
        m.lathe("metal", [(top + 4, 17), (top + 6, 18), (top + 16, 18), (top + 18, 16), (top + 40, 13), (top + 42, 0)], m.seg(18), cap0=False)
        # Fixed carrying handle and the lever above it, both reaching to the front.
        z = top + 34
        for rise, tip, name in ((0, -92, None), (22, -84, "lever")):
            def bar():
                m.loft("dark_metal", [[(sx * k, yy, z + rise + up + zz) for sx, zz in ((-1, 0), (1, 0), (1, 7), (-1, 7))] for yy, up, k in
                                      ((22, -4 if name else 0, 9), (0, 2 if name else 0, 11), (-40, 10 if name else -3, 12), (tip, 14 if name else -14, 11))][::-1], True, True, smooth=30)
            if name and m.near:
                with m.part(name, (0, 16, z + rise)):
                    bar()
            else:
                bar()
        if m.near:
            with m.part("safety_pin", (0, -14, z + 15)):    # pin through the lever, with its ring
                m.rod("metal", (-17, -14, z + 15), (17, -14, z + 15), 2, 8, .4)
                m.tube("metal", [(28 + 11 * math.cos(a), -14, z + 15 + 11 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 17)[:-1]], 1.3, 6, closed=True)
            m.slab("dark_metal", (12, 26, 22), (0, 8, z + 4), r=2, b=1, n=1)
        # Label: a wide white panel with a black band, as carbon dioxide extinguishers carry.
        a0, a1 = top * .22, top * .62
        side = lambda q: r
        m.wrap("label", "spot", side, a0, a1, -150, -30, n, lift=.25)
        m.wrap("dark_plastic", "spot", side, a1 + 6, a1 + 46, -165, -15, n, lift=.25)
        m.wrap_word("marks", "CARBON DIOXIDE", side, a1 + 26, 9, n, lift=.6)
        m.wrap_word("marks_dark", f"CO₂  {m.spec['safety']['agent_g'] / 1000:g} kg", side, a1 - 22, 14, n, lift=.6)
        if m.near:
            for i, text in enumerate(("1  Pull the pin", "2  Aim at the base of the fire", "3  Squeeze the lever", "4  Sweep from side to side")):
                m.wrap_word("marks_dark", text, side, a1 - 52 - 13 * i, 5.2, n, start=-50, lift=.6)
            m.wrap_word("marks_dark", "Do not touch the horn: frostbite", side, a0 + 12, 4.4, n, lift=.6)
        # Hose and horn at the right side.
        hx = r + 30
        m.tube("dark_metal", [(14, 0, top + 24), (50, 0, top + 24), (72, 0, top + 14), (hx - 4, 0, top - 14), (hx - 2, 0, top - 40)] if m.near
               else [(14, 0, top + 24), (72, 0, top + 14), (hx - 2, 0, top - 40)], 7, m.seg(12) if m.near else 5, smooth=60)
        with m.at(hx - 2, 0, 0):
            z1, z0 = top - 36, top - 230
            m.lathe("dark_plastic", [(z0, 20), (z0 + 2, 22.5), (z0 + 30, 21.5), (z0 + 110, 15), (z0 + 124, 12), (z0 + 128, 12.5), (z1 - 4, 11.5), (z1, 9), (z1, 0)] if m.near
                    else [(z0, 22), (z0 + 124, 12), (z1, 10)], m.seg(22), smooth=60, cap0=False)
            m.lathe("rubber", [(z0 + 40, 6), (z0 + 40, 17), (z0, 20)] if m.near else [(z0 + 30, 0), (z0, 20)], m.seg(22), cap0=False, cap1=False)
        m.empty("nozzle", (hx - 2, 0, top - 230))
        if m.near:                                   # strap that keeps the horn in place
            m.lathe("dark_plastic", [(top - 150, r + .2), (top - 150, r + 1.8), (top - 136, r + 1.8), (top - 136, r + .2)], n, cap0=False, cap1=False)
            m.slab("dark_plastic", (12, 20, 14), (r + 6, 0, top - 150), r=2, b=1, n=1)


def eyewash(m):
    w, h, d = m.spec["size_mm"]
    r = w / 2 - 2
    y = d / 2 - r - 70                                # centre of the bowl
    rim = h - 95
    n = m.seg(40)
    with m.at(0, y, 0):
        m.lathe("metal", [(0, 98), (2, 100), (9, 100), (12, 97), (14, 32), (26, 27), (28, 24)], m.seg(32), cap1=False)
        if m.near:
            for a in (45, 135, 225, 315):
                c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
                m.rod("dark_metal", (78 * c, 78 * s, 10), (78 * c, 78 * s, 19), 9, 6, 1)
        m.rod("metal", (0, 0, 20), (0, 0, rim - 70), 21, m.seg(20), 0)
        m.lathe("metal", [(rim - 104, 21), (rim - 102, 29), (rim - 78, 29), (rim - 72, 40), (rim - 66, 40)], m.seg(24), cap0=False, cap1=False)
        # Bowl, with a drain in the middle.
        m.lathe("green_plastic", [(rim - 70, 0), (rim - 70, 44), (rim - 62, 82), (rim - 36, r - 24), (rim - 6, r - 3), (rim - 2, r), (rim + 1, r - .6), (rim + 1, r - 5), (rim - 4, r - 8),
                                  (rim - 34, r - 30), (rim - 58, 80), (rim - 64, 40), (rim - 65, 0)], n, smooth=60)
        if m.near:
            m.lathe("metal", [(rim - 64.5, 26), (rim - 63, 25), (rim - 63.4, 0)], 20, cap0=False)
        # Two spray heads on a yoke, turned towards each other, with dust caps.
        for x in (-1, 1):
            m.tube("metal", [(0, 26, rim - 66), (0, 26, rim - 18), (x * 20, 26, rim - 6), (x * 58, 20, rim - 4), (x * 66, 0, rim + 4), (x * 66, -8, rim + 24)] if m.near
                   else [(0, 26, rim - 66), (0, 26, rim - 10), (x * 66, 0, rim + 20)], 7.5, m.seg(12) if m.near else 5, smooth=60)
            with m.at(x * 66, -8, rim + 22, rx=8, ry=-x * 10):
                m.lathe("green_plastic", [(0, 12), (3, 19), (20, 21), (24, 20)], m.seg(20), cap1=False)
                m.lathe("orange_plastic", [(22, 21.6), (30, 21.6), (35, 17), (37, 9), (37, 0)], m.seg(20), smooth=60, cap0=False)
        m.empty("water", (0, -8, rim + 60))
        # Push plate on the valve at the right.
        m.rod("metal", (20, -6, rim - 90), (78, -6, rim - 90), 10, m.seg(12), 1)
        push = [(78, -6, rim - 90), (96, -14, rim - 90), (108, -60, rim - 74), (104, -118, rim - 40)]
    with m.at(0, y, 0):
        def paddle():
            m.tube("metal", push if m.near else push[::3], 6, m.seg(10) if m.near else 5, smooth=60)
            with m.at(84, -148, rim - 32, rx=72):
                m.slab("green_plastic", (100, 84, 4), (0, 0, 0), r=14, b=1.4, n=4)
                if m.near:
                    with m.at(0, 0, 4, rx=-90):
                        m.word("PUSH", 15, (0, -.2, 0), "marks")
        if m.near:
            with m.part("paddle", (78, -6, rim - 90)):
                paddle()
        else:
            paddle()
    # Water supply from the wall, and the sign on its post.
    m.tube("metal", [(0, d / 2 - 6, rim - 90), (0, y + 18, rim - 90)], 12, m.seg(14))
    m.slab("metal", (90, 6, 90), (0, d / 2 - 3, rim - 135), r=10, b=1.5, n=3)
    m.slab("metal", (20, 5, 220), (0, d / 2 - 8.5, rim - 60 - 60), r=2, b=1, n=1)
    m.slab("green_plastic", (190, 5, 118), (0, d / 2 - 13, h - 118), r=8, b=1.2, n=3)
    with m.at(0, d / 2 - 15.7, 0):
        m.word("EYEWASH", 24, (0, 0, h - 46), "marks")
        if m.near:
            m.word(f"Rinse for {m.spec['safety']['rinse_min']} minutes", 11, (0, 0, h - 86), "marks")


BUILD = {"balance": balance, "ph_meter": ph_meter, "thermometer": thermometer, "barometer": barometer, "bunsen_burner": bunsen_burner, "hot_plate": hot_plate,
         "drying_oven": drying_oven, "burette_stand": burette_stand, "tripod": tripod, "test_tube_rack": test_tube_rack, "spatula": spatula,
         "stirring_rod": stirring_rod, "stopper_tube": stopper_tube, "fume_hood": fume_hood, "goggles": goggles, "gloves": gloves, "lab_coat": lab_coat,
         "fire_extinguisher": fire_extinguisher, "eyewash": eyewash}
