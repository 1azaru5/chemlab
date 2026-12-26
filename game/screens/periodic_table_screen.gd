class_name PeriodicTableScreen
extends LabScreen
## All 118 Elements in the usual layout. Works without the lab, so the main menu has it too.

static var _file: Dictionary = {}

var grid := ElementGrid.new()
var search := LabUi.field("Name, symbol, number or category")
var found: Array[Dictionary] = []      # best match first

var _look := LabUi.label("", &"Strong")
var _look_more := LabUi.label("", &"Soft", true)


## elements.json as it is, with the sources of its fields.
static func file() -> Dictionary:
	if _file.is_empty():
		var read: Variant = JSON.parse_string(FileAccess.get_file_as_string("res://data/elements.json"))
		if read is Dictionary:
			_file = read
	return _file


func _build() -> void:
	var elements: Array[Dictionary] = []
	elements.assign(file().get("elements", []))
	var all := LabUi.column(10)
	body.add_child(all)
	body.add_theme_constant_override(&"margin_top", 22)
	body.add_theme_constant_override(&"margin_bottom", 20)
	var head := LabUi.row(24)
	all.add_child(head)
	var title := LabUi.label("Periodic table of the Elements", &"Title")
	title.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	head.add_child(title)
	search.size_flags_horizontal = Control.SIZE_SHRINK_END
	search.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	search.custom_minimum_size.x = 340.0
	search.clear_button_enabled = true
	head.add_child(search)
	grid.set_elements(elements)
	grid.size_flags_vertical = Control.SIZE_EXPAND_FILL
	all.add_child(grid)
	all.add_child(LabUi.rule())
	var buttons := LabUi.row(12)
	all.add_child(buttons)
	buttons.add_child(LabUi.button("Back", close, &"Primary"))
	_look.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	_look_more.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	buttons.add_child(_look)
	buttons.add_child(_look_more)
	grid.looked_at.connect(_on_looked_at)
	grid.chosen.connect(open_element)
	grid.typed.connect(func(text: String) -> void:
		search.text = text
		search.grab_focus()
		search.caret_column = 1
		_search(text))
	search.text_changed.connect(_search)
	search.text_submitted.connect(func(_text: String) -> void:
		if not found.is_empty():
			open_element(found[0]))
	grid.select(1)


func first_focus() -> Control:
	return grid


func open_element(one: Dictionary) -> void:
	grid.select(int(one.number))
	app.open(ElementScreen.new(self, int(one.number)))


## The best match first: symbol, number, beginning of the name, then category and rest.
static func matching(elements: Array[Dictionary], text: String) -> Array[Dictionary]:
	var words := text.strip_edges().to_lower()
	var ranks: Array[Array] = [[], [], [], []]
	if words != "":
		for one: Dictionary in elements:
			var name_of := (one.name as String).to_lower()
			if (one.symbol as String).to_lower() == words or str(int(one.number)) == words:
				ranks[0].append(one)
			elif words.is_valid_int():
				continue
			elif name_of.begins_with(words):
				ranks[1].append(one)
			elif (one.category as String).to_lower().begins_with(words.trim_suffix("s") if words.length() > 4 else words):
				ranks[2].append(one)
			elif words.length() > 1 and name_of.contains(words):
				ranks[3].append(one)
	var all: Array[Dictionary] = []
	for rank: Array in ranks:
		all.append_array(rank)
	return all


func _search(text: String) -> void:
	found = matching(grid.elements, text)
	grid.matches.clear()
	for one: Dictionary in found:
		grid.matches[int(one.number)] = true
	grid.queue_redraw()
	if not found.is_empty():
		grid.select(int(found[0].number))
	elif text.strip_edges() != "":
		_look.text = "No Element found"
		_look_more.text = "Try a name, a symbol such as Fe, or a number from 1 to 118."


func _on_looked_at(one: Dictionary) -> void:
	_look.text = "%d  %s  %s" % [one.number, one.symbol, one.name]
	_look_more.text = "%s. Click or press Enter for everything about it." % one.category
