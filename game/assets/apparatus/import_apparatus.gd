@tool
extends EditorScenePostImport
## Finishes an Apparatus model on import: gives every surface the shared material of its role,
## and shows "near" up to 3 m from the camera and "far" beyond that.

const MATERIALS := "res://assets/apparatus/materials/%s.tres"
const SWITCH_AT := 3.0
## Shown at any distance, together with either version, because their absence would be seen.
const ALWAYS: Array[StringName] = [&"lid", &"electrode"]


func _post_import(scene: Node) -> Object:
	_lift(scene)
	_finish(scene, scene.has_node("far"))
	return scene


## The file holds one node named like the model. Its children belong directly under the scene.
func _lift(scene: Node) -> void:
	var inner := scene.get_child(0)
	for child in inner.get_children():
		_disown(child)
		inner.remove_child(child)
		scene.add_child(child)
		_own(child, scene)
	scene.remove_child(inner)
	inner.free()


func _disown(node: Node) -> void:
	node.owner = null
	for child in node.get_children():
		_disown(child)


func _own(node: Node, scene: Node) -> void:
	node.owner = scene
	for child in node.get_children():
		_own(child, scene)


func _finish(node: Node, has_far: bool) -> void:
	var instance := node as MeshInstance3D
	if instance != null:
		instance.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		instance.gi_mode = GeometryInstance3D.GI_MODE_DISABLED
		for surface in instance.mesh.get_surface_count():
			var role := instance.mesh.surface_get_material(surface).resource_name
			instance.mesh.surface_set_material(surface, load(MATERIALS % role) as Material)
		if instance.name in [&"far", &"liquid_far"]:
			instance.visibility_range_begin = SWITCH_AT
		elif has_far and instance.name not in ALWAYS:
			instance.visibility_range_end = SWITCH_AT
		# The game fills Containers, so a new one starts empty.
		if instance.name in [&"liquid", &"liquid_far"]:
			instance.visible = false
	for child in node.get_children():
		_finish(child, has_far)
