class_name KeyList
extends VBoxContainer
## Every key and what it does. Keys of the lab are looked up in the Input Map, so the list is right
## for the student's keyboard and for keys that were changed.

## Room for the keys in the first and the second column.
const KEYS_WIDE: Array[float] = [108.0, 76.0]
## Input actions or key names, then what they do.
const GROUPS: Array[Array] = [
	["Moving", [
		[[&"move_forward", &"move_left", &"move_back", &"move_right"], "Walk"],
		[[&"hurry"], "Run"],
		[[&"move_forward", &"move_forward"], "Tap twice and hold: run"],
		[[&"crouch"], "Crouch"],
		[[&"lean"], "Lean over the bench"],
	]],
	["With your hand", [
		[[&"use"], "Pick up, put down, hold to pour"],
		[[&"switch"], "Switch on, set to zero, stopper"],
		[[&"adjust_up"], "Choose or adjust"],
		[[&"stir"], "Hold to stir or swirl"],
		[[&"put_away"], "Put away"],
		[[&"let_go"], "Let go"],
	]],
	["Reading", [
		[[&"close_up"], "Look closely"],
		[[&"next_focus"], "Look at another part"],
		[[&"note_reading"], "Write down a reading"],
	]],
	["Session", [
		[["T"], "Speed of time: 1×, 10×, 60×"],
		[["Tab"], "Lab Notebook, answers and grade"],
		[["B"], "Catalog of Reagents and Apparatus"],
		[["P"], "Periodic table"],
		[["1", "5"], "Answer a Hazard"],
		[["I"], "Instructions"],
		[["H"], "Hint for the current step"],
		[["L"], "Hide or show the steps"],
		[["Esc"], "Menu"],
	]],
]


func _init(groups_wide: int = 1) -> void:
	add_theme_constant_override(&"separation", 4)
	var grid := GridContainer.new()
	grid.columns = groups_wide
	grid.add_theme_constant_override(&"h_separation", 28)
	grid.add_theme_constant_override(&"v_separation", 12)
	grid.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	add_child(grid)
	var number := -1
	for group: Array in GROUPS:
		number += 1
		var box := LabUi.column(3)
		box.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		grid.add_child(box)
		box.add_child(LabUi.label(group[0], &"Heading"))
		for entry: Array in group[1]:
			var line := LabUi.row(12)
			var keys := LabUi.row(3)
			var wide := KEYS_WIDE[number % groups_wide % 2]
			keys.custom_minimum_size.x = wide * LabUi.text_scale
			theme_changed.connect(func() -> void: keys.custom_minimum_size.x = wide * LabUi.text_scale)
			keys.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
			line.add_child(keys)
			for key: Variant in entry[0]:
				if key == "5":
					keys.add_child(LabUi.label("to", &"Small"))
				keys.add_child(LabKey.make(key if key is String else key_of(key)))
			line.add_child(LabUi.label(entry[1], &"", true))
			box.add_child(line)


## The name of the first key or mouse button of an input action.
static func key_of(action: StringName) -> String:
	var events := InputMap.action_get_events(action)
	if events.is_empty():
		return "none"
	if events[0] is InputEventMouseButton:
		match (events[0] as InputEventMouseButton).button_index:
			MOUSE_BUTTON_LEFT:
				return "Left"
			MOUSE_BUTTON_RIGHT:
				return "Right"
		return "Wheel"
	var key := events[0] as InputEventKey
	var code := key.keycode
	if code == KEY_NONE:
		code = key.physical_keycode
		var local := DisplayServer.keyboard_get_keycode_from_physical(code)
		if local != KEY_NONE:
			code = local
	return OS.get_keycode_string(code)
