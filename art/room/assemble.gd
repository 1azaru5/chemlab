extends SceneTree
## Turns the arrays, light maps and textures in build/room into Godot resources and writes
## game/scenes/room.tscn. Run through art/room/build.sh.

const OUT := "res://assets/room/"
## base_reflection, grazing_reflection, reflection_blur, metal
const SHEEN := {
	"floor": [0.045, 0.50, 2.6, 0.0], "epoxy": [0.040, 0.60, 2.4, 0.0], "wood": [0.030, 0.28, 3.6, 0.0],
	"paint": [0.030, 0.32, 3.2, 0.0], "steel": [0.72, 0.92, 2.2, 1.0], "terrazzo": [0.035, 0.50, 2.2, 0.0],
	"whiteboard": [0.045, 0.60, 2.0, 0.0], "print": [0.012, 0.25, 2.5, 0.0],
	"wall": [0.0, 0.0, 0.0, 0.0], "ceiling": [0.0, 0.0, 0.0, 0.0], "blind": [0.0, 0.0, 0.0, 0.0],
}

var work := ""
var room := {}
var textures := {}
var texture_bytes := 0


func _initialize() -> void:
	work = ProjectSettings.globalize_path("res://").path_join("../build/room").simplify_path()
	room = JSON.parse_string(FileAccess.get_file_as_string(work + "/room.json"))
	for atlas: String in ["shell", "furniture"]:
		textures["light_" + atlas] = _texture("light_%s.exr" % atlas, false, true)
	textures["pano"] = _texture("pano.exr", true, true)
	for material: String in SHEEN.keys() + ["backdrop"]:
		textures[material] = _texture("tex_%s.png" % material, true, false)
	_light_grid()
	var error := _scene()
	print("room: %d triangles, %d surfaces, %.1f MB of textures, save error %d" % [room.triangles, room.meshes.size(), texture_bytes / 1048576.0, error])
	quit(error)


func _texture(file: String, mipmaps: bool, light: bool) -> Texture2D:
	var image := Image.load_from_file(work.path_join(file))
	if light:
		image.convert(Image.FORMAT_RGBH)
	elif file in ["tex_backdrop.png", "tex_print.png"]:
		image.convert(Image.FORMAT_RGB8)
	if mipmaps:
		image.generate_mipmaps()
	var source := Image.COMPRESS_SOURCE_GENERIC if light else Image.COMPRESS_SOURCE_SRGB
	var error := image.compress(Image.COMPRESS_BPTC if light or file == "tex_print.png" else Image.COMPRESS_S3TC, source)
	if error != OK:
		push_error("Could not compress %s: %d" % [file, error])
	texture_bytes += image.get_data().size()
	var texture := ImageTexture.create_from_image(image)
	var path := OUT + file.get_basename().trim_prefix("tex_") + ".res"
	ResourceSaver.save(texture, path, ResourceSaver.FLAG_COMPRESS)
	texture.take_over_path(path)
	return texture


func _light_grid() -> void:
	var info: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(work + "/grid.json"))
	var numbers := FileAccess.get_file_as_bytes(work + "/grid.bin").to_float32_array()
	var colors := PackedColorArray()
	for i in range(0, numbers.size(), 3):
		colors.append(Color(numbers[i], numbers[i + 1], numbers[i + 2]))
	var grid := RoomLightGrid.new()
	grid.origin = _vector(info.origin)
	grid.spacing = info.spacing
	grid.count = Vector3i(_vector(info.count))
	grid.values = colors
	ResourceSaver.save(grid, OUT + "light_grid.res", ResourceSaver.FLAG_COMPRESS)
	grid.take_over_path(OUT + "light_grid.res")
	textures["grid"] = grid


func _vector(n: Array) -> Vector3:
	return Vector3(n[0], n[1], n[2])


func _mirror(material: ShaderMaterial) -> void:
	material.set_shader_parameter("room_panorama", textures.pano)
	material.set_shader_parameter("panorama_at", _vector(room.pano))
	material.set_shader_parameter("room_min", _vector(room.room_min))
	material.set_shader_parameter("room_max", _vector(room.room_max))


func _material(kind: String, atlas: String) -> ShaderMaterial:
	var key := "material_%s_%s" % [kind, atlas]
	if textures.has(key):
		return textures[key]
	var material := ShaderMaterial.new()
	if kind == "panel" or kind == "backdrop":
		material.shader = load(OUT + "room_glow.gdshader")
		material.set_shader_parameter("brightness", _vector(room.panel_light) if kind == "panel" else Vector3.ONE * 1.9)
		if kind == "backdrop":
			material.set_shader_parameter("picture", textures.backdrop)
	elif kind == "glass":
		material.shader = load(OUT + "room_glass.gdshader")
		_mirror(material)
	else:
		material.shader = load(OUT + "room_surface.gdshader")
		material.set_shader_parameter("surface", textures[kind])
		material.set_shader_parameter("light_map", textures["light_" + atlas])
		material.set_shader_parameter("base_reflection", SHEEN[kind][0])
		material.set_shader_parameter("grazing_reflection", SHEEN[kind][1])
		material.set_shader_parameter("reflection_blur", SHEEN[kind][2])
		material.set_shader_parameter("metal", SHEEN[kind][3])
		_mirror(material)
	var path := OUT + key.trim_prefix("material_") + "_material.res"
	ResourceSaver.save(material, path)
	material.take_over_path(path)
	textures[key] = material
	return material


func _meshes() -> Dictionary:
	var data := FileAccess.get_file_as_bytes(work + "/mesh.bin")
	var meshes := {}
	for entry: Dictionary in room.meshes:
		var n := int(entry.vertices)
		var at := int(entry.offset)
		var arrays := []
		arrays.resize(Mesh.ARRAY_MAX)
		arrays[Mesh.ARRAY_VERTEX] = data.slice(at, at + n * 12).to_vector3_array()
		at += n * 12
		arrays[Mesh.ARRAY_NORMAL] = data.slice(at, at + n * 12).to_vector3_array()
		at += n * 12
		arrays[Mesh.ARRAY_TEX_UV] = data.slice(at, at + n * 8).to_vector2_array()
		at += n * 8
		arrays[Mesh.ARRAY_TEX_UV2] = data.slice(at, at + n * 8).to_vector2_array()
		at += n * 8
		arrays[Mesh.ARRAY_COLOR] = data.slice(at, at + n * 16).to_color_array()
		at += n * 16
		arrays[Mesh.ARRAY_INDEX] = data.slice(at, at + int(entry.indices) * 4).to_int32_array()
		if not meshes.has(entry.node):
			meshes[entry.node] = ArrayMesh.new()
		var mesh: ArrayMesh = meshes[entry.node]
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
		mesh.surface_set_name(mesh.get_surface_count() - 1, entry.material)
		mesh.surface_set_material(mesh.get_surface_count() - 1, _material(entry.material, entry.atlas))
	return meshes


func _child(parent: Node, node: Node, title: String, root: Node) -> Node:
	node.name = title
	parent.add_child(node, true)
	node.owner = root
	return node


func _scene() -> Error:
	var top := Node3D.new()
	top.name = "Room"
	top.set_script(load(OUT + "room.gd"))
	top.set("light_grid", textures.grid)

	var world := _child(top, WorldEnvironment.new(), "WorldEnvironment", top) as WorldEnvironment
	var sky_material := PanoramaSkyMaterial.new()
	sky_material.panorama = textures.pano
	var sky := Sky.new()
	sky.sky_material = sky_material
	sky.radiance_size = Sky.RADIANCE_SIZE_128
	sky.process_mode = Sky.PROCESS_MODE_QUALITY
	var environment := Environment.new()
	environment.background_mode = Environment.BG_COLOR
	environment.background_color = Color(0.75, 0.8, 0.85)
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	environment.tonemap_mode = Environment.TONE_MAPPER_AGX
	environment.tonemap_exposure = 1.25
	ResourceSaver.save(environment, OUT + "environment.tres")
	environment.take_over_path(OUT + "environment.tres")
	world.environment = environment

	var model := _child(top, Node3D.new(), "Model", top)
	var meshes := _meshes()
	for title: String in meshes:
		var path := OUT + title.to_snake_case() + "_mesh.res"
		ResourceSaver.save(meshes[title], path, ResourceSaver.FLAG_COMPRESS)
		(meshes[title] as Resource).take_over_path(path)
		var instance := _child(model, MeshInstance3D.new(), title, top) as MeshInstance3D
		instance.mesh = meshes[title]
		instance.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF

	var body := _child(top, StaticBody3D.new(), "Collision", top)
	for entry: Dictionary in room.colliders:
		_box(body, entry, entry.name, top)
	for entry: Dictionary in room.areas:
		var area := _child(top, Area3D.new(), entry.name, top)
		_box(area, entry, "Shape", top)

	var places := _child(top, Node3D.new(), "Places", top)
	for entry: Dictionary in room.markers:
		var marker := _child(places, Marker3D.new(), entry.name, top) as Marker3D
		var facing := _vector(entry.facing)
		marker.position = _vector(entry.position)
		# +Z towards the person at the bench. The player start looks along its own -Z.
		var forward := facing if entry.group == "player_start" else -facing
		marker.basis = Basis.looking_at(forward, Vector3.UP)
		marker.gizmo_extents = 0.08
		marker.add_to_group(entry.group, true)

	var packed := PackedScene.new()
	var error := packed.pack(top)
	if error == OK:
		error = ResourceSaver.save(packed, "res://scenes/room.tscn")
	top.free()
	return error


func _box(parent: Node, entry: Dictionary, title: String, root: Node) -> void:
	var shape := BoxShape3D.new()
	shape.size = _vector(entry.size)
	var node := _child(parent, CollisionShape3D.new(), title, root) as CollisionShape3D
	node.shape = shape
	node.position = _vector(entry.center)
