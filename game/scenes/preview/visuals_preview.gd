extends Node3D
## Shows Apparatus with made-up Contents in the real room, to judge the shaders and measure them.
## Options after "--": --show=<scene, see SCENES>, --closeup=1, --highlight=1, and
## --measure=<seconds> with --from, --at and --fov to print frame rate, GPU time and draw calls.

const WATER := Color(1, 1, 1, 0)
# Share let through by 1 cm, as in state().
const COPPER := Color(0.0, 0.62, 0.93, 0.62)
const PINK := Color(1.0, 0.0, 0.42, 0.36)
const YELLOW := Color(1.0, 0.86, 0.0, 0.7)

var room: LabRoom
var views: Array[ApparatusView] = []
var options: Dictionary[String, String] = {}


func _ready() -> void:
	for argument: String in OS.get_cmdline_user_args():
		var parts := argument.trim_prefix("--").split("=", true, 1)
		options[parts[0]] = parts[1] if parts.size() == 2 else "1"
	room = (load("res://scenes/room.tscn") as PackedScene).instantiate() as LabRoom
	add_child(room)
	call("_show_" + options.get("show", "titration"))
	if options.get("closeup", "") != "":
		views[int(options["closeup"]) - 1].set_close_up(true)
	if options.has("highlight"):
		views[int(options["highlight"]) - 1].set_highlighted(true)
	if options.has("measure"):
		_measure.call_deferred(float(options["measure"]))


func put(id: String, at: Vector3, state: Dictionary = {}, turned: float = 0.0) -> ApparatusView:
	var view := ApparatusView.new()
	add_child(view)
	view.setup(id)
	view.position = at
	view.rotation.y = turned
	view.set_light(room.light_at(at + Vector3(0.0, 0.08, 0.0)))
	if not state.is_empty():
		view.apply_state(state)
	views.append(view)
	return view


func liquid(top: float, color: Color = WATER, cloudiness: float = 0.0) -> Dictionary:
	return {"volume_mL": 1.0, "top_m": top, "color": color, "cloudiness": cloudiness}


func filled(top: float, color: Color = WATER, more: Dictionary = {}, cloudiness: float = 0.0) -> Dictionary:
	var state := {"liquids": [liquid(top, color, cloudiness)]}
	state.merge(more, true)
	return state


func bed(top: float, color: Color, suspended: float = 0.0) -> Dictionary:
	return {"solid": {"mass_g": 1.0, "volume_mL": 5.0 if top > 0.0 else 0.0, "top_m": top, "color": color, "suspended": suspended}}


func _show_titration() -> void:
	var at := Vector3(-0.71, 0.9, 0.42)
	var stand := put("burette_stand", at)
	var flask := put("flask_250", at + stand.attachment("flask").position, filled(0.022, PINK, {}))
	var burette := put("burette_50", at + stand.attachment("burette").position, filled(0.36, WATER, {"flow_mL_per_s": 0.25}))
	burette.set_fall(burette.position.y - flask.surface_point().y)
	burette.apply_state(filled(0.36, WATER, {"flow_mL_per_s": 0.25}))
	put("beaker_100", at + Vector3(0.24, 0, 0.05), filled(0.035))
	var bottle := put("reagent_bottle", at + Vector3(-0.27, 0, 0.0), filled(0.09))
	bottle.set_label("NaOH (aq)\nabout 0.1 M\nstandardize before use")
	put("flask_125", at + Vector3(0.36, 0, -0.08))


func _show_barium() -> void:
	var white := Color(0.96, 0.96, 0.95)
	var at := Vector3(-1.35, 0.9, 0.42)
	var cloud: Array = [[0.97, 0.0, 1.0], [0.72, 0.003, 0.55], [0.22, 0.007, 0.15], [0.0, 0.009, 0.0]]
	for i: int in 4:
		put("beaker_250", at + Vector3(i * 0.13, 0, 0), filled(0.055, WATER, bed(cloud[i][1], white, cloud[i][2]), cloud[i][0]))
	put("weighing_boat", at + Vector3(0.05, 0, 0.14), {"solid": {"mass_g": 5.0, "volume_mL": 6.0, "top_m": 0.002, "color": white, "suspended": 0.0}})
	put("filter_paper", at + Vector3(0.52, 0.0, 0.05), {"solid": {"mass_g": 2.0, "volume_mL": 2.0, "top_m": 0.018, "color": white, "suspended": 0.0}})


func _show_copper() -> void:
	var at := Vector3(-1.3, 0.9, 0.42)
	put("beaker_250", at, filled(0.006, COPPER))
	put("beaker_250", at + Vector3(0.12, 0, 0), filled(0.03, COPPER))
	put("beaker_250", at + Vector3(0.24, 0, 0), filled(0.075, COPPER))
	put("flask_250", at + Vector3(0.36, 0, 0), filled(0.075, COPPER))
	put("test_tube_rack", at + Vector3(0.55, 0, 0.0))
	var rack := views[-1]
	var tubes := [COPPER, YELLOW, PINK, WATER]
	for i: int in 4:
		put("test_tube", rack.position + rack.attachment("place_%d" % (i + 1)).position, filled(0.07, tubes[i]))
	put("cylinder_100", at + Vector3(0.18, 0, 0.13), filled(0.11, COPPER))
	put("test_tube", rack.position + rack.attachment("place_6").position,
			{"liquids": [liquid(0.04, COPPER), liquid(0.08, Color(1.0, 0.75, 0.2, 0.3))]})


func _show_burner() -> void:
	var at := Vector3(-0.9, 0.9, 0.42)
	var tripod := put("tripod", at)
	var burner := put("bunsen_burner", at)
	var support := tripod.attachment("support").position
	burner.set_flame_ceiling(support.y - burner.attachment("flame").position.y - 0.004)
	burner.apply_state({"on": true, "level": 1.0, "burning": 1.0, "flame_color": Color(0.3, 0.5, 1.0)})
	put("beaker_250", at + support, filled(0.05, WATER, {"boiling": 0.7, "steam": 0.8, "bubbling": 0.0}))
	burner = put("bunsen_burner", at + Vector3(0.3, 0, 0.05))
	burner.apply_state({"on": true, "level": 0.7, "burning": 0.8, "flame_color": Color(0.3, 0.5, 1.0)})
	put("flask_250", at + Vector3(-0.24, 0, 0.06), filled(0.05, WATER, {"bubbling": 0.6}))
	put("beaker_100", at + Vector3(0.47, 0, 0.02), filled(0.02, WATER, {"burning": 0.7, "flame_color": Color(1.0, 0.7, 0.25)}))
	put("flask_125", at + Vector3(-0.4, 0, -0.04), filled(0.03, Color(0.3, 0.75, 0.55, 0.6), {"fumes": 0.8, "fume_color": Color(0.62, 0.30, 0.12)}))


func _show_shelf() -> void:
	var files := JSON.parse_string(FileAccess.get_file_as_string("res://data/reagents.json")) as Dictionary
	var reagents: Array = files["reagents"]
	var west: Array[Dictionary] = []
	var south: Array[Dictionary] = []
	var place := 0
	for marker: Marker3D in room.places(&"shelf_place"):
		if not marker.name.begins_with("Reagent"):
			continue
		var reagent: Dictionary = reagents[place % reagents.size()]
		var dry: bool = reagent["form"] == "solid"
		var color := Color(0.93, 0.93, 0.92) if dry else WATER
		if String(reagent["id"]).begins_with("cuso4"):
			color = Color(0.16, 0.42, 0.80) if dry else Color(0.0, 0.62, 0.93, 0.25)
		elif reagent["id"] in ["methyl_orange", "bromothymol_blue"]:
			color = Color(1.0, 0.45, 0.0, 0.9)
		(west if marker.name.begins_with("ReagentWest") else south).append({"transform": marker.global_transform, "label": reagent["label"],
				"color": color, "solid": dry, "light": room.light_at(marker.global_position + Vector3(0, 0.08, 0))})
		place += 1
	for group: Array[Dictionary] in [west, south]:
		var shelf := ReagentShelf.new()
		add_child(shelf)
		shelf.set_bottles(group)


func _show_instruments() -> void:
	var at := Vector3(-1.5, 0.9, 0.42)
	put("balance", at).set_display("12.345 g")
	put("weighing_boat", at + views[0].attachment("pan").position, {"solid": {"mass_g": 5.0, "volume_mL": 3.0, "top_m": 0.001, "color": Color(0.93, 0.93, 0.92), "suspended": 0.0}})
	views[0].set_part("door_right", 0.7)
	put("ph_meter", at + Vector3(0.3, 0, 0.03)).set_display("pH 7.00")
	var plate := put("hot_plate", at + Vector3(0.6, 0, 0))
	plate.apply_state({"on": true, "level": 0.6, "temperature_C": 180.0})
	put("beaker_250", at + Vector3(0.6, 0, 0) + plate.attachment("plate").position, filled(0.05, COPPER, {"steam": 0.5}))
	views[-1].set_stirring(0.8)
	var stick := put("thermometer", at + Vector3(0.8, 0, 0.1))
	stick.set_display("25.0")
	put("calorimeter", at + Vector3(0.95, 0, 0), filled(0.05))
	views[-1].set_part("lid", 0.0)
	put("wash_bottle", at + Vector3(1.1, 0, -0.03), filled(0.08))
	put("filter_funnel", at + Vector3(1.25, 0.05, 0.0))
	put("filter_paper", at + Vector3(1.25, 0.05, 0.0) + views[-1].attachment("paper").position)


## Special cases: layers, an inverted gas tube, a highlighted object, swaying and stirred liquid.
func _show_cases() -> void:
	var at := Vector3(-1.25, 0.9, 0.42)
	put("beaker_100", at, {"liquids": [liquid(0.02, COPPER), liquid(0.045, YELLOW)]})
	var trough := put("water_trough", at + Vector3(0.25, 0, -0.02), filled(0.06))
	var tube := put("gas_tube_50", trough.position + Vector3(0.0, 0.57, 0.0))
	tube.rotation.z = PI
	tube.apply_state(filled(0.21, WATER, {"inverted": true}))
	put("beaker_250", at + Vector3(0.5, 0, 0), filled(0.05, COPPER)).set_stirring(1.0)
	put("flask_250", at + Vector3(0.64, 0, 0), filled(0.04, PINK, {"stoppered": true})).set_highlighted(true)
	var swaying := put("beaker_250", at + Vector3(0.78, 0, 0), filled(0.05, COPPER))
	put("bunsen_burner", at + Vector3(0.92, 0, 0)).set_highlighted(true)
	put("cylinder_10", at + Vector3(1.02, 0, 0.05), filled(0.06, YELLOW))
	put("test_tube", at + Vector3(0.12, 0.0, 0.1), filled(0.05, WATER, bed(0.012, Color(0.96, 0.96, 0.95))))
	var time := 0.0
	while is_inside_tree():
		await get_tree().process_frame
		time += get_process_delta_time()
		swaying.position.x = at.x + 0.78 + 0.02 * sin(time * 9.0)


func _show_mishap() -> void:
	var at := Vector3(-1.2, 0.9, 0.45)
	put("beaker_250", at, {"broken": true})
	for spill: Array in [[Vector3(0.02, 0, 0.02), 40.0, COPPER, false], [Vector3(0.3, 0, 0.05), 15.0, WATER, false], [Vector3(0.5, 0, 0.0), 6.0, WATER, true]]:
		var puddle := Spill.new()
		add_child(puddle)
		puddle.position = at + spill[0]
		puddle.set_light(room.light_at(puddle.position + Vector3(0, 0.05, 0)))
		puddle.set_spill(spill[1], spill[2], Color(0.96, 0.96, 0.95, 1.0 if spill[3] else 0.0), spill[3])
	var from := put("beaker_250", at + Vector3(0.72, 0.17, -0.02), filled(0.045, COPPER))
	from.rotation.z = 1.05
	from.set_height_above(0.2)
	var to := put("beaker_250", at + Vector3(0.6, 0, 0.0), filled(0.03, COPPER))
	var stream := PourStream.new()
	add_child(stream)
	stream.set_light(room.light_at(to.position))
	stream.pour(from.attachment("spout").global_position, to.surface_point(), 12.0, from.pour_color())
	to.disturb(1.0)


## Everything at once: the worst picture the budgets have to survive.
func _show_worst() -> void:
	_show_shelf()
	_show_burner()
	var at := Vector3(-0.9, 0.9, 0.42)
	put("beaker_600", at + Vector3(-0.02, 0, 0.16), filled(0.07, COPPER, {"bubbling": 0.6, "steam": 0.4}))
	put("beaker_250", at + Vector3(0.11, 0, 0.13), filled(0.06, PINK))
	put("flask_250", at + Vector3(-0.13, 0, 0.14), filled(0.05, WATER, {}, 0.6))
	views[-3 - 0].set_close_up(true)
	for i: int in 6:
		put("beaker_250", Vector3(-1.85 + i * 0.35, 0.9, -0.42), filled(0.03 + 0.008 * i, [COPPER, WATER, PINK, YELLOW][i % 4]))
		put("flask_250", Vector3(-1.7 + i * 0.35, 0.9, -0.36), filled(0.03 + 0.008 * i, [WATER, PINK, COPPER, YELLOW][i % 4]))


func _measure(seconds: float) -> void:
	var camera := Camera3D.new()
	add_child(camera)
	camera.fov = float(options.get("fov", "60"))
	var from := (options["from"] as String).split_floats(",")
	var at := (options["at"] as String).split_floats(",")
	camera.look_at_from_position(Vector3(from[0], from[1], from[2]), Vector3(at[0], at[1], at[2]))
	camera.make_current()
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	var view := get_viewport().get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(view, true)
	await get_tree().create_timer(1.5).timeout
	var frames := 0
	var gpu := 0.0
	var cpu := 0.0
	var times: Array[float] = []
	var start := Time.get_ticks_usec()
	var last := start
	while Time.get_ticks_usec() - start < seconds * 1e6:
		await get_tree().process_frame
		var now := Time.get_ticks_usec()
		times.append((now - last) / 1000.0)
		last = now
		frames += 1
		gpu += RenderingServer.viewport_get_measured_render_time_gpu(view)
		cpu += RenderingServer.viewport_get_measured_render_time_cpu(view)
	times.sort()
	print("MEASURE %s: %.0f fps, frame mean %.2f ms, 99%% %.2f ms, GPU %.2f ms, render CPU %.2f ms, draw calls %d, triangles %d, textures %.0f MB, animating %s" % [
			options.get("show", ""), frames / seconds, seconds * 1000.0 / frames, times[int(times.size() * 0.99)], gpu / frames, cpu / frames,
			RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME),
			RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_PRIMITIVES_IN_FRAME),
			RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TEXTURE_MEM_USED) / 1048576.0,
			views.any(func(v: ApparatusView) -> bool: return v.is_animating())])
	get_tree().quit()


## Clear glass on a black bench, broken pieces, and a little white solid on a white boat.
func _show_bare() -> void:
	var at := Vector3(-0.71, 0.9, 0.42)
	put("beaker_250", at)
	put("beaker_100", at + Vector3(0.12, 0.0, 0.0), filled(0.03))
	put("flask_125", at + Vector3(0.23, 0.0, 0.0), filled(0.025))
	put("cylinder_100", at + Vector3(0.34, 0.0, 0.0))
	put("beaker_100", at + Vector3(0.12, 0.0, 0.16), {"broken": true})
	put("weighing_boat", at + Vector3(0.36, 0.0, 0.16), {"solid": {"mass_g": 0.53, "volume_mL": 0.65, "top_m": 0.001, "color": Color(0.96, 0.96, 0.95), "suspended": 0.0}})
	put("beaker_100", Vector3(-0.3, 0.0, 1.8), {"broken": true})
