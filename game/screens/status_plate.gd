class_name StatusPlate
extends PanelContainer
## Clock, speed of time, protective equipment worn and Safety Score, in the top right corner.

const EQUIPMENT: Dictionary[String, String] = {"goggles": "Goggles", "gloves": "Gloves", "lab_coat": "Lab coat"}
const SPEEDS: Array[int] = [1, 10, 60]

var clock_label := LabUi.label("0:00:00", &"PlateNumber")
var score_label := LabUi.label("100", &"PlateNumber")

var _worn: Dictionary[String, LabGlyph] = {}
var _words: Dictionary[String, Label] = {}
var _speeds: Dictionary[int, PanelContainer] = {}


func _init() -> void:
	theme_type_variation = &"Plate"
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	size_flags_horizontal = Control.SIZE_SHRINK_END
	size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	var all := LabUi.column(7)
	all.custom_minimum_size.x = 272.0
	add_child(all)
	var top := LabUi.row(4)
	all.add_child(top)
	clock_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	top.add_child(clock_label)
	for speed: int in SPEEDS:
		var box := LabUi.panel(&"Plate")
		box.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		box.add_child(LabUi.label("%d×" % speed, &"Plate"))
		_speeds[speed] = box
		top.add_child(box)
	top.add_child(LabKey.make("T", true))
	all.add_child(_rule())
	var middle := LabUi.row(14)
	all.add_child(middle)
	for item: String in EQUIPMENT:
		var pair := LabUi.row(6)
		middle.add_child(pair)
		_worn[item] = LabGlyph.make(&"empty", 14.0, LabUi.ON_PLATE)
		pair.add_child(_worn[item])
		_words[item] = LabUi.label(EQUIPMENT[item], &"PlateSoft")
		pair.add_child(_words[item])
	all.add_child(_rule())
	var bottom := LabUi.row(8)
	all.add_child(bottom)
	var name_of := LabUi.label("Safety Score", &"Plate")
	name_of.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	bottom.add_child(name_of)
	bottom.add_child(score_label)
	all.add_child(_rule())
	var keys := LabUi.row(12)
	all.add_child(keys)
	for pair: Array in [["Tab", "Notebook"], ["B", "Catalog"], ["P", "Elements"]]:
		var one := LabUi.row(5)
		one.add_child(LabKey.make(pair[0], true))
		one.add_child(LabUi.label(pair[1], &"PlateSoft"))
		keys.add_child(one)
	show_speed(1)


func show_clock(seconds: float) -> void:
	var text := LabUi.clock(seconds)
	if clock_label.text != text:
		clock_label.text = text


func show_speed(factor: int) -> void:
	for speed: int in _speeds:
		var on := speed == factor
		_speeds[speed].add_theme_stylebox_override(&"panel", LabUi.flat(LabUi.ON_PLATE if on else Color.TRANSPARENT, LabUi.ON_PLATE, 0, Vector2(7.0, 1.0), 2))
		(_speeds[speed].get_child(0) as Label).add_theme_color_override(&"font_color", LabUi.INK if on else LabUi.ON_PLATE_SOFT)


func show_safety(safety: Dictionary) -> void:
	score_label.text = "%.0f" % safety.get("score", 100.0)
	var ppe: Dictionary = safety.get("ppe", {})
	for item: String in _worn:
		var on: bool = ppe.get(item, false)
		_worn[item].kind = &"check" if on else &"empty"
		_words[item].theme_type_variation = &"PlateStrong" if on else &"PlateSoft"


func _rule() -> ColorRect:
	var line := LabUi.rule()
	line.color = Color(LabUi.ON_PLATE, 0.22)
	return line
