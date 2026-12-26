"""Render contact sheets of the finished models, to judge them by eye.

tools/blender.sh art/apparatus/sheet.py <name> <columns> <id[:part=value...]> ...
An id may carry options: id:far shows the simple version, id:turn=30 turns it, id:tilt=20 sets how
far the camera looks down, id:zoom=x,y,z,size frames size mm around that point (Godot axes, mm),
id:fill=0.5 fills it to that share of its capacity, id:fill=mark fills it to its last mark.
Writes art/apparatus/sheets/<name>.png.
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import common

CELL = 1.0


def main():
    name, columns, *items = sys.argv[sys.argv.index("--") + 1:]
    columns = int(columns)
    with open(os.path.join(common.ROOT, "data", "apparatus.json")) as f:
        specs = {a["id"]: a for a in json.load(f)["apparatus"]}
    common.clear()
    scene = bpy.context.scene
    marks = bpy.data.images.load(os.path.join(common.OUT, "marks.png"))
    show = {m: common.blender_material(m, marks) for m in common.MATERIALS}
    for index, item in enumerate(items):
        ident, *rest = item.split(":")
        options = dict(o.split("=") if "=" in o else (o, "1") for o in rest)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(common.OUT, ident + ".glb"))
        new = [o for o in bpy.data.objects if o not in before]
        root = next(o for o in new if o.parent is None)
        hide = "near" if "far" in options else "far"
        for o in list(new):
            if o.type != "MESH":
                continue
            base = o.name.split(".")[0]
            for slot in o.material_slots:
                slot.material = show[slot.material.name.split(".")[0]]
            if base == hide or ("far" in options and base != "far") or base == "liquid_far" or (base == "liquid" and "fill" not in options):
                new.remove(o)
                bpy.data.objects.remove(o)
            elif base == "liquid":
                s = specs[ident]
                profile = common.Profile(s["inner_profile_mm"])
                level = s["graduations"]["marks_mm"][-1][1] if options["fill"] == "mark" else profile.height(float(options["fill"]) * s["capacity_mL"])
                b = bmesh.new()
                b.from_mesh(o.data)
                cut = bmesh.ops.bisect_plane(b, geom=b.verts[:] + b.edges[:] + b.faces[:], plane_co=(0, 0, level / 1000), plane_no=(0, 0, 1), clear_outer=True)
                bmesh.ops.contextual_create(b, geom=[e for e in cut["geom_cut"] if isinstance(e, bmesh.types.BMEdge)])
                b.to_mesh(o.data)
        bpy.context.view_layer.update()
        turn = Matrix.Rotation(math.radians(float(options.get("tilt", 12))), 4, "X") @ Matrix.Rotation(math.radians(float(options.get("turn", 25))), 4, "Z")
        points = [turn @ o.matrix_world @ v.co for o in new if o.type == "MESH" for v in o.data.vertices]
        if "zoom" in options:
            x, y, z, size = (float(v) / 1000 for v in options["zoom"].split(","))
            center = turn @ Vector((x, -z, y))
        else:
            lo, hi = (Vector(f(p[k] for p in points) for k in range(3)) for f in (min, max))
            center, size = (lo + hi) / 2, max(hi.x - lo.x, hi.z - lo.z)
        k = CELL * .86 / size
        column, row = index % columns, index // columns
        place = Vector((column * CELL, 0, -row * CELL * 1.0))
        root.matrix_world = Matrix.Translation(place) @ Matrix.Scale(k, 4) @ Matrix.Translation(-center) @ turn
        c = bpy.data.curves.new("t", "FONT")
        c.body, c.size, c.align_x = item[:46], .038, "CENTER"
        t = bpy.data.objects.new("t", c)
        t.matrix_world = Matrix.Translation(place + Vector((0, -1.6, -.492))) @ Matrix.Rotation(math.pi / 2, 4, "X")
        scene.collection.objects.link(t)
    rows = math.ceil(len(items) / columns)
    # A light grey room with windows at the left and lamps above, so that glass has something to reflect.
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 3, 0), rotation=(math.pi / 2, 0, 0))
    wall = bpy.data.materials.new("wall")
    wall.use_nodes = True
    node = next(n for n in wall.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    node.inputs["Base Color"].default_value = (.36, .38, .41, 1)
    node.inputs["Roughness"].default_value = 1
    bpy.context.object.data.materials.append(wall)
    middle = Vector(((columns - 1) / 2 * CELL, 0, -(rows - 1) / 2 * CELL))

    def lamp(where, size, power):
        data = bpy.data.lights.new("l", "AREA")
        data.shape, data.size, data.size_y, data.energy = "RECTANGLE", *size, power
        ob = bpy.data.objects.new("l", data)
        ob.location = middle + Vector(where)
        ob.rotation_euler = (middle - ob.location).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(ob)
    lamp((-7, -5, 3), (2.5, 5), 700)
    lamp((3, -5, 8), (7, 1.2), 500)
    lamp((8, -7, 0), (1, 6), 200)
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    next(n for n in world.node_tree.nodes if n.type == "BACKGROUND").inputs[0].default_value = (.42, .45, .5, 1)
    scene.world = world
    camera = bpy.data.objects.new("c", bpy.data.cameras.new("c"))
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = max(columns, rows) * CELL
    camera.matrix_world = Matrix.Translation(middle + Vector((0, -12, 0))) @ Matrix.Rotation(math.pi / 2, 4, "X")
    scene.collection.objects.link(camera)
    scene.camera = camera
    r = scene.render
    r.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 14, True
    scene.cycles.max_bounces, scene.cycles.transmission_bounces, scene.cycles.transparent_max_bounces = 14, 14, 24
    pixels = 360 if len(items) > 6 else 560
    r.resolution_x, r.resolution_y = columns * pixels, rows * pixels
    scene.view_settings.view_transform = "Standard"
    os.makedirs(os.path.join(HERE, "sheets"), exist_ok=True)
    r.image_settings.file_format, r.filepath = "PNG", os.path.join(HERE, "sheets", name + ".png")
    bpy.ops.render.render(write_still=True)


main()
