class_name ExtinguisherCloud
extends Node3D
## The cold white cloud from the carbon dioxide extinguisher. Keep one and use it again.

const LASTS_S := 1.5
const HANGS_S := 1.1               # as LIFE in spray.gdshader
const PUFFS := 48

var _cloud := MultiMeshInstance3D.new()
var _look: ShaderMaterial
var _clock := 0.0


func _init() -> void:
	top_level = true
	_look = VisualLibrary.material(&"spray", 4)
	_look.set_shader_parameter(&"lasts", LASTS_S)
	_cloud.multimesh = VisualLibrary.swarm(PUFFS)
	_cloud.material_override = _look
	_cloud.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_cloud.custom_aabb = AABB(Vector3.ONE * -3.0, Vector3.ONE * 6.0)
	_cloud.visible = false
	add_child(_cloud)
	set_process(false)


func spray(from: Vector3, to: Vector3) -> void:
	global_position = from
	_look.set_shader_parameter(&"from", from)
	_look.set_shader_parameter(&"to", to)
	_clock = 0.0
	_look.set_shader_parameter(&"clock", _clock)
	_cloud.visible = true
	set_process(true)


func set_light(color: Color) -> void:
	_cloud.set_instance_shader_parameter(&"tint", VisualLibrary.light(color))


func is_spraying() -> bool:
	return _cloud.visible


func _process(delta: float) -> void:
	_clock += delta
	_look.set_shader_parameter(&"clock", _clock)
	if _clock > LASTS_S + HANGS_S:
		_cloud.visible = false
		set_process(false)
