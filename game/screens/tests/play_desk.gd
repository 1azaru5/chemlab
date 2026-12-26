extends SceneTree
## Plays the catalog, the periodic table, the Lab Notebook, the calculator, the report of a
## Sandbox Session and About with simulated keys and mouse.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://screens/tests/play_desk.gd -- --reports=/abs/folder [--shots=/abs/folder]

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
	_calculator()
	await d.start_app(ProjectSettings.globalize_path(reports))
	app = d.app
	await d.snap("menu")
	await _periodic_table()
	await _about()
	if await d.enter("titration"):
		await _catalog()
		await _notebook()
		await d.key(KEY_ESCAPE)
		await d.snap("pause")
		await d.click(d.button("Main menu"))
		await d.click(d.button("Yes, leave"))
		await _sandbox()
		await d.key(KEY_ESCAPE)
		await d.click(d.button("Main menu"))
		await d.click(d.button("Yes, leave"))
		await _incident()
	await d.end()


## Expected values worked out by hand or with a table of logarithms.
func _calculator() -> void:
	var c := LabCalculator.new()
	for one: Array in [["2+3*4", 14.0], ["(2+3)*4", 20.0], ["-2^2", -4.0], ["2^-1", 0.5], ["2^3^2", 512.0], ["8/4/2", 1.0],
			["1.5E-3*2", 0.003], ["sqrt(16)", 4.0], ["\u221a9", 3.0], ["log(1000)", 3.0], ["ln(exp(2))", 2.0], ["0,5 \u00d7 4", 2.0], ["ans+1", 3.0], ["1E3", 1000.0]]:
		var got := c.work_out(one[0])
		d.check(got.ok and is_equal_approx(got.value, one[1]), "%s = %s, not %s %s" % [one[0], one[1], got.value, got.message])
	for wrong: String in ["", "1/0", "2+", "(2+3", "OS.execute(1)", "2 3 x", "log 5", "1.2.3", "sqrt(-1)"]:
		d.check(not c.work_out(wrong).ok, "'%s' is refused" % wrong)
	for one: Array in [[0.002507, "0.002507"], [0.00001234, "1.234E-5"], [1.0 / 3.0, "0.33333333"], [1234.5, "1234.5"], [6.02e23, "6.02E23"], [0.0, "0"], [-0.5, "-0.5"], [1000.0, "1000"]]:
		d.check(LabCalculator.words(one[0]) == one[1], "%s is written %s, not %s" % [one[0], one[1], LabCalculator.words(one[0])])


func _periodic_table() -> void:
	await d.click(d.button("Periodic table"))
	var table := app.front() as PeriodicTableScreen
	if not d.check(table != null, "the periodic table opens from the menu"):
		return
	d.check(table.grid.elements.size() == 118 and table.grid._places.size() == 118 and table.grid._by_place.size() == 118, "118 Elements in 118 places")
	# Places every textbook table agrees on: column and row from 0.
	for one: Array in [[1, 0, 0], [2, 17, 0], [5, 12, 1], [26, 7, 3], [71, 2, 5], [79, 10, 5], [118, 17, 6], [57, 2, 7], [70, 15, 7], [102, 15, 8]]:
		d.check(table.grid._by_place.get(Vector2i(one[1], one[2])) == one[0], "Element %d stands in its place" % one[0])
	await d.snap("table")
	await d.key(KEY_DOWN)
	d.check(table.grid.current == 3, "down from hydrogen is lithium")
	for text: Array in [["Fe", 26], ["79", 79], ["merc", 80], ["in", 49]]:
		var found := PeriodicTableScreen.matching(table.grid.elements, text[0])
		d.check(not found.is_empty() and int(found[0].number) == text[1], "'%s' finds %d first" % text)
	await d.write("halogen")
	d.check(table.found.size() == 6 and table.search.text == "halogen", "typing searches at once: '%s' %d" % [table.search.text, table.found.size()])
	await d.snap("table_search")
	table.search.text = ""
	await d.write("uranium")
	await d.key(KEY_ENTER)
	var one := app.front() as ElementScreen
	d.check(one != null and one.number == 92, "Enter opens the page of uranium")
	await d.snap("element_u")
	await d.key(KEY_ESCAPE)
	d.check(app.front() == table, "Escape goes back to the table")
	# Every property of every Element has words, and nothing unknown looks like a number.
	for element: Dictionary in table.grid.elements:
		for property: Array in ElementScreen.PROPERTIES:
			d.check(element.has(property[0]), "%s has the field %s" % [element.symbol, property[0]])
			var words := ElementScreen.words_of(element, property[0])
			d.check(words != "" and words != "<null>" and (element[property[0]] != null or words == "unknown" or property[0] == "group"), "%s %s: %s" % [element.symbol, property[0], words])
			if element[property[0]] is float:
				d.check(is_equal_approx(words.replace("\u2212", "-").to_float(), element[property[0]]), "%s %s is shown right: %s" % [element.symbol, property[0], words])
	d.check(ElementScreen.words_of(table.grid.elements[25], "electron_configuration") == "[Ar] 4s\u00b2 3d\u2076", "iron: " + ElementScreen.words_of(table.grid.elements[25], "electron_configuration"))
	d.check(ElementScreen.PROPERTIES.size() + 3 == (table.grid.elements[0] as Dictionary).size(), "every field is on the page")
	for number: int in [1, 118]:
		app.open(ElementScreen.new(table, number))
		await d.snap("element_%d" % number)
		await d.key(KEY_ESCAPE)
	await d.key(KEY_ESCAPE)


func _about() -> void:
	await d.click(d.button("About and licences"))
	var about := app.front() as AboutScreen
	if not d.check(about != null, "About opens"):
		return
	await d.snap("about")
	d.check(FileAccess.get_file_as_string(AboutScreen.NOTICE) == FileAccess.get_file_as_string(ProjectSettings.globalize_path("res://").path_join("../NOTICE")), "the copy of NOTICE is up to date")
	for title: String in about.pages:
		var from := Time.get_ticks_msec()
		await d.click(about.pages[title])
		d.check(about.page.get_child_count() > 0 and about._head.text == title, "the page %s" % title)
		print("  About, %s: %d ms" % [title, Time.get_ticks_msec() - from])
		await d.snap("about_" + title.to_lower().replace(" ", "_"))
	await d.key(KEY_ESCAPE)


func _catalog() -> void:
	await d.snap("hud")
	await d.key(KEY_B)
	var catalog := app.front() as CatalogScreen
	if not d.check(catalog != null, "B opens the catalog"):
		return
	d.check(root.disable_3d and paused, "the lab is neither drawn nor running behind it")
	d.check(catalog.group == "needed" and catalog.shown.size() == 10, "what the experiment needs comes first: %d" % catalog.shown.size())
	d.check(catalog.entries.size() == app.lab.session.reagents.size() + app.lab.session.catalog.size() - 1, "everything is in it")
	for one: Dictionary in catalog.entries:
		if one.what == "apparatus":
			d.check(CatalogScreen.USES.has(one.shape) or CatalogScreen.USES.has(one.id), "%s says what it is for" % one.id)
		else:
			for hazard: String in app.lab.session.reagents[one.id].hazards:
				d.check(HazardSign.WORDS.has(hazard), "a sign for %s" % hazard)
	var in_groups: Dictionary[String, bool] = {}
	for group: Array in CatalogScreen.GROUPS:
		if group[0] not in ["needed", "reagents", "apparatus"]:
			for one: Dictionary in catalog._of_group(group):
				d.check(not in_groups.has(one.key), "%s is in one group only" % one.key)
				in_groups[one.key] = true
	d.check(in_groups.size() == catalog.entries.size(), "every entry is in a group: %d of %d" % [in_groups.size(), catalog.entries.size()])
	await d.snap("catalog_needed")
	await d.click(catalog._groups["reagents"])
	d.check(catalog.shown.size() == app.lab.session.reagents.size(), "all Reagents")
	catalog.choose(catalog.entries.filter(func(one: Dictionary) -> bool: return one.id == "hexane")[0])
	await d.snap("catalog_reagents")
	await d.click(catalog._groups["apparatus"])
	catalog.choose(catalog.entries.filter(func(one: Dictionary) -> bool: return one.id == "beaker_250")[0])
	await d.snap("catalog_apparatus")
	catalog.choose(catalog.entries.filter(func(one: Dictionary) -> bool: return one.id == "burette_50")[0])
	await d.snap("catalog_burette")
	await d.click(catalog._groups["safety"])
	d.check(catalog.take_button.disabled, "the eyewash cannot be taken")
	await d.snap("catalog_safety")
	for one: Array in [["salt", "reagent:nacl"], ["scale", "apparatus:balance"], ["spoon", "apparatus:spatula"], ["vinegar", "reagent:acetic_1m"]]:
		catalog.search.text = one[0]
		catalog.search.text_changed.emit(one[0])
		d.check(catalog.rows.has(one[1]), "'%s' finds %s" % one)
	catalog.search.text = ""
	catalog.search.text_changed.emit("")
	await d.click(catalog.search)
	await d.write("naoh")
	d.check(catalog.shown.size() == 3, "NaOH is on three bottles: %d" % catalog.shown.size())
	await d.write("zz")
	await d.snap("catalog_nothing")
	await d.key(KEY_ESCAPE)
	d.check(app.front() == null, "Escape closes the catalog")
	await d.fetch("250 ml bea", "beaker_250")
	# With a full hand, the catalog says so and offers to put it back.
	await d.key(KEY_B)
	catalog = app.front() as CatalogScreen
	d.check(catalog.take_button.disabled, "a full hand cannot take")
	await d.snap("catalog_full_hand")
	await d.click(d.button("Put it back"))
	d.check(app.lab.hand.held == null and not catalog.take_button.disabled, "the hand is empty")
	await d.click(catalog.rows["reagent:khp"], true)
	await d.wait(0.2)
	d.check(app.front() == null and app.lab.hand.held != null and app.lab.hand.held.reagent.get("id", "") == "khp", "a double click takes it")
	await d.put_away()
	# At the cabinet and at a shelf, E opens it. The wall panel opens the table.
	var lab := app.lab
	for one: Array in [["Spot_bottle_hcl_1m", KEY_E, "CatalogScreen"], ["Spot_cabinet", KEY_E, "CatalogScreen"], ["Spot_periodic_table", KEY_NONE, "PeriodicTableScreen"]]:
		var spot: LabSpot = null
		for child: Node in lab.stock.get_children():
			if child is LabSpot and (String(child.name).begins_with(one[0]) or String((child as LabSpot).kind) == String(one[0]).trim_prefix("Spot_")):
				spot = child
				break
		if not d.check(spot != null, "there is %s" % one[0]):
			continue
		# Stand before it.
		var away := spot.global_transform.basis.z.normalized()
		if one[0] == "Spot_cabinet":
			away = Vector3(0.0, 0.0, 1.0)
		var stand := spot.global_position + away * 1.25
		lab.player.stand_at(Transform3D(Basis.IDENTITY, Vector3(stand.x, 0.0, stand.z)))
		await d.wait(0.2)
		await d.aim_at(spot.global_position)
		await d.snap("at_" + String(one[0]).to_lower())
		if one[1] == KEY_NONE:
			await d.tap(&"use")
		else:
			await d.tap(&"switch")
		var name_of: String = (app.front().get_script() as Script).get_global_name() if app.front() != null else "nothing"
		if d.check(name_of == one[2], "%s opens %s, not %s" % [one[0], one[2], name_of]):
			if one[0] == "Spot_bottle_hcl_1m":
				await d.wait(0.1)
				d.check((app.front() as CatalogScreen).chosen.id == "hcl_1m", "with the Reagent of that place chosen")
			await d.key(KEY_ESCAPE)


func _notebook() -> void:
	var session := app.lab.session
	await d.key(KEY_TAB)
	var book := app.front() as NotebookScreen
	if not d.check(book != null, "Tab opens the Lab Notebook"):
		return
	await d.snap("notebook_empty")
	await d.write("burette start")
	await d.key(KEY_ENTER)
	await d.write("1,25")
	await d.click(book.units["mL"])
	await d.click(d.button("Write it down"))
	d.check(session.notebook.size() == 1 and session.notebook[0].value == "1.25" and session.notebook[0].unit == "mL" and session.notebook[0].label == "burette start", "a reading is written: %s" % [session.notebook])
	await d.write("x")
	await d.key(KEY_ENTER)
	await d.write("abc")
	await d.key(KEY_ENTER)
	d.check(book.units.values().filter(func(one: Button) -> bool: return one.button_pressed) == [book.units["mL"]], "only one unit is chosen")
	d.check(session.notebook.size() == 1 and book._problem.text != "", "words are no value")
	await d.click(book.note)
	await d.write("Pink stayed for half a minute.")
	await d.key(KEY_ENTER)
	d.check(session.notebook.size() == 2 and session.notebook[1].note == "Pink stayed for half a minute.", "a note is written")
	await d.click(book.sum)
	await d.write("0.512/204.22")
	await d.key(KEY_ENTER)
	# 0.512 / 204.22 = 0.0025071002
	d.check(book._result.text == "Ans = 0.0025071002", "the calculator works: %s" % book._result.text)
	d.check(book.answers.size() == 3, "three answers are asked for")
	await d.click(book.answers["khp_mass"])
	await d.write("0.512")
	await d.key(KEY_ENTER)
	d.check(is_equal_approx(session.simulation.guided_state().answers[0].value, 0.512), "the answer is given")
	for i: int in 9:
		session.write_reading("Analytical balance, weighing boat", "0.51%d" % i, "g")
	await d.snap("notebook")
	await d.click(d.button("Hand in for a grade"))
	await d.snap("notebook_question")
	await d.key(KEY_ESCAPE)
	d.check(app.front() == book and not session.simulation.guided_state().finished, "not handed in")
	app.settings.set_value("text_size", 1.3)
	await d.snap("notebook_largest")
	app.settings.set_value("text_size", 1.0)
	await d.key(KEY_ESCAPE)


func _sandbox() -> void:
	if not await d.enter(""):
		return
	var session := app.lab.session
	d.check(session.notebook.is_empty(), "a new Session has an empty Lab Notebook")
	# The pH meter has no unit, and can be written down all the same.
	app.lab.player.stand_at(Transform3D(Basis.IDENTITY, Vector3(0.35, 0.0, 1.25)))
	await d.wait(0.2)
	var barometer: LabItem = null
	for id: int in session.items:
		if session.items[id].kind == "barometer":
			barometer = session.items[id]
	await d.wait(2.0)
	d.check(session.record_instrument(barometer).ok and session.notebook[0].unit == "kPa", "the barometer: %s" % [session.notebook])
	d.check(session.write_reading("pH meter", "7.01", "").ok, "a reading without a unit")
	await d.key(KEY_TAB)
	d.check((app.front() as NotebookScreen).answers.is_empty(), "no answers in the Sandbox")
	await d.click(d.button("Finish and save a report"))
	var end := app.front() as ReportScreen
	if d.check(end != null, "the report screen"):
		await d.key(KEY_ENTER)
		d.check(FileAccess.file_exists(end.saved) and FileAccess.get_file_as_string(end.saved).contains("</html>"), "saved in %s" % end.saved)
		var first := end.saved
		await d.click(end.save_button)
		d.check(end.saved != first and FileAccess.file_exists(first), "a second copy does not replace the first")
		await d.snap("report_sandbox")
		for path: String in [first, end.saved]:
			DirAccess.remove_absolute(path)
		await d.click(d.button("Back to the lab"))
		await d.key(KEY_ESCAPE)


## Work that a severe Hazard cut short can still be graded and saved.
func _incident() -> void:
	if not await d.enter("gas"):
		return
	var session := app.lab.session
	var beaker := session.add_apparatus("beaker_100")
	d.check(session.simulation.drop(beaker.id, 20.0).get("broke", false), "the beaker breaks")
	await d.wait(0.3)
	session.simulation.remove(beaker.id)      # by hand and without gloves
	d.check(await d.until(func() -> bool: return app.front() is IncidentScreen, 6.0), "the Incident Report opens")
	await d.snap("incident")
	await d.click(d.button("Grade and report"))
	var end := app.front() as ReportScreen
	if d.check(end != null and end.grade.get("ok", false), "it is graded"):
		await d.click(end.save_button)
		d.check(FileAccess.get_file_as_string(end.saved).contains("Incident Report"), "the report has the Incident Report")
		DirAccess.remove_absolute(end.saved)
		await d.snap("report_incident")
