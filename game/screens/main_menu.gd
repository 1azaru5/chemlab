class_name MainMenu
extends LabScreen
## The first screen: the Sandbox, the four Guided Experiments, settings and quit.

const FOLDER := "res://data/experiments"
## The order in which an introductory course takes them. Others follow after these.
const ORDER: Array[String] = ["titration", "calorimetry", "gravimetric", "gas"]

var sandbox: Button
var rows: Dictionary[String, Button] = {}


func _init() -> void:
	super()
	can_go_back = false


## Title and objective of every Guided Experiment, without waiting for the lab to load.
static func experiments() -> Array[Dictionary]:
	var found: Array[Dictionary] = []
	for file: String in ResourceLoader.list_directory(FOLDER):
		if file.get_extension() == "json":
			var entry: Variant = JSON.parse_string(FileAccess.get_file_as_string(FOLDER.path_join(file)))
			if entry is Dictionary:
				found.append({"id": entry.id, "title": entry.title, "objective": entry.objective})
	var place := func(one: Dictionary) -> int: return ORDER.find(one.id) if one.id in ORDER else ORDER.size()
	found.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return place.call(a) < place.call(b))
	return found


func _build() -> void:
	var halves := LabUi.row(72)
	body.add_child(halves)
	var left := LabUi.column(12)
	left.custom_minimum_size.x = 340.0
	left.alignment = BoxContainer.ALIGNMENT_CENTER
	halves.add_child(left)
	left.add_child(LabUi.label("ChemLab", &"Display"))
	left.add_child(LabUi.label("A chemistry laboratory where the chemistry is real.", &"Soft", true))
	left.add_child(_gap(18))
	sandbox = LabUi.button("Open the Sandbox", func() -> void: app.begin(""), &"Primary")
	left.add_child(sandbox)
	left.add_child(LabUi.label("Any Reagent with any Apparatus. No goals.", &"Small", true))
	left.add_child(_gap(18))
	left.add_child(LabUi.button("Periodic table", func() -> void: app.open(PeriodicTableScreen.new())))
	left.add_child(LabUi.button("Settings and keys", func() -> void: app.open(SettingsScreen.new())))
	left.add_child(LabUi.button("About and licences", func() -> void: app.open(AboutScreen.new())))
	left.add_child(LabUi.button("Quit", app.quit))

	var right := scrolling(halves, 1.0, 0)
	right.alignment = BoxContainer.ALIGNMENT_CENTER
	right.size_flags_vertical = Control.SIZE_EXPAND_FILL
	(right.get_parent() as Control).size_flags_vertical = Control.SIZE_EXPAND_FILL
	right.add_child(LabUi.label("Guided Experiments", &"Heading"))
	right.add_child(_gap(10))
	right.add_child(LabUi.rule())
	var number := 0
	for one: Dictionary in experiments():
		number += 1
		var line := _row(number, one)
		rows[one.id] = line
		right.add_child(line)
		right.add_child(LabUi.rule())


func first_focus() -> Control:
	return sandbox


func _gap(high: float) -> Control:
	var space := Control.new()
	space.custom_minimum_size.y = high
	return space


func _row(number: int, one: Dictionary) -> Button:
	var made := LabUi.button("", app.begin.bind(one.id), &"Row")
	made.tooltip_text = ""
	made.accessibility_name = one.title
	var inside := LabUi.frame(16)
	made.add_child(inside)
	var line := LabUi.row(18)
	inside.add_child(line)
	var digit := LabUi.label(str(number), &"Title")
	digit.custom_minimum_size.x = 26.0
	digit.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	line.add_child(digit)
	var words := LabUi.column(3)
	words.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	line.add_child(words)
	words.add_child(LabUi.label(one.title, &"Heading", true))
	words.add_child(LabUi.label(one.objective, &"Soft", true))
	line.add_child(LabGlyph.make(&"arrow", 18.0, LabUi.SOFT))
	inside.minimum_size_changed.connect(func() -> void: made.custom_minimum_size.y = inside.get_combined_minimum_size().y)
	return made
