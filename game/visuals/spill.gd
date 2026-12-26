class_name Spill
extends Node3D
## A puddle of spilled liquid or scattered solid. Place it on the surface it lies on.

## Depth of a free puddle of water, which sets how far a volume spreads.
const DEPTH_M := 0.003

var _mesh: MeshInstance3D
var _look: ShaderMaterial
var _grown := 0.0


func _init() -> void:
	_look = VisualLibrary.material(&"puddle", -2)
	_look.set_shader_parameter(&"grown", 0.0)
	_mesh = VisualLibrary.instance(VisualLibrary.flat_square(), _look, self, "Puddle")
	_mesh.position.y = 0.0008
	set_process(false)


func _ready() -> void:
	_look.set_shader_parameter(&"seed", fposmod(global_position.x * 37.0 + global_position.z * 91.0, 50.0))


## `color` is a liquid colour as in state(). `cloud` is the sRGB colour of solid in it and, in
## `a`, how much that hides. `dry` draws scattered solid instead of a puddle.
func set_spill(volume_mL: float, color: Color, cloud: Color = Color(1, 1, 1, 0), dry: bool = false) -> void:
	var radius := sqrt(maxf(volume_mL, 0.05) * 1e-6 / (DEPTH_M * PI)) / 0.72
	_look.set_shader_parameter(&"radius", radius)
	_look.set_shader_parameter(&"stain", VisualLibrary.stain(color))
	_look.set_shader_parameter(&"cover", Vector4(cloud.r, cloud.g, cloud.b, cloud.a))
	_look.set_shader_parameter(&"dry", float(dry))
	_mesh.custom_aabb = AABB(Vector3(-radius * 1.3, -0.01, -radius * 1.3), Vector3(radius * 2.6, 0.02, radius * 2.6))
	set_process(_grown < 1.0)


func set_light(color: Color) -> void:
	_mesh.set_instance_shader_parameter(&"tint", VisualLibrary.light(color))


func _process(delta: float) -> void:
	_grown = move_toward(_grown, 1.0, delta * (0.4 + 3.0 * (1.0 - _grown)))
	_look.set_shader_parameter(&"grown", _grown)
	if _grown >= 1.0:
		set_process(false)
