extends SceneTree
## Checks the visuals with real states from LabSimulation, drawn on the real GPU.
## Run: tools/godot.sh --path game -s res://scenes/preview/visuals_check.gd [-- --out=/abs/picture.png]

const FOLDER := "res://data"

var failures := 0


func _initialize() -> void:
	_run.call_deferred()


func check(right: bool, what: String) -> void:
	print("ok      " if right else "FAILED  ", what)
	if not right:
		failures += 1


func _run() -> void:
	var room := (load("res://scenes/room.tscn") as PackedScene).instantiate() as LabRoom
	root.add_child(room)
	var camera := Camera3D.new()
	root.add_child(camera)
	camera.fov = 42.0
	camera.look_at_from_position(Vector3(-1.0, 1.15, 0.98), Vector3(-1.0, 0.95, 0.42))
	camera.make_current()
	var began := Time.get_ticks_msec()
	await VisualLibrary.warm_up(room)
	print("        all shaders drawn once in ", Time.get_ticks_msec() - began, " ms")
	await _check_tone(room, camera)
	_check_measures()
	await _check_lab(room)
	await _check_moments(room)
	print("failures: ", failures)
	quit(mini(failures, 1))


## undo_tone() must give back the colour it is asked for, or tinted liquids would be wrong.
func _check_tone(room: LabRoom, camera: Camera3D) -> void:
	var shader := Shader.new()
	shader.code = "shader_type spatial; render_mode unshaded, fog_disabled, depth_test_disabled;\n" \
			+ "#include \"res://visuals/shaders/common.gdshaderinc\"\nuniform vec3 shown; void fragment() { ALBEDO = undo_tone(shown); }"
	var look := ShaderMaterial.new()
	look.shader = shader
	look.render_priority = 100
	var card := VisualLibrary.instance(VisualLibrary.square(), look, room, "Card")
	card.global_transform = camera.global_transform.translated_local(Vector3(0.0, 0.0, -0.3))
	for wanted: Vector3 in [Vector3(1.0, 1.0, 1.0), Vector3(0.5, 0.5, 0.5), Vector3(0.12, 0.12, 0.12), Vector3(0.95, 0.55, 0.75)]:
		look.set_shader_parameter(&"shown", wanted)
		await process_frame
		await RenderingServer.frame_post_draw
		var got := root.get_texture().get_image().get_pixel(683, 384)
		var error := maxf(absf(got.r - wanted.x), maxf(absf(got.g - wanted.y), absf(got.b - wanted.z)))
		check(error < 0.04, "undo_tone %s gives (%.3f, %.3f, %.3f)" % [wanted, got.r, got.g, got.b])
	# Godot's AgX curve cannot show some strong blues and greens at all, so the closest is drawn.
	look.set_shader_parameter(&"shown", Vector3(0.62, 0.9, 0.97))
	await process_frame
	await RenderingServer.frame_post_draw
	print("        out of reach: (0.62, 0.90, 0.97) gives ", root.get_texture().get_image().get_pixel(683, 384))
	card.free()


func _check_measures() -> void:
	# "Liquid colour" in ARCHITECTURE.md: pow(1 - a * (1 - rgb), d) after d cm. By hand for
	# a = 0.5 and red = 0.2: 1 - 0.5 * 0.8 = 0.6 after 1 cm, and 0.6^3 = 0.216 after 3 cm.
	var k := VisualLibrary.absorption(Color(0.2, 1.0, 1.0, 0.5))
	check(absf(exp(-k.x * 0.03) - 0.216) < 1e-4 and absf(k.y) < 1e-6, "absorption follows the liquid colour rule")
	var beaker := (load("res://assets/apparatus/beaker_250.glb") as PackedScene).instantiate() as Node3D
	var line := VisualLibrary.inner_line(&"beaker_250", beaker.get_node("liquid") as MeshInstance3D)
	# data/apparatus.json gives 33.9 mm; the liquid mesh is drawn up to 0.12 mm inside the glass.
	check(absf(VisualLibrary.radius_at(line, 0.05) - 0.0339) < 0.0002, "inner radius of the beaker at 50 mm")
	beaker.free()


func _check_lab(room: LabRoom) -> void:
	var lab := LabSimulation.new()
	var files: Dictionary = {}
	_read_data(FOLDER, "", files)
	var problem: String = lab.load_data(files)
	check(problem == "", "data loads " + problem)
	lab.start_session({"seed": 7, "guided": "", "ambient_C": 25.0, "pressure_kPa": 101.325})
	var recipes: Array = [
		["beaker_250", [["cuso4_0_1m", 20.0]]],
		["beaker_250", [["cuso4_0_1m", 100.0]]],
		["beaker_250", [["cuso4_0_1m", 200.0]]],
		["beaker_250", [["bacl2_0_1m", 50.0], ["na2so4_0_1m", 50.0]]],
		["flask_250", [["naoh_0_1m", 50.0], ["phenolphthalein", 0.2]]],
		["flask_125", [["hcl_1m", 40.0], ["mg_ribbon", 0.05]]],
		["beaker_100", [["cuso4_5h2o", 8.0]]],
		["cylinder_100", [["water", 40.0], ["hexane", 30.0]]],
	]
	var views: Array[ApparatusView] = []
	var ids: Array[int] = []
	var seen: Array[int] = []
	for i: int in recipes.size():
		var id: int = lab.place(recipes[i][0])
		for add: Array in recipes[i][1]:
			var result: Dictionary = lab.add_reagent(id, add[0], add[1])
			check(result.ok, "%s into %s %s" % [add[0], recipes[i][0], result.message])
		var view := ApparatusView.new()
		room.add_child(view)
		view.setup(recipes[i][0])
		view.position = Vector3(-1.42 + 0.12 * i, 0.9, 0.42 - 0.03 * (i % 2))
		view.set_light(room.light_at(view.position + Vector3(0.0, 0.05, 0.0)))
		views.append(view)
		ids.append(id)
		seen.append(-1)
		lab.stir(id, 0.0)
	for step: int in 240:
		lab.advance(1.0 / 60.0)
		for i: int in ids.size():
			var state: Dictionary = lab.state(ids[i])
			if state.revision != seen[i]:
				seen[i] = state.revision
				views[i].apply_state(state)
		if step % 8 == 0:
			await process_frame
	for i: int in ids.size():
		var state: Dictionary = lab.state(ids[i])
		var short: Array = []
		for layer: Dictionary in state.liquids:
			short.append("%.1f mm %s cloud %.2f" % [layer.top_m * 1000.0, layer.color, layer.cloudiness])
		print("        ", recipes[i][1], " -> ", short, " solid top %.1f mm suspended %.2f bubbling %.2f steam %.3f processing %s" % [state.solid.top_m * 1000.0, state.solid.suspended, state.bubbling, state.steam, views[i].is_processing()])
	check(views[7].get_node("cylinder_100/Border").visible, "hexane on water shows two layers")
	var settled := Time.get_ticks_msec()
	while Time.get_ticks_msec() - settled < 2500:
		await process_frame
	for i: int in [0, 1, 2, 4]:
		check(not views[i].is_processing() and not views[i].is_animating(), "resting Contents cost nothing (%s)" % recipes[i][0])
	check(views[5].is_animating(), "magnesium in acid bubbles")
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--out="):
			await RenderingServer.frame_post_draw
			root.get_texture().get_image().save_png(argument.trim_prefix("--out="))
	# Time for one apply_state and one set_light on the main thread.
	var state: Dictionary = lab.state(ids[1])
	var start := Time.get_ticks_usec()
	for i: int in 200:
		views[1].apply_state(state)
	var each := (Time.get_ticks_usec() - start) / 200.0
	print("        apply_state takes %.0f us" % each)
	check(each < 330.0, "12 Containers that all change take less than the 4 ms of a frame")
	views[1].position.x += 0.01
	await process_frame
	check(views[1].is_processing(), "a carried liquid sways")
	views[1].apply_state({"broken": true})
	await process_frame
	check(not views[1].is_processing(), "a broken Container is at rest")
	for part: String in ApparatusView.PARTS:
		for view: ApparatusView in views:
			view.set_part(part, 0.5)
	check(views[0].attachment("mouth") != null and views[0].attachment("nothing") == null, "attachments")


## Things that happen once: a drop, a splash, the end of a pour, a bottle taken from the shelf.
func _check_moments(room: LabRoom) -> void:
	var burette := ApparatusView.new()
	room.add_child(burette)
	burette.setup("burette_50")
	burette.position = Vector3(-1.15, 1.06, 0.62)
	burette.set_fall(0.15)
	burette.set_light(Color(0.45, 0.43, 0.4))
	burette.apply_state({"liquids": [{"volume_mL": 20.0, "top_m": 0.3, "color": Color(0.0, 0.62, 0.93, 0.62), "cloudiness": 0.0}]})
	var beaker := ApparatusView.new()
	room.add_child(beaker)
	beaker.setup("beaker_100")
	beaker.position = Vector3(-0.9, 0.9, 0.62)
	beaker.set_light(Color(0.45, 0.43, 0.4))
	beaker.apply_state({"liquids": [{"volume_mL": 20.0, "top_m": 0.03, "color": Color(0.0, 0.62, 0.93, 0.62), "cloudiness": 0.0}]})
	var stream := PourStream.new()
	room.add_child(stream)
	stream.pour(Vector3(-0.9, 1.1, 0.62), beaker.surface_point(), 8.0, beaker.pour_color())
	burette.drip()
	beaker.splash()
	beaker.disturb(1.0)
	await create_timer(0.13).timeout
	check(burette.is_animating() and beaker.is_animating() and stream.is_pouring(), "drop, splash and stream are drawn")
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--moment="):
			await RenderingServer.frame_post_draw
			root.get_texture().get_image().save_png(argument.trim_prefix("--moment="))
	stream.stop()
	await create_timer(4.0).timeout
	check(not burette.is_animating() and not beaker.is_animating() and not stream.is_pouring(), "and end by themselves")
	var shelf := ReagentShelf.new()
	room.add_child(shelf)
	var bottles: Array[Dictionary] = []
	for i: int in 3:
		bottles.append({"transform": Transform3D(Basis.IDENTITY, Vector3(i * 0.2, 1.4, 0.0)), "label": "NaCl", "color": Color.WHITE, "solid": i == 1, "light": Color(0.5, 0.5, 0.5)})
	shelf.set_bottles(bottles)
	var glass := (shelf.get_node("Near_near") as MultiMeshInstance3D).multimesh
	shelf.set_present(1, false)
	check(glass.get_instance_transform(1).basis.x.length() < 0.001 and glass.get_instance_transform(2).basis.x.length() > 0.9, "a bottle can be taken from the shelf")
	shelf.set_present(1, true)
	check(glass.get_instance_transform(1).basis.x.length() > 0.9, "and put back")


func _read_data(folder: String, prefix: String, files: Dictionary) -> void:
	for file: String in DirAccess.get_files_at(folder):
		if file.ends_with(".json"):
			files[prefix + file] = FileAccess.get_file_as_string(folder.path_join(file))
	for inner: String in DirAccess.get_directories_at(folder):
		_read_data(folder.path_join(inner), prefix + inner + "/", files)
