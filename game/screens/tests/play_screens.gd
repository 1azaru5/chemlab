extends SceneTree
## Plays the menu, every Guided Experiment's start, the HUD, a minor and a severe Hazard with
## simulated keys and mouse.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://screens/tests/play_screens.gd [-- --shots=/abs/folder]

var d: LabDriver
var app: ChemLab


func _initialize() -> void:
	_play.call_deferred()


func _key(code: Key) -> void:
	for pressed: bool in [true, false]:
		var event := InputEventKey.new()
		event.keycode = code
		event.physical_keycode = code
		event.pressed = pressed
		Input.parse_input_event(event)
		await d.wait(0.05)
	await d.wait(0.1)


func _click(control: Control) -> void:
	var at := control.get_global_rect().get_center() * root.content_scale_factor
	for pressed: bool in [true, false]:
		var event := InputEventMouseButton.new()
		event.button_index = MOUSE_BUTTON_LEFT
		event.position = at
		event.global_position = at
		event.pressed = pressed
		Input.parse_input_event(event)
		await d.wait(0.05)
	await d.wait(0.1)


func _shot(title: String) -> void:
	if d.shots != "":
		await d.wait(0.3)
		await _snap(title)


## A screen on which nothing changes is not drawn again by itself, so this asks for it.
func _snap(title: String) -> void:
	if d.shots == "":
		return
	if app.front() != null:
		app.front().queue_redraw()
	await RenderingServer.frame_post_draw
	root.get_texture().get_image().save_png(d.shots.path_join(title + ".png"))


func _button(text: String) -> Button:
	for one: Node in app.front().find_children("*", "Button", true, false):
		if (one as Button).text == text:
			return one
	d.check(false, "there is a button '%s'" % text)
	return null


func _play() -> void:
	LabSettings.path = "user://settings_test.cfg"
	DirAccess.remove_absolute(LabSettings.path)
	d = LabDriver.new(self)
	app = (load("res://screens/main.tscn") as PackedScene).instantiate() as ChemLab
	root.add_child(app)
	await d.wait(0.5)
	var menu := app.front() as MainMenu
	d.check(menu != null and menu.rows.size() == 4, "the menu shows four Guided Experiments")
	d.check(root.disable_3d, "the lab is not drawn behind the menu")
	await _shot("menu")

	# Settings, by mouse and keys, and kept in a file.
	await _click(_button("Settings and keys"))
	var screen := app.front() as SettingsScreen
	d.check(screen != null, "settings open")
	await _key(KEY_RIGHT)
	d.check(is_equal_approx(app.settings.values.sensitivity, 1.1), "an arrow key moves the slider: %s" % app.settings.values.sensitivity)
	(screen.controls["volume"] as Control).grab_focus()
	await _key(KEY_LEFT)
	d.check(is_equal_approx(app.settings.values.volume, 0.95) and is_equal_approx(AudioServer.get_bus_volume_linear(0), 0.95), "the volume is turned down: %s" % app.settings.values.volume)
	await _click((screen.controls["invert_y"] as Node).get_child(1) as Control)
	await _shot("settings")
	await _click((screen.controls["text_size"] as Node).get_child(2) as Control)
	await _shot("settings_largest")
	await _key(KEY_ESCAPE)
	d.check(app.front() is MainMenu, "Escape leaves the settings")
	await _shot("menu_largest")
	var again := LabSettings.new()
	again.load_file()
	d.check(again.values.invert_y and is_equal_approx(again.values.sensitivity, 1.1) and is_equal_approx(again.values.volume, 0.95) and is_equal_approx(again.values.text_size, 1.3), "the settings are kept: %s" % again.values)

	# Into every Guided Experiment and back.
	for id: String in MainMenu.ORDER:
		menu = app.front() as MainMenu
		var first := app.lab == null
		if first:
			menu.rows[id].grab_focus()
			_key(KEY_ENTER)
			await d.wait(0.2)
			d.check(app.front() is LoadingScreen, "a loading screen")
			await _snap("loading")
			var last := Time.get_ticks_msec()
			var longest := 0
			var slowest := ""
			while app.front() is LoadingScreen:
				await process_frame
				if Time.get_ticks_msec() - last > longest:
					longest = Time.get_ticks_msec() - last
					slowest = String((app.front() as LoadingScreen)._step.text) if app.front() is LoadingScreen else "start"
				last = Time.get_ticks_msec()
			print("  longest time without a new picture while loading: %d ms (%s)" % [longest, slowest])
		else:
			await _click(menu.rows[id])
		if not d.check(await d.until(func() -> bool: return app.front() is GuideScreen, 60.0), "the instructions of %s open" % id):
			quit(1)
			return
		d.lab = app.lab
		d.check(app.lab.session.simulation.guided_state().id == id, "it is %s" % id)
		await _shot("guide_" + id)
		if first:
			await _key(KEY_PAGEDOWN)
			for scroll: ScrollContainer in app.front().scrollers:
				d.check(scroll.scroll_vertical > 0, "Page Down scrolls")
			await _key(KEY_UP)
			await _shot("guide_scrolled")
		await _key(KEY_ENTER)
		d.check(app.front() == null and app.lab.is_playing() and not root.disable_3d, "in the lab")
		d.check(app.hud.guide.visible, "the current step is on the HUD")
		if first:
			d.check(app.lab.player.invert_y and is_equal_approx(app.lab.player.sensitivity, 1.1), "the settings reach the student")
			await _shot("lab_largest")
			app.settings.set_value("text_size", 1.0)
			app.settings.set_value("invert_y", false)
			app.settings.set_value("sensitivity", 1.0)
			await _hud_test()
		await _key(KEY_ESCAPE)
		d.check(app.front() is PauseScreen and paused, "Escape opens the menu")
		var clock := app.lab.session.simulation.clock()
		await d.wait(0.5)
		d.check(app.lab.session.simulation.clock() == clock, "time stands still")
		await _click(_button("Main menu"))
		if first:
			await _shot("question")
			await _key(KEY_ESCAPE)
			d.check(app.front() is PauseScreen, "Escape says no")
			await _click(_button("Main menu"))
		await _click(_button("Yes, leave"))
		d.check(app.front() is MainMenu and not app.lab.session.running, "back in the menu")

	await _hazards()
	await _sizes()
	print("%s failures" % d.failures if d.failures > 0 else "all checks passed")
	DirAccess.remove_absolute(LabSettings.path)
	app.queue_free()
	await process_frame
	await process_frame
	quit(1 if d.failures > 0 else 0)


func _hud_test() -> void:
	var lab := app.lab
	await _shot("hud_start")
	await _key(KEY_H)
	d.check(app.hud.guide.hint_shown, "H shows the hint")
	await _shot("hud_hint")
	await _key(KEY_T)
	d.check(lab.session.simulation.time_scale() == 10, "T speeds time up")
	await _key(KEY_T)
	d.check(lab.session.simulation.time_scale() == 60, "and further")
	await _shot("hud_60x")
	await _key(KEY_T)
	d.check(lab.session.simulation.time_scale() == 1, "and back")
	await _key(KEY_I)
	d.check(app.front() is GuideScreen, "I opens the instructions")
	await _key(KEY_I)
	d.check(app.front() == null, "and closes them")
	for item: String in ["goggles", "gloves", "lab_coat"]:
		lab.session.wear(item, true)
	await d.wait(0.5)
	d.check(app.hud.guide.state.step == 1, "the panel moves to the next step")
	d.check(not app.hud.guide.hint_shown, "the old hint is gone")
	await _shot("hud_step_done")
	await d.walk_to(1.9, 1.8)
	await d.walk_to(0.35, 1.25)
	var flask := await d.bring("apparatus", "flask_250", Vector3(0.3, 0.9, 0.5))
	lab.hand.take("reagent", "water")
	await d.look(flask, 0.05)
	await _shot("hud_holding")
	await d.pour_until(func() -> bool: return flask.liquid_mL() > 60.0, 80.0)
	lab.hand.put_back()
	await d.look(flask, 0.05)
	await d.tap(&"close_up")
	await d.wait(0.8)
	await _key(KEY_L)
	d.check(app.hud.guide.folded, "L folds the steps away")
	await _shot("close_up")
	await d.tap(&"close_up")
	await d.wait(0.5)


func _hazards() -> void:
	await _click((app.front() as MainMenu).sandbox)
	var lab := app.lab
	d.check(app.front() == null and lab.session.running and not app.hud.guide.visible, "the Sandbox starts")
	lab.hand.message.connect(func(text: String) -> void: print("  message: ", text))
	# Minor: a careless pour with everything worn, answered with a wrong and then a right key.
	for item: String in ["goggles", "gloves", "lab_coat"]:
		lab.session.wear(item, true)
	await _splash()
	d.check(lab.session.running and app.hud.banner.visible, "a minor Hazard shows the banner")
	await _shot("banner")
	var active := (lab.session.safety.active as Array).size()
	var score: float = lab.session.safety.score
	await _key(KEY_1)
	d.check(lab.session.safety.score < score, "the extinguisher does not help: %s to %s" % [score, lab.session.safety.score])
	await _shot("banner_wrong")
	await _key(KEY_2)
	await d.wait(0.4)
	await _shot("banner_answering")
	d.check(await d.until(func() -> bool: return (lab.session.safety.active as Array).size() < active, 30.0), "the eyewash ends it")
	await _shot("banner_over")
	d.check(app.hud.banner.visible == not (lab.session.safety.active as Array).is_empty(), "the banner goes with the Hazard")
	# Severe: the same without goggles.
	await _key(KEY_ESCAPE)
	await _click(_button("Start again"))
	await _click(_button("Yes, start again"))
	d.check(app.front() == null and lab.session.running and lab.session.items.size() == 4, "the Session starts again")
	await _splash()
	d.check(not lab.session.running, "a severe Hazard ends the Session")
	await _shot("severe")
	d.check(await d.until(func() -> bool: return app.front() is IncidentScreen, 5.0), "the Incident Report opens")
	await _shot("incident")
	await _key(KEY_ENTER)
	await d.wait(0.3)
	d.check(app.front() == null and lab.session.running and lab.session.safety.score == 100.0, "Try again starts a new Session")
	d.check(not app.hud.banner.visible, "without the old banner")


## Other window sizes, picture quality and what an open screen costs.
func _sizes() -> void:
	app.settings.set_value("smoothing", 2)
	d.check(root.msaa_3d == Viewport.MSAA_4X, "4x smooth edges")
	app.settings.set_value("smoothing", 1)
	app.settings.set_value("full_screen", true)
	await d.wait(0.3)
	print("  window mode after choosing full screen: ", root.mode)
	app.settings.set_value("full_screen", false)
	await d.wait(0.3)
	app.go_to_menu()
	app.begin("gas")
	await d.wait(0.3)
	print("  draw calls with the instructions open: ", RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME))
	for wide: Vector2i in [Vector2i(1920, 1080), Vector2i(1024, 768)]:
		root.size = wide
		await d.wait(0.3)
		print("  window %s, scale %.2f" % [root.size, root.content_scale_factor])
		await _shot("guide_%d" % wide.x)
	app.front().close()
	await _shot("hud_1024")
	root.size = Vector2i(1366, 768)
	for shown: bool in [true, false]:
		app.hud.visible = shown
		app.lab.prompt.visible = shown
		await d.wait(0.5)
		print("  draw calls in the lab %s the HUD: %d" % ["with" if shown else "without", RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME)])


func _splash() -> void:
	var lab := app.lab
	await d.walk_to(1.9, 1.8)
	await d.walk_to(0.35, 1.25)
	var flask := await d.bring("apparatus", "flask_125", Vector3(0.1, 0.9, 0.5))
	lab.hand.take("reagent", "hcl_6m")
	await d.look(flask, 0.06)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 400.0))
	await d.until(func() -> bool: return not (lab.session.safety.active as Array).is_empty(), 6.0)
	d.send(&"use", false)
	await d.wait(0.1)
