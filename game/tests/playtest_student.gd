extends ScreenDriver
## A first-year student for the playtests: only keys and mouse, the catalog, the displays and the eyes.
## What the eyes see on glass is the drawn level, rounded as a student rounds between two marks.

var seen: Array[String] = []          # every message the student was shown


func begin(reports: String) -> void:
	await start_app(reports)


func go(guided: String) -> bool:
	if not await enter(guided):
		return false
	lab.hand.message.connect(func(text: String) -> void: seen.append(text))
	return true


## Prints what the screen offers for the thing under the crosshair.
func offers(note: String = "") -> void:
	var words: Array[String] = []
	for action: StringName in lab.hand.options:
		words.append("%s: %s" % [action, lab.hand.options[action].text])
	print("  offers %s [%s] %s" % [note, lab.hand._title(), "; ".join(words)])


## The words on a button for an action, or "".
func offer(action: StringName) -> String:
	return lab.hand.options[action].text if lab.hand.options.has(action) else ""


func dress(items: Array = ["lab_coat", "goggles", "gloves"]) -> void:
	await walk_to(1.75, 2.6)
	for hook: String in items:
		await aim_at((lab.stock.get_node("Spot_hook_" + hook) as LabSpot).global_position)
		await tap(&"use")
		check(lab.session.safety.ppe[hook], "%s is on" % hook)


func fixed(shape: String) -> LabItem:
	var found: LabItem = null
	for id: int in lab.session.items:
		var item := lab.session.items[id]
		if item.shape == shape and item.fixed and (found == null or item.global_position.x > found.global_position.x):
			found = item
	return found


## T until the clock runs at this speed.
func speed(factor: int) -> void:
	for i: int in 3:
		if lab.session.simulation.time_scale() == factor:
			return
		await key(KEY_T)
	check(lab.session.simulation.time_scale() == factor, "the speed becomes %d, is %d" % [factor, lab.session.simulation.time_scale()])


## What the eyes read on the scale of a Container, to a fraction of a mark.
func eyes(item: LabItem, to_mL: float) -> float:
	var level := item.liquid_mL()
	if item.entry.graduations.get("reads_from", "bottom") == "top":
		level = item.entry.capacity_mL - level
	return snappedf(level, to_mL)


## Tab, name, value, unit, Enter, Escape.
func write_down(label: String, value: String, unit: String) -> void:
	await key(KEY_TAB)
	var book := app.front() as NotebookScreen
	if not check(book != null, "Tab opens the Lab Notebook"):
		return
	await click(book.what)
	await write(label)
	await click(book.units[unit])
	await click(book.value)
	await write(value)
	await key(KEY_ENTER)
	var last: Dictionary = lab.session.notebook[-1] if not lab.session.notebook.is_empty() else {}
	check(last.get("value", "") == value and last.get("unit", "") == unit, "written down %s %s %s: %s" % [label, value, unit, last])
	await key(KEY_ESCAPE)
	check(app.front() == null, "Escape closes the Lab Notebook")


## The value of the last line in the Lab Notebook with this unit.
func noted(unit: String) -> float:
	for i: int in range(lab.session.notebook.size() - 1, -1, -1):
		if lab.session.notebook[i].get("unit", "") == unit:
			return (lab.session.notebook[i].value as String).to_float()
	return NAN


## N on an instrument, after its display stops moving to the eye.
func read_display(instrument: LabItem, target: LabItem, up: float = -1.0) -> float:
	var last := ""
	for i: int in 40:
		var now: String = lab.session.simulation.read(instrument.id).text
		if now == last:
			break
		last = now
		await wait(1.0)
	await look(target, up)
	var before := lab.session.notebook.size()
	await tap(&"note_reading")
	if not check(lab.session.notebook.size() == before + 1, "N writes down the %s (%s)" % [instrument.title, lab.prompt.message()]):
		return NAN
	print("  noted ", lab.session.notebook[-1])
	return (lab.session.notebook[-1].value as String).to_float()


func progress(note: String) -> void:
	var steps: Array = lab.session.simulation.guided_state().steps
	print("  STEPS %s: %s" % [note, " ".join(steps.map(func(s: Dictionary) -> String: return "%s%s" % ["+" if s.done else "-", s.id]))])


## Answers, hands in, looks at the grade and saves.
func hand_in(values: Array, name_of: String) -> void:
	await key(KEY_TAB)
	var book := app.front() as NotebookScreen
	for one: Array in values:
		await click(book.answers[one[0]])
		await write(one[1])
	await key(KEY_ENTER)
	await snap(name_of + "_notebook")
	await click(button("Hand in for a grade"))
	await snap(name_of + "_ask")
	await click(button("Yes, hand it in"))
	var report := app.front() as ReportScreen
	if not check(report != null and report.grade.get("ok", false), "graded"):
		return
	await snap(name_of + "_grade")
	for part: Dictionary in report.grade.parts:
		print("  GRADE %s %.1f/%.0f %s" % [part.name, part.score, part.max, part.comment])
	print("  TOTAL %.1f, Safety Score %s" % [report.grade.total, lab.session.safety.score])
	await click(report.save_button)
	await snap(name_of + "_saved")
	print("  saved ", report.saved, " ", FileAccess.file_exists(report.saved))
	await click(button("Back to the lab"))
	check(app.front() == null and lab.is_playing(), "back in the lab")


## Pours from the hand until the eyes see this level in `into`.
func fill_to(into: LabItem, level_mL: float, pull: float = 40.0, up: float = -1.0) -> void:
	await look(into, up)
	await pour_until(func() -> bool: return into.liquid_mL() >= level_mL, pull, 60.0)
