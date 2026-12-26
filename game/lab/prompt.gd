class_name LabPrompt
extends CanvasLayer
## The crosshair, the name of what it is on with the keys that do something now, and short
## messages. Names and keys stand in the bottom left corner and messages at the top, so that
## nothing covers what the student is working on.

const MESSAGE_S := 4.0
const MARGIN := 14
const WIDE := 300.0
const MOST_NOTICES := 3

var _cross := Control.new()
var _bottom := LabUi.frame(MARGIN)
var _top := LabUi.frame(MARGIN)
var _plate := LabUi.panel(&"Plate")
var _title := LabUi.label("", &"PlateStrong", true)
var _keys := LabUi.column(4)
var _lines: Array[HBoxContainer] = []
var _notices := LabUi.column(6)
var _target := ""
var _message := ""
var _crowded := false      # the banner takes the room, so the messages come one at a time


func _init() -> void:
	layer = 2
	_cross.set_anchors_preset(Control.PRESET_CENTER)
	_cross.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_cross.draw.connect(func() -> void:
		_cross.draw_circle(Vector2.ZERO, 3.5, Color(0.0, 0.0, 0.0, 0.45), true, -1.0, true)
		_cross.draw_circle(Vector2.ZERO, 2.0, Color(1.0, 1.0, 1.0, 0.9), true, -1.0, true))
	add_child(_cross)
	for one: MarginContainer in [_bottom, _top]:
		one.theme = LabUi.theme()
		add_child(one)
	_plate.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
	_plate.size_flags_vertical = Control.SIZE_SHRINK_END
	_plate.visible = false
	_bottom.add_child(_plate)
	var all := LabUi.column(6)
	all.custom_minimum_size.x = WIDE
	_plate.add_child(all)
	all.add_child(_title)
	all.add_child(_keys)
	_notices.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	_notices.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
	_top.add_child(_notices)
	set_process(false)


## Text of LabHand.prompt(): a title, then "[key] what it does" with spaces between.
func show_target(text: String) -> void:
	if _target == text:
		return
	_target = text
	var title: PackedStringArray = []
	var pairs: Array[PackedStringArray] = []
	for line: String in text.split("\n", false):
		if not line.begins_with("["):
			title.append(line)
			continue
		for part: String in line.split("     ", false):
			var end := part.find("] ")
			if part.begins_with("[") and end > 0:
				pairs.append(PackedStringArray([part.substr(1, end - 1), part.substr(end + 2)]))
	_plate.visible = not (title.is_empty() and pairs.is_empty())
	_title.text = " ".join(title)
	_title.visible = not title.is_empty()
	_keys.visible = not pairs.is_empty()
	# The lines are kept and used again, because this changes with every look around.
	while _lines.size() < pairs.size():
		var line := LabUi.row(9)
		var holder := LabUi.row(0)
		holder.custom_minimum_size.x = 24.0
		holder.add_child(LabKey.make(""))
		line.add_child(holder)
		line.add_child(LabUi.label("", &"Plate", true))
		_lines.append(line)
		_keys.add_child(line)
	for i: int in _lines.size():
		_lines[i].visible = i < pairs.size()
		if i < pairs.size():
			(_lines[i].get_child(0).get_child(0) as LabKey).key = pairs[i][0]
			(_lines[i].get_child(1) as Label).text = pairs[i][1]


## What the hand has to say: a refusal or a result.
func show_message(text: String) -> void:
	if text == "":
		return
	_message = text
	show_notice(text)


## A short message at the top, with a sign of LabGlyph before it.
func show_notice(text: String, sign_of: StringName = &"") -> void:
	for old: Node in _notices.get_children():
		if old.get_meta(&"text") == text:
			old.set_meta(&"left", _time_for(text))
			if _crowded:
				_notices.move_child(old, -1)
				_show_waiting()
			return
	var plate := LabUi.panel(&"Plate")
	plate.size_flags_horizontal = Control.SIZE_SHRINK_CENTER
	plate.set_meta(&"text", text)
	plate.set_meta(&"left", _time_for(text))
	var line := LabUi.row(9)
	plate.add_child(line)
	if sign_of != &"":
		line.add_child(LabGlyph.make(sign_of, 17.0, LabUi.TEXT))
	var words := LabUi.label(text, &"PlateStrong")
	var most := 460.0      # clear of the plates in the corners, also with the largest text
	var points := LabUi.size_of(18)
	if LabUi.bold_font().get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, points).x > most:
		words.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		words.custom_minimum_size.x = most
	line.add_child(words)
	_notices.add_child(plate)
	if _notices.get_child_count() > MOST_NOTICES:
		var oldest := _notices.get_child(0)
		_notices.remove_child(oldest)
		oldest.queue_free()
	_show_waiting()
	set_process(true)


## Room to leave at the top, for the Hazard banner.
func set_top(pixels: int) -> void:
	_top.add_theme_constant_override(&"margin_top", MARGIN + pixels)
	_crowded = pixels > 0
	_show_waiting()


## Under the banner only the newest message is seen. The others wait until it has gone.
func _show_waiting() -> void:
	for notice: Control in _notices.get_children():
		notice.visible = not _crowded or notice.get_index() == _notices.get_child_count() - 1


func set_crosshair(on: bool) -> void:
	_cross.visible = on


func clear() -> void:
	_message = ""
	LabUi.clear(_notices)
	set_process(false)


## The last message of the hand, or empty once it has gone.
func message() -> String:
	return _message


func target_text() -> String:
	return _target


func _process(delta: float) -> void:
	for notice: Control in _notices.get_children():
		if not notice.visible:
			continue
		var left: float = notice.get_meta(&"left") - delta
		notice.set_meta(&"left", left)
		if left <= 0.0:
			if notice.get_meta(&"text") == _message:
				_message = ""
			_notices.remove_child(notice)
			notice.queue_free()
			_show_waiting()
	if _notices.get_child_count() == 0:
		set_process(false)


func _time_for(text: String) -> float:
	return MESSAGE_S + text.length() * 0.03
