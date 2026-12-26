class_name LabRoom
extends Node3D
## The laboratory. Built by art/room/build.sh: do not edit room.tscn by hand.

## Height of the opening under the sash in its working position, in metres.
const SASH_OPENING := 0.43

@export var light_grid: RoomLightGrid

@onready var _hood_shape: CollisionShape3D = $FumeHoodArea/Shape
@onready var _sash: Node3D = $Model/Sash
@onready var _sash_glass: Node3D = $Model/SashGlass


## Average baked light at a world position. Multiply it into the colour of a moving object.
func light_at(world_position: Vector3) -> Color:
	return light_grid.sample(to_local(world_position))


## Whether a world position counts as inside the fume hood.
func is_in_fume_hood(world_position: Vector3) -> bool:
	var box := _hood_shape.shape as BoxShape3D
	var p := _hood_shape.global_transform.affine_inverse() * world_position
	return absf(p.x) <= box.size.x / 2.0 and absf(p.y) <= box.size.y / 2.0 and absf(p.z) <= box.size.z / 2.0


## Moves the sash. 0 is closed and 1 is the working position, in which the scene starts.
func set_sash(openness: float) -> void:
	var y := (clampf(openness, 0.0, 1.0) - 1.0) * SASH_OPENING
	_sash.position.y = y
	_sash_glass.position.y = y


## Places of one kind, such as &"bench_place", &"shelf_place" or &"hood_place". The -Z axis of
## each marker points away from the person who uses it, so an Apparatus faces them along +Z.
func places(group: StringName) -> Array[Marker3D]:
	var found: Array[Marker3D] = []
	for marker: Marker3D in $Places.get_children():
		if marker.is_in_group(group):
			found.append(marker)
	return found
