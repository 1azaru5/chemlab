class_name LabUi
extends RefCounted
## The one look of every screen: colours, the Theme and small builders. Neutral dark panels that
## step back behind the lab, one blue accent for the main action and the place the student is at,
## and red for Hazards and errors only.
##
## Label variations: Display, Title, Section, Heading, Strong, Soft, Small, Accent, Error;
## Plate, PlateStrong, PlateSoft, PlateNumber on the plates of the HUD; BannerTitle, BannerText;
## InkTitle, InkHeading, InkStrong, Ink on something light.
## Button variations: Primary, Compact, Menu, Side, Row. Panel variations: Sheet, Card, Plate,
## Inset, BottleLabel.

const GROUND := Color("1a1d20")        # title and button bands, wells
const PANEL := Color("23272b")
const RAISED := Color("343a40")        # what can be pressed
const HOVER := Color("434b53")
const LINE := Color("3c434a")          # between the lines of a table
const EDGE := Color("76818c")          # around a field
const TEXT := Color("f2f4f5")
const SOFT := Color("b6bec6")
const ACCENT := Color("6fb8f2")        # the bottle caps of the lab, lighter for a dark ground
const ON_ACCENT := Color("10161b")
const SELECTED := Color("284c68")
const ERROR := Color("ff9d8c")
const HAZARD := Color("c5281c")
const LIGHT := Color("ffffff")         # a bottle label, a button on the Hazard banner
const INK := Color("1a1d20")
const CAP := Color("17497a")           # the lines on a bottle label
const PLATE := Color(0.103, 0.114, 0.125, 0.9)

const REGULAR := preload("res://screens/fonts/SourceSans3-Regular.ttf")
const SEMIBOLD := preload("res://screens/fonts/SourceSans3-Semibold.ttf")

const BASE_SIZE := 18
## Label variation: size, bold, colour.
const LABELS: Dictionary[StringName, Array] = {
	&"Display": [54, true, TEXT], &"Title": [32, true, TEXT], &"Section": [25, true, TEXT],
	&"Heading": [20, true, TEXT], &"Strong": [18, true, TEXT], &"Soft": [18, false, SOFT],
	&"Small": [16, false, SOFT], &"Accent": [17, true, ACCENT], &"Error": [17, true, ERROR],
	&"Plate": [17, false, TEXT], &"PlateStrong": [18, true, TEXT],
	&"PlateSoft": [16, false, SOFT], &"PlateNumber": [24, true, TEXT],
	&"BannerTitle": [28, true, LIGHT], &"BannerText": [20, false, LIGHT],
	&"InkTitle": [30, true, INK], &"InkHeading": [20, true, INK], &"InkStrong": [18, true, INK],
	&"Ink": [18, false, INK],
}

static var text_scale := 1.0
static var _theme: Theme


static func theme() -> Theme:
	if _theme == null:
		_theme = Theme.new()
		_build()
	return _theme


## Makes all text larger or smaller. Every open screen follows at once.
static func set_text_scale(factor: float) -> void:
	text_scale = clampf(factor, 0.8, 1.6)
	_set_sizes()


static func size_of(points: int) -> int:
	return roundi(points * text_scale)


static func font() -> Font:
	return REGULAR


static func bold_font() -> Font:
	return SEMIBOLD


static func flat(fill: Color, border: Color = Color.TRANSPARENT, width: int = 0, margin := Vector2(12.0, 8.0), radius: int = 4) -> StyleBoxFlat:
	var box := StyleBoxFlat.new()
	box.bg_color = fill
	box.border_color = border
	box.set_border_width_all(width)
	box.set_corner_radius_all(radius)
	box.content_margin_left = margin.x
	box.content_margin_right = margin.x
	box.content_margin_top = margin.y
	box.content_margin_bottom = margin.y
	return box


static func label(text: String, variation: StringName = &"", wraps: bool = false) -> Label:
	var made := Label.new()
	made.text = text
	made.theme_type_variation = variation
	made.mouse_filter = Control.MOUSE_FILTER_IGNORE
	if wraps:
		made.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		made.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	return made


static func button(text: String, pressed: Callable, variation: StringName = &"") -> Button:
	var made := Button.new()
	made.text = text
	made.theme_type_variation = variation
	made.pressed.connect(pressed)
	return made


## One of a set of buttons of which exactly one is pressed.
static func toggle(text: String, group: ButtonGroup, on: bool, chosen: Callable, variation: StringName = &"Compact") -> Button:
	var made := button(text, chosen, variation)
	made.toggle_mode = true
	made.button_group = group
	made.button_pressed = on
	return made


## A line to write on. `hint` is shown while it is empty.
static func field(hint: String, wide: float = 0.0) -> LineEdit:
	var made := LineEdit.new()
	made.placeholder_text = hint
	made.accessibility_name = hint
	made.context_menu_enabled = false
	if wide > 0.0:
		made.custom_minimum_size.x = wide * text_scale
	else:
		made.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	return made


## A number the student typed, with a decimal point or comma, or "" if it is not one.
static func number_in(text: String) -> String:
	var plain := text.strip_edges().replace("\u2212", "-")
	if plain.count(",") == 1 and not plain.contains("."):
		plain = plain.replace(",", ".")
	return plain if plain.is_valid_float() else ""


## The first letter large, except in "pH", which is a sign and no word.
static func capital(text: String) -> String:
	return text if text.begins_with("pH") else text.left(1).to_upper() + text.substr(1)


static func rule() -> ColorRect:
	var line := ColorRect.new()
	line.color = LINE
	line.custom_minimum_size = Vector2(0.0, 1.0)
	line.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return line


static func column(gap: int = 8) -> VBoxContainer:
	var box := VBoxContainer.new()
	box.add_theme_constant_override(&"separation", gap)
	box.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return box


static func row(gap: int = 8) -> HBoxContainer:
	var box := HBoxContainer.new()
	box.add_theme_constant_override(&"separation", gap)
	box.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return box


static func panel(variation: StringName) -> PanelContainer:
	var made := PanelContainer.new()
	made.theme_type_variation = variation
	made.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return made


## Fills its parent and keeps its children away from the edges.
static func frame(margin: int) -> MarginContainer:
	var made := MarginContainer.new()
	made.set_anchors_preset(Control.PRESET_FULL_RECT)
	made.mouse_filter = Control.MOUSE_FILTER_IGNORE
	for side: StringName in [&"margin_left", &"margin_right", &"margin_top", &"margin_bottom"]:
		made.add_theme_constant_override(side, margin)
	return made


static func clear(box: Node) -> void:
	for child: Node in box.get_children():
		box.remove_child(child)
		child.queue_free()


## Simulated seconds as h:mm:ss.
static func clock(seconds: float) -> String:
	var whole := int(seconds)
	return "%d:%02d:%02d" % [whole / 3600, whole / 60 % 60, whole % 60]


static func _build() -> void:
	# A sign that the font lacks comes from the one in the engine.
	for one: FontFile in [REGULAR, SEMIBOLD]:
		one.fallbacks = [ThemeDB.fallback_font]
	_theme.default_font = REGULAR
	_theme.set_color(&"font_color", &"Label", TEXT)
	_theme.set_constant(&"line_spacing", &"Label", 2)
	for variation: StringName in LABELS:
		_theme.set_type_variation(variation, &"Label")
		_theme.set_color(&"font_color", variation, LABELS[variation][2])
		if LABELS[variation][1]:
			_theme.set_font(&"font", variation, SEMIBOLD)

	var focus := flat(Color.TRANSPARENT, TEXT, 2, Vector2.ZERO, 6)
	focus.draw_center = false
	focus.set_expand_margin_all(4.0)
	# Inside the edge, for what stands close to its neighbours.
	var focus_inside := flat(Color.TRANSPARENT, TEXT, 2, Vector2.ZERO)
	focus_inside.draw_center = false
	var usual := Vector2(18.0, 9.0)
	_style_button(&"Button", flat(RAISED, RAISED, 0, usual), flat(HOVER, HOVER, 0, usual), flat(ACCENT, ACCENT, 0, usual), focus, TEXT, ON_ACCENT)
	_theme.set_type_variation(&"Primary", &"Button")
	var main := Vector2(22.0, 10.0)
	_style_button(&"Primary", flat(ACCENT, ACCENT, 0, main), flat(ACCENT.lightened(0.25), ACCENT, 0, main), flat(ACCENT.darkened(0.15), ACCENT, 0, main), focus, ON_ACCENT, ON_ACCENT)
	_theme.set_font(&"font", &"Primary", SEMIBOLD)
	_theme.set_type_variation(&"Compact", &"Button")
	var small := Vector2(10.0, 3.0)
	_style_button(&"Compact", flat(RAISED, RAISED, 0, small), flat(HOVER, HOVER, 0, small), flat(ACCENT, ACCENT, 0, small), focus, TEXT, ON_ACCENT)
	for kind: StringName in [&"Button", &"Compact", &"Primary"]:
		_theme.set_stylebox(&"disabled", kind, flat(PANEL, LINE, 1, small if kind == &"Compact" else main if kind == &"Primary" else usual))
		_theme.set_color(&"font_disabled_color", kind, SOFT)
	# Lists: nothing is drawn around an entry until it is pointed at or chosen.
	for kind: Array in [[&"Menu", Vector2(0.0, 8.0)], [&"Side", Vector2(10.0, 2.0)], [&"Row", Vector2.ZERO]]:
		_theme.set_type_variation(kind[0], &"Button")
		var looks: Array[StyleBoxFlat] = [flat(Color.TRANSPARENT, TEXT, 0, kind[1]), flat(RAISED, TEXT, 0, kind[1]), flat(SELECTED, TEXT, 0, kind[1]), focus_inside.duplicate()]
		if kind[0] == &"Menu":
			# The words stand under the title. Only the fill reaches out to the left and right.
			for look: StyleBoxFlat in looks:
				look.expand_margin_left = 12.0
				look.expand_margin_right = 12.0
		_style_button(kind[0], looks[0], looks[1], looks[2], looks[3], TEXT, TEXT)
	var field := flat(GROUND, EDGE, 1, Vector2(10.0, 5.0))
	_theme.set_stylebox(&"normal", &"LineEdit", field)
	_theme.set_stylebox(&"read_only", &"LineEdit", flat(PANEL, LINE, 1, Vector2(10.0, 5.0)))
	_theme.set_stylebox(&"focus", &"LineEdit", focus_inside)
	for color: Array in [[&"font_color", TEXT], [&"font_uneditable_color", TEXT], [&"font_placeholder_color", SOFT], [&"caret_color", ACCENT],
			[&"selection_color", ACCENT], [&"font_selected_color", ON_ACCENT], [&"clear_button_color", SOFT], [&"clear_button_color_pressed", TEXT]]:
		_theme.set_color(color[0], &"LineEdit", color[1])

	for kind: Array in [[&"Sheet", flat(Color(PANEL, 0.97), LINE, 0, Vector2(20.0, 18.0), 6)], [&"Card", flat(PANEL, EDGE, 1, Vector2(30.0, 26.0), 6)],
			[&"Plate", flat(PLATE, INK, 0, Vector2(14.0, 11.0), 6)], [&"Inset", flat(RAISED, INK, 0, Vector2(12.0, 9.0))]]:
		_theme.set_type_variation(kind[0], &"PanelContainer")
		_theme.set_stylebox(&"panel", kind[0], kind[1])
	# White with a blue line above and below the words, as on the bottles.
	var on_bottle := flat(LIGHT, CAP, 0, Vector2(14.0, 14.0), 2)
	on_bottle.border_width_top = 4
	on_bottle.border_width_bottom = 4
	_theme.set_type_variation(&"BottleLabel", &"PanelContainer")
	_theme.set_stylebox(&"panel", &"BottleLabel", on_bottle)
	_theme.set_stylebox(&"panel", &"TooltipPanel", flat(GROUND, EDGE, 1, Vector2(10.0, 5.0)))
	_theme.set_color(&"font_color", &"TooltipLabel", TEXT)

	_theme.set_stylebox(&"slider", &"HSlider", flat(HOVER, INK, 0, Vector2(0.0, 2.0), 2))
	for part: StringName in [&"grabber_area", &"grabber_area_highlight"]:
		_theme.set_stylebox(part, &"HSlider", flat(ACCENT, INK, 0, Vector2(0.0, 2.0), 2))
	_theme.set_stylebox(&"focus", &"HSlider", focus)
	_theme.set_icon(&"grabber", &"HSlider", _knob(TEXT))
	_theme.set_icon(&"grabber_highlight", &"HSlider", _knob(ACCENT))
	for bar: StringName in [&"VScrollBar", &"HScrollBar"]:
		for part: Array in [[&"scroll", Color.TRANSPARENT], [&"scroll_focus", Color.TRANSPARENT], [&"grabber", HOVER], [&"grabber_highlight", EDGE], [&"grabber_pressed", SOFT]]:
			_theme.set_stylebox(part[0], bar, flat(part[1], INK, 0, Vector2(4.0, 4.0)))
	_theme.set_stylebox(&"background", &"ProgressBar", flat(HOVER, INK, 0, Vector2.ZERO, 2))
	_theme.set_stylebox(&"fill", &"ProgressBar", flat(ACCENT, INK, 0, Vector2.ZERO, 2))
	_set_sizes()


static func _set_sizes() -> void:
	theme()
	_theme.default_font_size = size_of(BASE_SIZE)
	_theme.set_font_size(&"font_size", &"Button", size_of(BASE_SIZE))
	_theme.set_font_size(&"font_size", &"Primary", size_of(19))
	_theme.set_font_size(&"font_size", &"Compact", size_of(16))
	_theme.set_font_size(&"font_size", &"Menu", size_of(19))
	_theme.set_font_size(&"font_size", &"Side", size_of(17))
	_theme.set_font_size(&"font_size", &"TooltipLabel", size_of(16))
	_theme.set_font_size(&"font_size", &"LineEdit", size_of(BASE_SIZE))
	for variation: StringName in LABELS:
		_theme.set_font_size(&"font_size", variation, size_of(LABELS[variation][0]))


static func _style_button(kind: StringName, normal: StyleBox, hover: StyleBox, pressed: StyleBox, focus: StyleBox, text: Color, text_pressed: Color) -> void:
	_theme.set_stylebox(&"normal", kind, normal)
	_theme.set_stylebox(&"hover", kind, hover)
	_theme.set_stylebox(&"pressed", kind, pressed)
	_theme.set_stylebox(&"hover_pressed", kind, pressed)
	_theme.set_stylebox(&"focus", kind, focus)
	for state: StringName in [&"font_color", &"font_hover_color", &"font_focus_color"]:
		_theme.set_color(state, kind, text)
	for state: StringName in [&"font_pressed_color", &"font_hover_pressed_color"]:
		_theme.set_color(state, kind, text_pressed)


## A round knob with a smooth edge.
static func _knob(color: Color) -> ImageTexture:
	var side := 20
	var picture := Image.create_empty(side, side, false, Image.FORMAT_RGBA8)
	for x: int in side:
		for y: int in side:
			var out := Vector2(x + 0.5, y + 0.5).distance_to(Vector2(side, side) * 0.5)
			picture.set_pixel(x, y, Color(color, clampf(side * 0.5 - out, 0.0, 1.0)))
	return ImageTexture.create_from_image(picture)
