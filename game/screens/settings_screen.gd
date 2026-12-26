class_name SettingsScreen
extends LabScreen
## Settings on the left, the list of keys on the right. Everything takes effect at once.

const SIZES: Dictionary[String, Variant] = {"Normal": 1.0, "Large": 1.15, "Largest": 1.3}
const SWITCH: Dictionary[String, Variant] = {"Off": false, "On": true}
const SMOOTHING: Dictionary[String, Variant] = {"Off": 0, "2×": 1, "4×": 2}

var controls: Dictionary[String, Control] = {}
var _sample := AudioStreamPlayer.new()   # so that the student hears how loud it is


func _build() -> void:
	var parts := sheet("Settings")
	var left := scrolling(parts.content, 0.62, 14)
	_slider(left, "sensitivity", "Mouse sensitivity", 0.1, func(value: float) -> String: return "%.1f" % value)
	_slider(left, "field_of_view", "Field of view", 5.0, func(value: float) -> String: return "%.0f°" % value)
	_slider(left, "volume", "Sound volume", 0.05, func(value: float) -> String: return "%.0f %%" % (value * 100.0) if value > 0.0 else "Off")
	_sample.stream = LabSound.ONCE[&"glass_down_small"]
	add_child(_sample)
	(controls["volume"] as HSlider).value_changed.connect(func(_now: float) -> void:
		if not _sample.playing:
			_sample.play())
	_choice(left, "invert_y", "Inverted look", "Moving the mouse up looks down.", SWITCH)
	_choice(left, "text_size", "Text size", "", SIZES)
	_choice(left, "full_screen", "Full screen", "", SWITCH)
	_choice(left, "smoothing", "Smooth edges", "Anti-aliasing. Off is fastest, 4× looks best.", SMOOTHING)
	var right := scrolling(parts.content, 1.0)
	right.add_child(KeyList.new(2))
	var buttons: HBoxContainer = parts.buttons
	buttons.add_child(LabUi.button("Done", close, &"Primary"))
	buttons.add_child(LabUi.button("Standard settings", _reset))
	_to_top()


func first_focus() -> Control:
	return controls["sensitivity"]


## The first slider takes the focus before everything has its place, which can scroll it away.
func _to_top() -> void:
	for i: int in 2:
		await get_tree().process_frame
	if is_inside_tree():
		scrollers[0].scroll_vertical = 0


func _exit_tree() -> void:
	app.settings.save_file()


func _slider(parent: Container, what: String, title: String, step: float, words: Callable) -> void:
	var box := LabUi.column(4)
	parent.add_child(box)
	var line := LabUi.row()
	box.add_child(line)
	line.add_child(LabUi.label(title, &"Strong", true))
	var value := LabUi.label(words.call(app.settings.values[what]))
	line.add_child(value)
	var slider := HSlider.new()
	slider.min_value = LabSettings.LEAST[what]
	slider.max_value = LabSettings.MOST[what]
	slider.step = step
	slider.value = app.settings.values[what]
	slider.custom_minimum_size.y = 28.0
	slider.accessibility_name = title
	slider.value_changed.connect(func(now: float) -> void:
		value.text = words.call(now)
		app.settings.set_value(what, now))
	# The engine gives a slider with the focus no ring of its own.
	slider.draw.connect(func() -> void:
		if slider.has_focus():
			slider.draw_style_box(slider.get_theme_stylebox(&"focus"), Rect2(Vector2.ZERO, slider.size)))
	slider.focus_entered.connect(slider.queue_redraw)
	slider.focus_exited.connect(slider.queue_redraw)
	box.add_child(slider)
	controls[what] = slider


func _choice(parent: Container, what: String, title: String, detail: String, choices: Dictionary[String, Variant]) -> void:
	# Off and On stand beside their title, so that all settings fit without scrolling.
	var line: BoxContainer = LabUi.row() if choices == SWITCH else LabUi.column(6)
	parent.add_child(line)
	var words := LabUi.column(0)
	words.alignment = BoxContainer.ALIGNMENT_CENTER
	words.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	line.add_child(words)
	words.add_child(LabUi.label(title, &"Strong", true))
	if detail != "":
		words.add_child(LabUi.label(detail, &"Small", true))
	var group := ButtonGroup.new()
	var set_of := LabUi.row(4)
	set_of.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	line.add_child(set_of)
	for name_of: String in choices:
		var one := LabUi.button(name_of, func() -> void: app.settings.set_value(what, choices[name_of]))
		one.toggle_mode = true
		one.button_group = group
		one.button_pressed = is_same(choices[name_of], app.settings.values[what])
		one.accessibility_name = "%s: %s" % [title, name_of]
		set_of.add_child(one)
	controls[what] = set_of


func _reset() -> void:
	for what: String in LabSettings.DEFAULTS:
		app.settings.set_value(what, LabSettings.DEFAULTS[what])
	var fresh := SettingsScreen.new()
	app.open(fresh)
	app.close(self)
