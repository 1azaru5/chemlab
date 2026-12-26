class_name CatalogScreen
extends LabScreen
## Everything the student can take: Reagents from the shelves and Apparatus from the cabinet, with
## groups on the left, the list in the middle and the chosen thing on the right.

## Group id, title, and what is in it: "needed", "reagent" with shelves, or "apparatus" with shapes
## or classes. An empty list means all.
const GROUPS: Array[Array] = [
	["needed", "For this experiment", "needed", []],
	["reagents", "All Reagents", "reagent", []],
	["acids", "Acids", "reagent", ["acids"]],
	["bases", "Bases", "reagent", ["bases"]],
	["solutions", "Salt solutions", "reagent", ["solutions"]],
	["solids", "Solids", "reagent", ["solids"]],
	["metals", "Metals", "reagent", ["metals"]],
	["indicators", "Indicators", "reagent", ["indicators"]],
	["buffers", "Buffers", "reagent", ["buffers"]],
	["solvents", "Water and solvents", "reagent", ["water", "solvents"]],
	["apparatus", "All Apparatus", "apparatus", []],
	["containers", "Containers", "apparatus", ["container"]],
	["measuring", "Measuring volume", "apparatus", ["burette", "pipette", "cylinder", "gas_tube"]],
	["instruments", "Instruments", "apparatus", ["instrument"]],
	["heat", "Heat sources", "apparatus", ["heat_source"]],
	["tools", "Stands and tools", "apparatus", ["support"]],
	["safety", "Safety equipment", "apparatus", ["safety"]],
]
const FORMS: Dictionary[String, String] = {
	"solution": "Solution, measured in mL", "liquid": "Liquid, measured in mL", "solid": "Solid, measured in g",
}
const USES: Dictionary[String, String] = {
	"beaker": "For mixing, heating and pouring. Its marks are only rough.",
	"erlenmeyer": "For titrating and for reactions you want to swirl. The narrow neck keeps splashes in.",
	"test_tube": "For trying something out with a few milliliters.",
	"burette": "Lets out a solution drop by drop and shows how much has left. Hang it in the burette stand.",
	"pipette": "Measures one volume, very exactly. Fill it to the ring mark.",
	"cylinder": "Measures volumes better than a beaker, but not as well as a burette or pipette.",
	"weighing_boat": "Holds a solid on the balance.",
	"calorimeter": "Two foam cups with a lid. Keeps heat in, so that you can measure it.",
	"funnel": "Holds filter paper, or helps to fill something narrow.",
	"filter_paper": "Keeps a solid back and lets the liquid through. Put it into the funnel.",
	"gas_tube": "Collects a gas over water and shows its volume. Fill it with water and turn it over in the trough.",
	"trough": "Holds the water in which a gas collection tube stands.",
	"wash_bottle": "For rinsing with deionized water.",
	"stopper_tube": "Leads a gas from a flask into a collection tube.",
	"balance": "Weighs what is on its pan. Set it to zero with the empty Container on it.",
	"ph_meter": "Shows how acidic a solution is. Calibrate it with buffers before you trust it.",
	"thermometer": "Shows the temperature of what its tip is in.",
	"barometer": "Shows the air pressure in the room.",
	"bunsen_burner": "An open gas flame. Keep flammable Reagents far away.",
	"hot_plate": "Heats a flat-bottomed Container without a flame.",
	"drying_oven": "Dries solids and filter paper at a set temperature.",
	"burette_stand": "Holds a burette upright, with room for a flask under it.",
	"tripod": "Holds a Container above a Bunsen burner.",
	"test_tube_rack": "Keeps test tubes upright.",
	"spatula": "Moves small amounts of a solid.",
	"stirring_rod": "For stirring by hand.",
	"fume_hood": "Draws gases and vapors away from you. Work in it with anything toxic or strong-smelling.",
	"goggles": "Protect your eyes. Wear them from start to finish.",
	"gloves": "Protect your hands from splashes. They do not protect from heat.",
	"lab_coat": "Protects your skin and clothes.",
	"fire_extinguisher": "Puts out most small fires. Never use it on burning metal.",
	"eyewash": "Rinses your eyes and skin after a splash.",
}

static var _profiles: Dictionary[String, Dictionary] = {}      # apparatus.json by id, for the drawings

var entries: Array[Dictionary] = []
var shown: Array[Dictionary] = []      # what the list shows now
var group := "reagents"
var chosen: Dictionary = {}
## Everyday words that a student may look for, by Reagent or Apparatus.
const EVERYDAY: Dictionary[String, String] = {
	"balance": "scale scales weighing",
	"spatula": "spoon scoop",
	"nacl": "salt table salt",
	"nahco3": "baking soda bicarbonate",
	"na2co3": "washing soda",
	"caco3": "chalk limestone marble",
	"acetic_1m": "vinegar",
	"mgso4_7h2o": "epsom salt",
	"hcl_1m": "muriatic acid",
	"hcl_6m": "muriatic acid",
	"hcl_conc": "muriatic acid",
	"naoh_solid": "lye caustic soda",
	"ethanol": "alcohol",
	"cuso4_5h2o": "blue vitriol",
	"weighing_boat": "dish tray",
	"cylinder_10": "measuring cylinder",
	"cylinder_100": "measuring cylinder",
	"bunsen_burner": "gas flame lighter",
	"hot_plate": "heater stove",
	"drying_oven": "heater",
	"water_trough": "basin tub bowl",
	"calorimeter": "coffee cup styrofoam",
	"filter_funnel": "filtration",
	"stopper_tube": "delivery tube cork",
	"reagent_bottle": "jar",
	"stirring_rod": "stick stirrer",
	"goggles": "glasses eye protection",
	"lab_coat": "apron",
	"burette_stand": "clamp holder",
	"water": "distilled",
	"al_foil": "aluminium",
	"ph_meter": "electrode probe",
	"thermometer": "temperature probe",
	"barometer": "pressure",
}

var search := LabUi.field("Search the catalog")
var take_button: Button
var rows: Dictionary[String, Button] = {}      # "reagent:khp"

var _list: VBoxContainer
var _title := LabUi.label("", &"Section", true)
var _detail: VBoxContainer
var _groups: Dictionary[String, Button] = {}
var _hand := LabUi.row(10)
var _start_with := ""
var _row_group := ButtonGroup.new()
var _most_signs := 0      # of a Reagent in the list, so that all formulas end in one line


## `open_group` is an id of GROUPS, or "" for what the student needs. `select` is an entry's key.
func _init(open_group: String = "", select: String = "") -> void:
	super()
	group = open_group
	_start_with = select


static func key_of(what: String, id: String) -> String:
	return "%s:%s" % [what, id]


func _build() -> void:
	_collect()
	var needed := entries.any(func(one: Dictionary) -> bool: return not (one.need as Dictionary).is_empty())
	if group == "" or (group == "needed" and not needed):
		group = "needed" if needed else "reagents"
	var parts := sheet("Catalog")
	var line: HBoxContainer = parts.head
	search.size_flags_horizontal = Control.SIZE_SHRINK_END
	search.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	search.custom_minimum_size.x = 340.0 * LabUi.text_scale
	search.clear_button_enabled = true
	line.add_child(search)
	search.text_changed.connect(func(_text: String) -> void: _show_list())
	search.text_submitted.connect(func(_text: String) -> void:
		if not shown.is_empty():
			choose(shown[0])
			if not take_button.disabled:
				take_button.grab_focus())
	(parts.content as HBoxContainer).add_theme_constant_override(&"separation", 28)

	var left := scrolling(parts.content, 0.36, 1)
	for one: Array in GROUPS:
		if one[0] == "needed" and not needed:
			continue
		if one[0] in ["reagents", "apparatus"]:
			var space := Control.new()
			space.custom_minimum_size.y = 6.0
			left.add_child(space)
		var made := LabUi.button("%s  (%d)" % [one[1], _of_group(one).size()], show_group.bind(one[0]), &"Side")
		made.alignment = HORIZONTAL_ALIGNMENT_LEFT
		made.toggle_mode = true
		_groups[one[0]] = made
		left.add_child(made)

	var middle := LabUi.column(8)
	middle.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	(parts.content as HBoxContainer).add_child(middle)
	middle.add_child(_title)
	_list = scrolling(middle, 1.0, 0)
	_detail = scrolling(parts.content, 0.64, 10)

	var buttons: HBoxContainer = parts.buttons
	take_button = LabUi.button("Take it", take, &"Primary")
	buttons.add_child(take_button)
	buttons.add_child(LabUi.button("Back to the lab", close))
	_hand.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_hand.alignment = BoxContainer.ALIGNMENT_END
	buttons.add_child(_hand)
	_show_hand()
	_show_list()
	for one: Dictionary in shown:
		if one.key == _start_with:
			choose(one)
			rows[one.key].grab_focus.call_deferred()


func first_focus() -> Control:
	return search if _start_with == "" else null


func show_group(id: String) -> void:
	group = id
	search.text = ""
	_show_list()


## Shows one entry on the right.
func choose(one: Dictionary) -> void:
	if chosen.get("key", "") == one.key and _detail.get_child_count() > 0:
		return
	chosen = one
	if rows.has(one.key):
		rows[one.key].button_pressed = true
	LabUi.clear(_detail)
	if one.what == "reagent":
		_show_reagent(one)
	else:
		_show_apparatus(one)
	var need: Dictionary = one.need
	if not need.is_empty():
		_detail.add_child(LabUi.rule())
		var count := int(need.get("count", 1))
		_detail.add_child(LabUi.label("For this experiment", &"Strong"))
		_detail.add_child(LabUi.label(LabUi.capital(need.use) + ("  (take %d)" % count if count > 1 else ""), &"", true))
	_detail.add_child(LabUi.rule())
	_detail.add_child(LabUi.label(GuideScreen.place_of(app, one.what, one.id), &"Soft", true))
	if _is_out(one):
		var out := LabUi.row(8)
		out.add_child(LabGlyph.make(&"check", 15.0))
		out.add_child(LabUi.label("You have already taken this out.", &"Soft", true))
		_detail.add_child(out)
	_show_hand()


## Takes the chosen thing into the hand and goes back to the lab.
func take() -> void:
	if chosen.is_empty() or take_button.disabled:
		return
	var result := app.lab.hand.take(chosen.what, chosen.id)
	if result.ok:
		app.close_all()
	else:
		_show_hand(result.message)


func _collect() -> void:
	if _profiles.is_empty():
		var file: Variant = JSON.parse_string(FileAccess.get_file_as_string("res://data/apparatus.json"))
		if file is Dictionary:
			for one: Dictionary in file.apparatus:
				_profiles[one.id] = one
	var needs: Dictionary[String, Dictionary] = {}
	var order: Array[String] = []
	for need: Dictionary in GuideScreen.needs(app):
		needs[key_of(need.kind, need.id)] = need
		order.append(key_of(need.kind, need.id))
	var session := app.lab.session
	for id: String in session.reagents:
		var one := session.reagents[id]
		var lines := (one.label as String).split("\n")
		_add("reagent", id, one.name, lines[0], one.shelf if one.has("shelf") else "", needs)
	for id: String in session.catalog:
		if id == LabItem.BOTTLE:
			continue
		var one := session.catalog[id]
		_add("apparatus", id, one.name, "", one["class"], needs)
	# What the experiment needs keeps the order in which its instructions name it.
	entries.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		var x := order.find(a.key)
		var y := order.find(b.key)
		if x != y:
			return y < 0 or (x >= 0 and x < y)
		if a.what != b.what:
			return a.what == "reagent"
		return (a.name as String).naturalnocasecmp_to(b.name) < 0)


func _add(what: String, id: String, name_of: String, short: String, kind: String, needs: Dictionary[String, Dictionary]) -> void:
	var key := key_of(what, id)
	var shape: String = app.lab.session.catalog[id].shape if what == "apparatus" else ""
	entries.append({"key": key, "what": what, "id": id, "name": LabUi.capital(name_of), "short": short, "kind": kind,
			"shape": shape, "need": needs.get(key, {})})


func _of_group(one: Array) -> Array[Dictionary]:
	return entries.filter(func(entry: Dictionary) -> bool:
		if one[2] == "needed":
			return not (entry.need as Dictionary).is_empty()
		if entry.what != one[2]:
			return false
		var wanted: Array = one[3]
		if one[0] == "containers" and entry.shape in ["burette", "pipette", "cylinder", "gas_tube"]:
			return false
		return wanted.is_empty() or entry.kind in wanted or entry.shape in wanted)


func _show_list() -> void:
	var words := search.text.strip_edges().to_lower()
	if words == "":
		for one: Array in GROUPS:
			if one[0] == group:
				shown = _of_group(one)
				if group != "needed":
					shown.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return (a.name as String).naturalnocasecmp_to(b.name) < 0)
				_title.text = one[1]
	else:
		var parts := words.split(" ", false)
		shown = entries.filter(func(one: Dictionary) -> bool:
			var text := _search_text(one)
			for part: String in parts:
				if not text.contains(part):
					return false
			return true)
		_title.text = "%d found for \"%s\"" % [shown.size(), search.text.strip_edges()]
	for id: String in _groups:
		_groups[id].set_pressed_no_signal(words == "" and id == group)
	LabUi.clear(_list)
	rows.clear()
	_most_signs = 0
	for one: Dictionary in shown:
		if one.what == "reagent":
			_most_signs = maxi(_most_signs, (app.lab.session.reagents[one.id].hazards as Array).size())
	(_list.get_parent().get_parent() as ScrollContainer).scroll_vertical = 0
	for one: Dictionary in shown:
		var line := _row(one)
		rows[one.key] = line
		_list.add_child(line)
	if shown.is_empty():
		_list.add_child(LabUi.label("Nothing here has that name. Try a formula, such as NaOH, or a shorter word.", &"Soft", true))
		chosen = {}
		LabUi.clear(_detail)
		_show_hand()
	elif not rows.has(chosen.get("key", "")):
		choose(shown[0])
	else:
		rows[chosen.key].button_pressed = true


## Formulas can be typed with ordinary digits.
func _search_text(one: Dictionary) -> String:
	var text := "%s %s %s" % [one.name, one.id, one.kind]
	if one.what == "reagent":
		var reagent := app.lab.session.reagents[one.id]
		text += " " + String(reagent.label)
		for hazard: String in reagent.hazards:
			text += " " + HazardSign.WORDS.get(hazard, hazard)
	text += " " + EVERYDAY.get(one.id, "")
	for i: int in 10:
		text = text.replace(String.chr(0x2080 + i), str(i))
	return text.to_lower()


func _row(one: Dictionary) -> Button:
	var made := Button.new()
	made.theme_type_variation = &"Row"
	made.toggle_mode = true
	made.button_group = _row_group
	made.accessibility_name = one.name
	made.custom_minimum_size.y = 38.0 * LabUi.text_scale
	var line := LabUi.row(10)
	line.set_anchors_preset(Control.PRESET_FULL_RECT)
	line.offset_left = 12.0
	line.offset_right = -10.0
	made.add_child(line)
	var title := LabUi.label(one.name, &"")
	title.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	title.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	title.max_lines_visible = 2
	title.resized.connect(func() -> void:
		var wide := title.get_theme_font(&"font").get_string_size(title.text, HORIZONTAL_ALIGNMENT_LEFT, -1, title.get_theme_font_size(&"font_size")).x
		var long := wide > title.size.x
		title.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART if long else TextServer.AUTOWRAP_OFF
		made.custom_minimum_size.y = (60.0 if long else 38.0) * LabUi.text_scale)
	line.add_child(title)
	if _is_out(one):
		line.add_child(LabGlyph.make(&"check", 14.0, LabUi.SOFT))
	if one.what == "reagent":
		line.add_child(LabUi.label(one.short, &"Small"))
		var signs := LabUi.row(2)
		signs.custom_minimum_size.x = maxf(_most_signs * 29.0 - 2.0, 0.0)
		signs.alignment = BoxContainer.ALIGNMENT_END
		line.add_child(signs)
		for hazard: String in app.lab.session.reagents[one.id].hazards:
			signs.add_child(HazardSign.make(hazard, 27.0))
	made.focus_entered.connect(choose.bind(one))
	# Enter goes on to the button that takes it. A double click takes it at once.
	made.pressed.connect(func() -> void:
		choose(one)
		if not Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT) and Input.is_action_pressed(&"ui_accept") and not take_button.disabled:
			take_button.grab_focus())
	made.gui_input.connect(func(event: InputEvent) -> void:
		var click := event as InputEventMouseButton
		if click != null and click.double_click and click.button_index == MOUSE_BUTTON_LEFT:
			choose(one)
			take.call_deferred())
	return made


func _show_reagent(one: Dictionary) -> void:
	var reagent := app.lab.session.reagents[one.id]
	# The label as it is on the bottle.
	var label := LabUi.panel(&"BottleLabel")
	_detail.add_child(label)
	var words := LabUi.column(0)
	label.add_child(words)
	var lines := (reagent.label as String).split("\n")
	for i: int in lines.size():
		var text := LabUi.label(lines[i], &"InkTitle" if i == 0 and lines[0].length() < 14 else &"InkHeading" if i == 0 else &"Ink", true)
		text.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		words.add_child(text)
	_detail.add_child(LabUi.label(one.name, &"Heading", true))
	_detail.add_child(LabUi.label(FORMS.get(reagent.form, reagent.form), &"Soft", true))
	var hazards: Array = reagent.hazards
	for hazard: String in hazards:
		var line := LabUi.row(12)
		line.add_child(HazardSign.make(hazard, 40.0))
		line.add_child(LabUi.label(HazardSign.WORDS.get(hazard, hazard), &"Strong", true))
		_detail.add_child(line)
	if hazards.is_empty():
		_detail.add_child(LabUi.label("No hazard sign on this bottle", &"Strong", true))
	_detail.add_child(LabUi.label(reagent.safety_note, &"", true))


func _show_apparatus(one: Dictionary) -> void:
	var entry := app.lab.session.catalog[one.id]
	var raw: Dictionary = _profiles.get(one.id, {})
	var figure := ApparatusFigure.new()
	figure.entry = raw
	figure.custom_minimum_size.y = 64.0 if one.shape in ["burette", "pipette", "gas_tube"] else 150.0
	_detail.add_child(figure)
	_detail.add_child(LabUi.label(one.name, &"Heading", true))
	_detail.add_child(LabUi.label(USES.get(one.shape, USES.get(one.id, "")), &"", true))
	if entry.has("graduations"):
		var marks: Dictionary = entry.graduations
		var text := "Mark at %s mL" % LabCalculator.words(marks.to_mL)
		if marks.to_mL > marks.from_mL:
			text = "Marks from %s to %s\u00a0mL, every %s\u00a0mL" % [LabCalculator.words(marks.from_mL), LabCalculator.words(marks.to_mL), LabCalculator.words(marks.step_mL)]
		_detail.add_child(LabUi.label("%s, good to \u00b1%s\u00a0mL" % [text, LabCalculator.words(marks.tolerance_mL)], &"Soft", true))
	var instrument: Dictionary = raw.get("instrument", {})
	if not instrument.is_empty():
		var unit := "\u00a0" + String(instrument.unit) if instrument.unit != "" else ""
		_detail.add_child(LabUi.label("Measures %s from %s to %s%s, in steps of %s%s" % [instrument.measures,
				LabCalculator.words(instrument.min).replace("-", "\u2212"), LabCalculator.words(instrument.max), unit, LabCalculator.words(instrument.resolution), unit], &"Soft", true))


func _is_out(one: Dictionary) -> bool:
	var session := app.lab.session
	if one.what == "reagent":
		return session.bottles.has(one.id)
	for id: int in session.items:
		if session.items[id].kind == one.id and not session.items[id].fixed:
			return true
	return false


## The bottom line: what is in the hand, and whether the chosen thing can be taken.
func _show_hand(problem: String = "") -> void:
	LabUi.clear(_hand)
	var held := app.lab.hand.held
	var can: bool = not chosen.is_empty() and (chosen.what == "reagent" or app.lab.hand.can_take(chosen.id))
	take_button.disabled = held != null or not can or not app.lab.session.running
	var words := problem
	if problem == "" and held != null:
		words = "Your hand is full. You are holding the %s." % held.title
	elif problem == "" and not chosen.is_empty() and not can:
		words = "This stays where it is in the room."
	if words != "":
		var text := LabUi.label(words, &"Soft")
		text.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		_hand.add_child(text)
	if held != null:
		_hand.add_child(LabUi.button("Put it back", func() -> void:
			var result := app.lab.hand.put_back()
			_show_hand("" if result.ok else result.message)))
