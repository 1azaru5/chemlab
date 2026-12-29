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
	shows_bench = true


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
	var parts := menu(500.0, true)
	var left: VBoxContainer = parts.left
	left.add_child(gap(34))
	left.add_child(LabUi.label("ChemLab", &"Display"))
	left.add_child(LabUi.label("A chemistry lab that calculates the chemistry while you work.", &"Soft", true))
	left.add_child(gap(26))
	sandbox = LabUi.button("Open the Sandbox", func() -> void: app.begin(""), &"Primary")
	left.add_child(sandbox)
	left.add_child(LabUi.label("Any Reagent with any Apparatus. No goals.", &"Small", true))
	left.add_child(gap(22))
	left.add_child(_entry("Periodic table", func() -> void: app.open(PeriodicTableScreen.new())))
	left.add_child(_entry("Settings and keys", func() -> void: app.open(SettingsScreen.new())))
	left.add_child(_entry("About and licences", func() -> void: app.open(AboutScreen.new())))
	left.add_child(_entry("Quit", app.quit))

	var right: VBoxContainer = parts.right
	var title := LabUi.label("Guided Experiments", &"Section")
	title.add_theme_stylebox_override(&"normal", LabUi.flat(Color.TRANSPARENT, Color.TRANSPARENT, 0, Vector2(12.0, 0.0)))      # in line with the rows
	right.add_child(title)
	right.add_child(gap(4))
	for one: Dictionary in experiments():
		var line := _row(one)
		rows[one.id] = line
		right.add_child(line)


func first_focus() -> Control:
	return sandbox


func _entry(text: String, pressed: Callable) -> Button:
	var made := LabUi.button(text, pressed, &"Menu")
	made.alignment = HORIZONTAL_ALIGNMENT_LEFT
	return made


func _row(one: Dictionary) -> Button:
	var made := LabUi.button("", app.begin.bind(one.id), &"Row")
	made.accessibility_name = one.title
	var inside := LabUi.frame(12)
	made.add_child(inside)
	var line := LabUi.row(16)
	inside.add_child(line)
	var words := LabUi.column(2)
	words.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	line.add_child(words)
	line.add_child(LabGlyph.make(&"arrow", 16.0, LabUi.SOFT))
	words.add_child(LabUi.label(one.title, &"Heading", true))
	words.add_child(LabUi.label(one.objective, &"Soft", true))
	inside.minimum_size_changed.connect(func() -> void: made.custom_minimum_size.y = inside.get_combined_minimum_size().y)
	return made
