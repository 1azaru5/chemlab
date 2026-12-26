class_name LabSpot
extends StaticBody3D
## A place in the room that the student can use: a bottle on its shelf, the cabinet, a sink, a hook.

var kind := &""        # bottle, cabinet, sink, hook, eyewash, extinguisher, hood, sash, periodic_table, whiteboard
var value := ""        # which Reagent, or which protective equipment
var title := ""


static func make(parent: Node, new_kind: StringName, new_value: String, new_title: String, at: Transform3D, size: Vector3) -> LabSpot:
	var spot := LabSpot.new()
	spot.kind = new_kind
	spot.value = new_value
	spot.title = new_title
	spot.name = "Spot_%s_%s" % [new_kind, new_value]
	spot.collision_layer = LabItem.LAYER
	spot.collision_mask = 0
	var node := CollisionShape3D.new()
	var box := BoxShape3D.new()
	box.size = size
	node.shape = box
	spot.add_child(node)
	parent.add_child(spot)
	spot.global_transform = at
	return spot


func set_reachable(on: bool) -> void:
	collision_layer = LabItem.LAYER if on else 0
