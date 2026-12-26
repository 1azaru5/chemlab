class_name ReagentShelf
extends Node3D
## A group of Reagent bottles standing on shelves, drawn together with MultiMeshes: about ten
## draw calls for all of them. Make one for each wall. A bottle that is taken into the hand is
## hidden here and drawn with an ApparatusView instead.

const MODEL := "res://assets/apparatus/reagent_bottle.glb"
const FILL_M := 0.108          # full to just below the shoulder
const NEAR_M := 2.6            # beyond this distance from the bottles the simple model is drawn

var _bottles: Array[Dictionary] = []
var _groups: Array[Dictionary] = []   # multimesh, members (index of bottle), offset


## Each bottle: `transform` (global Transform3D of its base), `label` (String), `color` (Color as
## in reagents()), `solid` (bool) and `light` (Color from LabRoom.light_at).
func set_bottles(bottles: Array[Dictionary]) -> void:
	for child: Node in get_children():
		child.queue_free()
	_groups.clear()
	_bottles = bottles
	if bottles.is_empty():
		return
	var middle := Vector3.ZERO
	for bottle: Dictionary in bottles:
		middle += (bottle.transform as Transform3D).origin / bottles.size()
	global_transform = Transform3D(Basis.IDENTITY, middle)
	var model := (load(MODEL) as PackedScene).instantiate() as Node3D
	var liquids := range(bottles.size()).filter(func(i: int) -> bool: return not bottles[i].solid)
	var solids := range(bottles.size()).filter(func(i: int) -> bool: return bottles[i].solid)
	var all := range(bottles.size())
	for near: bool in [true, false]:
		_add(model, "near" if near else "far", all, near, null)
		if near:
			_add(model, "stopper", all, near, null)
			_add(model, "label_surface", all, near, LabelAtlas.shared(get_tree()).look())
		var liquid := "liquid" if near else "liquid_far"
		var line := VisualLibrary.inner_line(&"reagent_bottle", model.get_node("liquid") as MeshInstance3D)
		var cone := VisualLibrary.cone_between(line, 0.0, FILL_M)
		for look: Array in [[liquids, &"shelf_liquid"], [solids, &"shelf_solid"]]:
			var material := VisualLibrary.material(look[1])
			material.set_shader_parameter(&"cone", cone)
			_add(model, liquid, look[0], near, material)
	var shadow := VisualLibrary.material(&"shadow", -2)
	shadow.set_shader_parameter(&"footprint", Vector2.ONE * 0.042)
	shadow.set_shader_parameter(&"spread", 0.03)
	shadow.set_shader_parameter(&"strength", 0.45)
	_add_mesh(VisualLibrary.flat_square(), Transform3D(Basis.IDENTITY, Vector3(0.0, 0.0004, 0.0)), all, true, shadow, "shadow")
	var top := VisualLibrary.material(&"surface")
	var line_near := VisualLibrary.inner_line(&"reagent_bottle", model.get_node("liquid") as MeshInstance3D)
	top.set_shader_parameter(&"top", FILL_M)
	top.set_shader_parameter(&"radius", VisualLibrary.radius_at(line_near, FILL_M))
	_add_mesh(VisualLibrary.disc(), (model.get_node("liquid") as Node3D).transform, liquids, true, top, "surface")
	model.free()


## Hides or shows one bottle, by its place in the Array given to set_bottles.
func set_present(index: int, present: bool) -> void:
	for group: Dictionary in _groups:
		var at: int = (group.members as Array).find(index)
		if at >= 0:
			(group.multimesh as MultiMesh).set_instance_transform(at, _place(index, group.offset, present))


func _add(model: Node3D, part: String, members: Array, near: bool, look: Material) -> void:
	var source := model.get_node(part) as MeshInstance3D
	_add_mesh(source.mesh, source.transform, members, near, look, part)


func _add_mesh(mesh: Mesh, offset: Transform3D, members: Array, near: bool, look: Material, part: String) -> void:
	if members.is_empty():
		return
	var many := MultiMesh.new()
	many.transform_format = MultiMesh.TRANSFORM_3D
	many.use_colors = true
	many.use_custom_data = true
	many.mesh = mesh
	many.instance_count = members.size()
	for i: int in members.size():
		var bottle := _bottles[members[i]]
		many.set_instance_transform(i, _place(members[i], offset, true))
		var light := VisualLibrary.light(bottle.light)
		many.set_instance_color(i, Color(light.x, light.y, light.z))
		var data := Vector4.ZERO
		if part == "label_surface":
			data = LabelAtlas.shared(get_tree()).cell(bottle.label)
		elif bottle.solid:
			data = Vector4(bottle.color.r, bottle.color.g, bottle.color.b, FILL_M * 0.85)
		else:
			var per_cm := VisualLibrary.absorption(bottle.color) * 0.01
			data = Vector4(per_cm.x, per_cm.y, per_cm.z, FILL_M)
		many.set_instance_custom_data(i, Color(data.x, data.y, data.z, data.w))
	var node := MultiMeshInstance3D.new()
	node.name = ("Near_" if near else "Far_") + part
	node.multimesh = many
	node.material_override = look
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	if near:
		node.visibility_range_end = NEAR_M
	else:
		node.visibility_range_begin = NEAR_M
	node.set_instance_shader_parameter(&"tint", Vector4(1.0, 1.0, 1.0, 0.0))
	add_child(node)
	_groups.append({"multimesh": many, "members": members, "offset": offset})


func _place(index: int, offset: Transform3D, present: bool) -> Transform3D:
	var there := global_transform.affine_inverse() * (_bottles[index].transform as Transform3D) * offset
	return there if present else Transform3D(Basis.from_scale(Vector3.ONE * 1e-6), there.origin)
