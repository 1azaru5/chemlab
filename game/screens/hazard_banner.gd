class_name HazardBanner
extends PanelContainer
## The full-width band for an active Hazard: what is wrong, and the responses with their keys.
## All five responses are always offered. Which one helps is for the student to know.

signal chosen(hazard: int, action: String)

const TITLES: Dictionary[String, String] = {"fire": "Fire", "toxic_gas": "Toxic gas", "splash": "Splash",
		"thermal_runaway": "Thermal runaway", "broken_glassware": "Broken glassware"}
const RESPONSES: Array[Array] = [["extinguisher", "Use the fire extinguisher", "Using the fire extinguisher"],
		["eyewash", "Rinse at the eyewash", "Rinsing at the eyewash"], ["clean_up", "Clean it up", "Cleaning up"],
		["turn_off_heat", "Turn off the heat", "Turning off the heat"], ["ventilate", "Run the fume hood fans", "Running the fume hood fans"]]

## The Hazard in view, as in LabSimulation.safety().active. Empty if there is none.
var hazard: Dictionary = {}

var _title := LabUi.label("", &"BannerTitle")
var _more := LabUi.label("", &"BannerText")
var _text := LabUi.label("", &"BannerText", true)
var _result := LabUi.label("", &"BannerText", true)
var _choices := HFlowContainer.new()
var _results: Dictionary[int, String] = {}
var _ends: Dictionary[int, float] = {}


func _init() -> void:
	add_theme_stylebox_override(&"panel", LabUi.flat(LabUi.HAZARD, LabUi.LIGHT, 0, Vector2(24.0, 14.0), 0))
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	set_anchors_preset(Control.PRESET_TOP_WIDE)
	var line := LabUi.row(22)
	add_child(line)
	line.add_child(LabGlyph.make(&"warning", 64.0, LabUi.LIGHT))
	var words := LabUi.column(4)
	words.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	line.add_child(words)
	var head := LabUi.row(18)
	words.add_child(head)
	head.add_child(_title)
	_more.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	head.add_child(_more)
	words.add_child(_text)
	words.add_child(_result)
	_choices.add_theme_constant_override(&"h_separation", 8)
	_choices.add_theme_constant_override(&"v_separation", 6)
	_choices.mouse_filter = Control.MOUSE_FILTER_IGNORE
	words.add_child(_choices)
	for i: int in RESPONSES.size():
		var box := PanelContainer.new()
		box.add_theme_stylebox_override(&"panel", LabUi.flat(LabUi.LIGHT, LabUi.INK, 0, Vector2(9.0, 5.0)))
		box.mouse_filter = Control.MOUSE_FILTER_IGNORE
		var inside := LabUi.row(8)
		box.add_child(inside)
		inside.add_child(LabKey.make(str(i + 1), true))
		inside.add_child(LabUi.label(RESPONSES[i][1], &"InkStrong"))
		_choices.add_child(box)
	visible = false


func forget() -> void:
	_results.clear()
	_ends.clear()
	show_safety({}, 0.0)


func show_safety(safety: Dictionary, clock: float) -> void:
	hazard = {}
	var active: Array = safety.get("active", [])
	# The newest one that nobody has answered yet, or else the newest.
	for one: Dictionary in active:
		if hazard.is_empty() or one.answering == "" or hazard.answering != "":
			hazard = one
	if hazard.is_empty():
		visible = false
		return
	_title.text = "Hazard: " + TITLES.get(hazard.kind, "Danger")
	_more.text = "and %d more" % (active.size() - 1) if active.size() > 1 else ""
	_text.text = hazard.text
	tick(clock)
	visible = true


## The text of a response, and how long it takes.
func show_result(id: int, result: Dictionary, clock: float) -> void:
	var words: String = result.get("message", "")
	if result.get("ok", false) and not result.get("works", true):
		words = "That does not help. " + words
	_results[id] = words
	if result.get("takes_s", 0.0) > 0.0 and result.get("works", false):
		_ends[id] = clock + float(result.takes_s)


## Counts down while a response is under way.
func tick(clock: float) -> void:
	if hazard.is_empty():
		return
	var said: String = _results.get(int(hazard.id), "")
	var under_way := false
	for response: Array in RESPONSES:
		if hazard.answering == response[0]:
			under_way = true
			var left := ceili(_ends.get(int(hazard.id), clock) - clock)
			said = "%s%s. %s" % [response[2], ": %d s left" % left if left > 0 else "", said]
	_result.visible = said != ""
	if _result.text != said:
		_result.text = said
	_choices.visible = not under_way and hazard.get("severity", "minor") != "severe"


## A digit was pressed. True if it chose a response.
func press(digit: int) -> bool:
	if not visible or not _choices.visible or digit < 1 or digit > RESPONSES.size():
		return false
	chosen.emit(int(hazard.id), RESPONSES[digit - 1][0])
	return true
