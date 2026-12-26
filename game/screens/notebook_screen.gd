class_name NotebookScreen
extends LabScreen
## The Lab Notebook: readings and notes on the left, the answers of a Guided Experiment and a
## calculator on the right. Time in the lab stands still, so nobody has to hurry with a sum.
## LabSession keeps what was written; this only shows it.

## Guided Experiments recognize a reading by its unit, so these are written exactly like this.
const UNITS: Array[String] = ["g", "mL", "\u00b0C", "kPa", "s", "cm"]
const KEYPAD: Array[String] = ["7", "8", "9", "\u00f7", "(", ")", "4", "5", "6", "\u00d7", "^", "sqrt", "1", "2", "3", "\u2212", "log", "ln",
		"0", ".", "E", "+", "Ans", "="]

static var _calculator := LabCalculator.new()

var what := LabUi.field("What you read, for example: burette, start")
var value := LabUi.field("Value", 110.0)
var note := LabUi.field("Write a note")
var sum := LabUi.field("Calculate, for example: 12.5 / 1000")
var answers: Dictionary[String, LineEdit] = {}
var units: Dictionary[String, Button] = {}
var hand_in: Button

var _unit := "g"
var _about: LabItem
var _entries: VBoxContainer
var _scroll: ScrollContainer
var _problem := LabUi.label("", &"Accent", true)
var _result := LabUi.label("", &"Strong", true)
var _marks: Dictionary[String, LabGlyph] = {}


## `about` is a Container with a scale that the student is looking at: its name is filled in, and
## the value is left to the student.
func _init(about: LabItem = null) -> void:
	super()
	_about = about


func _build() -> void:
	var state := app.lab.session.simulation.guided_state()
	var guided: bool = state.get("id", "") != ""
	var parts := sheet("Lab Notebook", (state.title as String).to_upper() if guided else "")
	(parts.content as HBoxContainer).add_theme_constant_override(&"separation", 44)
	var left := LabUi.column(8)
	left.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	left.size_flags_stretch_ratio = 1.3
	(parts.content as HBoxContainer).add_child(left)
	# In line with the entries, which leave room for a scroll bar.
	var head := MarginContainer.new()
	head.add_theme_constant_override(&"margin_left", 4)
	head.add_theme_constant_override(&"margin_right", 22)
	head.add_child(_line(["Time", "What", "Value", "Unit"], &"Small", null))
	left.add_child(head)
	left.add_child(LabUi.rule())
	_entries = scrolling(left, 1.0, 0)
	_scroll = _entries.get_parent().get_parent()
	_scroll.vertical_scroll_mode = ScrollContainer.SCROLL_MODE_SHOW_ALWAYS
	left.add_child(LabUi.rule())
	_build_writing(left)

	var right := scrolling(parts.content, 1.0, 8)
	if guided:
		_build_answers(right, state)
		right.add_child(_gap(6))
	_build_calculator(right)

	var buttons: HBoxContainer = parts.buttons
	buttons.add_child(LabUi.button("Back to the lab", close, &"Primary"))
	if not guided:
		hand_in = LabUi.button("Finish and save a report", func() -> void: app.open(ReportScreen.new()))
	elif state.finished:
		hand_in = LabUi.button("See the grade", func() -> void: app.open(ReportScreen.new()))
	else:
		hand_in = LabUi.button("Hand in for a grade", _ask_to_hand_in)
	buttons.add_child(hand_in)
	var help := LabUi.label("Time in the lab stands still. What is written stays, as with ink: after a slip, write it again.", &"Small", true)
	help.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	buttons.add_child(help)
	_show_entries()
	app.lab.session.notebook_changed.connect(_show_entries)


func first_focus() -> Control:
	return value if what.text != "" else what


## Answers count as given, and half-written lines wait until the next time.
func close() -> void:
	for id: String in answers:
		give_answer(id)
	app.lab.session.notebook_draft = {"what": what.text, "value": value.text, "note": note.text}
	super()


func _build_writing(parent: Container) -> void:
	parent.add_child(LabUi.label("Write down a reading", &"Heading"))
	var first := LabUi.row(8)
	parent.add_child(first)
	first.add_child(what)
	value.alignment = HORIZONTAL_ALIGNMENT_RIGHT
	first.add_child(value)
	var second := LabUi.row(5)
	parent.add_child(second)
	var group := ButtonGroup.new()
	for unit: String in UNITS:
		units[unit] = LabUi.toggle(unit, group, unit == _unit, _choose_unit.bind(unit))
		units[unit].custom_minimum_size.x = 44.0
		second.add_child(units[unit])
	units[""] = LabUi.toggle("no unit", group, false, _choose_unit.bind(""))
	second.add_child(units[""])
	_problem.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	_problem.size_flags_vertical = Control.SIZE_FILL
	second.add_child(_problem)
	second.add_child(LabUi.button("Write it down", write_reading, &"Compact"))
	var third := LabUi.row(8)
	parent.add_child(third)
	third.add_child(note)
	var add_note := LabUi.button("Write the note", write_note, &"Compact")
	third.add_child(add_note)
	what.text_submitted.connect(func(_text: String) -> void: value.grab_focus())
	# A name that is already there is replaced by typing.
	what.select_all_on_focus = true
	value.text_submitted.connect(func(_text: String) -> void: write_reading())
	note.text_submitted.connect(func(_text: String) -> void: write_note())
	var draft := app.lab.session.notebook_draft
	what.text = draft.get("what", "")
	value.text = draft.get("value", "")
	note.text = draft.get("note", "")
	if _about != null and is_instance_valid(_about):
		what.text = LabUi.capital(_about.title)
		_choose_unit("mL")


func _build_answers(parent: Container, state: Dictionary) -> void:
	parent.add_child(LabUi.label("Your answers", &"Heading"))
	for one: Dictionary in state.answers:
		var line := LabUi.row(10)
		parent.add_child(line)
		var prompt := LabUi.label(one.prompt, &"", true)
		prompt.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		line.add_child(prompt)
		var field := LabUi.field("Answer", 124.0)
		field.accessibility_name = one.prompt
		field.alignment = HORIZONTAL_ALIGNMENT_RIGHT
		field.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		field.editable = not state.finished
		if one.get("value") != null:
			field.text = LabCalculator.words(one.value)
		line.add_child(field)
		answers[one.id] = field
		var unit := LabUi.label(one.unit)
		unit.custom_minimum_size.x = 58.0 * LabUi.text_scale
		unit.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		line.add_child(unit)
		_marks[one.id] = LabGlyph.make(&"check" if field.text != "" else &"empty", 15.0)
		line.add_child(_marks[one.id])
		field.text_submitted.connect(func(_text: String) -> void:
			if give_answer(one.id) and field.find_next_valid_focus() != null:
				field.find_next_valid_focus().grab_focus())
		field.focus_exited.connect(func() -> void: give_answer(one.id))


func _build_calculator(parent: Container) -> void:
	parent.add_child(LabUi.label("Calculator", &"Heading"))
	parent.add_child(sum)
	sum.text_submitted.connect(func(_text: String) -> void: calculate())
	sum.keep_editing_on_text_submit = true
	parent.add_child(_result)
	_result.text = "Ans = " + LabCalculator.words(_calculator.last)
	var pad := GridContainer.new()
	pad.columns = 6
	pad.add_theme_constant_override(&"h_separation", 5)
	pad.add_theme_constant_override(&"v_separation", 5)
	parent.add_child(pad)
	for key: String in KEYPAD:
		var one := LabUi.button(key, _press.bind(key), &"Compact")
		one.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		# The keyboard types into the line itself, so Tab need not stop at every key.
		one.focus_mode = Control.FOCUS_NONE
		pad.add_child(one)


func write_reading() -> void:
	var number := LabUi.number_in(value.text)
	if number == "":
		_problem.text = "The value is not a number."
		value.grab_focus()
		return
	var label := what.text.strip_edges()
	if label == "":
		_problem.text = "Say what you read."
		what.grab_focus()
		return
	var result := app.lab.session.write_reading(label, number, _unit)
	_problem.text = "" if result.ok else result.message
	if result.ok:
		what.text = ""
		value.text = ""
		what.grab_focus()


func write_note() -> void:
	var text := note.text.strip_edges()
	if text != "":
		var result := app.lab.session.write_note(text)
		_problem.text = "" if result.ok else result.message
		if result.ok:
			note.text = ""


## True if the field holds a number and the library took it.
func give_answer(id: String) -> bool:
	var field := answers[id]
	if not field.editable or not is_inside_tree():
		return false
	var number := LabUi.number_in(field.text)
	if number == "":
		_marks[id].kind = &"empty" if field.text.strip_edges() == "" else &"warning"
		return false
	var result := app.lab.session.simulation.submit_answer(id, number.to_float())
	_marks[id].kind = &"check" if result.ok else &"warning"
	return result.ok


func calculate() -> void:
	var result := _calculator.work_out(sum.text)
	_result.text = "Ans = " + LabCalculator.words(result.value) if result.ok else result.message
	if result.ok:
		sum.select_all()


func _press(key: String) -> void:
	if key == "=":
		calculate()
		return
	_insert(key + "(" if key in LabCalculator.FUNCTIONS else key)


func _insert(text: String) -> void:
	if sum.has_selection():
		sum.delete_text(sum.get_selection_from_column(), sum.get_selection_to_column())
		sum.deselect()
	sum.insert_text_at_caret(text)


func _choose_unit(unit: String) -> void:
	_unit = unit
	units[unit].button_pressed = true


func _ask_to_hand_in() -> void:
	var open: PackedStringArray = []
	for id: String in answers:
		if not give_answer(id):
			open.append(answers[id].accessibility_name)
	ask("Hand in your work?", ("There is no answer yet to: %s. " % "; ".join(open) if not open.is_empty() else "") + "Your answers cannot be changed after grading.",
			"Yes, hand it in", func() -> void:
				app.open(ReportScreen.new())
				app.close(self))


func _show_entries() -> void:
	LabUi.clear(_entries)
	for one: Dictionary in app.lab.session.notebook:
		if one.has("note"):
			_entries.add_child(_line([LabUi.clock(one.time), one.note, "", ""], &"", null))
		else:
			var use := LabUi.button("Use", _use.bind(one.value), &"Compact")
			use.accessibility_name = "Put %s into the calculator" % one.value
			use.tooltip_text = "Put this value into the calculator"
			_entries.add_child(_line([LabUi.clock(one.time), one.label, String(one.value).replace("-", "\u2212"), one.unit], &"Strong", use))
		_entries.add_child(LabUi.rule())
	if app.lab.session.notebook.is_empty():
		_entries.add_child(LabUi.label("Nothing is written down yet.", &"Strong", true))
		_entries.add_child(LabUi.label("In the lab, N writes down what an instrument shows. What you read on a scale, such as a burette, you write here yourself.", &"Soft", true))
	_to_end.call_deferred()


func _use(number: String) -> void:
	_insert(number)
	sum.grab_focus()
	sum.deselect.call_deferred()


func _to_end() -> void:
	await get_tree().process_frame
	if is_inside_tree():
		_scroll.scroll_vertical = int(_scroll.get_v_scroll_bar().max_value)


## Time, what, value, unit in aligned columns.
func _line(words: Array[String], look: StringName, last: Control) -> HBoxContainer:
	var line := LabUi.row(12)
	line.custom_minimum_size.y = 30.0 * LabUi.text_scale if look != &"Small" else 0.0
	var wide: Array[float] = [58.0, 0.0, 90.0, 34.0]
	for i: int in 4:
		if i >= 2 and look == &"":
			continue
		var one := LabUi.label(words[i], &"Small" if i == 0 else look if i == 2 else &"Small" if look == &"Small" else &"", i == 1)
		one.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
		one.size_flags_vertical = Control.SIZE_FILL
		if wide[i] > 0.0:
			one.custom_minimum_size.x = wide[i] * LabUi.text_scale
		if i == 0 or i == 2:
			one.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
		line.add_child(one)
	if look != &"":
		var end := LabUi.row(0)
		end.custom_minimum_size.x = 48.0 * LabUi.text_scale
		if last != null:
			last.size_flags_vertical = Control.SIZE_SHRINK_CENTER
			end.add_child(last)
		line.add_child(end)
	return line


func _gap(high: float) -> Control:
	var space := Control.new()
	space.custom_minimum_size.y = high
	return space
