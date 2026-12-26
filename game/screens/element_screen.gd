class_name ElementScreen
extends LabScreen
## One Element with every property of elements.json, its unit and its source.

const PREDICTED_CONFIGURATION := 109      # as elements.json notes, from meitnerium on
const PREDICTED_STATE := 110              # from darmstadtium on
## Field, title, unit.
const PROPERTIES: Array[Array] = [
	["atomic_mass", "Atomic mass", "u"],
	["category", "Category", ""],
	["group", "Group", ""],
	["period", "Period", ""],
	["block", "Block", ""],
	["electron_configuration", "Electron configuration", ""],
	["electronegativity", "Electronegativity", ""],
	["atomic_radius_pm", "Atomic radius (van der Waals)", "pm"],
	["ionization_energy_eV", "First ionization energy", "eV"],
	["electron_affinity_eV", "Electron affinity", "eV"],
	["oxidation_states", "Oxidation states", ""],
	["standard_state", "Standard state", ""],
	["melting_point_K", "Melting point", "K"],
	["boiling_point_K", "Boiling point", "K"],
	["density_g_cm3", "Density", "g/cm\u00b3"],
	["year_discovered", "Discovered", ""],
]

var table: PeriodicTableScreen
var number := 1
var next_button: Button


func _init(new_table: PeriodicTableScreen, new_number: int) -> void:
	super()
	table = new_table
	number = new_number


func _build() -> void:
	var elements := table.grid.elements
	var one := elements[number - 1]
	var parts := sheet(one.name, "ELEMENT %d" % number)
	var content: HBoxContainer = parts.content
	var left := LabUi.column(12)
	left.custom_minimum_size.x = 250.0
	content.add_child(left)
	var tile := LabUi.panel(&"Paper")
	tile.add_theme_stylebox_override(&"panel", LabUi.flat(ElementGrid.CATEGORIES.get(one.category, LabUi.SHADE), LabUi.INK, 0, Vector2(18.0, 14.0), 0))
	left.add_child(tile)
	var inside := LabUi.column(4)
	tile.add_child(inside)
	inside.add_child(LabUi.label(str(number), &"Heading"))
	var symbol := LabUi.label(one.symbol, &"Display")
	symbol.add_theme_font_size_override(&"font_size", LabUi.size_of(92))
	symbol.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	inside.add_child(symbol)
	var mass := LabUi.label(plain(one.atomic_mass), &"Heading")
	mass.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	inside.add_child(mass)
	left.add_child(LabUi.label("%s  %s" % [ElementGrid.letter(one.category), one.category], &"Strong", true))

	var right := scrolling(content, 1.0, 0)
	right.add_child(_line(["Property", "Value", "Unit", "Source"], [&"Small", &"Small", &"Small", &"Small"]))
	right.add_child(LabUi.rule())
	for property: Array in PROPERTIES:
		var value := words_of(one, property[0])
		var known := value != "unknown"
		right.add_child(_line([property[1], value, property[2] if known else "", _source(one, property[0]) if known else ""],
				[&"Soft", &"Strong" if known else &"Soft", &"", &"Small"]))
		right.add_child(LabUi.rule())

	var buttons: HBoxContainer = parts.buttons
	buttons.add_child(LabUi.button("Back to the table", close, &"Primary"))
	var previous := LabUi.button("Previous Element", _go.bind(-1))
	previous.disabled = number == 1
	buttons.add_child(previous)
	next_button = LabUi.button("Next Element", _go.bind(1))
	next_button.disabled = number == elements.size()
	buttons.add_child(next_button)


func first_focus() -> Control:
	return next_button if not next_button.disabled else null


static func _line(words: Array[String], looks: Array[StringName]) -> HBoxContainer:
	var wide: Array[float] = [290.0, 270.0, 80.0, 0.0]
	var line := LabUi.row(16)
	line.custom_minimum_size.y = 27.0 * LabUi.text_scale
	for i: int in 4:
		var text := LabUi.label(words[i], looks[i], true)
		text.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
		text.size_flags_vertical = Control.SIZE_FILL
		if wide[i] > 0.0:
			text.size_flags_horizontal = Control.SIZE_FILL
			text.custom_minimum_size.x = wide[i] * LabUi.text_scale
		line.add_child(text)
	return line


## A value as it is shown. Numbers keep all the digits of the file.
static func words_of(one: Dictionary, field: String) -> String:
	var value: Variant = one.get(field)
	if value == null:
		return "none (between groups 2 and 3)" if field == "group" else "unknown"
	match field:
		"electron_configuration":
			return _raised(value) + (" (predicted)" if one.number >= PREDICTED_CONFIGURATION else "")
		"oxidation_states":
			if (value as Array).is_empty():
				return "unknown"
			var all: PackedStringArray = []
			for state: float in value:
				all.append("0" if state == 0.0 else ("+%d" % state if state > 0.0 else "\u2212%d" % -state))
			return ", ".join(all)
		"standard_state":
			return String(value) + (" (predicted)" if one.number >= PREDICTED_STATE else "")
		"year_discovered":
			return "in ancient times" if value is String else str(int(value))
	return plain(value) if value is float else String(value)


## All digits that the file has, never as a power of ten.
static func plain(value: float) -> String:
	if value == roundf(value):
		return str(int(value)).replace("-", "\u2212")
	var places := 0
	while places < 14 and absf(value - snappedf(value, pow(10.0, -places))) > absf(value) * 1e-10:
		places += 1
	return String.num(value, places).replace("-", "\u2212")


## "[Ar]4s2 3d6" with the numbers of electrons raised.
static func _raised(text: String) -> String:
	var made := ""
	var after_letter := false
	for letter: String in text:
		if after_letter and "0123456789".contains(letter):
			made += ["\u2070", "\u00b9", "\u00b2", "\u00b3", "\u2074", "\u2075", "\u2076", "\u2077", "\u2078", "\u2079"][int(letter)]
		else:
			after_letter = "spdf".contains(letter)
			made += letter
	return made.replace("]", "] ")


func _source(one: Dictionary, field: String) -> String:
	var file := PeriodicTableScreen.file()
	var entry: Dictionary = file.field_sources.get(field, {"source": file.source})
	var from_wikidata: bool = entry.source == "wikidata_elements"
	# Two fields mix sources for a few Elements, as the notes in elements.json say.
	if field == "atomic_mass" and one.symbol in ["Tc", "Sg", "Ds", "Cn", "Fl", "Mc", "Og"]:
		from_wikidata = false
	if field == "year_discovered":
		from_wikidata = one.symbol in ["Al", "Ca"]
	return "Wikidata" if from_wikidata else "PubChem"


func _go(way: int) -> void:
	var fresh := ElementScreen.new(table, number + way)
	table.grid.select(number + way)
	app.open(fresh)
	app.close(self)
