"""Tileable surface textures (made with numpy), the print sheet and the view outside."""
import json
import math
import os

import bpy
import numpy as np

from layout import PRINTS, SHEET

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FONTS = os.path.join(bpy.utils.system_resource("DATAFILES"), "fonts")
RNG = np.random.default_rng(11)

# Metres covered by one repeat of each texture.
TILE = {"floor": 1.6, "wall": 1.0, "ceiling": 1.2, "wood": 1.2, "epoxy": 0.6, "steel": 0.5,
        "terrazzo": 0.5, "paint": 0.6, "whiteboard": 1.0, "blind": 0.2}


def to_srgb(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= 0.0031308, 12.92 * x, 1.055 * x ** (1 / 2.4) - 0.055)


def to_linear(x):
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)


def noise(n, low, high, stretch=(1, 1), slope=1.0):
    """Periodic noise with features between n/high and n/low texels. Zero mean, unit spread."""
    f = np.fft.fft2(RNG.standard_normal((n, n)))
    fy = np.fft.fftfreq(n)[:, None] * n * stretch[1]
    fx = np.fft.fftfreq(n)[None, :] * n * stretch[0]
    r = np.hypot(fx, fy)
    f = f * np.where((r >= low) & (r <= high), 1.0 / np.maximum(r, 1) ** slope, 0)
    x = np.fft.ifft2(f).real
    return x / x.std()


def mix(a, b, t):
    return a + (np.asarray(b) - a) * t[..., None]


def surfaces():
    """Each is linear colour plus a gloss factor in alpha (1 is the material's full sheen)."""
    out = {}

    def add(name, rgb, gloss):
        out[name] = np.dstack([np.clip(rgb, 0, 1), np.clip(gloss, 0, 1)])
    n = 1024
    base = np.ones((n, n, 3)) * (0.45, 0.455, 0.445)
    base *= (1 + 0.025 * noise(n, 1, 8) + 0.02 * noise(n, 8, 60))[..., None]
    for color, cut, lo, hi in (((0.70, 0.70, 0.68), 1.6, 90, 200), ((0.20, 0.215, 0.23), 1.7, 100, 220),
                               ((0.33, 0.29, 0.24), 2.1, 110, 230), ((0.10, 0.11, 0.12), 2.5, 140, 260)):
        base = mix(base, color, 0.75 * np.clip((noise(n, lo, hi, slope=0) - cut) * 3, 0, 1))
    scuff = np.clip(noise(n, 2, 60, slope=1.3) * 0.5, -1, 1)
    add("floor", base, 0.80 + 0.10 * scuff + 0.05 * noise(n, 60, 250, slope=0.5))
    n = 512
    roll = noise(n, 60, 200, slope=0.3)
    add("wall", np.ones((n, n, 3)) * (0.78, 0.775, 0.75) * (1 + 0.010 * roll + 0.012 * noise(n, 1, 8))[..., None], np.ones((n, n)))
    # Two by two ceiling tiles of 0.6 m in a white grid.
    n = 1024
    c = (np.arange(n) + 0.5) / n * 1.2
    e = np.minimum(c % 0.6, 0.6 - c % 0.6)
    d = np.minimum(e[None, :], e[:, None])
    tile = 0.82 * (1 + 0.02 * noise(n, 60, 300, slope=0))
    pits = np.clip((noise(n, 70, 260, (1, 1), 0) - 1.9) * 2.5, 0, 1) + np.clip((noise(n, 18, 90, (1, 3), 0.3) - 2.3) * 3, 0, 1)
    tile = tile * (1 - 0.42 * np.clip(pits, 0, 1))
    tile = np.where(d < 0.020, tile * (0.72 + 0.28 * np.clip((d - 0.012) / 0.008, 0, 1)), tile)
    tile = np.where(d < 0.012, 0.80, tile)
    tile = np.where((d > 0.0112) & (d < 0.0132), 0.42, tile)
    add("ceiling", tile[..., None] * np.array((1, 0.995, 0.975)), np.ones((n, n)))
    # Maple: fine vertical grain, slow bands, short dark pores and a little cross figure.
    x, y = np.meshgrid(np.arange(n) / n, np.arange(n) / n)
    warp = 0.030 * noise(n, 1, 4, (1, 1), 1.5) + 0.006 * noise(n, 2, 14, (1, 1), 1)
    rings = np.sin(2 * math.pi * (x * 13 + warp * 14)) * 0.5 + np.sin(2 * math.pi * (x * 31 + warp * 22)) * 0.3
    grain = noise(n, 20, 330, (1, 26), 0.4)
    pores = np.clip((noise(n, 60, 420, (1, 22), 0) - 1.7) * 1.4, 0, 1)
    figure = noise(n, 5, 26, (1, 0.45), 0.6)
    tone = 0.055 * rings + 0.050 * grain + 0.008 * figure + 0.05 * noise(n, 1, 6, (1, 4))
    wood = np.array((0.585, 0.385, 0.215)) * np.exp(tone[..., None] * np.array((0.75, 1.0, 1.35)))
    add("wood", wood * (1 - 0.20 * pores[..., None]), 0.8 + 0.08 * grain)
    n = 512
    dark = np.ones((n, n, 3)) * (0.021, 0.022, 0.024) * (1 + 0.10 * noise(n, 40, 250, slope=0))[..., None]
    dark = mix(dark, (0.075, 0.078, 0.082), 0.7 * np.clip((noise(n, 90, 250, slope=0) - 2.0) * 2, 0, 1))
    add("epoxy", dark, 0.78 + 0.05 * noise(n, 1, 14, slope=1.2) + 0.05 * noise(n, 40, 200, slope=0.5))
    brush = noise(n, 3, 256, (30, 1), 0.2)
    add("steel", np.ones((n, n, 3)) * (0.58, 0.585, 0.59) * (1 + 0.045 * brush)[..., None], 0.80 + 0.07 * brush)
    stone = np.ones((n, n, 3)) * (0.36, 0.36, 0.35)
    for color, cut in (((0.62, 0.61, 0.58), 0.75), ((0.13, 0.135, 0.14), 1.2), ((0.40, 0.34, 0.28), 1.5)):
        stone = mix(stone, color, np.clip((noise(n, 35, 90, slope=0) - cut) * 4, 0, 1))
    add("terrazzo", stone, 0.8 + 0.05 * noise(n, 5, 50))
    n = 256
    add("paint", np.ones((n, n, 3)) * (1 + 0.006 * noise(n, 2, 100))[..., None] * 0.985, 0.8 + 0.08 * noise(n, 1, 30))
    n = 512
    wipe = np.clip(noise(n, 1, 40, (1, 5), 1.0), -2.5, 2.5)
    add("whiteboard", np.array((0.80, 0.81, 0.82)) * (1 - 0.012 * np.clip(wipe, 0, 3))[..., None], 0.85 + 0.06 * wipe)
    n = 128
    q = np.arange(n) * 2 * math.pi / n
    weave = 1 + 0.05 * np.sin(q * 32)[None, :] * np.sin(q * 32)[:, None] + 0.02 * noise(n, 2, 60)
    add("blind", np.array((0.66, 0.67, 0.67)) * weave[..., None], np.zeros((n, n)))
    return out


def save_image(path, rgba, linear_file=False):
    """`rgba` has its first row at the bottom."""
    h, w = rgba.shape[:2]
    if rgba.shape[2] == 3:
        rgba = np.dstack([rgba, np.ones((h, w))])
    image = bpy.data.images.new("out", w, h, alpha=True, float_buffer=linear_file)
    image.colorspace_settings.name = "Linear Rec.709" if linear_file else "sRGB"
    image.alpha_mode = "CHANNEL_PACKED"
    image.pixels.foreach_set(np.asarray(rgba, np.float32).ravel())
    image.filepath_raw = path
    image.file_format = "OPEN_EXR" if linear_file else "PNG"
    image.save()
    bpy.data.images.remove(image)


# --- flat drawings rendered straight down ---------------------------------------------------
class Sheet:
    def __init__(self, width, height):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.w, self.h = width, height
        self.scene = bpy.context.scene
        self.materials, self.level = {}, 0
        self.fonts = {k: bpy.data.fonts.load(os.path.join(FONTS, "Inter.woff2")) for k in ("r",)}
        self.origin = (0, 0)

    def material(self, color):
        if color not in self.materials:
            m = bpy.data.materials.new("flat")
            m.use_nodes = True
            t = m.node_tree
            t.nodes.clear()
            e, o = t.nodes.new("ShaderNodeEmission"), t.nodes.new("ShaderNodeOutputMaterial")
            e.inputs[0].default_value = (*to_linear(np.array(color, float)), 1)
            t.links.new(e.outputs[0], o.inputs[0])
            self.materials[color] = m
        return self.materials[color]

    def _add(self, data, color):
        data.materials.append(self.material(color))
        ob = bpy.data.objects.new("d", data)
        self.level += 1
        ob.location = (self.origin[0], -self.origin[1], self.level * 0.002)
        self.scene.collection.objects.link(ob)
        return ob

    def poly(self, points, color):
        me = bpy.data.meshes.new("p")
        me.from_pydata([(x, -y, 0) for x, y in points], [], [list(range(len(points)))])
        self._add(me, color)

    def rect(self, x, y, w, h, color, r=0):
        if not r:
            return self.poly([(x, y), (x + w, y), (x + w, y + h), (x, y + h)], color)
        pts = []
        for cx, cy, a0 in ((x + w - r, y + r, -90), (x + w - r, y + h - r, 0), (x + r, y + h - r, 90), (x + r, y + r, 180)):
            pts += [(cx + r * math.cos(math.radians(a)), cy + r * math.sin(math.radians(a))) for a in range(a0, a0 + 91, 15)]
        self.poly(pts, color)

    def circle(self, x, y, r, color, ry=None):
        self.poly([(x + r * math.cos(a), y + (ry or r) * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 49)[:-1]], color)

    def line(self, x0, y0, x1, y1, w, color):
        d = np.array((x1 - x0, y1 - y0), float)
        s = np.array((-d[1], d[0])) / np.linalg.norm(d) * w / 2
        self.poly([(x0 + s[0], y0 + s[1]), (x1 + s[0], y1 + s[1]), (x1 - s[0], y1 - s[1]), (x0 - s[0], y0 - s[1])], color)

    def text(self, x, y, body, size, color, align="LEFT", bold=0.0, fit=None):
        """`y` is the baseline."""
        c = bpy.data.curves.new("t", "FONT")
        c.body, c.size, c.align_x, c.font = body, size, align, self.fonts["r"]
        c.offset = bold * size * 0.012
        c.space_line = 1.25
        ob = self._add(c, color)
        ob.location.x += x
        ob.location.y -= y
        if fit:
            bpy.context.view_layer.update()
            if ob.dimensions.x > fit:
                ob.scale.x = ob.scale.y = fit / ob.dimensions.x
        return ob

    def render(self, path):
        s = self.scene
        s.render.engine = "CYCLES"
        s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces = 16, False, 0
        s.render.resolution_x, s.render.resolution_y = self.w, self.h
        s.view_settings.view_transform = "Standard"
        cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
        cam.data.type, cam.data.ortho_scale = "ORTHO", max(self.w, self.h)
        cam.location = (self.w / 2, -self.h / 2, 50)
        s.collection.objects.link(cam)
        s.camera = cam
        s.render.filepath = path
        s.render.image_settings.file_format = "PNG"
        bpy.ops.render.render(write_still=True)


FAMILY = {"Alkali metal": (.95, .72, .66), "Alkaline earth metal": (.97, .83, .62), "Transition metal": (.96, .92, .68),
          "Post-transition metal": (.76, .87, .78), "Metalloid": (.66, .85, .82), "Nonmetal": (.70, .84, .94),
          "Halogen": (.76, .77, .94), "Noble gas": (.87, .77, .92), "Lanthanide": (.94, .82, .88), "Actinide": (.90, .76, .80)}
FAMILY = {k: tuple(c ** 1.9 for c in v) for k, v in FAMILY.items()}      # stronger, to survive bright light


def prints(path):
    s = Sheet(*SHEET)
    ink, white = (.09, .10, .12), (.97, .97, .96)
    s.rect(0, 0, *SHEET, white)
    # Periodic table, from data/elements.json.
    elements = json.load(open(os.path.join(ROOT, "data", "elements.json")))["elements"]
    s.text(768, 62, "Periodic Table of the Elements", 50, ink, "CENTER", 1)
    cw, ch, x0, y0 = 82, 88, 30, 92
    for e in elements:
        number = e["number"]
        if 57 <= number <= 71:
            col, top = number - 57 + 3, y0 + 7 * ch + 28
        elif 89 <= number <= 103:
            col, top = number - 89 + 3, y0 + 8 * ch + 28
        else:
            col, top = e["group"], y0 + (e["period"] - 1) * ch
        x = x0 + (col - 1) * cw
        s.rect(x + 2, top + 2, cw - 4, ch - 4, FAMILY[e["category"]], 4)
        s.text(x + 8, top + 20, str(number), 15, ink)
        s.text(x + cw / 2, top + 54, e["symbol"], 37, ink, "CENTER", 1)
        s.text(x + cw / 2, top + 68, e["name"], 11.5, ink, "CENTER", fit=cw - 8)
        if e["atomic_mass"]:
            s.text(x + cw / 2, top + 81, f"{e['atomic_mass']:.4g}", 11.5, ink, "CENTER")
    for text, row in (("57-71", 5), ("89-103", 6)):
        s.rect(x0 + 2 * cw + 2, y0 + row * ch + 2, cw - 4, ch - 4, (.91, .91, .90), 4)
        s.text(x0 + 2.5 * cw, y0 + row * ch + 50, text, 17, ink, "CENTER")
    for i, (name, color) in enumerate(FAMILY.items()):
        x, y = x0 + 3.1 * cw + (i % 3) * 235, y0 + 18 + (i // 3) * 32
        s.rect(x, y, 24, 20, color, 3)
        s.text(x + 32, y + 16, name, 18, ink)

    def place(name):
        s.origin = PRINTS[name][:2]
        return PRINTS[name][2:]
    # Laboratory rules.
    w, h = place("rules")
    s.rect(0, 0, w, h, (.98, .98, .97))
    s.rect(0, 0, w, 96, (.07, .25, .45))
    s.text(w / 2, 62, "Laboratory rules", 44, white, "CENTER", 1)
    for i, line in enumerate(("Wear goggles and a lab coat at all times.", "Read the label twice before you pour.",
                              "Work with volatile acids in the fume hood.", "Add acid to water, never water to acid.",
                              "Never leave a lit burner unattended.", "Do not eat, drink or taste anything.",
                              "Report every spill and broken glass.", "Know where the eyewash station is.",
                              "Wash your hands before you leave.")):
        y = 150 + i * 57
        s.circle(40, y - 8, 17, (.07, .25, .45))
        s.text(40, y - 1, str(i + 1), 21, white, "CENTER", 1)
        s.text(70, y, line, 21, ink, fit=w - 90)
    green, red, blue = (.0, .52, .33), (.76, .10, .12), (.0, .33, .62)
    w, h = place("eyewash")
    s.rect(0, 0, w, h, green)
    s.rect(14, 14, w - 28, h - 28, white), s.rect(20, 20, w - 40, h - 40, green)
    s.circle(w / 2, 150, 105, white, 58), s.circle(w / 2, 150, 46, green), s.circle(w / 2, 150, 20, white)
    for dx in (-60, -20, 20, 60):
        s.line(w / 2 + dx * 0.5, 325, w / 2 + dx * 1.25, 232, 13, white)
    s.rect(w / 2 - 82, 330, 164, 22, white, 8)
    s.text(w / 2, 432, "Eyewash", 66, white, "CENTER", 1)
    w, h = place("extinguisher")
    s.rect(0, 0, w, h, red)
    s.rect(14, 14, w - 28, h - 28, white), s.rect(20, 20, w - 40, h - 40, red)
    s.rect(150, 130, 100, 230, white, 26), s.rect(180, 96, 40, 50, white), s.rect(160, 78, 116, 20, white, 6)
    s.line(160, 100, 104, 150, 16, white), s.line(108, 140, 108, 260, 16, white), s.rect(94, 250, 28, 60, white, 6)
    s.text(w / 2, 428, "Fire extinguisher", 40, white, "CENTER", 1)
    w, h = place("goggles")
    s.rect(0, 0, w, h, white)
    s.circle(w / 2, 188, 160, blue)
    s.circle(w / 2, 180, 92, white, 112)
    s.rect(w / 2 - 98, 140, 196, 26, blue)
    s.rect(w / 2 - 84, 128, 78, 62, blue, 20), s.rect(w / 2 + 6, 128, 78, 62, blue, 20)
    s.rect(w / 2 - 72, 140, 54, 38, white, 12), s.rect(w / 2 + 18, 140, 54, 38, white, 12)
    s.text(w / 2, 410, "Eye protection", 48, blue, "CENTER", 1), s.text(w / 2, 462, "must be worn", 48, blue, "CENTER", 1)
    w, h = place("exit")
    s.rect(0, 0, w, h, green)
    s.text(330, 160, "Exit", 128, white, "LEFT", 1)
    s.rect(196, 36, 84, 168, white), s.rect(206, 46, 64, 158, green)
    s.circle(168, 62, 17, white)
    for a in ((160, 84, 142, 140, 30), (160, 92, 204, 106, 14), (150, 92, 112, 116, 14), (142, 134, 172, 164, 16), (172, 164, 160, 204, 16),
              (140, 136, 116, 176, 16), (116, 176, 78, 182, 16)):
        s.line(*a, white)
    s.line(30, 120, 66, 120, 16, white), s.poly([(26, 120), (52, 94), (52, 146)], white)
    w, h = place("clock")
    s.circle(119, 119, 119, white)
    for i in range(60):
        a, r = i * math.pi / 30, (94 if i % 5 == 0 else 104)
        s.line(119 + r * math.sin(a), 119 - r * math.cos(a), 119 + 111 * math.sin(a), 119 - 111 * math.cos(a), 5 if i % 5 == 0 else 2, ink)
    for angle, length, width in ((305, 58, 8), (60, 88, 5.5)):
        a = math.radians(angle)
        s.line(119 - 14 * math.sin(a), 119 + 14 * math.cos(a), 119 + length * math.sin(a), 119 - length * math.cos(a), width, ink)
    s.circle(119, 119, 7, ink)
    w, h = place("hood_label")
    s.rect(0, 0, w, h, (.95, .95, .94))
    s.text(24, 50, "Fume hood 1", 42, ink, "LEFT", 1), s.text(24, 88, "Keep the sash as low as you can while you work.", 21, ink)
    w, h = place("hood_panel")
    s.rect(0, 0, w, h, (.16, .17, .19)), s.rect(16, 16, 164, 92, (.03, .10, .09), 6)
    s.text(98, 74, "0.50", 48, (.55, .95, .80), "CENTER", 1), s.text(98, 98, "m/s", 18, (.55, .95, .80), "CENTER")
    s.circle(216, 42, 13, (.20, .85, .35)), s.text(238, 49, "Safe", 19, white)
    s.circle(216, 84, 13, (.32, .13, .12)), s.text(238, 91, "Alarm", 19, white)
    for i, name in enumerate(("Light", "Fan", "Mute")):
        s.rect(16 + i * 92, 124, 82, 40, (.32, .34, .37), 6), s.text(57 + i * 92, 151, name, 19, white, "CENTER")
    w, h = place("ghs")
    s.rect(0, 0, w, h, (.97, .80, .12))
    s.text(w / 2, 80, "Chemical storage", 48, ink, "CENTER", 1), s.text(w / 2, 134, "Keep locked. Authorised staff only.", 25, ink, "CENTER")
    w, h = place("gauge")
    s.rect(0, 0, w, h, white)
    s.render(path)


def backdrop(path):
    """A hazy university courtyard seen from an upper floor."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene

    def material(color, rough=None, scale=1.0, other=None):
        m = bpy.data.materials.new("m")
        m.use_nodes = True
        t = m.node_tree
        b = next(n for n in t.nodes if n.type == "BSDF_PRINCIPLED")
        b.inputs["Base Color"].default_value = (*color, 1)
        b.inputs["Roughness"].default_value = 0.9 if rough is None else rough
        if other:
            tex, ramp = t.nodes.new("ShaderNodeTexNoise"), t.nodes.new("ShaderNodeValToRGB")
            tex.inputs["Scale"].default_value = scale
            tex.inputs["Detail"].default_value = 8
            ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = 0.35, 0.65
            ramp.color_ramp.elements[0].color, ramp.color_ramp.elements[1].color = (*color, 1), (*other, 1)
            t.links.new(tex.outputs[0], ramp.inputs[0])
            t.links.new(ramp.outputs[0], b.inputs["Base Color"])
        return m

    def cube(lo, hi, m):
        lo, hi = np.array(lo, float), np.array(hi, float)
        me = bpy.data.meshes.new("b")
        v = [[(lo, hi)[(i >> k) & 1][k] for k in range(3)] for i in range(8)]
        me.from_pydata(v, [], [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)])
        me.materials.append(m)
        s.collection.objects.link(bpy.data.objects.new("b", me))
    grass = material((.10, .17, .045), other=(.17, .24, .08), scale=0.15)
    paving, brick = material((.42, .40, .36)), material((.30, .14, .09), other=(.40, .20, .13), scale=3)
    stone, glass, roof = material((.62, .59, .52)), material((.05, .07, .09), 0.08), material((.16, .17, .19))
    leaves = [material((.05, .11, .02), other=(.13, .22, .05), scale=2.5), material((.08, .13, .03), other=(.20, .24, .07), scale=2.5)]
    bark, ground = material((.10, .075, .05)), -7.5
    cube((-150, 0, ground - 1), (150, 250, ground), grass)
    cube((-150, 26, ground), (150, 29, ground + .03), paving), cube((-3, 0, ground), (0, 60, ground + .04), paving)

    def building(x0, x1, y, floors, wall, bay=3.6):
        top = ground + floors * 3.6 + 0.8
        cube((x0, y, ground), (x1, y + 14, top), wall)
        cube((x0 - .3, y - .3, top), (x1 + .3, y + 14.3, top + .5), stone)
        for f in range(floors):
            cube((x0, y - .10, ground + f * 3.6 - .05), (x1, y, ground + f * 3.6 + .2), stone)
            x = x0 + 1.0
            while x + 1.9 < x1:
                z = ground + f * 3.6 + 1.1
                cube((x - .1, y - .12, z - .15), (x + 2.0, y + .1, z), stone)
                cube((x, y - .04, z), (x + 1.9, y + .1, z + 1.8), stone)
                for a in (0.08, 1.0):
                    cube((x + a, y - .06, z + .08), (x + a + .82, y, z + 1.72), glass)
                x += bay
        cube((x0 + 6, y + 4, top + .5), (x0 + 11, y + 9, top + 2.5), roof)
    building(-62, -14, 58, 4, brick), building(-8, 34, 74, 5, stone, 3.2), building(38, 90, 60, 3, brick)
    rng = np.random.default_rng(5)
    for x, y, size in ((-21, 36, 4.6), (-11.5, 44, 4.0), (6.5, 40, 5.0), (17, 34, 4.2), (29, 46, 5.2), (-34, 42, 5.0), (42, 40, 4.8), (12, 62, 4.6), (-3.5, 56, 4.0)):
        cube((x - .22, y - .22, ground), (x + .22, y + .22, ground + size), bark)
        for i in range(16):
            d = rng.normal(size=3)
            d = d / np.linalg.norm(d) * rng.uniform(0.2, 0.75) * size * 0.62
            bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=5, radius=size * rng.uniform(.26, .42), location=(x + d[0], y + d[1], ground + size * 1.35 + d[2] * 0.85))
            o = bpy.context.object
            tex = bpy.data.textures.new("n", "CLOUDS")
            tex.noise_scale, tex.noise_depth = 0.45, 3
            mod = o.modifiers.new("d", "DISPLACE")
            mod.texture, mod.strength, mod.texture_coords = tex, 1.1, "GLOBAL"
            o.data.materials.append(leaves[i % 2])
    w = bpy.data.worlds.new("w")
    s.world, w.use_nodes = w, True
    t = w.node_tree
    bg = next(n for n in t.nodes if n.type == "BACKGROUND")
    co, sep, ramp = t.nodes.new("ShaderNodeTexCoord"), t.nodes.new("ShaderNodeSeparateXYZ"), t.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color, ramp.color_ramp.elements[1].color = (.86, .92, .97, 1), (.36, .58, .88, 1)
    ramp.color_ramp.elements[1].position = 0.55
    t.links.new(co.outputs["Generated"], sep.inputs[0]), t.links.new(sep.outputs[2], ramp.inputs[0]), t.links.new(ramp.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = 0.95
    sun = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN"))
    sun.data.energy, sun.data.angle, sun.data.color, sun.rotation_euler = 2.6, 0.03, (1, .93, .82), (math.radians(50), 0, math.radians(35))
    s.collection.objects.link(sun)
    # The camera matches the backdrop plane as seen from the middle of the room.
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    distance = 3.5 + 5.5
    cam.location, cam.rotation_euler = (0, 0, 1.6), (math.radians(90), 0, 0)
    cam.data.sensor_width = 36
    cam.data.lens = 36 * distance / 24
    cam.data.shift_y = ((-3.2 + 6) - 1.6) / 24
    s.collection.objects.link(cam)
    s.camera = cam
    s.render.engine = "CYCLES"
    s.cycles.samples, s.cycles.use_denoising, s.cycles.max_bounces = 48, True, 4
    s.render.resolution_x, s.render.resolution_y = 2048, 1024
    s.view_settings.view_transform = "Standard"
    s.render.filepath = path
    s.render.image_settings.file_format = "PNG"
    bpy.ops.render.render(write_still=True)


def soften(source, path):
    """Haze and a slight blur, because an eye that is adapted to the room sees outside like this."""
    image = bpy.data.images.load(source)
    w, h = image.size
    data = np.empty(w * h * 4, np.float32)
    image.pixels.foreach_get(data)
    rgb = to_linear(data.reshape(h, w, 4)[..., :3])
    offsets = np.arange(-7, 8)
    weights = np.exp(-(offsets / 2.6) ** 2 / 2)
    for axis in (0, 1):
        padded = np.pad(rgb, [(7, 7) if a == axis else (0, 0) for a in range(3)], mode="edge")
        rgb = sum(k * np.take(padded, np.arange(rgb.shape[axis]) + 7 + o, axis) for k, o in zip(weights / weights.sum(), offsets))
    grey = rgb.mean(-1, keepdims=True)
    rgb = (grey + (rgb - grey) * 0.75) * 0.80 + np.array((0.80, 0.87, 0.93)) * 0.20
    save_image(path, to_srgb(rgb))
