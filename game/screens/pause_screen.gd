class_name PauseScreen
extends LabScreen
## The menu during a Session. Time in the lab stands still.

var back: Button
var again: Button
var leave: Button


func _build() -> void:
	var parts := sheet("The lab is waiting", "PAUSED")
	var content: HBoxContainer = parts.content
	var left := scrolling(content, 0.42, 9)
	left.add_child(LabUi.label("Time in the lab stands still while this menu is open.", &"Soft", true))
	back = LabUi.button("Back to the lab", close, &"Primary")
	left.add_child(back)
	if app.guided != "":
		left.add_child(LabUi.button("Instructions", func() -> void: app.open(GuideScreen.new())))
	left.add_child(LabUi.button("Lab Notebook", func() -> void: app.open(NotebookScreen.new())))
	left.add_child(LabUi.button("Settings", func() -> void: app.open(SettingsScreen.new())))
	left.add_child(LabUi.button("About and licences", func() -> void: app.open(AboutScreen.new())))
	again = LabUi.button("Start again", func() -> void:
		ask("Start this Session again?", "The lab is tidied up, and everything you have done and written in this Session is lost.",
				"Yes, start again", app.start_again))
	left.add_child(again)
	leave = LabUi.button("Main menu", func() -> void:
		ask("Leave this Session?", "The Session ends, and everything you have done and written in it is lost.",
				"Yes, leave", app.go_to_menu))
	left.add_child(leave)
	left.add_child(LabUi.button("Quit ChemLab", func() -> void:
		ask("Quit ChemLab?", "The Session ends, and everything you have done and written in it is lost.", "Yes, quit", app.quit)))
	var right := scrolling(content, 1.0)
	right.add_child(KeyList.new(2))
	(parts.buttons as HBoxContainer).add_child(LabKey.make("Esc"))
	(parts.buttons as HBoxContainer).add_child(LabUi.label("Back to the lab", &"Small"))


func first_focus() -> Control:
	return back
