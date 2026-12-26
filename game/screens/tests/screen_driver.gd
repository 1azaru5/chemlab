class_name ScreenDriver
extends LabDriver
## Plays the whole program with simulated keys and mouse, screens included.

var app: ChemLab


## Opens the menu. Settings and reports go to places of their own.
func start_app(reports: String) -> void:
	LabSettings.path = "user://settings_test.cfg"
	DirAccess.remove_absolute(LabSettings.path)
	ReportScreen.folder = reports
	app = (load("res://screens/main.tscn") as PackedScene).instantiate() as ChemLab
	tree.root.add_child(app)
	await wait(0.5)


func end() -> void:
	print("%s failures" % failures if failures > 0 else "all checks passed")
	DirAccess.remove_absolute(LabSettings.path)
	app.queue_free()
	await tree.process_frame
	await tree.process_frame
	tree.quit(1 if failures > 0 else 0)


## Starts a Session from the menu, or the Sandbox with "".
func enter(guided: String) -> bool:
	var menu := app.front() as MainMenu
	await click(menu.sandbox if guided == "" else menu.rows[guided])
	var ready := await until(func() -> bool: return app.lab != null and app.lab.is_prepared and not app.front() is LoadingScreen and app.lab.session.running, 90.0)
	if not check(ready, "the Session opens"):
		return false
	lab = app.lab
	if not lab.hand.message.is_connected(_print_message):
		lab.hand.message.connect(_print_message)
		lab.session.event_happened.connect(func(event: Dictionary) -> void:
			if event.type in ["broke", "hazard_raised", "score_changed", "session_ended", "overflow", "step_done", "ignited"]:
				print("  event: ", event.type, " ", event.text))
	if guided != "":
		await key(KEY_ENTER)
	check(app.front() == null and lab.is_playing(), "in the lab")
	return true


func _print_message(text: String) -> void:
	print("  message: ", text)


func key(code: Key, letter: String = "") -> void:
	for pressed: bool in [true, false]:
		var event := InputEventKey.new()
		event.keycode = code
		event.physical_keycode = code
		event.unicode = letter.unicode_at(0) if letter != "" else 0
		event.pressed = pressed
		Input.parse_input_event(event)
		await tree.process_frame
	await tree.process_frame


func write(text: String) -> void:
	for letter: String in text:
		await key(OS.find_keycode_from_string(letter.to_upper()), letter)
	await wait(0.05)


func click(control: Control, twice: bool = false) -> void:
	if control == null:
		return
	var at := control.get_global_rect().get_center() * tree.root.content_scale_factor
	for pressed: bool in [true, false, true, false] if twice else [true, false]:
		var event := InputEventMouseButton.new()
		event.button_index = MOUSE_BUTTON_LEFT
		event.position = at
		event.global_position = at
		event.pressed = pressed
		event.double_click = twice and pressed
		Input.parse_input_event(event)
		await wait(0.04)
	await wait(0.1)


func button(text: String) -> Button:
	for one: Node in app.front().find_children("*", "Button", true, false):
		if (one as Button).text == text:
			return one
	check(false, "there is a button '%s'" % text)
	return null


## A picture of a screen, also when nothing on it changes.
func snap(title: String) -> void:
	if shots == "":
		return
	await wait(0.25)
	if app.front() != null:
		app.front().queue_redraw()
	await RenderingServer.frame_post_draw
	tree.root.get_texture().get_image().save_png(shots.path_join(title + ".png"))


## Takes something as a student does: B, type, Enter, Enter.
func fetch(words: String, kind: String) -> LabItem:
	await key(KEY_B)
	if not check(app.front() is CatalogScreen, "B opens the catalog"):
		return null
	await write(words)
	await key(KEY_ENTER)
	await key(KEY_ENTER)
	await wait(0.15)
	var held := lab.hand.held
	check(app.front() == null and held != null and (held.kind == kind or held.reagent.get("id", "") == kind), "%s is in the hand" % kind)
	return held


## Puts what is held away with X, looking at nothing.
func put_away() -> void:
	await aim_at(lab.player.camera.global_position + Vector3(0.3, 1.2, 0.3))
	await tap(&"put_away")
	check(lab.hand.held == null, "the hand is empty again")
