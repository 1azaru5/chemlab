extends "res://tests/measure_lab.gd"
## Speed of the complete game, from the menu, with the HUD and every screen. In real time and alone:
## tools/alone.sh tools/godot.sh --path game -s res://tests/playtest_speed.gd -- [--shots=/abs/folder] [--screens] [--capped]
## --capped draws 60 pictures a second, as the game does on a 60 Hz screen.

const Student := preload("res://tests/playtest_student.gd")


func _measure() -> void:
	var d := Student.new(self)
	await d.begin(ProjectSettings.globalize_path("user://reports_playtest"))
	await process_frame
	print("menu %.1f s after the program started" % (Time.get_ticks_msec() / 1000.0))
	var clicked := Time.get_ticks_msec()
	if not await d.go("titration"):
		await d.end()
		return
	print("standing in the lab %.1f s after the click, %.1f s after the program started" % [(Time.get_ticks_msec() - clicked) / 1000.0, Time.get_ticks_msec() / 1000.0])
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)
	var lab := d.lab
	var session := lab.session
	lab.frame_saver.enabled = false
	if OS.get_cmdline_user_args().has("--capped"):
		lab.frame_saver.process_mode = Node.PROCESS_MODE_DISABLED
		Engine.max_fps = 60
	_shell = root.get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(_shell, true)
	var first := Clock.new()
	first.process_priority = -1000
	first.process_physics_priority = -1000
	first.process_mode = Node.PROCESS_MODE_ALWAYS
	root.add_child(first)
	_clock = Clock.new()
	_clock.other = first
	_clock.process_priority = 1000
	_clock.process_physics_priority = 1000
	_clock.process_mode = Node.PROCESS_MODE_ALWAYS
	root.add_child(_clock)
	if OS.get_cmdline_user_args().has("--screens"):
		await _screens(d)
	else:
		await _bench(d)
	print("video memory %.0f MB (textures %.0f MB), process %.0f MB, %d triangles in view" % [Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED) / 1e6,
			Performance.get_monitor(Performance.RENDER_TEXTURE_MEM_USED) / 1e6, _resident_MB(),
			Performance.get_monitor(Performance.RENDER_TOTAL_PRIMITIVES_IN_FRAME)])
	await d.end()


func _bench(d: Student) -> void:
	var lab := d.lab
	var session := lab.session
	await d.walk_to(1.9, 1.9)
	d.send(&"move_forward", true)
	await _run(d, "walking and looking around", func(t: float) -> void: d.mouse(Vector2(9.0 + sin(t) * 4.0, cos(t * 2.0) * 2.0)))
	d.send(&"move_forward", false)
	await d.walk_to(1.9, 1.9)
	await d.walk_to(0.0, 1.9)
	await d.walk_to(0.2, 1.3)
	for i: int in 12:
		var item := session.add_apparatus(["beaker_250", "flask_250", "beaker_100"][i % 3])
		session.put_down(item, Transform3D(Basis.IDENTITY, Vector3(-0.35 + 0.16 * (i % 6), 0.9, 0.35 + 0.2 * floorf(i / 6.0))))
		session.simulation.add_reagent(item.id, "hcl_1m", 60.0)
		session.simulation.add_reagent(item.id, ["caco3", "zn_granules", "cuso4_5h2o"][i % 3], 3.0)
	var burner := session.add_apparatus("bunsen_burner")
	session.put_down(burner, Transform3D(Basis.IDENTITY, Vector3(0.65, 0.9, 0.5)))
	session.simulation.set_heat(burner.id, true, 0.7)
	for one: String in ["goggles", "lab_coat"]:
		session.wear(one, true)
	await d.aim_at(Vector3(0.1, 0.95, 0.45))
	await _run(d, "12 reacting Containers at 1x", func(t: float) -> void: d.mouse(Vector2(sin(t * 3.0) * 4.0, 0.0)))
	_advance(session, "advance per frame at 1x")
	await d.picture("speed_12")
	session.simulation.set_time_scale(60)
	# A Hazard sets the speed back to 1, so it is set again in every frame.
	var stopped := [0]
	await _run(d, "12 reacting Containers at 60x", func(t: float) -> void:
		d.mouse(Vector2(sin(t * 3.0) * 4.0, 0.0))
		if session.simulation.time_scale() != 60:
			stopped[0] += 1
			session.simulation.set_time_scale(60))
	print("  a Hazard stopped 60x %d times, %.0f s of lab time went by, Session runs: %s" % [stopped[0], session.simulation.clock(), session.running])
	print("  before the library alone at 60x: speed %d" % session.simulation.time_scale())
	session.simulation.set_time_scale(60)
	_advance(session, "advance per frame at 60x")
	session.simulation.set_time_scale(1)
	print("  Session runs: ", session.running)
	lab.close_up.enter(session.items[session.items.keys()[-7]])
	await _run(d, "close-up through several Containers with the burner lit", func(t: float) -> void: d.mouse(Vector2(sin(t * 2.0) * 4.0, 0.0)))
	await d.picture("speed_closeup")
	lab.close_up.leave()


## What the library alone takes in 600 frames of a sixtieth of a second.
func _advance(session: LabSession, title: String) -> void:
	session.set_process(false)
	var times: Array[float] = []
	var factor := session.simulation.time_scale()
	for i: int in 600:
		if session.simulation.time_scale() != factor:
			session.simulation.set_time_scale(factor)
		var begun := Time.get_ticks_usec()
		session.simulation.advance(1.0 / 60.0)
		times.append((Time.get_ticks_usec() - begun) / 1000.0)
	session.set_process(true)
	print("%s: %s, speed %d at the end" % [title, _times(times), session.simulation.time_scale()])


func _screens(d: Student) -> void:
	for one: Array in [["periodic table", KEY_P], ["catalog", KEY_B], ["Lab Notebook", KEY_TAB], ["instructions", KEY_I], ["menu", KEY_ESCAPE]]:
		var begun := Time.get_ticks_usec()
		await d.key(one[1])
		await process_frame
		print("%s opens in %.0f ms: %s" % [one[0], (Time.get_ticks_usec() - begun) / 1000.0, d.app.front() != null])
		await _run(d, one[0], func(_t: float) -> void: d.app.front().queue_redraw())
		if one[0] == "menu":
			await d.click(d.button("Settings"))
			await _run(d, "settings", func(_t: float) -> void: d.app.front().queue_redraw())
			await d.key(KEY_ESCAPE)
		while d.app.front() != null:
			await d.key(KEY_ESCAPE)
