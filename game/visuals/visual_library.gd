class_name VisualLibrary
extends RefCounted
## Meshes, shaders and measurements that all views share, made once.

const PANORAMA: Texture2D = preload("res://assets/room/pano.res")
const SHADERS := "res://visuals/shaders/%s.gdshader"

static var _shaders: Dictionary[StringName, Shader] = {}
static var _meshes: Dictionary[StringName, Mesh] = {}
static var _profiles: Dictionary[StringName, PackedVector2Array] = {}
static var _swarms: Dictionary[int, MultiMesh] = {}


## A new material of one of the shaders in visuals/shaders.
static func material(shader_name: StringName, priority: int = 0) -> ShaderMaterial:
	if not _shaders.has(shader_name):
		_shaders[shader_name] = load(SHADERS % shader_name) as Shader
	var made := ShaderMaterial.new()
	made.shader = _shaders[shader_name]
	made.render_priority = priority
	made.set_shader_parameter(&"room_panorama", PANORAMA)
	return made


## An instance that takes no part in lights and shadows.
static func instance(mesh: Mesh, look: Material, parent: Node, node_name: String) -> MeshInstance3D:
	var made := MeshInstance3D.new()
	made.name = node_name
	made.mesh = mesh
	made.material_override = look
	made.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	parent.add_child(made)
	return made


## One-metre flat square facing up, for shadows and puddles.
static func flat_square() -> Mesh:
	if not _meshes.has(&"flat"):
		var plane := PlaneMesh.new()
		plane.size = Vector2.ONE
		_meshes[&"flat"] = plane
	return _meshes[&"flat"]


static func square() -> Mesh:
	if not _meshes.has(&"square"):
		var quad := QuadMesh.new()
		quad.size = Vector2.ONE
		_meshes[&"square"] = quad
	return _meshes[&"square"]


## Disc for a liquid's surface. x is the share of the radius and z the angle; the shader places it.
static func disc() -> Mesh:
	if not _meshes.has(&"disc"):
		var rings: Array[float] = [0.0, 0.3, 0.52, 0.68, 0.79, 0.87, 0.925, 0.96, 0.985, 1.0]
		var around := 40
		var points := PackedVector3Array()
		var index := PackedInt32Array()
		for r: float in rings:
			for i: int in around + 1:
				points.append(Vector3(r, 0.0, TAU * i / around))
		for k: int in rings.size() - 1:
			for i: int in around:
				var a := k * (around + 1) + i
				var b := a + around + 1
				index.append_array([a, b, b + 1, a, b + 1, a + 1])
		_meshes[&"disc"] = _build(points, PackedVector3Array(), index)
	return _meshes[&"disc"]


static func tube() -> Mesh:
	if not _meshes.has(&"tube"):
		var cylinder := CylinderMesh.new()
		cylinder.top_radius = 0.5
		cylinder.bottom_radius = 0.5
		cylinder.height = 1.0
		cylinder.radial_segments = 8
		cylinder.rings = 14
		cylinder.cap_top = false
		cylinder.cap_bottom = false
		_meshes[&"tube"] = cylinder
	return _meshes[&"tube"]


## Heap of a dry solid: radius 1, height 1.
static func heap() -> Mesh:
	if not _meshes.has(&"heap"):
		var points := PackedVector3Array()
		var normals := PackedVector3Array()
		var index := PackedInt32Array()
		var around := 28
		var rings := 9
		for k: int in rings:
			var r := float(k) / (rings - 1)
			var y := 0.5 * (1.0 + cos(PI * r)) * 0.55 + 0.45 * (1.0 - r)
			var slope := -0.275 * PI * sin(PI * r) - 0.45
			for i: int in around + 1:
				var turn := TAU * i / around
				points.append(Vector3(sin(turn) * r, y, cos(turn) * r))
				normals.append(Vector3(-sin(turn) * slope * 0.7, 1.0, -cos(turn) * slope * 0.7).normalized())
		for k: int in rings - 1:
			for i: int in around:
				var a := k * (around + 1) + i
				var b := a + around + 1
				index.append_array([a, b + 1, b, a, a + 1, b + 1])
		_meshes[&"heap"] = _build(points, normals, index)
	return _meshes[&"heap"]


## Pieces of a broken Container of radius 1, lying on the bench.
static func shards() -> Mesh:
	if not _meshes.has(&"shards"):
		var dice := RandomNumberGenerator.new()
		dice.seed = 11
		var points := PackedVector3Array()
		var normals := PackedVector3Array()
		var share := PackedVector2Array()  # 0 in the middle of a piece, 1 at its edge
		var index := PackedInt32Array()
		for piece: int in 22:
			var small := piece > 11
			var size := dice.randf_range(0.12, 0.3) if small else dice.randf_range(0.45, 0.85)
			var turn := dice.randf() * TAU
			var away := sqrt(dice.randf()) * (2.3 if small else 1.35)
			# A bent patch of the old wall with ragged edges, lying on its back or leaning.
			var lean := Basis(Vector3.UP, dice.randf() * TAU) * Basis(Vector3.RIGHT, dice.randf_range(-0.35, 0.35))
			var bend := 0.55
			var first := points.size()
			var corners := 7
			var patch: Array[Vector3] = [Vector3.ZERO]
			for c: int in corners:
				var angle := TAU * c / corners + dice.randf_range(-0.3, 0.3)
				var reach := size * dice.randf_range(0.45, 1.0)
				patch.append(Vector3(cos(angle) * reach, 0.0, sin(angle) * reach * 0.8))
			var lowest := 0.0
			var placed: Array[Vector3] = []
			for q: Vector3 in patch:
				q.y = q.x * q.x * bend
				q = lean * q
				placed.append(q)
				lowest = minf(lowest, q.y)
			for i: int in placed.size():
				share.append(Vector2(minf(i, 1.0), 0.0))
				points.append(placed[i] + Vector3(cos(turn) * away, 0.012 - lowest, sin(turn) * away))
				normals.append((lean * Vector3(-2.0 * bend * patch[i].x, 1.0, 0.0)).normalized())
			for c: int in corners:
				index.append_array([first, first + 1 + c, first + 1 + (c + 1) % corners])
		_meshes[&"shards"] = _build(points, normals, index, share)
	return _meshes[&"shards"]


## Many squares or balls with four random numbers each, moved by their shader.
static func swarm(count: int, balls: bool = false) -> MultiMesh:
	var key := count * 2 + int(balls)
	if not _swarms.has(key):
		var dice := RandomNumberGenerator.new()
		dice.seed = 5
		var made := MultiMesh.new()
		made.transform_format = MultiMesh.TRANSFORM_3D
		made.use_custom_data = true
		if balls:
			var ball := SphereMesh.new()
			ball.radius = 0.5
			ball.height = 1.0
			ball.radial_segments = 10
			ball.rings = 5
			made.mesh = ball
		else:
			made.mesh = square()
		made.instance_count = count
		for i: int in count:
			made.set_instance_transform(i, Transform3D.IDENTITY)
			made.set_instance_custom_data(i, Color((i + dice.randf() * 0.7) / count, dice.randf(), dice.randf(), dice.randf()))
		_swarms[key] = made
	return _swarms[key]


## Inner radius (y) at heights (x) above the inside bottom, read from a model's liquid mesh.
static func inner_line(id: StringName, liquid: MeshInstance3D) -> PackedVector2Array:
	if not _profiles.has(id):
		var widest: Dictionary[float, float] = {}
		var points: PackedVector3Array = liquid.mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
		for p: Vector3 in points:
			var h := snappedf(p.y, 1e-5)
			widest[h] = maxf(widest.get(h, 0.0), Vector2(p.x, p.z).length())
		var heights: Array = widest.keys()
		heights.sort()
		var line := PackedVector2Array()
		for h: float in heights:
			line.append(Vector2(h, widest[h]))
		_profiles[id] = line
	return _profiles[id]


static func radius_at(line: PackedVector2Array, height: float) -> float:
	if line.is_empty():
		return 0.0
	for i: int in range(1, line.size()):
		if height <= line[i].x:
			var low := line[i - 1]
			var high := line[i]
			return lerpf(low.y, high.y, clampf(inverse_lerp(low.x, high.x, height), 0.0, 1.0))
	return line[line.size() - 1].y


## The cone that fits the largest slice of the Contents between two heights: its radius at
## height 0 and the growth per metre. The liquid shaders take the wall to be this cone.
static func cone_between(line: PackedVector2Array, low: float, high: float) -> Vector2:
	var best := -1.0
	var cone := Vector2(radius_at(line, high), 0.0)
	for i: int in range(1, line.size()):
		var a := line[i - 1]
		var b := line[i]
		var tall := minf(b.x, high) - maxf(a.x, low)
		if tall <= 0.0 or b.x - a.x < 1e-4:
			continue
		var weight := tall * (a.y + b.y) * (a.y + b.y)
		if weight > best:
			best = weight
			var growth := (b.y - a.y) / (b.x - a.x)
			cone = Vector2(a.y - growth * a.x, growth)
	return cone


## Natural absorption per metre of a liquid whose `color` is what 1 cm lets through (see "Liquid
## colour" in ARCHITECTURE.md).
static func absorption(color: Color) -> Vector3:
	return Vector3(_per_metre(color.r, color.a), _per_metre(color.g, color.a), _per_metre(color.b, color.a))


## Share of light let through by 1 cm.
static func stain(color: Color) -> Vector3:
	return Vector3(1.0 - color.a * (1.0 - color.r), 1.0 - color.a * (1.0 - color.g), 1.0 - color.a * (1.0 - color.b)) \
			.clamp(Vector3.ONE * 1e-4, Vector3.ONE)


## Light for the `tint` of the shaders. Eyes adapt to warm light, so part of its colour is taken out.
static func light(color: Color, highlight: float = 0.0) -> Vector4:
	var grey := color.r * 0.3 + color.g * 0.59 + color.b * 0.11
	return Vector4(lerpf(color.r, grey, 0.45), lerpf(color.g, grey, 0.45), lerpf(color.b, grey, 0.45), highlight)


static func rgb(color: Color) -> Vector3:
	return Vector3(color.r, color.g, color.b)


## Draws every shader once, far below the floor's surface but in view of the camera, so that the
## first drop or flame does not make the picture stutter. Await it while loading.
static func warm_up(parent: Node) -> void:
	var camera := parent.get_viewport().get_camera_3d()
	if camera == null:
		return
	var shown: Array[Node] = []
	for file: String in ResourceLoader.list_directory("res://visuals/shaders"):
		if not file.ends_with(".gdshader"):
			continue
		var speck := instance(square(), material(StringName(file.get_basename())), parent, "WarmUp")
		speck.custom_aabb = AABB(Vector3.ONE * -50.0, Vector3.ONE * 100.0)
		speck.global_position = camera.global_position - camera.global_basis.z * 0.5
		speck.scale = Vector3.ONE * 1e-4
		shown.append(speck)
		if shown.size() % 4 == 0:
			await parent.get_tree().process_frame
	await parent.get_tree().process_frame
	await parent.get_tree().process_frame
	for speck: Node in shown:
		speck.queue_free()


static func _per_metre(channel: float, strength: float) -> float:
	return -log(clampf(1.0 - strength * (1.0 - channel), 1e-6, 1.0)) * 100.0


static func _build(points: PackedVector3Array, normals: PackedVector3Array, index: PackedInt32Array,
		places := PackedVector2Array()) -> ArrayMesh:
	var arrays: Array = []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = points
	if not normals.is_empty():
		arrays[Mesh.ARRAY_NORMAL] = normals
	if not places.is_empty():
		arrays[Mesh.ARRAY_TEX_UV] = places
	arrays[Mesh.ARRAY_INDEX] = index
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh
