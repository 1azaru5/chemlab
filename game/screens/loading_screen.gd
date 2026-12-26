class_name LoadingScreen
extends LabScreen
## Shown while the lab is loaded. The bar creeps on between two real steps and a mark keeps
## moving, so that it never looks frozen.

var _title: String
var _detail: String
var _bar := ProgressBar.new()
var _step := LabUi.label("Opening the lab", &"Soft")
var _mark := Control.new()
var _goal := 0.0
var _time := 0.0


func _init(title: String, detail: String) -> void:
	super()
	_title = title
	_detail = detail
	can_go_back = false
	shows_bench = true
	hides_lab = false                # the shaders are drawn once behind the picture


func _build() -> void:
	var centre := CenterContainer.new()
	body.add_child(centre)
	var card := LabUi.panel(&"Sheet")
	centre.add_child(card)
	var all := LabUi.column(10)
	all.custom_minimum_size.x = 560.0
	card.add_child(all)
	all.add_child(LabUi.label(_title, &"Title", true))
	all.add_child(LabUi.label(_detail, &"Soft", true))
	var space := Control.new()
	space.custom_minimum_size.y = 10.0
	all.add_child(space)
	_bar.show_percentage = false
	_bar.max_value = 1.0
	_bar.step = 0.0
	_bar.custom_minimum_size.y = 4.0
	all.add_child(_bar)
	var line := LabUi.row(12)
	all.add_child(line)
	line.add_child(_step)
	_mark.custom_minimum_size = Vector2(44.0, 20.0)
	_mark.draw.connect(func() -> void:
		for i: int in 3:
			var strength := 0.25 + 0.75 * maxf(0.0, cos(_time * 5.0 - i * 1.1))
			_mark.draw_rect(Rect2(i * 12.0, 9.0, 6.0, 6.0), Color(LabUi.TEXT, strength)))
	line.add_child(_mark)


func show_step(text: String, share: float) -> void:
	_step.text = text
	_goal = maxf(_goal, share)


func _process(delta: float) -> void:
	delta = minf(delta, 0.1)
	_time += delta
	# Quickly to what is done, then slowly on towards what is not.
	var speed := 1.2 if _bar.value < _goal else 0.03
	_bar.value = minf(_bar.value + speed * delta, 0.98)
	_mark.queue_redraw()
