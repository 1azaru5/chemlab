class_name GuideScreen
extends LabScreen
## The instructions of the Guided Experiment on one sheet: objective, background, what is needed
## and where to find it, and all steps with the current one marked.

## Where fixed Apparatus stands, in words. The places are those of room.tscn.
const PLACES: Dictionary[String, String] = {
	"balance": "On the balance table, in the corner past the coat hooks",
	"barometer": "On the wall above the balance table",
	"drying_oven": "On the long bench past the coat hooks",
}
const SAFETY: Dictionary[String, String] = {
	"goggles": "On the wall hooks", "gloves": "On the wall hooks", "lab_coat": "On the wall hooks",
	"fume_hood": "Built into the room", "eyewash": "On the wall, next to the fire extinguisher",
	"fire_extinguisher": "On the wall, next to the eyewash",
}
const SHELVES: Dictionary[String, String] = {
	"ReagentWest": "On the shelves near the fume hood",
	"ReagentSouth": "On the shelves next to the coat hooks",
	"IslandShelf": "On the shelf of the middle bench",
}

## Opened before the student begins, not to look something up.
var first_time := false
var begin_button: Button


func _init(new_first_time: bool = false) -> void:
	super()
	first_time = new_first_time


func _build() -> void:
	var state := app.lab.session.simulation.guided_state()
	var parts := sheet(state.title, "GUIDED EXPERIMENT")
	var left := scrolling(parts.content, 1.0)
	left.add_child(LabUi.label("Objective", &"Heading"))
	left.add_child(LabUi.label(state.objective, &"", true))
	left.add_child(_gap())
	left.add_child(LabUi.label("Background", &"Heading"))
	left.add_child(LabUi.label(state.background, &"", true))

	var right := scrolling(parts.content, 1.25)
	right.add_child(LabUi.label("Steps", &"Heading"))
	var steps: Array = state.steps
	for i: int in steps.size():
		right.add_child(step_line(i, steps[i], i == int(state.step)))
	right.add_child(_gap())
	right.add_child(LabUi.label("What you need", &"Heading"))
	# Sorted by place, so that one walk is enough for each.
	var by_place: Dictionary[String, Array] = {}
	for need: Dictionary in needs(app):
		var place := where(need)
		if not by_place.has(place):
			by_place[place] = []
		by_place[place].append(need)
	for place: String in by_place:
		right.add_child(LabUi.rule())
		right.add_child(LabUi.label(place, &"Soft", true))
		var list := LabUi.column(4)
		right.add_child(list)
		for need: Dictionary in by_place[place]:
			var line := LabUi.row(16)
			list.add_child(line)
			var count := int(need.get("count", 1))
			var name_of := LabUi.label(String(need.name).left(1).to_upper() + String(need.name).substr(1) + (" (%d)" % count if count > 1 else ""), &"Strong", true)
			name_of.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
			line.add_child(name_of)
			line.add_child(LabUi.label(need.use, &"", true))
	right.add_child(LabUi.rule())

	var buttons: HBoxContainer = parts.buttons
	begin_button = LabUi.button("Go into the lab" if first_time else "Back to the lab", close, &"Primary")
	buttons.add_child(begin_button)
	if first_time:
		buttons.add_child(LabUi.button("Main menu", app.go_to_menu))
	var help := LabUi.label("In the lab, I opens these instructions again. H gives a hint for the current step.", &"Small", true)
	help.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	help.size_flags_vertical = Control.SIZE_FILL
	buttons.add_child(help)


func first_focus() -> Control:
	return begin_button


## One line of the list of steps.
static func step_line(number: int, step: Dictionary, current: bool) -> HBoxContainer:
	var line := LabUi.row(10)
	var sign_of := LabGlyph.make(&"check" if step.done else &"current" if current else &"empty", 16.0 * LabUi.text_scale, LabUi.ACCENT if current and not step.done else LabUi.INK)
	sign_of.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	line.add_child(sign_of)
	var words := "%d.  %s" % [number + 1, step.text]
	line.add_child(LabUi.label(words + ("  (now)" if current and not step.done else ""), &"Strong" if current else &"Soft" if step.done else &"", true))
	return line


func where(need: Dictionary) -> String:
	return place_of(app, need.kind, need.id)


## Where to find an Apparatus or a Reagent, in words.
static func place_of(of_app: ChemLab, what: String, id: String) -> String:
	if what == "reagent":
		return SHELVES.get(of_app.lab.stock.shelf_of(id), "On the Reagent shelves")
	return PLACES.get(id, SAFETY.get(id, "In the tall cabinet with the yellow sign"))


## What the Guided Experiment of this Session needs. Empty in the Sandbox.
static func needs(of_app: ChemLab) -> Array:
	for one: Dictionary in of_app.lab.session.simulation.guided_experiments():
		if one.id == of_app.guided:
			return one.needs
	return []


func _gap() -> Control:
	var space := Control.new()
	space.custom_minimum_size.y = 6.0
	return space
