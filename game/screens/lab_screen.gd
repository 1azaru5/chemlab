class_name LabScreen
extends Control
## A full sheet of paper over the lab. ChemLab.open() shows it and close() takes it away.
## Build the content in _build(), which runs once when the screen enters the tree.

## Time in the lab stands still while this screen is open.
var pauses := true
## Nothing of the lab can be seen, so it is not drawn.
var hides_lab := true
## Escape closes the screen.
var can_go_back := true

var app: ChemLab
var body := MarginContainer.new()
var scrollers: Array[ScrollContainer] = []     # all moved by Page Up, Page Down and the arrow keys

var _question: Control
var _asked_from: Control


func _init() -> void:
	set_anchors_preset(Control.PRESET_FULL_RECT)
	theme = LabUi.theme()


func _ready() -> void:
	var paper := ColorRect.new()
	paper.color = LabUi.PAPER
	paper.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(paper)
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


## Title line, a rule, then the content, then a row of buttons at the bottom.
func sheet(title: String, over: String = "") -> Dictionary:
	var all := LabUi.column(14)
	body.add_child(all)
	var head := LabUi.column(2)
	all.add_child(head)
	if over != "":
		head.add_child(LabUi.label(over, &"Accent"))
	head.add_child(LabUi.label(title, &"Title", true))
	all.add_child(LabUi.rule())
	var content := LabUi.row(56)
	content.size_flags_vertical = Control.SIZE_EXPAND_FILL
	all.add_child(content)
	all.add_child(LabUi.rule())
	var buttons := LabUi.row(12)
	all.add_child(buttons)
	return {"head": head, "content": content, "buttons": buttons}


## A column of `share` of the width that scrolls if it is too long.
func scrolling(parent: Container, share: float, gap: int = 10) -> VBoxContainer:
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	scroll.size_flags_stretch_ratio = share
	scroll.follow_focus = true
	parent.add_child(scroll)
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
	(_question as ColorRect).color = Color(LabUi.INK, 0.55)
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
	inside.add_child(LabUi.label(question, &"Heading", true))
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
	var side := roundi(maxf(size.x * 0.055, (size.x - 1320.0) * 0.5))
	body.add_theme_constant_override(&"margin_left", side)
	body.add_theme_constant_override(&"margin_right", side)
	body.add_theme_constant_override(&"margin_top", 34)
	body.add_theme_constant_override(&"margin_bottom", 28)
