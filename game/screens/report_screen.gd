class_name ReportScreen
extends LabScreen
## The end of a Session: the grade of a Guided Experiment by part, the Safety Score, and the
## report as a file. Opening it for a Guided Experiment hands the work in.

## Where reports go. Empty means the Documents folder of the student, in a folder ChemLab.
static var folder := ""

var grade: Dictionary = {}
var saved := ""
var save_button: Button

var _where := LabUi.label("", &"", true)
var _after := LabUi.row(12)


func _build() -> void:
	var simulation := app.lab.session.simulation
	var guided := app.guided != ""
	var title := "Report on this Session"
	if guided:
		grade = simulation.finish_guided()
		title = simulation.guided_state().title
	var parts := sheet("Grade" if guided else title, title if guided else "Sandbox")
	var left := LabUi.column(8)
	left.custom_minimum_size.x = 310.0
	(parts.content as HBoxContainer).add_child(left)
	if guided and grade.get("ok", false):
		left.add_child(_big("%d" % roundi(grade.total), "of 100 points"))
		left.add_child(LabUi.rule())
	var score := LabUi.row(12)
	score.add_child(LabUi.label("Safety Score", &"", true))
	score.add_child(LabUi.label("%.0f of 100" % app.lab.session.safety.get("score", 100.0), &"Strong"))
	left.add_child(score)
	left.add_child(LabUi.rule())
	left.add_child(LabUi.label("Your report", &"Heading"))
	left.add_child(LabUi.label("One file with your %sreadings and notes. Any web browser can open it, print it or make a PDF of it." % ("grade, answers, " if guided else ""), &"Soft", true))
	left.add_child(gap(0))
	save_button = LabUi.button("Save the report", save, &"Primary")
	left.add_child(save_button)
	left.add_child(_where)
	left.add_child(_after)

	var right := scrolling(parts.content, 1.0, 6)
	if guided and not grade.get("ok", false):
		right.add_child(LabUi.label(grade.get("message", "This work cannot be graded."), &"Strong", true))
	elif guided:
		_show_parts(right)
	else:
		_show_written(right)

	var buttons: HBoxContainer = parts.buttons
	buttons.add_child(LabUi.button("Back to the lab" if app.lab.session.running else "Back", close))
	buttons.add_child(LabUi.button("Start again", func() -> void:
		ask("Start this Session again?", "The lab is tidied up. " + ("Your report is saved." if saved != "" else "Your report is not saved yet and would be lost."),
				"Yes, start again", app.start_again)))
	buttons.add_child(LabUi.button("Main menu", func() -> void:
		ask("Leave this Session?", "The Session ends. " + ("Your report is saved." if saved != "" else "Your report is not saved yet and would be lost."),
				"Yes, leave", app.go_to_menu)))


func first_focus() -> Control:
	return save_button


## Points without a needless ".0".
static func points(value: float) -> String:
	return String.num(snappedf(value, 0.1), 1).trim_suffix(".0")


## Writes the report into a new file and shows its path.
func save() -> void:
	var file := write(app.guided, app.lab.session.simulation.report_html())
	if file.path == "":
		_where.text = file.message
		return
	saved = file.path
	_where.text = "Saved here:\n" + saved
	save_button.text = "Save another copy"
	if _after.get_child_count() == 0:
		_after.add_child(LabUi.button("Open it", func() -> void: OS.shell_open(address(saved)), &"Compact"))
		_after.add_child(LabUi.button("Show the folder", func() -> void: OS.shell_show_in_file_manager(saved), &"Compact"))
		_after.add_child(LabUi.button("Copy the path", func() -> void: DisplayServer.clipboard_set(saved), &"Compact"))


## The file:// address of a file. A path on Windows starts with a drive ("C:/") and needs one more slash.
static func address(path: String) -> String:
	return "file:///" + path.trim_prefix("/").uri_encode().replace("%2F", "/").replace("%3A", ":")


## Never writes over an older report. {path, message}
static func write(guided: String, html: String) -> Dictionary:
	if html == "":
		return {"path": "", "message": "There is nothing to save yet."}
	var places: Array[String] = [folder]
	if folder == "":
		places = [OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS).path_join("ChemLab"), ProjectSettings.globalize_path("user://reports")]
	var now := Time.get_datetime_dict_from_system()
	var name_of := "ChemLab %s %04d-%02d-%02d %02d.%02d" % [guided if guided != "" else "Sandbox", now.year, now.month, now.day, now.hour, now.minute]
	var problem := OK
	for place: String in places:
		if not place.is_absolute_path():
			continue
		DirAccess.make_dir_recursive_absolute(place)
		var path := place.path_join(name_of + ".html")
		var copy := 2
		while FileAccess.file_exists(path):
			path = place.path_join("%s (%d).html" % [name_of, copy])
			copy += 1
		var file := FileAccess.open(path, FileAccess.WRITE)
		if file == null:
			problem = FileAccess.get_open_error()
			continue
		var whole := file.store_string(html)
		file.close()
		if whole:
			return {"path": path, "message": ""}
		problem = ERR_FILE_CANT_WRITE
		DirAccess.remove_absolute(path)
	return {"path": "", "message": "The report could not be saved in %s: %s. Is the disk full or protected?" % [places[0], error_string(problem).to_lower()]}


func _show_parts(parent: Container) -> void:
	for part: Dictionary in grade.parts:
		var share: float = part.score / part.max if part.max > 0.0 else 0.0
		var line := LabUi.row(14)
		parent.add_child(line)
		var sign_of := LabGlyph.make(&"check" if share >= 0.995 else &"minus" if share > 0.0 else &"empty", 16.0)
		sign_of.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
		sign_of.custom_minimum_size.y = 24.0 * LabUi.text_scale      # as high as a line of text
		line.add_child(sign_of)
		var words := LabUi.column(2)
		words.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		line.add_child(words)
		words.add_child(LabUi.label(part.name, &"Strong", true))
		words.add_child(LabUi.label(part.comment, &"", true))
		var got := LabUi.label(points(part.score), &"Heading")
		got.custom_minimum_size.x = 48.0 * LabUi.text_scale
		got.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
		got.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
		line.add_child(got)
		var most := LabUi.label("of " + points(part.max), &"Soft")
		most.custom_minimum_size.x = 50.0 * LabUi.text_scale
		most.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
		line.add_child(most)
		parent.add_child(LabUi.rule())


func _show_written(parent: Container) -> void:
	parent.add_child(LabUi.label("In your Lab Notebook", &"Heading"))
	for one: Dictionary in app.lab.session.notebook:
		var line := LabUi.row(14)
		var time := LabUi.label(LabUi.clock(one.time), &"Small")
		time.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		line.add_child(time)
		line.add_child(LabUi.label(one.note if one.has("note") else one.label, &"", true))
		if one.has("value"):
			line.add_child(LabUi.label(("%s %s" % [one.value, one.unit]).strip_edges(), &"Strong"))
		parent.add_child(line)
		parent.add_child(LabUi.rule())
	if app.lab.session.notebook.is_empty():
		parent.add_child(LabUi.label("Nothing was written down in this Session.", &"Soft", true))


func _big(number: String, words: String) -> HBoxContainer:
	var line := LabUi.row(10)
	var digits := LabUi.label(number, &"Display")
	digits.add_theme_font_size_override(&"font_size", LabUi.size_of(60))
	line.add_child(digits)
	var after := LabUi.label(words, &"Soft")
	after.size_flags_vertical = Control.SIZE_SHRINK_END
	line.add_child(after)
	return line
