class_name ChemLab
extends Node
## The whole program: the menu first, then the lab with its HUD, and every screen over it.
## Screens reach the lab through `app.lab` and other screens through open(), close(), begin(),
## start_again() and go_to_menu().

const LAB := "res://lab/lab.tscn"
const DESIGN_SIZE := Vector2(1366.0, 768.0)
const REPORT_AFTER_S := 2.0          # time to see what happened before the Incident Report

signal screen_changed

var settings := LabSettings.new()
var lab: LabGame
var hud: LabHud
var guided := ""                     # Guided Experiment of this Session, empty in the Sandbox
var screens: Array[LabScreen] = []   # the last one is in front

var _layer := CanvasLayer.new()
var _loading := false
var _sessions := 0


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	get_window().title = "ChemLab"
	get_window().size_changed.connect(_fit)
	_fit()
	_layer.layer = 10
	add_child(_layer)
	settings.load_file()
	settings.changed.connect(_apply)
	_apply()
	open(MainMenu.new())
	# The lab loads in the background while the student reads the menu.
	ResourceLoader.load_threaded_request(LAB)


func _exit_tree() -> void:
	if lab == null and ResourceLoader.load_threaded_get_status(LAB) != ResourceLoader.THREAD_LOAD_INVALID_RESOURCE:
		# What was asked for has to be fetched, or it is never freed.
		ResourceLoader.load_threaded_get(LAB)
	OS.low_processor_usage_mode = false
	get_tree().paused = false


func front() -> LabScreen:
	return screens[-1] if not screens.is_empty() else null


func open(screen: LabScreen) -> void:
	screen.app = self
	screens.append(screen)
	_layer.add_child(screen)
	_arrange()


func close(screen: LabScreen) -> void:
	if not screen in screens:
		return
	screens.erase(screen)
	screen.queue_free()
	_arrange()
	if front() != null and front().first_focus() != null:
		front().first_focus().grab_focus.call_deferred()


func close_all() -> void:
	for screen: LabScreen in screens:
		screen.queue_free()
	screens.clear()
	_arrange()


## Starts a Session: a Guided Experiment by its id, or "" for the Sandbox.
func begin(new_guided: String) -> void:
	if _loading:
		return
	if lab == null:
		_loading = true
		var ready := await _load_lab(new_guided)
		_loading = false
		if not ready:
			return
	guided = new_guided
	_sessions += 1
	var result := lab.start_session({"seed": randi(), "guided": guided, "ambient_C": 25.0, "pressure_kPa": 101.325})
	if not result.get("ok", false):
		_fail(result.get("message", "The Session could not start."))
		return
	close_all()
	if guided != "":
		open(GuideScreen.new(true))


func start_again() -> void:
	begin(guided)


func go_to_menu() -> void:
	_sessions += 1
	if lab != null:
		lab.stop()
	for screen: LabScreen in screens:
		screen.queue_free()
	screens.clear()
	open(MainMenu.new())


func quit() -> void:
	settings.save_file()
	get_tree().quit()


func _load_lab(new_guided: String) -> bool:
	var title := "Opening the Sandbox"
	var detail := "Any Reagent with any Apparatus. No goals."
	for one: Dictionary in MainMenu.experiments():
		if one.id == new_guided:
			title = one.title
			detail = one.objective
	var loading := LoadingScreen.new(title, detail)
	close_all()
	open(loading)
	await get_tree().process_frame
	var progress: Array = [0.0]
	while ResourceLoader.load_threaded_get_status(LAB, progress) == ResourceLoader.THREAD_LOAD_IN_PROGRESS:
		loading.show_step("Building the room", 0.5 * float(progress[0]))
		await get_tree().process_frame
	var scene := ResourceLoader.load_threaded_get(LAB) as PackedScene
	if scene == null:
		_fail("The lab could not be loaded. Some files of the program may be missing.")
		return false
	loading.show_step("Building the room", 0.55)
	await get_tree().process_frame
	lab = scene.instantiate() as LabGame
	lab.start_at_once = false
	# This node goes on while the tree is paused. The lab must not.
	lab.process_mode = Node.PROCESS_MODE_PAUSABLE
	lab.preparing.connect(loading.show_step)
	var problem := [""]
	lab.failed.connect(func(reason: String) -> void: problem[0] = reason)
	add_child(lab)
	while not lab.is_prepared and problem[0] == "":
		await get_tree().process_frame
	if problem[0] != "":
		_fail(problem[0])
		lab.queue_free()
		lab = null
		return false
	lab.session.ended.connect(_on_session_ended)
	lab.hand.cabinet_requested.connect(func() -> void: open(CatalogScreen.new("apparatus")))
	lab.hand.shelf_requested.connect(func(reagent: String) -> void: open(CatalogScreen.new("reagents", CatalogScreen.key_of("reagent", reagent))))
	lab.hand.reading_requested.connect(func(item: LabItem) -> void: open(NotebookScreen.new(item)))
	lab.hand.board_requested.connect(_on_board_requested)
	hud = LabHud.new(self)
	add_child(hud)
	_apply()
	return true


func _on_board_requested(kind: StringName) -> void:
	if kind == &"periodic_table":
		open(PeriodicTableScreen.new())
	elif guided != "":
		open(GuideScreen.new())
	else:
		lab.prompt.show_notice("Nothing is written here. In a Guided Experiment you find the steps on it.")


func _fail(reason: String) -> void:
	go_to_menu()
	front().ask("The lab did not open", reason, "Quit ChemLab", quit)


func _on_session_ended() -> void:
	var number := _sessions
	await get_tree().create_timer(REPORT_AFTER_S, true).timeout
	if number == _sessions and screens.is_empty() and not lab.session.simulation.incident_report().is_empty():
		open(IncidentScreen.new())


func _apply() -> void:
	settings.apply(get_window(), lab.player if lab != null else null)


## The screens are laid out for a height of 768 and grow with the window.
func _fit() -> void:
	var now := Vector2(get_window().size)
	get_window().content_scale_factor = clampf(minf(now.x / DESIGN_SIZE.x, now.y / DESIGN_SIZE.y), 0.6, 6.0)


func _arrange() -> void:
	for screen: LabScreen in screens:
		screen.visible = screen == front()
	get_viewport().disable_3d = front() != null and front().hides_lab
	# A sheet of paper is only drawn again when something on it changes.
	OS.low_processor_usage_mode = front() != null and front().hides_lab
	get_tree().paused = front() != null and front().pauses and not front() is LoadingScreen
	if lab != null and lab.is_prepared:
		lab.set_playing(screens.is_empty() and lab.session.running)
		lab.prompt.visible = screens.is_empty()
		if hud != null:
			hud.visible = screens.is_empty()
	screen_changed.emit()


func _step_back() -> void:
	if not front().go_back() and front().can_go_back:
		front().close()


## A line that is being written on would keep the first Escape for itself.
func _input(event: InputEvent) -> void:
	if event.is_action_pressed(&"ui_cancel") and front() != null and get_viewport().gui_get_focus_owner() is LineEdit:
		get_viewport().set_input_as_handled()
		_step_back()


func _unhandled_key_input(event: InputEvent) -> void:
	var key := event as InputEventKey
	if key == null or not key.pressed or key.echo:
		return
	var code := key.keycode if key.keycode != KEY_NONE else key.physical_keycode
	if code == KEY_ESCAPE:
		if front() != null:
			_step_back()
		elif lab != null and lab.session.running:
			open(PauseScreen.new())
		get_viewport().set_input_as_handled()
	elif front() is GuideScreen and code == KEY_I:
		front().close()
		get_viewport().set_input_as_handled()
	elif front() == null and lab != null and lab.is_playing() and hud.press(code):
		get_viewport().set_input_as_handled()
