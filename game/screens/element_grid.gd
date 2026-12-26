class_name ElementGrid
extends Control
## The periodic table in its usual layout, drawn as one piece. Mouse, arrow keys, Enter.
## Each category has a colour and a letter, and the key in the gap explains both.

signal chosen(element: Dictionary)
signal looked_at(element: Dictionary)
## A letter or digit was typed while the table had the focus.
signal typed(text: String)

const CATEGORIES: Dictionary[String, Color] = {
	"Alkali metal": Color("efbfa8"), "Alkaline earth metal": Color("f0d798"),
	"Transition metal": Color("cbd6e2"), "Post-transition metal": Color("b3d3c2"),
	"Metalloid": Color("d3dc9d"), "Nonmetal": Color("a5d3ea"), "Halogen": Color("bcbbea"),
	"Noble gas": Color("e2bade"), "Lanthanide": Color("e2d2b8"), "Actinide": Color("cdb7a0"),
}
const COLUMNS := 18
const HEAD := 0.36          # of a cell, for the numbers of the groups
const GAP := 0.42           # above the two rows of the f block

var elements: Array[Dictionary] = []
var matches: Dictionary[int, bool] = {}     # by atomic number, empty while nothing is searched
var current := 1
var only_category := ""                     # under the mouse in the key

var _places: Dictionary[int, Vector2] = {}   # by atomic number: column and row, in cells
var _by_place: Dictionary[Vector2i, int] = {}


func _init() -> void:
	focus_mode = Control.FOCUS_ALL
	accessibility_name = "Periodic table"
	focus_entered.connect(queue_redraw)
	focus_exited.connect(queue_redraw)


func set_elements(new_elements: Array[Dictionary]) -> void:
	elements = new_elements
	for one: Dictionary in elements:
		var number := int(one.number)
		var column := 0
		var row := int(one.period) - 1
		if one.group == null:
			column = number - (57 if row == 5 else 89) + 2
			row += 2
		else:
			column = int(one.group) - 1
		_by_place[Vector2i(column, row)] = number
		_places[number] = Vector2(column, row + HEAD + (GAP if row > 6 else 0.0))
	queue_redraw()


func select(number: int) -> void:
	if number != current:
		current = number
		queue_redraw()
	looked_at.emit(elements[number - 1])


static func letter(category: String) -> String:
	return String.chr(65 + CATEGORIES.keys().find(category))


func _cell() -> Vector2:
	return Vector2(size.x / (COLUMNS + 0.4), size.y / (9.0 + HEAD + GAP))


func _rect(number: int) -> Rect2:
	var cell := _cell()
	return Rect2((_places[number] + Vector2(0.4, 0.0)) * cell, cell - Vector2(3.0, 3.0))


func _draw() -> void:
	var cell := _cell()
	if cell.y < 12.0:
		return      # not laid out yet
	var font := ThemeDB.fallback_font
	var bold := LabUi.bold_font()
	var small := mini(LabUi.size_of(12), int(cell.y * 0.25))
	var big := mini(LabUi.size_of(20), int(cell.y * 0.42))
	for column: int in COLUMNS:
		draw_string(font, Vector2((column + 0.4) * cell.x, small), str(column + 1), HORIZONTAL_ALIGNMENT_CENTER, cell.x - 3.0, small, LabUi.SOFT)
	for row: int in 7:
		draw_string(font, Vector2(0.0, (row + HEAD + 0.6) * cell.y), str(row + 1), HORIZONTAL_ALIGNMENT_LEFT, -1.0, small, LabUi.SOFT)
	# Boxes first, then the letters, one font and size after the other: whatever follows its like is
	# drawn in one go.
	for one: Dictionary in elements:
		draw_rect(_rect(int(one.number)), CATEGORIES.get(one.category, LabUi.SHADE) if _is_on(one) else LabUi.PAPER)
	for one: Dictionary in elements:
		if not _is_on(one):
			_frame(_rect(int(one.number)), LabUi.RULE, 1.0)
	_frame(_rect(current).grow(1.0), LabUi.ACCENT if has_focus() else LabUi.INK, 3.0 if has_focus() else 2.0)
	for one: Dictionary in elements:
		var box := _rect(int(one.number))
		var ink := _ink(one)
		var left := box.position.x + 4.0
		var wide := box.size.x - 8.0
		draw_string(font, Vector2(left, box.position.y + small + 1.0), str(int(one.number)), HORIZONTAL_ALIGNMENT_LEFT, wide, small, ink)
		draw_string(font, Vector2(left, box.position.y + small + 1.0), letter(one.category), HORIZONTAL_ALIGNMENT_RIGHT, wide, small, Color(ink, 0.75 * ink.a))
		draw_string(font, Vector2(left, box.end.y - 4.0), "%.2f" % (one.atomic_mass + 1e-9), HORIZONTAL_ALIGNMENT_CENTER, wide, small, ink)
	for one: Dictionary in elements:
		var box := _rect(int(one.number))
		draw_string(bold, Vector2(box.position.x + 4.0, box.position.y + box.size.y * 0.5 + big * 0.42), one.symbol, HORIZONTAL_ALIGNMENT_CENTER, box.size.x - 8.0, big, _ink(one))
	for row: int in 2:
		var y := (7.0 + row + HEAD + GAP + 0.6) * cell.y
		draw_string(font, Vector2(0.0, y), "57 to 70" if row == 0 else "89 to 102", HORIZONTAL_ALIGNMENT_RIGHT, 2.3 * cell.x, small + 1, LabUi.SOFT)
	var i := 0
	for category: String in CATEGORIES:
		var box := _key_box(i)
		draw_rect(Rect2(box.position, Vector2(box.size.y, box.size.y)), CATEGORIES[category])
		i += 1
	i = 0
	for category: String in CATEGORIES:
		var box := _key_box(i)
		var mark := Rect2(box.position, Vector2(box.size.y, box.size.y))
		draw_string(bold, Vector2(mark.position.x, mark.position.y + mark.size.y * 0.5 + small * 0.4), letter(category), HORIZONTAL_ALIGNMENT_CENTER, mark.size.x, small + 1, LabUi.INK)
		draw_string(bold if category == only_category else font, Vector2(mark.end.x + 9.0, box.position.y + box.size.y * 0.5 + small * 0.45), category, HORIZONTAL_ALIGNMENT_LEFT, -1.0, small + 2, LabUi.INK)
		i += 1


func _is_on(one: Dictionary) -> bool:
	if only_category != "":
		return one.category == only_category
	return matches.is_empty() or matches.has(int(one.number))


func _ink(one: Dictionary) -> Color:
	return LabUi.INK if _is_on(one) else Color(LabUi.SOFT, 0.5)


## An outline of four plain boxes. Lines cannot be drawn together with boxes.
func _frame(box: Rect2, color: Color, wide: float) -> void:
	var half := wide * 0.5
	for edge: float in [box.position.y - half, box.end.y - half]:
		draw_rect(Rect2(box.position.x - half, edge, box.size.x + wide, wide), color)
	for edge: float in [box.position.x - half, box.end.x - half]:
		draw_rect(Rect2(edge, box.position.y + half, wide, box.size.y - wide), color)


## The key stands in the gap above the transition metals, in two columns.
func _key_box(i: int) -> Rect2:
	var cell := _cell()
	var high := cell.y * 0.46
	return Rect2(Vector2((3.0 + (i / 5) * 4.6) * cell.x, (HEAD + 0.05) * cell.y + (i % 5) * (high + 5.0)), Vector2(4.2 * cell.x, high))


func _at(point: Vector2) -> int:
	for number: int in _places:
		if _rect(number).has_point(point):
			return number
	return 0


func _gui_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		var category := ""
		for i: int in CATEGORIES.size():
			if _key_box(i).has_point((event as InputEventMouseMotion).position):
				category = CATEGORIES.keys()[i]
		if category != only_category:
			only_category = category
			queue_redraw()
		var under := _at((event as InputEventMouseMotion).position)
		if under > 0 and under != current:
			select(under)
	elif event is InputEventMouseButton and event.is_pressed() and (event as InputEventMouseButton).button_index == MOUSE_BUTTON_LEFT:
		var under := _at((event as InputEventMouseButton).position)
		if under > 0:
			select(under)
			chosen.emit(elements[under - 1])
			accept_event()
	elif event.is_action_pressed(&"ui_accept"):
		chosen.emit(elements[current - 1])
		accept_event()
	elif event is InputEventKey and event.is_pressed():
		for way: Array in [[&"ui_left", Vector2i.LEFT], [&"ui_right", Vector2i.RIGHT], [&"ui_up", Vector2i.UP], [&"ui_down", Vector2i.DOWN]]:
			if event.is_action(way[0]):
				_step(way[1])
				accept_event()
				return
		var code := (event as InputEventKey).unicode
		if code > 32:
			typed.emit(String.chr(code))
			accept_event()


## To the next Element in that direction, over gaps.
func _step(way: Vector2i) -> void:
	var from: Vector2i = _by_place.find_key(current)
	var to := from + way
	while Rect2i(0, 0, COLUMNS, 9).has_point(to):
		if _by_place.has(to):
			select(_by_place[to])
			return
		to += way


func _notification(what: int) -> void:
	if what == NOTIFICATION_MOUSE_EXIT and only_category != "":
		only_category = ""
		queue_redraw()
