extends SceneTree
## One complete titration with only what a student has: catalog, hands, Lab Notebook, calculator,
## answers, grade and saved report. The burette is read from the drawn level, to 0.05 mL, as a
## student's eyes would.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://screens/tests/play_student.gd -- --reports=/abs/folder [--shots=/abs/folder]

const BURETTE_ML := 53.83      # full to the brim, apparatus.json: the scale counts down from it

var d: ScreenDriver
var app: ChemLab


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	d = ScreenDriver.new(self)
	var reports := "user://reports_test"
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--reports="):
			reports = argument.trim_prefix("--reports=")
	await d.start_app(ProjectSettings.globalize_path(reports))
	app = d.app
	if await d.enter("titration"):
		await _work()
	await d.end()


func _work() -> void:
	var lab := app.lab
	var session := lab.session
	await d.walk_to(1.75, 2.6)
	for hook: String in ["lab_coat", "goggles", "gloves"]:
		await d.aim_at((lab.stock.get_node("Spot_hook_" + hook) as LabSpot).global_position)
		await d.tap(&"use")

	# Weigh the KHP.
	await d.walk_to(1.0, 2.0)
	await d.walk_to(-3.4, 2.0)
	await d.walk_to(-3.75, 2.45)
	var balance: LabItem = null
	for id: int in session.items:
		if session.items[id].shape == "balance" and (balance == null or session.items[id].global_position.x > balance.global_position.x):
			balance = session.items[id]
	var boat := await d.fetch("weighing boat", "weighing_boat")
	await d.put_into(balance, 0.066)
	await d.wait(6.0)
	await d.look(boat, 0.01)
	await d.tap(&"switch")
	await d.wait(1.0)
	await d.fetch("khp", "khp")
	await d.look(boat, 0.01)
	await d.pour_until(func() -> bool: return session.simulation.read(balance.id).value > 0.45, -20.0)
	await d.put_away()
	await d.wait(6.0)
	await d.look(boat, 0.01)
	await d.tap(&"note_reading")
	if not d.check(session.notebook.size() == 1 and session.notebook[0].unit == "g", "N writes the mass down: %s" % [session.notebook]):
		return
	d.check(session.notebook[0].value == session.simulation.read(balance.id).text, "it is what the display shows")
	print("  really on the boat: %.4f g" % boat.solid_g())
	var grams: String = session.notebook[0].value
	print("  notebook: ", session.notebook[0])

	# Stand, burette and flask on the bench.
	await d.pick_up(boat, 0.01)
	await d.walk_to(-3.2, 2.0)
	await d.walk_to(-0.75, 1.3)
	await d.set_down(Vector3(-0.35, 0.9, 0.45))
	await d.fetch("burette stand", "burette_stand")
	var stand := await d.set_down(Vector3(-0.75, 0.9, 0.42))
	var burette := await d.fetch("50 ml burette", "burette_50")
	await d.put_into(stand, 0.008)
	var flask := await d.fetch("250 ml erl", "flask_250")
	await d.put_into(stand, 0.008)
	await d.pick_up(boat, 0.01)
	await d.look(flask, 0.05)
	await d.pour_until(func() -> bool: return boat.solid_g() < 0.002, 200.0)
	print("  left on the boat %.4f g, in the flask %.4f g" % [boat.solid_g(), flask.solid_g()])
	await d.set_down(Vector3(-0.35, 0.9, 0.45))
	await d.fetch("deionized", "water")
	await d.look(flask, 0.05)
	await d.pour_until(func() -> bool: return flask.liquid_mL() > 50.0, 80.0)
	await d.put_away()
	await d.fetch("phenolphthalein", "phenolphthalein")
	await d.look(flask, 0.05)
	await d.tap(&"use")
	await d.tap(&"use")
	await d.put_away()
	await d.look(flask, 0.05)
	d.send(&"stir", true)
	await d.wait(1.0)
	await d.key(KEY_T)
	d.check(await d.until(func() -> bool: return flask.solid_g() < 0.0005, 120.0), "the KHP dissolves")
	d.send(&"stir", false)
	while session.simulation.time_scale() != 1:
		await d.key(KEY_T)

	# Fill the burette and write down where it starts.
	await d.fetch("0.1 m sodium hydroxide", "naoh_0_1m")
	await d.look(burette, 0.4)
	await d.pour_until(func() -> bool: return burette.liquid_mL() > 49.0, 60.0)
	await d.put_away()
	await d.look(burette, 0.4)
	await d.tap(&"close_up")
	await d.wait(0.8)
	await d.snap("student_burette")
	var start := await _read_burette(burette, "start")
	await d.snap("student_after_reading")

	# Titrate.
	await d.tap(&"next_focus")
	await d.wait(0.6)
	d.send(&"stir", true)
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 240.0))
	await d.wait(0.3)
	d.send(&"use", false)
	var about := grams.to_float() / 204.22 / 0.1 * 1000.0
	var full := burette.liquid_mL()
	await d.until(func() -> bool: return full - burette.liquid_mL() > about * 0.92, 120.0)
	await d.tap(&"switch")
	await d.wait(1.5)
	var pink := func() -> bool: return flask.state.liquids[0].color.a > 0.02
	d.check(not pink.call(), "still colorless before the end point")
	var drops := 0
	while not pink.call() and drops < 130:
		await d.tap(&"use")
		await d.wait(0.6)
		drops += 1
	await d.wait(3.0)
	d.send(&"stir", false)
	d.check(pink.call(), "pink stays after %d drops" % drops)
	await d.tap(&"next_focus")
	await d.wait(0.6)
	var end := await _read_burette(burette, "end")
	await d.tap(&"close_up")

	# Work it out and answer, with what stands in the Lab Notebook.
	await d.key(KEY_TAB)
	var book := app.front() as NotebookScreen
	await d.click(book.sum)
	await d.write("%s-%s" % [end, start])
	await d.key(KEY_ENTER)
	var volume := book._result.text.trim_prefix("Ans = ")
	await d.write("%s/204.22/(ans/1000)" % grams)
	await d.key(KEY_ENTER)
	var concentration := book._result.text.trim_prefix("Ans = ")
	print("  mass %s g, volume %s mL, concentration %s mol/L" % [grams, volume, concentration])
	for one: Array in [["khp_mass", grams], ["volume", volume], ["concentration", concentration]]:
		await d.click(book.answers[one[0]])
		await d.write(one[1])
	await d.snap("student_notebook")
	await d.click(d.button("Hand in for a grade"))
	await d.click(d.button("Yes, hand it in"))
	var report := app.front() as ReportScreen
	if not d.check(report != null and report.grade.get("ok", false), "graded"):
		return
	await d.snap("student_grade")
	for part: Dictionary in report.grade.parts:
		print("  %s %.1f/%.0f %s" % [part.name, part.score, part.max, part.comment])
	print("  total ", report.grade.total)
	# The library loses up to 4 % of a solid that is poured in small steps (Trace::close_if_empty),
	# which costs points for the mass, the concentration and the end point..
	d.check(report.grade.total > 80.0, "good work gets a good grade: %s" % report.grade.total)
	await d.click(report.save_button)
	await d.snap("student_saved")
	var html := FileAccess.get_file_as_string(report.saved)
	d.check(html.contains(grams) and html.contains("Burette, end") and html.contains("Concentration"), "the report holds the work")
	print("  saved: ", report.saved)
	await d.click(d.button("Back to the lab"))
	d.check(app.front() == null and lab.is_playing(), "back in the lab")
	await d.key(KEY_TAB)
	d.check(d.button("See the grade") != null and not (app.front() as NotebookScreen).answers["volume"].editable, "answers are closed after grading")
	await d.key(KEY_ESCAPE)


## Looks at the burette, N opens the Lab Notebook, and the student types what they read.
func _read_burette(burette: LabItem, when: String) -> String:
	d.mouse(Vector2(0.0, app.lab.close_up.rise() / 0.0002))
	await d.wait(0.3)
	var seen := "%.2f" % snappedf(BURETTE_ML - burette.liquid_mL(), 0.05)
	await d.tap(&"note_reading")
	var book := app.front() as NotebookScreen
	if not d.check(book != null, "N at the burette opens the Lab Notebook"):
		return seen
	d.check(book.value.text == "" and book.what.text == "50 mL burette", "the name is there, the value is not: '%s' '%s'" % [book.what.text, book.value.text])
	book.what.grab_focus()
	d.check(book.what.get_selected_text() == "50 mL burette", "typing replaces the name")
	book.what.text = ""
	await d.write("Burette, " + when)
	await d.key(KEY_ENTER)
	await d.write(seen)
	await d.key(KEY_ENTER)
	var last: Dictionary = app.lab.session.notebook[-1]
	d.check(last.value == seen and last.unit == "mL", "written down: %s" % [last])
	await d.key(KEY_ESCAPE)
	return seen
