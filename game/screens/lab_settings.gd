class_name LabSettings
extends RefCounted
## What the student has chosen for themselves. Kept in user://settings.cfg between runs.

signal changed

const DEFAULTS: Dictionary[String, Variant] = {"sensitivity": 1.0, "field_of_view": 70.0, "invert_y": false,
		"volume": 1.0, "text_size": 1.0, "full_screen": false, "smoothing": 1}
const LEAST: Dictionary[String, float] = {"sensitivity": 0.2, "field_of_view": 50.0, "volume": 0.0, "text_size": 1.0,
		"smoothing": 0.0}
const MOST: Dictionary[String, float] = {"sensitivity": 3.0, "field_of_view": 100.0, "volume": 1.0, "text_size": 1.3,
		"smoothing": 2.0}

## Tests choose another file, so that they leave the student's own settings alone.
static var path := "user://settings.cfg"

var values: Dictionary[String, Variant] = DEFAULTS.duplicate()


func load_file() -> void:
	var file := ConfigFile.new()
	if file.load(path) != OK:
		return
	for what: String in DEFAULTS:
		var value: Variant = file.get_value("settings", what, DEFAULTS[what])
		# A damaged file must not give a camera without a view.
		if typeof(value) == typeof(DEFAULTS[what]):
			values[what] = _fit(what, value)


func set_value(what: String, value: Variant) -> void:
	value = _fit(what, value)
	if values[what] == value:
		return
	values[what] = value
	changed.emit()


func save_file() -> void:
	var file := ConfigFile.new()
	for what: String in values:
		file.set_value("settings", what, values[what])
	var problem := file.save(path)
	if problem != OK:
		push_warning("The settings could not be saved: %s" % error_string(problem))


func _fit(what: String, value: Variant) -> Variant:
	if value is bool:
		return value
	if value is int:
		return clampi(value, int(LEAST[what]), int(MOST[what]))
	return clampf(value, LEAST[what], MOST[what]) if is_finite(value) else DEFAULTS[what]


func apply(window: Window, player: LabPlayer) -> void:
	if LabUi.text_scale != values.text_size:
		LabUi.set_text_scale(values.text_size)
	# 0 has no value in decibels, so silence is a switch of its own.
	AudioServer.set_bus_mute(0, values.volume <= 0.0)
	if values.volume > 0.0:
		AudioServer.set_bus_volume_linear(0, values.volume)
	window.msaa_3d = values.smoothing as Viewport.MSAA
	var mode := Window.MODE_FULLSCREEN if values.full_screen else Window.MODE_WINDOWED
	if values.full_screen != (window.mode == Window.MODE_FULLSCREEN or window.mode == Window.MODE_EXCLUSIVE_FULLSCREEN):
		window.mode = mode
	if player != null:
		player.sensitivity = values.sensitivity
		player.invert_y = values.invert_y
		player.field_of_view = values.field_of_view
