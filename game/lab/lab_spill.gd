class_name LabSpill
extends StaticBody3D
## A puddle on a bench or the floor that the student can wipe up.

var apparatus := 0           # id of what it came from
var volume_mL := 0.0
var puddle := Spill.new()
var _shape := CylinderShape3D.new()


func _init() -> void:
	collision_layer = LabItem.LAYER
	collision_mask = 0
	add_child(puddle)
	var node := CollisionShape3D.new()
	_shape.height = 0.004
	node.shape = _shape
	add_child(node)


func add(volume: float, color: Color, cloud: Color) -> void:
	volume_mL += volume
	puddle.set_spill(volume_mL, color, cloud)
	_shape.radius = clampf(sqrt(volume_mL * 1e-6 / (Spill.DEPTH_M * PI)), 0.04, 0.4)
