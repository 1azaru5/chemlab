class_name IncidentScreen
extends LabScreen
## The Incident Report after a severe Hazard: what happened, why, the correct practice, and the
## timeline that led to it.

var again: Button


func _init() -> void:
	super()
	can_go_back = false


func _build() -> void:
	var report := app.lab.session.simulation.incident_report()
	var parts := sheet("Incident Report: " + report.title)
	var left := scrolling(parts.content, 1.0)
	for part: Array in [["What happened", report.what_happened], ["Why", report.why], ["Correct practice", report.correct_practice]]:
		left.add_child(LabUi.label(part[0], &"Heading"))
		left.add_child(LabUi.label(part[1], &"", true))
		var space := Control.new()
		space.custom_minimum_size.y = 8.0
		left.add_child(space)
	var right := scrolling(parts.content, 0.9, 7)
	var score := LabUi.row()
	right.add_child(score)
	score.add_child(LabUi.label("Safety Score at the end", &"Heading", true))
	score.add_child(LabUi.label("%.0f of 100" % app.lab.session.safety.score, &"Heading"))
	right.add_child(LabUi.rule())
	right.add_child(LabUi.label("Timeline", &"Heading"))
	var timeline: Array = report.timeline
	for i: int in timeline.size():
		var entry: Dictionary = timeline[i]
		var line := LabUi.row(18)
		right.add_child(line)
		var last := i == timeline.size() - 1
		var time := LabUi.label(LabUi.clock(entry.time), &"Strong" if last else &"Soft")
		time.size_flags_vertical = Control.SIZE_SHRINK_BEGIN
		time.horizontal_alignment = HORIZONTAL_ALIGNMENT_RIGHT
		time.custom_minimum_size.x = 62.0 * LabUi.text_scale
		line.add_child(time)
		line.add_child(LabUi.label(entry.text, &"Strong" if last else &"", true))
	var buttons: HBoxContainer = parts.buttons
	again = LabUi.button("Try again", app.start_again, &"Primary")
	buttons.add_child(again)
	if app.guided != "":
		buttons.add_child(LabUi.button("Grade and report", func() -> void: app.open(ReportScreen.new())))
	else:
		buttons.add_child(LabUi.button("Report", func() -> void: app.open(ReportScreen.new())))
	buttons.add_child(LabUi.button("Main menu", app.go_to_menu))
	var end := LabUi.label("The Session has ended. Nobody was hurt: this is a simulation, so you can try again.", &"Small", true)
	end.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	end.size_flags_vertical = Control.SIZE_FILL
	buttons.add_child(end)


func first_focus() -> Control:
	return again
