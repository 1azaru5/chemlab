"""Generate the Apparatus models from data/apparatus.json.

tools/blender.sh art/apparatus/build.py [id ...]     no ids builds everything
Writes game/assets/apparatus/<id>.glb, marks.png and materials/*.tres.
"""
import json
import os
import sys

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")]
import common
import equipment
import glassware

IMPORT = """[remap]

importer="{importer}"

[deps]

source_file="res://assets/apparatus/{file}"

[params]

{params}
"""
SCENE = """nodes/root_type="Node3D"
nodes/root_name="{id}"
meshes/ensure_tangents=false
meshes/generate_lods=false
meshes/create_shadow_meshes=false
meshes/light_baking=0
animation/import=false
import_script/path="res://assets/apparatus/import_apparatus.gd\""""
PICTURE = """compress/mode=0
mipmaps/generate=true
process/fix_alpha_border=false
detect_3d/compress_to=0"""


def settings(file, importer, params):
    """Import settings, written once. Godot fills in the rest and keeps the file."""
    path = os.path.join(common.OUT, file + ".import")
    if not os.path.exists(path):
        with open(path, "w") as f:
            f.write(IMPORT.format(importer=importer, file=file, params=params))


def main():
    wanted = sys.argv[sys.argv.index("--") + 1:]
    with open(os.path.join(common.ROOT, "data", "apparatus.json")) as f:
        specs = json.load(f)["apparatus"]
    shapes = {**glassware.BUILD, **equipment.BUILD}
    missing = [s["shape"] for s in specs if s["shape"] not in shapes]
    if missing:
        raise SystemExit(f"no model for the shapes {missing}")
    os.makedirs(common.OUT, exist_ok=True)
    atlas = common.Atlas()

    def make(spec, near):
        m = common.Model(spec, atlas, near)
        m.marks = shapes[spec["shape"]](m)
        return m
    for spec in specs:                               # first pass: collect every word to print
        make(spec, True), make(spec, False)
    atlas.draw(os.path.join(common.OUT, "marks.png"))
    settings("marks.png", "texture", PICTURE)
    common.write_materials(os.path.join(common.OUT, "materials"))
    print(f"{'model':18} {'near':>5} {'far':>5}  parts")
    for spec in specs:
        if wanted and spec["id"] not in wanted:
            continue
        near, far = make(spec, True), make(spec, False)
        common.export(near, far, os.path.join(common.OUT, spec["id"] + ".glb"))
        settings(spec["id"] + ".glb", "scene", SCENE.format(id=spec["id"]))
        extra = {k: p.triangles() for k, p in near.parts.items() if k != "near"}
        print(f"{spec['id']:18} {near.parts['near'].triangles() + sum(extra.values()):5} {far.parts['far'].triangles():5}  {extra}")


main()
