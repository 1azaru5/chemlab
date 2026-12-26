extends SceneTree
## Takes a picture of every screen and of the HUD, to look at them. It checks only that nothing
## sticks out of the window. Text sizes are 1.0, 1.15 and 1.3.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://screens/tests/show_screens.gd -- --shots=/abs/folder
##      [--window=1366x768] [--text=1.0]

var d: ScreenDriver
var app: ChemLab


func _initialize() -> void:
	_tour.call_deferred()


func _show(screen: LabScreen, title: String) -> void:
	app.open(screen)
	await _look(title)


func _look(title: String) -> void:
	await d.wait(0.1)
	await d.snap(title)
	var whole := Rect2(Vector2.ZERO, Vector2(root.size) / root.content_scale_factor).grow(1.0)
	for one: Node in (app.front() if app.front() != null else app.hud).find_children("*", "Control", true, false):
		var part := one as Control
		if not part.is_visible_in_tree() or part.size == Vector2.ZERO or _scrolls(part):
			continue
		if part is Label or part is BaseButton or part is LineEdit or part is LabKey:
			d.check(whole.encloses(part.get_global_rect()), "%s: %s '%s' is inside the window: %s" % [title, part.get_class(), part.get("text"), part.get_global_rect()])


func _scrolls(part: Control) -> bool:
	var above := part.get_parent()
	while above != null:
		if above is ScrollContainer:
			return true
		above = above.get_parent()
	return false


func _back() -> void:
	app.close(app.front())
	await d.wait(0.05)


## Changes the text size in the settings while a menu is open under them. Afterwards the menu has
## to be as wide as one that is built with that size.
func _resize_text(title: String) -> void:
	var menu := app.front()
	var usual := LabUi.text_scale
	for size: float in [1.0 if usual > 1.2 else 1.3, usual]:
		app.open(SettingsScreen.new())
		await d.wait(0.05)
		app.settings.set_value("text_size", size)
		await _back()
		await _look("%s_%d" % [title, roundi(size * 100.0)])
		var now := _widths(menu)
		app.open(menu.get_script().new())
		await d.wait(0.05)
		var wanted := _widths(app.front())
		await _back()
		d.check(now == wanted, "%s with text size %.2f has the widths of a new one: %s, %s" % [title, size, now, wanted])


func _widths(menu: LabScreen) -> Array[int]:
	var found: Array[int] = []
	for one: Node in menu.find_children("*", "Control", true, false):
		if one is PanelContainer or one is BaseButton or one is LabKey or (one is Label and one.get_parent() is HBoxContainer):
			found.append(roundi((one as Control).size.x))
	return found


func _tour() -> void:
	var window := Vector2i(1366, 768)
	var text := 1.0
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--window="):
			var parts := argument.trim_prefix("--window=").split("x")
			window = Vector2i(int(parts[0]), int(parts[1]))
		elif argument.begins_with("--text="):
			text = argument.to_float() if argument.is_valid_float() else argument.trim_prefix("--text=").to_float()
	d = ScreenDriver.new(self)
	await d.start_app("user://reports_test")
	root.size = window
	app = d.app
	app.settings.set_value("text_size", text)
	app.go_to_menu()
	await _look("01_menu")
	await _resize_text("25_menu")
	await _show(SettingsScreen.new(), "02_settings")
	await _back()
	var table := PeriodicTableScreen.new()
	await _show(table, "03_table")
	table._search("halogen")
	await _look("04_table_search")
	await _show(ElementScreen.new(table, 26), "05_element")
	await _back()
	await _back()
	await _show(AboutScreen.new(), "06_about")
	await _back()
	app.begin("titration")
	await d.wait(0.2)
	await _look("07_loading")
	if not d.check(await d.until(func() -> bool: return app.front() is GuideScreen, 60.0), "the lab opens"):
		quit(1)
		return
	await _look("08_guide")
	await _back()
	d.lab = app.lab
	var session := app.lab.session
	await _look("09_hud")
	await d.key(KEY_H)
	await _look("10_hud_hint")
	await d.key(KEY_L)
	for item: String in ["goggles", "gloves", "lab_coat"]:
		session.wear(item, true)
	await d.wait(0.3)
	await _look("11_hud_folded")
	await d.key(KEY_L)
	await _show(NotebookScreen.new(), "12_notebook_empty")
	await _back()
	session.write_reading("Analytical balance, weighing boat", "0.481", "g")
	session.write_note("The powder dissolves slowly. Swirled for about two minutes.")
	session.write_reading("Burette, start", "4.60", "mL")
	session.write_reading("Burette, end", "29.20", "mL")
	var book := NotebookScreen.new()
	await _show(book, "13_notebook")
	(book.answers.values()[0] as LineEdit).text = "0.481"
	book.give_answer(book.answers.keys()[0])
	book.what.text = "Burette"
	book.value.text = "abc"
	book.write_reading()
	book.sum.text = "0.481/204.22/(24.6/1000)"
	book.calculate()
	await _look("14_notebook_problem")
	book._ask_to_hand_in()
	await _look("15_question")
	book.go_back()
	await _back()
	await _show(CatalogScreen.new(), "16_catalog_needed")
	await _back()
	await _show(CatalogScreen.new("acids", "reagent:hcl_conc"), "17_catalog_reagent")
	await _back()
	var catalog := CatalogScreen.new("apparatus", "apparatus:burette_50")
	await _show(catalog, "18_catalog_burette")
	catalog.search.text = "xyz"
	catalog._show_list()
	await _look("19_catalog_nothing")
	await _back()
	await _show(PauseScreen.new(), "20_pause")
	await _resize_text("26_pause")
	await _back()
	await _show(ReportScreen.new(), "21_grade")
	await _back()
	app.guided = ""
	app.begin("")
	await d.wait(0.3)
	for item: String in ["goggles", "gloves", "lab_coat"]:
		session.wear(item, true)
	app.lab.prompt.show_notice("Goggles off in the lab. Put them on again.  (Safety Score \u22125)", &"warning")
	app.lab.prompt.show_notice("The balance shows 0.481 g. It is in your Lab Notebook.", &"check")
	await _look("22_hud_notices")
	await _show(ReportScreen.new(), "23_report_sandbox")
	await _back()
	var glass := session.add_apparatus("beaker_100")
	session.put_down(glass, Transform3D(Basis.IDENTITY, Vector3(0.1, 0.9, 0.5)))
	session.simulation.drop(glass.id, 4.0)
	await d.wait(0.3)
	d.check(app.hud.banner.visible, "the banner shows")
	await _look("24_banner")
	await d.end()
