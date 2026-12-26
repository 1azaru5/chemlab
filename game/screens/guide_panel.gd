class_name GuidePanel
extends MarginContainer
## The current step of a Guided Experiment in the corner of the view. Small enough to work beside,
## and it shrinks to one line on request.

const WIDE := 330.0

var state: Dictionary = {}
var folded := false
var hint_shown := false

var _paper := LabUi.panel(&"Paper")
var _plate := LabUi.panel(&"Plate")
var _title := LabUi.label("", &"Small", true)
var _count := LabUi.label("", &"Accent")
var _marks := LabUi.row(5)
var _text := LabUi.label("", &"Heading", true)
var _hint_box := LabUi.row(10)
var _hint := LabUi.label("", &"", true)
var _next := LabUi.label("", &"Small", true)
var _short := LabUi.label("", &"PlateStrong")
var _hint_key: Control


func _init() -> void:
	set_anchors_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	for one: PanelContainer in [_paper, _plate]:
		one.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
		one.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
		add_child(one)
	_paper.custom_minimum_size.x = WIDE
	var all := LabUi.column(8)
	_paper.add_child(all)
	all.add_child(_title)
	var head := LabUi.row(12)
	all.add_child(head)
	head.add_child(_count)
	_marks.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	head.add_child(_marks)
	all.add_child(_text)
	var bar := ColorRect.new()
	bar.color = LabUi.ACCENT
	bar.custom_minimum_size.x = 2.0
	bar.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_hint_box.add_child(bar)
	_hint_box.add_child(_hint)
	all.add_child(_hint_box)
	all.add_child(_next)
	all.add_child(LabUi.rule())
	var keys := LabUi.row(12)
	all.add_child(keys)
	_hint_key = _key("H", "Hint", false)
	keys.add_child(_hint_key)
	keys.add_child(_key("I", "Instructions", false))
	keys.add_child(_key("L", "Hide", false))
	var short := LabUi.row(10)
	_plate.add_child(short)
	short.add_child(_short)
	short.add_child(_key("L", "Show", true))
	visible = false


static func _key(key: String, words: String, dark: bool) -> HBoxContainer:
	var line := LabUi.row(5)
	line.add_child(LabKey.make(key, dark))
	line.add_child(LabUi.label(words, &"PlateSoft" if dark else &"Small"))
	return line


## `guided_state()` of the library, or an empty Dictionary in the Sandbox.
func show_state(new_state: Dictionary) -> void:
	if new_state.get("step", -1) != state.get("step", -1) or new_state.get("id", "") != state.get("id", ""):
		hint_shown = false
	state = new_state
	visible = state.get("id", "") != ""
	if not visible:
		return
	var steps: Array = state.steps
	var now := int(state.step)
	var over := now >= steps.size() or now < 0
	_title.text = state.title
	LabUi.clear(_marks)
	for i: int in steps.size():
		_marks.add_child(LabGlyph.make(&"check" if steps[i].done else &"current" if i == now else &"empty", 13.0, LabUi.ACCENT if i == now else LabUi.INK))
	_count.text = "All steps done" if over else "Step %d of %d" % [now + 1, steps.size()]
	_text.text = "Every step is done." if over else steps[now].text
	_short.text = _count.text
	_hint.text = "" if over else steps[now].hint
	_next.text = ""
	for i: int in range(now + 1, steps.size()):
		if not over and not steps[i].done:
			_next.text = "Then: " + steps[i].text
			break
	_next.visible = _next.text != ""
	_refresh()


func toggle_folded() -> void:
	folded = not folded
	_refresh()


func toggle_hint() -> void:
	if _hint.text == "":
		return
	hint_shown = folded or not hint_shown
	folded = false
	_refresh()


func _refresh() -> void:
	_paper.visible = not folded
	_plate.visible = folded
	_hint_box.visible = hint_shown and _hint.text != ""
	_hint_key.visible = _hint.text != ""
