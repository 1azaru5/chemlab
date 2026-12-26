extends SceneTree
## Playtest of the menu, every setting, the periodic table, the catalog, the Lab Notebook, and
## leaving and returning. Pictures at each stage.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/playtest_desk.gd -- --shots=/abs/folder

const Student := preload("res://tests/playtest_student.gd")
var d: Student


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	d = Student.new(self)
	await d.begin(ProjectSettings.globalize_path("user://reports_playtest"))
	var app := d.app
	await d.snap("menu")
	await d.click(d.button("Settings and keys"))
	var set_of := app.front() as SettingsScreen
	await d.snap("settings")
	for size: int in 3:
		await d.click((set_of.controls["text_size"] as Node).get_child(size) as Control)
		await d.snap("settings_text_%d" % size)
	await d.click((set_of.controls["text_size"] as Node).get_child(0) as Control)
	for one: String in ["invert_y", "smoothing", "full_screen"]:
		for child: Node in (set_of.controls[one] as Node).get_children():
			await d.click(child as Control)
			print("  setting %s = %s" % [one, app.settings.values[one]])
	for one: String in ["sensitivity", "field_of_view"]:
		(set_of.controls[one] as Control).grab_focus()
		var before: float = app.settings.values[one]
		await d.key(KEY_RIGHT)
		d.check(app.settings.values[one] > before, "%s: %.2f to %.2f" % [one, before, app.settings.values[one]])
	await d.click(d.button("Standard settings"))
	d.check(app.settings.values.hash() == LabSettings.DEFAULTS.hash(), "standard settings are back: %s" % app.settings.values)
	await d.key(KEY_ESCAPE)
	d.check(app.front() is MainMenu, "one Escape leaves settings after a reset")

	await d.click(d.button("Periodic table"))
	await d.snap("table")
	for words: String in ["iron", "fe", "79", "noble", "xx"]:
		var table := app.front() as PeriodicTableScreen
		await d.click(table.search)
		await d.key(KEY_HOME)
		for i: int in table.search.text.length():
			await d.key(KEY_DELETE)
		await d.write(words)
		print("  table '%s': %d found, first %s" % [words, table.found.size(), table.found[0].name if table.found.size() > 0 else "-"])
		await d.snap("table_" + words)
	var table2 := app.front() as PeriodicTableScreen
	for i: int in 2:
		await d.key(KEY_BACKSPACE)
	await d.write("iron")
	await d.key(KEY_ENTER)
	await d.snap("element")
	d.check(app.front() is ElementScreen, "Enter opens the Element")
	await d.key(KEY_ESCAPE)
	d.check(app.front() == table2, "Escape goes back to the table")
	for i: int in 3:
		if not app.front() is MainMenu:
			await d.key(KEY_ESCAPE)
			print("  Escape %d: %s" % [i + 1, app.front()])
	await d.click(d.button("About and licences"))
	await d.snap("about")
	await d.key(KEY_ESCAPE)

	# Into the lab.
	if not await d.go("titration"):
		await d.end()
		return
	var lab := d.lab
	await d.wait(0.5)
	await d.snap("lab_first")
	print("  start position ", lab.player.global_position)
	for group: String in ["balance_place", "oven_place", "hood_place", "hook_place", "safety_place"]:
		for one: Node in get_nodes_in_group(group):
			print("  place ", group, " ", (one as Node3D).global_position)
	for id: int in lab.session.items:
		print("  item ", lab.session.items[id].name, " ", lab.session.items[id].global_position)
	for one: Node in lab.stock.get_children():
		if one is LabSpot and (one as LabSpot).kind != &"bottle":
			print("  spot ", one.name, " ", (one as Node3D).global_position)
	await d.key(KEY_I)
	await d.snap("instructions")
	await d.key(KEY_ESCAPE)
	await d.key(KEY_H)
	await d.snap("hint")
	await d.key(KEY_B)
	await d.snap("catalog")
	for one: Array in CatalogScreen.GROUPS:
		var made := (app.front() as CatalogScreen)._groups.get(one[0]) as Button
		if made != null:
			await d.click(made)
			print("  catalog group %s: %d" % [one[1], (app.front() as CatalogScreen).shown.size()])
	await d.snap("catalog_last_group")
	var catalog := app.front() as CatalogScreen
	for words: String in ["naoh", "sodium hydroxide", "NaCl", "salt", "scale", "goggles", "spoon", "vinegar", "thermom", "hydrochloric"]:
		await d.click(catalog.search)
		await d.key(KEY_HOME)
		for i: int in catalog.search.text.length():
			await d.key(KEY_DELETE)
		await d.write(words)
		print("  catalog '%s': %s" % [words, ", ".join(catalog.shown.map(func(o: Dictionary) -> String: return str(o.get("name", o))).slice(0, 6))])
	await d.snap("catalog_search")
	while app.front() != null:
		await d.key(KEY_ESCAPE)
	await d.key(KEY_TAB)
	var book := app.front() as NotebookScreen
	await d.snap("notebook")
	await d.click(book.what)
	await d.write("test")
	await d.key(KEY_ENTER)
	await d.write("abc")
	await d.key(KEY_ENTER)
	await d.snap("notebook_wrong")
	await d.click(book.value)
	await d.key(KEY_END)
	for i: int in 5:
		await d.key(KEY_BACKSPACE)
	await d.write("1,25")
	await d.key(KEY_ENTER)
	print("  1,25 is taken as ", lab.session.notebook)
	await d.click(book.note)
	await d.write("a note")
	await d.key(KEY_ENTER)
	await d.click(book.sum)
	await d.write("0.5/204.22/(25/1000)")
	await d.key(KEY_ENTER)
	print("  calculator ", book._result.text)
	await d.write("1/0")
	await d.key(KEY_ENTER)
	print("  calculator 1/0 ", book._result.text)
	await d.snap("notebook_used")
	while app.front() != null:
		await d.key(KEY_ESCAPE)

	# Leave with the notebook written in, and come back.
	await d.key(KEY_ESCAPE)
	await d.snap("pause")
	for text: String in ["Instructions", "Lab Notebook", "Settings", "About and licences"]:
		await d.click(d.button(text))
		d.check(not app.front() is PauseScreen, "%s opens from the menu" % text)
		await d.key(KEY_ESCAPE)
		d.check(app.front() is PauseScreen, "Escape goes back to the menu from %s: %s" % [text, app.front()])
	await d.click(d.button("Main menu"))
	await d.snap("leave_ask")
	for one: Node in app.front().find_children("*", "Button", true, false):
		if (one as Button).text.begins_with("Yes"):
			await d.click(one as Button)
			break
	d.check(app.front() is MainMenu, "back at the main menu")
	await d.go("calorimetry")
	print("  notebook after coming back to another experiment: ", lab.session.notebook)
	await d.snap("lab_second")
	# Settings changed in the lab work at once.
	for turned: bool in [false, true]:
		var pitch := d.lab.player.pitch
		d.mouse(Vector2(0.0, 100.0))
		await d.wait(0.1)
		print("  mouse 100 px down, inverted %s: pitch changes by %.2f" % [turned, d.lab.player.pitch - pitch])
		await d.key(KEY_ESCAPE)
		await d.click(d.button("Settings"))
		await d.click(((app.front() as SettingsScreen).controls["invert_y"] as Node).get_child(0 if turned else 1) as Control)
		while app.front() != null:
			await d.key(KEY_ESCAPE)
	# Walk about and look at every corner.
	for one: Array in [[0.0, 2.0, Vector3(0, 0.9, 0)], [3.0, 0.0, Vector3(4.0, 1.3, -2.87)], [1.9, -1.9, Vector3(-4, 1.2, -2.0)], [1.9, 1.9, Vector3(0, 0.9, 0)], [-2.7, 1.9, Vector3(-3.75, 1.0, 2.95)], [1.75, 2.2, Vector3(2.0, 1.4, 3.0)]]:
		await d.walk_to(one[0], one[1])
		await d.aim_at(one[2])
		await d.picture("walk_%.0f_%.0f" % [one[0], one[1]])
	await d.end()
