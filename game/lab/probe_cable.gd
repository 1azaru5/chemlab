class_name ProbeCable
extends MeshInstance3D
## The cable between a pH meter and its electrode. It is rebuilt only when an end has moved.

const LENGTH_M := 0.9
const PARTS := 20
const SIDES := 5
const RADIUS_M := 0.0018

var _meter: LabItem
var _mesh := ArrayMesh.new()
var _from := Vector3.INF
var _to := Vector3.INF


func setup(meter: LabItem) -> void:
	_meter = meter
	top_level = true
	mesh = _mesh
	material_override = load("res://assets/apparatus/materials/rubber.tres") as Material
	cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF


func _process(_delta: float) -> void:
	if not is_instance_valid(_meter) or _meter.is_queued_for_deletion():
		queue_free()
		return
	var from := _meter.place_of("cable")
	var to := _meter.place_of("electrode_cable")
	if from.distance_squared_to(_from) + to.distance_squared_to(_to) < 1e-6:
		return
	_from = from
	_to = to
	_build()


func _build() -> void:
	# A hanging curve with a sag that uses up the spare length, but never goes below the bench.
	var span := _from.distance_to(_to)
	var sag := minf(sqrt(maxf(LENGTH_M * LENGTH_M - span * span, 0.0)) * 0.35, 0.4)
	var lowest := _meter.global_position.y + RADIUS_M
	var back := -_meter.global_basis.z * 0.09
	var points := PackedVector3Array()
	for i: int in PARTS + 1:
		var t := float(i) / PARTS
		var p := _from.lerp(_to, t) + back * (4.0 * t * (1.0 - t))
		p.y -= sag * 4.0 * t * (1.0 - t)
		if _from.y > lowest and _to.y > lowest:
			p.y = maxf(p.y, lowest)
		points.append(p)
	var vertices := PackedVector3Array()
	var normals := PackedVector3Array()
	var index := PackedInt32Array()
	for i: int in PARTS + 1:
		var along := (points[mini(i + 1, PARTS)] - points[maxi(i - 1, 0)]).normalized()
		var side := along.cross(Vector3.UP if absf(along.y) < 0.9 else Vector3.RIGHT).normalized()
		var up := side.cross(along)
		for k: int in SIDES:
			var turn := TAU * k / SIDES
			var normal := side * cos(turn) + up * sin(turn)
			vertices.append(points[i] - _from + normal * RADIUS_M)
			normals.append(normal)
			if i < PARTS:
				var a := i * SIDES + k
				var b := i * SIDES + (k + 1) % SIDES
				index.append_array([a, a + SIDES, b, b, a + SIDES, b + SIDES])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_INDEX] = index
	_mesh.clear_surfaces()
	_mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	global_position = _from
	var session := _meter.get_parent() as LabSession
	set_instance_shader_parameter(&"tint", VisualLibrary.light(session.room.light_at(_from.lerp(_to, 0.5))))
