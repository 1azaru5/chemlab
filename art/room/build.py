"""Stages of the room build. Run through art/room/build.sh, or one at a time:

  tools/blender.sh art/room/build.py textures
  tools/blender.sh art/room/build.py outside
  tools/blender.sh art/room/build.py geometry --size=2048
  tools/blender.sh art/room/build.py bake --atlas=shell --size=2048 --samples=24 --seed=1
  tools/blender.sh art/room/build.py pano
  tools/blender.sh art/room/build.py grid --samples=512
  tools/blender.sh art/room/build.py finish --size=2048

Bakes are many short passes with different seeds that are added up in build/room, so a
bake can be stopped and continued, and never holds the measurement lock for long.
"""
import json
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import bpy
import numpy as np

import layout
import textures
from kit import ATLASES, UNLIT

WORK = os.path.join(textures.ROOT, "build", "room")
PANO_AT = (-0.35, -0.0, 1.85)
LIGHT = dict(panel=6.5, panel_color=(1.0, 0.925, 0.82), sky=5.2, sky_color=(0.80, 0.91, 1.0), sun=5.5, sun_color=(1.0, 0.90, 0.75), hood=4.0)
GRID = dict(origin=(-4.25, -3.25, 0.15), spacing=0.5, count=(18, 14, 6))
PLAIN = {"print": (0.75, 0.75, 0.72)}


def option(name, default):
    for a in sys.argv:
        if a.startswith(f"--{name}="):
            return type(default)(a.split("=", 1)[1])
    return default


def file(name):
    return os.path.join(WORK, name)


def mean_colors():
    with open(file("means.json")) as f:
        return {**json.load(f), **PLAIN}


def stage_textures():
    means = {}
    for name, rgba in textures.surfaces().items():
        means[name] = rgba[..., :3].mean((0, 1)).tolist()
        textures.save_image(file(f"tex_{name}.png"), np.dstack([textures.to_srgb(rgba[..., :3]), rgba[..., 3]]))
    json.dump(means, open(file("means.json"), "w"))
    textures.prints(file("tex_print.png"))


def stage_outside():
    if not os.path.exists(file("outside.png")):
        textures.backdrop(file("outside.png"))
    textures.soften(file("outside.png"), file("tex_backdrop.png"))


def packed_room(size):
    room = layout.build()
    density = room.pack({a: size for a in ATLASES})
    return room, density


def stage_geometry():
    """Write mesh arrays in Godot's axes (x, z, -y), with v pointing down."""
    room, density = packed_room(option("size", 2048))
    turn = np.array(((1, 0, 0), (0, 0, -1), (0, 1, 0.0)))        # row vectors: (x, y, z) -> (x, z, -y)
    groups = {}
    for q in room.patches:
        if q.node == "Sash":
            # The part of the sash rails behind the fascia is dark where it was baked. Stretching
            # the lit part over it keeps the rails lit when the sash comes down.
            q.p[q.p[:, 2] > 2.0, 2] = layout.SASH_TOP
        groups.setdefault(q.node, {}).setdefault(q.material, []).append(q)
    index, triangles = [], 0
    with open(file("mesh.bin"), "wb") as f:
        for node, surfaces in groups.items():
            for material, patches in sorted(surfaces.items()):
                p, n, uv, lm, c, t = room.merged(patches)
                uv = uv / textures.TILE.get(material, 1.0)
                uv[:, 1], lm[:, 1] = 1 - uv[:, 1], 1 - lm[:, 1]
                entry = dict(node=node, material=material, atlas=patches[0].atlas, vertices=len(p), indices=t.size, offset=f.tell())
                triangles += len(t)
                for a in (p @ turn, n @ turn, uv, lm, c):
                    f.write(np.asarray(a, "<f4").tobytes())
                f.write(np.asarray(t[:, ::-1], "<i4").tobytes())   # Godot's front faces turn clockwise
                index.append(entry)

    def point(v):
        return [round(v[0], 4), round(v[2], 4), round(-v[1], 4)]

    def box(name, lo, hi):
        a, b = point(lo), point(hi)
        return dict(name=name, center=[(x + y) / 2 for x, y in zip(a, b)], size=[abs(x - y) for x, y in zip(a, b)])
    data = dict(meshes=index, triangles=triangles, texels_per_metre=density,
                colliders=[box(*c) for c in room.colliders], areas=[box(*a) for a in room.areas],
                markers=[dict(group=g, name=n, position=point(p), facing=point(d)) for g, n, p, d in room.markers],
                pano=point(PANO_AT), room_min=[-layout.W, 0, -layout.D], room_max=[layout.W, layout.H, layout.D],
                panel_light=[LIGHT["panel"] * c for c in LIGHT["panel_color"]])
    json.dump(data, open(file("room.json"), "w"), indent=1)
    print("geometry:", triangles, "triangles,", len(index), "surfaces, texels per metre", density)


# --- the scene that Cycles sees ----------------------------------------------------------
def material(emission=0.0):
    m = bpy.data.materials.new("surface")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    out, color = t.nodes.new("ShaderNodeOutputMaterial"), t.nodes.new("ShaderNodeVertexColor")
    color.layer_name = "Col"
    shader = t.nodes.new("ShaderNodeEmission" if emission else "ShaderNodeBsdfDiffuse")
    if emission:
        shader.inputs["Strength"].default_value = emission
    t.links.new(color.outputs[0], shader.inputs["Color"])
    t.links.new(shader.outputs[0], out.inputs[0])
    return m


def mesh_object(name, p, uv, colors, tris, m):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], tris.tolist())
    layer = me.uv_layers.new(name="LM")
    layer.data.foreach_set("uv", uv[tris.ravel()].astype(np.float32).ravel())
    c = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    c.data.foreach_set("color", colors.astype(np.float32).ravel())
    me.materials.append(m)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def area(name, location, rotation, w, h, radiance, color):
    d = bpy.data.lights.new(name, "AREA")
    d.shape, d.size, d.size_y, d.color = "RECTANGLE", w, h, color
    d.energy = radiance * math.pi * w * h
    ob = bpy.data.objects.new(name, d)
    ob.location, ob.rotation_euler = location, rotation
    ob.visible_camera = False
    bpy.context.scene.collection.objects.link(ob)


def cycles_scene(size, samples, seed):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    room, _ = packed_room(size)
    means = mean_colors()
    plain = material()
    objects = {}
    for atlas in ATLASES:
        group = [q for q in room.patches if q.atlas == atlas and q.material not in UNLIT]
        p, n, uv, lm, c, t = room.merged(group)
        tint = np.concatenate([np.tile(means.get(q.material, (1, 1, 1)), (len(q.p), 1)) for q in group])
        c = c.copy()
        c[:, :3] *= tint
        objects[atlas] = mesh_object(atlas, p, lm, c, t, plain)
    # The lamp panels only show in the panorama. The area lights below do the lighting.
    group = [q for q in room.patches if q.material == "panel"]
    p, n, uv, lm, c, t = room.merged(group)
    c = c * np.array((*LIGHT["panel_color"], 1))
    objects["panel"] = mesh_object("panel", p, lm, c, t, material(LIGHT["panel"]))
    objects["panel"].visible_diffuse = objects["panel"].visible_shadow = False
    s = bpy.context.scene
    for x, y in layout.PANELS:
        area("panel", (x, y, layout.H + 0.006), (0, 0, 0), 1.18, 0.58, LIGHT["panel"], LIGHT["panel_color"])
    for a, b in layout.WINDOWS:
        area("sky", ((a + b) / 2, layout.D + layout.REVEAL + 0.02, (layout.SILL + layout.HEAD) / 2), (math.radians(-90), 0, 0),
             b - a, layout.HEAD - layout.SILL, LIGHT["sky"], LIGHT["sky_color"])
    area("hood", (-layout.W + layout.HOOD_D - 0.355, layout.HOOD_Y, 2.066), (0, 0, 0), 0.13, 0.80, LIGHT["hood"], (1, 0.96, 0.9))
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.data.angle, sun.data.color = LIGHT["sun"], math.radians(2.5), LIGHT["sun_color"]
    direction = np.array((-0.42, -0.72, -0.56))
    from mathutils import Vector
    sun.rotation_euler = Vector(direction).to_track_quat("-Z", "Y").to_euler()
    s.collection.objects.link(sun)
    s.render.engine = "CYCLES"
    c = s.cycles
    c.device, c.samples, c.seed = "CPU", samples, seed
    c.max_bounces = c.diffuse_bounces = 10
    c.sample_clamp_indirect, c.use_adaptive_sampling, c.use_denoising = 6.0, False, False
    c.caustics_reflective = c.caustics_refractive = False
    s.render.threads_mode, s.render.threads = "FIXED", 4
    s.render.bake.margin, s.render.bake.margin_type = 2, "EXTEND"
    s.render.bake.use_pass_direct = s.render.bake.use_pass_indirect = True
    s.render.bake.use_pass_color = False
    return room, objects


def bake(ob, width, height):
    image = bpy.data.images.new("bake", width, height, alpha=False, float_buffer=True)
    image.colorspace_settings.name = "Non-Color"
    t = ob.data.materials[0].node_tree
    node = t.nodes.new("ShaderNodeTexImage")
    node.image = image
    t.nodes.active = node
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT"})
    data = np.empty(width * height * 4, np.float32)
    image.pixels.foreach_get(data)
    return data.reshape(height, width, 4)[..., :3].copy()


def stage_bake():
    size, samples, seed, atlas = option("size", 512), option("samples", 24), option("seed", 1), option("atlas", "shell")
    path = file(f"sum_{atlas}_{size}.npz")
    total, count, seeds = 0.0, 0, []
    if os.path.exists(path) and not option("fresh", 0):
        old = np.load(path)
        total, count, seeds = old["total"], int(old["count"]), old["seeds"].tolist()
    if seed in seeds:
        print("bake: pass", seed, "is already there")
        return
    start = time.time()
    _, objects = cycles_scene(size, samples, seed)
    light = bake(objects[atlas], size, size)
    np.savez(path + ".part.npz", total=(total + light.astype(np.float64) * samples).astype(np.float32), count=count + samples,
             seeds=seeds + [seed])
    os.replace(path + ".part.npz", path)
    print(f"bake: {atlas} {size} pass {seed}, {count + samples} samples so far, {time.time() - start:.0f} s, mean {light.mean():.3f}")


def blur_fill(light, valid, steps=24):
    """Grow lit texels into the ones that are hidden inside furniture or between charts."""
    light, known = np.where(valid[..., None], light, 0), valid.astype(np.float32)
    for _ in range(steps):
        a, k = np.zeros_like(light), np.zeros_like(known)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            a += np.roll(light * known[..., None], (dy, dx), (0, 1))
            k += np.roll(known, (dy, dx), (0, 1))
        new = (known == 0) & (k > 0)
        light[new] = a[new] / k[new][:, None]
        known[new] = 1
    light[known == 0] = light[valid].mean(0)
    return light


def denoise(light, name):
    """Run Blender's denoiser on an array through the compositor."""
    h, w = light.shape[:2]
    source, result = file(f"{name}_noisy.exr"), file(f"{name}_clean.exr")
    textures.save_image(source, light, True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine, s.cycles.samples = "CYCLES", 1
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    s.collection.objects.link(cam)
    s.camera = cam
    s.render.resolution_x, s.render.resolution_y = w, h
    group = bpy.data.node_groups.new("denoise", "CompositorNodeTree")
    group.interface.new_socket("Image", in_out="OUTPUT", socket_type="NodeSocketColor")
    image, clean, out = (group.nodes.new(k) for k in ("CompositorNodeImage", "CompositorNodeDenoise", "NodeGroupOutput"))
    image.image = bpy.data.images.load(source)
    if "HDR" in clean.inputs:
        clean.inputs["HDR"].default_value = True
    group.links.new(image.outputs["Image"], clean.inputs["Image"])
    group.links.new(clean.outputs[0], out.inputs[0])
    s.compositing_node_group = group
    s.render.use_compositing = True
    s.view_settings.view_transform = "Standard"
    s.render.image_settings.file_format = "OPEN_EXR"
    s.render.image_settings.color_depth = "32"
    s.render.filepath = result
    bpy.ops.render.render(write_still=True)
    return load(result)


def smooth_grain(light, reach=4, contrast=0.14):
    """Even out the faint grain that the denoiser takes for texture. Shadow edges are kept."""
    level = np.log(np.maximum(light.mean(-1), 1e-4))
    total, weight = np.zeros_like(light), np.zeros_like(level)
    for dy in range(-reach, reach + 1):
        for dx in range(-reach, reach + 1):
            near = np.roll(level, (dy, dx), (0, 1))
            w = np.exp(-((near - level) / contrast) ** 2 / 2 - (dx * dx + dy * dy) / (2 * 2.0 ** 2)).astype(np.float32)
            total += np.roll(light, (dy, dx), (0, 1)) * w[..., None]
            weight += w
    return total / weight[..., None]


def load(path):
    image = bpy.data.images.load(path)
    w, h = image.size
    data = np.empty(w * h * 4, np.float32)
    image.pixels.foreach_get(data)
    bpy.data.images.remove(image)
    return data.reshape(h, w, 4)[..., :3].copy()


def stage_finish():
    size = option("size", 512)
    for atlas in ATLASES:
        old = np.load(file(f"sum_{atlas}_{size}.npz"))
        light = old["total"] / int(old["count"])
        # Texels sealed inside furniture receive nothing at all. They are not shadows.
        valid = light.max(-1) > 0.0035
        light = blur_fill(light, valid)
        clean = denoise(light, atlas)
        error = abs(float(clean.mean()) / float(light.mean()) - 1)
        assert error < 0.05, f"the denoiser changed the mean light of {atlas} by {error:.1%}"
        clean = smooth_grain(clean)
        textures.save_image(file(f"light_{atlas}.exr"), np.maximum(clean, 0), True)
        print(f"finish: {atlas}, {int(old['count'])} samples, {valid.mean():.0%} lit, brightest {clean.max():.2f}, median {np.median(clean[valid]):.3f}")


def stage_pano():
    _, objects = cycles_scene(512, option("samples", 128), 3)
    s = bpy.context.scene
    # The view outside, as the camera sees it.
    room = layout.build()
    q = next(q for q in room.patches if q.material == "backdrop")
    ob = mesh_object("backdrop", q.p, q.uv, np.ones((4, 4)), q.tris, material(1.9))
    t = ob.data.materials[0].node_tree
    tex = t.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(file("tex_backdrop.png"))
    t.links.new(tex.outputs[0], next(n for n in t.nodes if n.type == "EMISSION").inputs["Color"])
    ob.visible_diffuse = ob.visible_shadow = False
    cam = bpy.data.objects.new("pano", bpy.data.cameras.new("pano"))
    cam.data.type = "PANO"
    cam.data.panorama_type = "EQUIRECTANGULAR"
    cam.location, cam.rotation_euler = PANO_AT, (math.radians(90), 0, 0)
    s.collection.objects.link(cam)
    s.camera = cam
    s.cycles.use_denoising = True
    s.render.resolution_x, s.render.resolution_y = 1024, 512
    s.render.image_settings.file_format, s.render.image_settings.color_depth = "OPEN_EXR", "32"
    s.render.filepath = file("pano_raw.exr")
    bpy.ops.render.render(write_still=True)
    # Godot's sky mapping starts at -Z, Blender's has it in the middle.
    pano = np.roll(load(file("pano_raw.exr")), 512, axis=1)
    textures.save_image(file("pano.exr"), np.clip(pano, 0, 24), True)
    print("pano: mean", pano.mean((0, 1)))


def stage_grid():
    """Light arriving at a coarse grid of points, from six directions each."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    _, objects = cycles_scene(512, option("samples", 256), 5)
    nx, ny, nz = GRID["count"]
    o, step = np.array(GRID["origin"]), GRID["spacing"]
    # Godot order: x fastest, then y (up), then z (which is -y here).
    points = np.array([(o[0] + i * step, -o[1] - k * step, o[2] + j * step) for k in range(ny) for j in range(nz) for i in range(nx)])
    # Godot directions +x -x +y -y +z -z, written in Blender axes.
    axes = np.array(((1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1), (0, -1, 0), (0, 1, 0)), float)
    graph = bpy.context.evaluated_depsgraph_get()
    trees = [BVHTree.FromObject(objects[a], graph) for a in ATLASES]
    rays = np.random.default_rng(3).normal(size=(48, 3))
    rays /= np.linalg.norm(rays, axis=1, keepdims=True)
    buried = np.zeros(len(points), bool)
    for i, p in enumerate(points):
        back = 0
        for r in rays:
            hits = [h for h in (t.ray_cast(Vector(p), Vector(r)) for t in trees) if h[0] is not None]
            if hits:
                h = min(hits, key=lambda h: h[3])
                back += h[1].dot(Vector(r)) > 0
        buried[i] = back > 12
    width, height = nx * 6, ny * nz
    p, uv, tris = [], [], []
    for i, point in enumerate(points):
        for k, d in enumerate(axes):
            u = np.roll(np.abs(d), 1)
            v = np.cross(d, u)
            m, b = point + d * 0.012, len(p)
            p += [m + (-u - v) * .004, m + (u - v) * .004, m + (u + v) * .004, m + (-u + v) * .004]
            x, y = (i % nx) * 6 + k, i // nx
            uv += [(x / width, y / height), ((x + 1) / width, y / height), ((x + 1) / width, (y + 1) / height), (x / width, (y + 1) / height)]
            tris += [(b, b + 1, b + 2), (b, b + 2, b + 3)]
    m = material()
    ob = mesh_object("grid", np.array(p), np.array(uv), np.ones((len(p), 4)) * 0.5, np.array(tris), m)
    ob.visible_diffuse = ob.visible_shadow = False
    bpy.context.scene.render.bake.margin = 0
    light = bake(ob, width, height).reshape(ny, nz, nx, 6, 3)
    known = ~buried.reshape(ny, nz, nx)
    print(f"grid: {buried.sum()} of {len(points)} points are inside furniture")
    while not known.all():
        a, n = np.zeros_like(light), np.zeros(known.shape)
        for axis in range(3):
            for way in (1, -1):
                k = np.roll(known, way, axis)
                edge = [slice(None)] * 3
                edge[axis] = 0 if way == 1 else -1
                k[tuple(edge)] = False
                a += np.roll(light, way, axis) * k[..., None, None]
                n += k
        new = ~known & (n > 0)
        light[new] = a[new] / n[new][:, None, None]
        known |= new
    np.asarray(light, "<f4").tofile(file("grid.bin"))
    json.dump(dict(origin=[o[0], o[2], o[1]], spacing=step, count=[nx, nz, ny]), open(file("grid.json"), "w"))
    print("grid: mean", light.mean((0, 1, 2, 3)), "darkest point", light.mean((3, 4)).min(), "brightest", light.mean((3, 4)).max())


if __name__ == "__main__":
    os.makedirs(WORK, exist_ok=True)
    stage = sys.argv[sys.argv.index("--") + 1]
    globals()["stage_" + stage]()
