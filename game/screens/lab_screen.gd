class_name LabScreen
extends Control
## A full screen over the lab. ChemLab.open() shows it and close() takes it away.
## Build the content in _build(), which runs once when the screen enters the tree.

## Time in the lab stands still while this screen is open.
var pauses := true
## Nothing of the lab can be seen, so it is not drawn.
var hides_lab := true
## Escape closes the screen.
var can_go_back := true
## The bench of the lab is seen behind the panels, instead of a plain ground.
var shows_bench := false

var app: ChemLab
var body := MarginContainer.new()
var scrollers: Array[ScrollContainer] = []     # all moved by Page Up, Page Down and the arrow keys

var _bands := Control.new()
var _question: Control
var _asked_from: Control


const BENCH := preload("res://screens/pictures/bench.webp")
const BAND := 18.0          # from the title and the buttons to the edge of their band
const COLUMN := 372.0       # width of the menu on the left


func _init() -> void:
	set_anchors_preset(Control.PRESET_FULL_RECT)
	theme = LabUi.theme()


func _ready() -> void:
	var ground := ColorRect.new()
	ground.color = LabUi.PANEL
	ground.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(ground)
	if shows_bench:
		var bench := TextureRect.new()
		bench.texture = BENCH
		bench.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		bench.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_COVERED
		bench.set_anchors_preset(Control.PRESET_FULL_RECT)
		bench.mouse_filter = Control.MOUSE_FILTER_IGNORE
		add_child(bench)
	_bands.set_anchors_preset(Control.PRESET_FULL_RECT)
	_bands.mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_child(_bands)
	body.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(body)
	resized.connect(_set_margins)
	_set_margins()
	_build()
	var first := first_focus()
	if first != null:
		first.grab_focus.call_deferred()


func _build() -> void:
	pass


## What the keyboard starts on.
func first_focus() -> Control:
	return null


## Escape was pressed. True if the screen used it for itself.
func go_back() -> bool:
	if _question != null:
		_answer(Callable())
		return true
	return false


func close() -> void:
	app.close(self)


## A band with the title, then the content, then a band with buttons. `beside` says in soft words
## what the screen is about. More can be added to `head`, which is a row.
func sheet(title: String, beside: String = "") -> Dictionary:
	var all := LabUi.column(roundi(BAND * 2.0))
	body.add_child(all)
	var head := LabUi.row(16)
	all.add_child(head)
	var name_of := LabUi.label(title, &"Title", beside == "")
	head.add_child(name_of)
	if beside != "":
		var about := LabUi.label(beside, &"Soft", true)
		about.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		head.add_child(about)
	var content := LabUi.row(56)
	content.size_flags_vertical = Control.SIZE_EXPAND_FILL
	all.add_child(content)
	var buttons := LabUi.row(12)
	all.add_child(buttons)
	_bands.draw.connect(func() -> void:
		var top := head.get_global_rect().end.y + BAND
		var bottom := buttons.get_global_rect().position.y - BAND
		_bands.draw_rect(Rect2(0.0, 0.0, size.x, top), LabUi.GROUND)
		_bands.draw_rect(Rect2(0.0, bottom, size.x, size.y - bottom), LabUi.GROUND))
	all.sort_children.connect(_bands.queue_redraw)
	return {"head": head, "content": content, "buttons": buttons}


## A menu down the left side and a panel on the right, with the bench between them. The panel is
## as high as what is in it and scrolls when that is too much. `grows` makes it wider with the text.
func menu(wide: float, grows: bool = false) -> Dictionary:
	for side: StringName in [&"margin_left", &"margin_right", &"margin_top", &"margin_bottom"]:
		body.add_theme_constant_override(side, 0)
	var halves := LabUi.row(0)
	body.add_child(halves)
	var column := PanelContainer.new()
	column.add_theme_stylebox_override(&"panel", LabUi.flat(Color(LabUi.PANEL, 0.97), LabUi.LINE, 0, Vector2(12.0, 34.0), 0))
	halves.add_child(column)
	var left := scrolling(column, 1.0, 4)
	for side: StringName in [&"margin_left", &"margin_right"]:
		(left.get_parent() as MarginContainer).add_theme_constant_override(side, 20 if side == &"margin_left" else 16)
	var middle := MarginContainer.new()
	middle.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	middle.mouse_filter = Control.MOUSE_FILTER_IGNORE
	for side: StringName in [&"margin_left", &"margin_right", &"margin_top", &"margin_bottom"]:
		middle.add_theme_constant_override(side, 34)
	halves.add_child(middle)
	var panel := LabUi.panel(&"Sheet")
	panel.size_flags_horizontal = Control.SIZE_SHRINK_END
	panel.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	middle.add_child(panel)
	var widths := func() -> void:
		column.custom_minimum_size.x = COLUMN * lerpf(1.0, LabUi.text_scale, 0.5)
		panel.custom_minimum_size.x = wide * (LabUi.text_scale if grows else 1.0)
	widths.call()
	visibility_changed.connect(widths)      # the text size may have changed in the settings
	var right := scrolling(panel, 1.0, 4)
	var scroll := scrollers[-1]
	var fit := func() -> void:
		scroll.custom_minimum_size.y = minf((right.get_parent() as Control).get_combined_minimum_size().y, size.y - 68.0 - 36.0)
	right.minimum_size_changed.connect(fit)
	resized.connect(fit)
	fit.call_deferred()
	return {"left": left, "right": right}


## An empty stretch between two groups.
static func gap(high: float) -> Control:
	var space := Control.new()
	space.custom_minimum_size.y = high
	space.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return space


## A column of `share` of the width that scrolls if it is too long. The scroll area reaches 4
## pixels further to the left than its place, so that its text is in line with the title and the
## ring around what has the focus is not cut off.
func scrolling(parent: Container, share: float, gap: int = 10) -> VBoxContainer:
	var place := MarginContainer.new()
	place.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	place.size_flags_vertical = Control.SIZE_EXPAND_FILL
	place.size_flags_stretch_ratio = share
	place.add_theme_constant_override(&"margin_left", -4)
	parent.add_child(place)
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.follow_focus = true
	place.add_child(scroll)
	var margin := MarginContainer.new()
	margin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	margin.add_theme_constant_override(&"margin_right", 14)
	margin.add_theme_constant_override(&"margin_left", 4)
	margin.add_theme_constant_override(&"margin_top", 4)
	margin.add_theme_constant_override(&"margin_bottom", 4)
	scroll.add_child(margin)
	var inside := LabUi.column(gap)
	margin.add_child(inside)
	scrollers.append(scroll)
	return inside


## Asks before something is lost. `action` runs if the student agrees.
func ask(question: String, detail: String, yes: String, action: Callable) -> void:
	if _question != null:
		return
	_asked_from = get_viewport().gui_get_focus_owner()
	body.focus_behavior_recursive = Control.FOCUS_BEHAVIOR_DISABLED
	_question = ColorRect.new()
	(_question as ColorRect).color = Color(0.0, 0.0, 0.0, 0.6)
	_question.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(_question)
	var centre := CenterContainer.new()
	centre.set_anchors_preset(Control.PRESET_FULL_RECT)
	_question.add_child(centre)
	var card := LabUi.panel(&"Card")
	card.custom_minimum_size.x = 520.0
	centre.add_child(card)
	var inside := LabUi.column(14)
	card.add_child(inside)
	inside.add_child(LabUi.label(question, &"Section", true))
	inside.add_child(LabUi.label(detail, &"Soft", true))
	var buttons := LabUi.row(12)
	inside.add_child(buttons)
	buttons.add_child(LabUi.button(yes, _answer.bind(action)))
	var no := LabUi.button("No, go back", _answer.bind(Callable()), &"Primary")
	buttons.add_child(no)
	no.grab_focus.call_deferred()


func _answer(action: Callable) -> void:
	_question.queue_free()
	_question = null
	body.focus_behavior_recursive = Control.FOCUS_BEHAVIOR_INHERITED
	if action.is_valid():
		action.call()
	elif _asked_from != null and is_instance_valid(_asked_from):
		_asked_from.grab_focus()


func _unhandled_key_input(event: InputEvent) -> void:
	if scrollers.is_empty() or not event.is_pressed() or _question != null:
		return
	var way := 0.0
	if event.is_action(&"ui_page_down"):
		way = 0.8
	elif event.is_action(&"ui_page_up"):
		way = -0.8
	elif event.is_action(&"ui_down"):
		way = 0.12
	elif event.is_action(&"ui_up"):
		way = -0.12
	if way != 0.0:
		for scroll: ScrollContainer in scrollers:
			scroll.scroll_vertical += roundi(way * scroll.size.y)
		accept_event()


func _set_margins() -> void:
	if shows_bench:
		return
	var side := roundi(maxf(size.x * 0.055, (size.x - 1320.0) * 0.5))
	body.add_theme_constant_override(&"margin_left", side)
	body.add_theme_constant_override(&"margin_right", side)
	body.add_theme_constant_override(&"margin_top", roundi(BAND))
	body.add_theme_constant_override(&"margin_bottom", roundi(BAND))
