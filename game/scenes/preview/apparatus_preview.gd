extends Node3D
## Every Apparatus model at its real size on benches, to check names, scale, origins and materials.
## Command line options after "--": --only=<id> shows one model at the origin.

const FOLDER := "res://assets/apparatus/"
const BENCH := 0.9
const ON_FLOOR: Array[String] = ["fume_hood", "eyewash", "drying_oven", "lab_coat", "fire_extinguisher"]
const BENCH_WIDTH := 2.6


func _ready() -> void:
	var only := ""
	for argument in OS.get_cmdline_user_args():
		if argument.begins_with("--only="):
			only = argument.trim_prefix("--only=")
	var names: Array[String] = []
	for file in ResourceLoader.list_directory(FOLDER):
		if file.ends_with(".glb"):
			names.append(file.get_basename())
	names.sort()
	if only != "":
		_show(only, Vector3.ZERO)
		return
	var row := 0
	var x := 0.0
	var floor_x := 0.0
	_bench(0)
	for id in names:
		if id in ON_FLOOR:
			var wide := _width(id)
			_show(id, Vector3(3.4 + floor_x + wide * 0.5, 0.0, -1.2))
			floor_x += wide + 0.15
			continue
		var width := _width(id)
		if x + width > BENCH_WIDTH:
			row += 1
			x = 0.0
			_bench(row)
		_show(id, Vector3(x + width * 0.5, BENCH + row * 0.35, -row * 0.75))
		x += width + 0.06


func _load(id: String) -> Node3D:
	return (load(FOLDER + id + ".glb") as PackedScene).instantiate() as Node3D


func _width(id: String) -> float:
	var model := _load(id)
	var box := (model.get_node("near") as MeshInstance3D).get_aabb()
	model.free()
	return maxf(box.size.x, 0.05)


func _show(id: String, at: Vector3) -> void:
	var model := _load(id)
	add_child(model)
	var box := (model.get_node("near") as MeshInstance3D).get_aabb()
	model.position = at
	if at != Vector3.ZERO:
		model.position.x -= box.get_center().x
		model.position.y -= minf(box.position.y, 0.0)
	for part: String in ["liquid", "liquid_far"]:
		if model.has_node(part):
			_fill(model.get_node(part) as MeshInstance3D)
	var surface := model.find_child("screen_surface", true, false) as MeshInstance3D
	if surface != null:
		_write_on(surface, id)


## Shows the liquid mesh up to 40 percent of its height, cut off by a small shader as in the game.
func _fill(liquid: MeshInstance3D) -> void:
	var shader := Shader.new()
	shader.code = "shader_type spatial; render_mode cull_disabled; uniform float top; varying float h;" \
		+ "void vertex() { h = VERTEX.y; } void fragment() { if (h > top) discard; ALBEDO = vec3(0.3, 0.55, 0.8); ALPHA = 0.5; ROUGHNESS = 0.1; }"
	var material := ShaderMaterial.new()
	material.shader = shader
	material.set_shader_parameter("top", liquid.get_aabb().end.y * 0.4)
	liquid.material_override = material
	liquid.visible = true


## Proves that the game can draw on a screen, the right way up.
func _write_on(surface: MeshInstance3D, id: String) -> void:
	var size := surface.get_aabb().size
	var view := SubViewport.new()
	view.size = Vector2i(256, int(256.0 * Vector2(size.y, size.z).length() / size.x))
	view.render_target_update_mode = SubViewport.UPDATE_ONCE
	var back := ColorRect.new()
	back.color = Color(0.62, 0.72, 0.64)
	back.size = view.size
	view.add_child(back)
	var text := Label.new()
	text.text = {"balance": "12.345 g", "ph_meter": "pH 7.00", "thermometer": "25.0", "barometer": "101.32 kPa", "drying_oven": "110 °C"}.get(id, "0.50 m/s")
	text.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	text.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	text.add_theme_font_size_override("font_size", 100 if id == "thermometer" else 44)
	text.add_theme_color_override("font_color", Color(0.05, 0.08, 0.06))
	view.add_child(text)
	text.position = Vector2.ZERO
	text.size = view.size
	add_child(view)
	var material := StandardMaterial3D.new()
	material.albedo_texture = view.get_texture()
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	surface.material_override = material


func _bench(row: int) -> void:
	var top := MeshInstance3D.new()
	var box := BoxMesh.new()
	box.size = Vector3(BENCH_WIDTH + 0.2, 0.04, 0.7)
	var material := StandardMaterial3D.new()
	material.albedo_color = Color(0.13, 0.13, 0.14)
	material.roughness = 0.6
	box.material = material
	top.mesh = box
	top.position = Vector3(BENCH_WIDTH * 0.5, BENCH + row * 0.35 - 0.02, -row * 0.75)
	add_child(top)
