class_name PourStream
extends Node3D
## Liquid pouring through the air between two points, for example from a beaker's spout to the
## surface of another Container's Contents. Keep one and use it again.

var _mesh: MeshInstance3D
var _look: ShaderMaterial
var _start := 0.0
var _reach := 0.0
var _on := false


func _init() -> void:
	top_level = true
	_look = VisualLibrary.material(&"stream", 2)
	_mesh = VisualLibrary.instance(VisualLibrary.tube(), _look, self, "Stream")
	_mesh.custom_aabb = AABB(Vector3(-0.6, -1.2, -0.6), Vector3(1.2, 1.5, 1.2))
	_mesh.visible = false
	set_process(false)


## Call when the pour begins and whenever a point or the flow changes. `cloud` is the colour of
## what floats in the liquid, with the share it hides in `a`.
func pour(from: Vector3, to: Vector3, mL_per_s: float, color: Color, cloud: Color = Color(1, 1, 1, 0)) -> void:
	global_position = from
	_look.set_shader_parameter(&"from", from)
	_look.set_shader_parameter(&"to", to)
	_look.set_shader_parameter(&"flow", maxf(mL_per_s, 0.5))
	_look.set_shader_parameter(&"stain", VisualLibrary.stain(color))
	_look.set_shader_parameter(&"cover", Vector4(cloud.r, cloud.g, cloud.b, cloud.a))
	if not _on:
		_on = true
		_start = 0.0
		_reach = 0.0
		_mesh.visible = true
		set_process(true)
		_show_ends()


## Ends the pour. The last of the liquid still falls.
func stop() -> void:
	if _on:
		_on = false
		set_process(true)


func set_light(color: Color) -> void:
	_mesh.set_instance_shader_parameter(&"tint", VisualLibrary.light(color))


func is_pouring() -> bool:
	return _mesh.visible


func _process(delta: float) -> void:
	_reach = minf(_reach + delta * 6.0, 1.0)
	if not _on:
		_start += delta * 6.0
		if _start >= 1.0:
			_mesh.visible = false
	_show_ends()
	if not _mesh.visible or (_on and _reach >= 1.0):
		set_process(false)


func _show_ends() -> void:
	_look.set_shader_parameter(&"reach", _reach)
	_look.set_shader_parameter(&"start", _start)
