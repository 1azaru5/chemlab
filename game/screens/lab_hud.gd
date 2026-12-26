class_name LabHud
extends CanvasLayer
## What floats over the lab while the student works. The crosshair, the key hints and the short
## messages belong to LabPrompt; this holds the rest and listens to the Session.

const MARGIN := 14
const TICK_S := 0.25

var app: ChemLab
var status := StatusPlate.new()
var guide := GuidePanel.new()
var banner := HazardBanner.new()

var _frame := LabUi.frame(MARGIN)
var _edge := Control.new()
var _until_tick := 0.0


func _init(new_app: ChemLab) -> void:
	app = new_app
	layer = 3
	_edge.set_anchors_preset(Control.PRESET_FULL_RECT)
	_edge.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_edge.draw.connect(func() -> void:
		_edge.draw_rect(Rect2(Vector2.ZERO, _edge.size).grow(-4.0), LabUi.ACCENT, false, 8.0))
	add_child(_edge)
	_frame.theme = LabUi.theme()
	banner.theme = LabUi.theme()
	add_child(_frame)
	_frame.add_child(guide)
	_frame.add_child(status)
	add_child(banner)
	_edge.visible = false
	banner.chosen.connect(func(hazard: int, action: String) -> void: app.lab.session.respond(hazard, action))
	banner.resized.connect(_make_room)
	banner.visibility_changed.connect(_make_room)


func _ready() -> void:
	var session := app.lab.session
	session.started.connect(_on_started)
	session.event_happened.connect(_on_event)
	session.safety_changed.connect(_on_safety)
	session.responded.connect(_on_responded)
	app.lab.close_up.entered.connect(func(_item: LabItem) -> void: app.lab.prompt.set_crosshair(false))
	app.lab.close_up.left.connect(func() -> void: app.lab.prompt.set_crosshair(true))


func _process(delta: float) -> void:
	_until_tick -= delta
	if _until_tick > 0.0:
		return
	_until_tick = TICK_S
	if app.lab.session.loaded:
		var now := app.lab.session.simulation.clock()
		status.show_clock(now)
		banner.tick(now)


## Keys of the HUD. ChemLab passes them on while the student is in the lab.
func press(key: Key) -> bool:
	var session := app.lab.session
	if key >= KEY_1 and key <= KEY_9:
		return banner.press(key - KEY_0)
	if key >= KEY_KP_1 and key <= KEY_KP_9:
		return banner.press(key - KEY_KP_0)
	match key:
		KEY_T:
			var next := StatusPlate.SPEEDS[(StatusPlate.SPEEDS.find(session.simulation.time_scale()) + 1) % StatusPlate.SPEEDS.size()]
			var result := session.set_time_scale(next)
			status.show_speed(session.simulation.time_scale())
			if not result.ok:
				app.lab.prompt.show_notice(result.message, &"minus")
			return true
		KEY_H:
			guide.toggle_hint()
			return guide.visible
		KEY_L:
			guide.toggle_folded()
			return guide.visible
		KEY_I:
			if guide.visible:
				app.open(GuideScreen.new())
			return guide.visible
		KEY_TAB:
			var target := app.lab.hand.target as LabItem
			app.open(NotebookScreen.new(target if target != null and target.entry.has("graduations") else null))
			return true
		KEY_B:
			app.open(CatalogScreen.new())
			return true
		KEY_P:
			app.open(PeriodicTableScreen.new())
			return true
	return false


func _on_started(options: Dictionary) -> void:
	banner.forget()
	guide.folded = false
	guide.show_state(app.lab.session.simulation.guided_state() if options.get("guided", "") != "" else {})
	status.show_speed(1)
	app.lab.prompt.clear()


func _on_event(event: Dictionary) -> void:
	var prompt := app.lab.prompt
	match event.type:
		"time_scale_changed":
			status.show_speed(int(event.factor))
		"step_done":
			guide.show_state(app.lab.session.simulation.guided_state())
			prompt.show_notice(event.text, &"check")
		"score_changed":
			# The banner already tells the rest.
			if event.rule not in HazardBanner.TITLES and event.rule != "wrong_response":
				var change: float = event.change
				var points := "" if is_zero_approx(change) else "  (Safety Score %+.0f)" % change
				prompt.show_notice(String(event.text) + points.replace("-", "\u2212"), &"warning" if change <= 0.0 else &"check")
		"session_ended":
			prompt.show_target("")
		"overflow", "ignited", "hazard_cleared", "broke":
			prompt.show_notice(event.text, &"check" if event.type == "hazard_cleared" else &"warning")


func _on_safety(safety: Dictionary) -> void:
	status.show_safety(safety)
	banner.show_safety(safety, app.lab.session.simulation.clock())


func _on_responded(hazard: int, _action: String, result: Dictionary) -> void:
	banner.show_result(hazard, result, app.lab.session.simulation.clock())
	banner.tick(app.lab.session.simulation.clock())


## The banner pushes everything else down instead of covering it.
func _make_room() -> void:
	var top := roundi(banner.size.y) if banner.visible else 0
	_edge.visible = banner.visible
	_frame.add_theme_constant_override(&"margin_top", MARGIN + top)
	app.lab.prompt.set_top(top)
