class_name PauseScreen
extends LabScreen
## The menu during a Session. Time in the lab stands still.

var back: Button
var again: Button
var leave: Button


func _init() -> void:
	super()
	shows_bench = true


func _build() -> void:
	var parts := menu(860.0)
	var left: VBoxContainer = parts.left
	left.add_child(LabUi.label("Paused", &"Title"))
	left.add_child(LabUi.label("Time in the lab stands still while this menu is open.", &"Soft", true))
	left.add_child(gap(16))
	back = LabUi.button("Back to the lab", close, &"Primary")
	left.add_child(back)
	var line := LabUi.row(0)
	line.set_anchors_preset(Control.PRESET_FULL_RECT)
	line.offset_right = -12.0
	line.alignment = BoxContainer.ALIGNMENT_END
	line.add_child(LabKey.make("Esc", true))
	back.add_child(line)
	left.add_child(gap(10))
	if app.guided != "":
		left.add_child(_entry("Instructions", func() -> void: app.open(GuideScreen.new())))
	left.add_child(_entry("Lab Notebook", func() -> void: app.open(NotebookScreen.new())))
	left.add_child(_entry("Settings", func() -> void: app.open(SettingsScreen.new())))
	left.add_child(_entry("About and licences", func() -> void: app.open(AboutScreen.new())))
	left.add_child(gap(10))
	again = _entry("Start again", func() -> void:
		ask("Start this Session again?", "The lab is tidied up, and everything you have done and written in this Session is lost.",
				"Yes, start again", app.start_again))
	left.add_child(again)
	leave = _entry("Main menu", func() -> void:
		ask("Leave this Session?", "The Session ends, and everything you have done and written in it is lost.",
				"Yes, leave", app.go_to_menu))
	left.add_child(leave)
	left.add_child(_entry("Quit ChemLab", func() -> void:
		ask("Quit ChemLab?", "The Session ends, and everything you have done and written in it is lost.", "Yes, quit", app.quit)))
	(parts.right as VBoxContainer).add_child(KeyList.new(2))


func _entry(text: String, pressed: Callable) -> Button:
	var made := LabUi.button(text, pressed, &"Menu")
	made.alignment = HORIZONTAL_ALIGNMENT_LEFT
	return made


func first_focus() -> Control:
	return back
