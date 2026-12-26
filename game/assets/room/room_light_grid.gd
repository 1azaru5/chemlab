class_name RoomLightGrid
extends Resource
## Baked light at a coarse grid of points, so that moving objects match the light where they are.
##
## Values are linear light in the same units as the light maps: a white surface that receives
## Color(1, 1, 1) is drawn as linear 1.0 before tone mapping.

@export var origin := Vector3.ZERO
@export var spacing := 0.5
@export var count := Vector3i.ONE
## Six directions for each point in the order +x -x +y -y +z -z, with x running fastest,
## then y, then z. A direction holds the light that falls on a surface facing that way.
@export var values := PackedColorArray()


## Average light from all directions at a world position.
func sample(position: Vector3) -> Color:
	var sum := Color(0, 0, 0)
	for direction in 6:
		sum += _direction(position, direction)
	return Color(sum.r / 6.0, sum.g / 6.0, sum.b / 6.0)


## Light on a surface at a world position that faces along `normal`.
func sample_facing(position: Vector3, normal: Vector3) -> Color:
	var n := normal.normalized()
	var x := _direction(position, 0 if n.x > 0.0 else 1) * (n.x * n.x)
	var y := _direction(position, 2 if n.y > 0.0 else 3) * (n.y * n.y)
	var z := _direction(position, 4 if n.z > 0.0 else 5) * (n.z * n.z)
	var sum := x + y + z
	return Color(sum.r, sum.g, sum.b)


func _direction(position: Vector3, direction: int) -> Color:
	var g := ((position - origin) / spacing).clamp(Vector3.ZERO, Vector3(count - Vector3i.ONE))
	var a := Vector3i(g.floor())
	var b := (a + Vector3i.ONE).min(count - Vector3i.ONE)
	var t := g - Vector3(a)
	var low := _row(a.x, b.x, a.y, a.z, t.x, direction).lerp(_row(a.x, b.x, b.y, a.z, t.x, direction), t.y)
	var high := _row(a.x, b.x, a.y, b.z, t.x, direction).lerp(_row(a.x, b.x, b.y, b.z, t.x, direction), t.y)
	return low.lerp(high, t.z)


func _row(x0: int, x1: int, y: int, z: int, t: float, direction: int) -> Color:
	var start := (z * count.y + y) * count.x
	return values[(start + x0) * 6 + direction].lerp(values[(start + x1) * 6 + direction], t)
