class_name LabUi
extends RefCounted
## The one look of every screen: colours, the Theme and small builders. Paper with ink for what
## is read, dark plates for what floats over the lab, and one accent colour that marks where the
## student is and what is urgent.
##
## Label variations: Display, Title, Heading, Strong, Soft, Small, Accent on paper;
## Plate, PlateStrong, PlateSoft, PlateNumber on dark plates; BannerTitle, BannerText.
## Button variations: Primary, Compact, Row. Panel variations: Paper, Card, Plate, BottleLabel.

const PAPER := Color("f7f5ef")
const SHADE := Color("e9e6dc")
const RULE := Color("cfcbbf")
const INK := Color("1c252e")
const SOFT := Color("55606b")
const ACCENT := Color("b5381a")
const PLATE := Color(0.07, 0.09, 0.115, 0.84)
const ON_PLATE := Color("f4f3ee")
const ON_PLATE_SOFT := Color("bcc2c8")

const BASE_SIZE := 16
## Label variation: size, bold, colour.
const LABELS: Dictionary[StringName, Array] = {
	&"Display": [46, true, INK], &"Title": [30, true, INK], &"Heading": [18, true, INK],
	&"Strong": [16, true, INK], &"Soft": [16, false, SOFT], &"Small": [14, false, SOFT],
	&"Accent": [14, true, ACCENT],
	&"Plate": [15, false, ON_PLATE], &"PlateStrong": [16, true, ON_PLATE],
	&"PlateSoft": [14, false, ON_PLATE_SOFT], &"PlateNumber": [21, true, ON_PLATE],
	&"BannerTitle": [26, true, Color.WHITE], &"BannerText": [18, false, Color.WHITE],
}

static var text_scale := 1.0
static var _theme: Theme
static var _bold: FontVariation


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


static func bold_font() -> Font:
	theme()
	return _bold


static func flat(fill: Color, border: Color = Color.TRANSPARENT, width: int = 0, margin := Vector2(12.0, 8.0), radius: int = 3) -> StyleBoxFlat:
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
	line.color = RULE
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
	var font := ThemeDB.fallback_font
	_bold = FontVariation.new()
	_bold.base_font = font
	_bold.variation_embolden = 0.7
	_theme.default_font = font
	_theme.set_color(&"font_color", &"Label", INK)
	_theme.set_constant(&"line_spacing", &"Label", 2)
	for variation: StringName in LABELS:
		_theme.set_type_variation(variation, &"Label")
		_theme.set_color(&"font_color", variation, LABELS[variation][2])
		if LABELS[variation][1]:
			_theme.set_font(&"font", variation, _bold)

	var focus := flat(Color.TRANSPARENT, ACCENT, 2)
	focus.draw_center = false
	focus.set_expand_margin_all(3.0)
	_style_button(&"Button", flat(PAPER, INK, 1, Vector2(18.0, 9.0)), flat(SHADE, INK, 1, Vector2(18.0, 9.0)), flat(INK, INK, 1, Vector2(18.0, 9.0)), focus, INK)
	_theme.set_color(&"font_pressed_color", &"Button", PAPER)
	_theme.set_color(&"font_hover_pressed_color", &"Button", PAPER)
	_theme.set_type_variation(&"Primary", &"Button")
	_style_button(&"Primary", flat(INK, INK, 1, Vector2(22.0, 11.0)), flat(Color("34424f"), INK, 1, Vector2(22.0, 11.0)), flat(Color.BLACK, INK, 1, Vector2(22.0, 11.0)), focus, PAPER)
	_theme.set_font(&"font", &"Primary", _bold)
	_theme.set_type_variation(&"Compact", &"Button")
	_style_button(&"Compact", flat(PAPER, RULE, 1, Vector2(9.0, 3.0)), flat(SHADE, INK, 1, Vector2(9.0, 3.0)), flat(INK, INK, 1, Vector2(9.0, 3.0)), focus, INK)
	for kind: StringName in [&"Button", &"Compact", &"Primary"]:
		_theme.set_stylebox(&"disabled", kind, flat(SHADE, RULE, 1, Vector2(9.0, 3.0) if kind == &"Compact" else Vector2(18.0, 9.0)))
		_theme.set_color(&"font_disabled_color", kind, SOFT)
	for state: StringName in [&"font_pressed_color", &"font_hover_pressed_color"]:
		_theme.set_color(state, &"Compact", PAPER)
	_theme.set_stylebox(&"normal", &"LineEdit", flat(Color.WHITE, SOFT, 1, Vector2(9.0, 5.0)))
	_theme.set_stylebox(&"read_only", &"LineEdit", flat(SHADE, RULE, 1, Vector2(9.0, 5.0)))
	_theme.set_stylebox(&"focus", &"LineEdit", focus)
	for color: Array in [[&"font_color", INK], [&"font_uneditable_color", INK], [&"font_placeholder_color", SOFT], [&"caret_color", INK], [&"selection_color", Color(ACCENT, 0.25)], [&"font_selected_color", INK]]:
		_theme.set_color(color[0], &"LineEdit", color[1])
	var row_focus := flat(SHADE, ACCENT, 0, Vector2.ZERO, 0)
	row_focus.border_width_left = 4
	row_focus.draw_center = false
	_theme.set_type_variation(&"Row", &"Button")
	_style_button(&"Row", flat(Color.TRANSPARENT, INK, 0, Vector2.ZERO, 0), flat(SHADE, INK, 0, Vector2.ZERO, 0), flat(RULE, INK, 0, Vector2.ZERO, 0), row_focus, INK)

	_theme.set_type_variation(&"Paper", &"PanelContainer")
	_theme.set_stylebox(&"panel", &"Paper", flat(PAPER, RULE, 1, Vector2(16.0, 14.0), 4))
	_theme.set_type_variation(&"Card", &"PanelContainer")
	_theme.set_stylebox(&"panel", &"Card", flat(PAPER, INK, 1, Vector2(32.0, 28.0), 4))
	_theme.set_type_variation(&"BottleLabel", &"PanelContainer")
	_theme.set_stylebox(&"panel", &"BottleLabel", flat(Color.WHITE, INK, 2, Vector2(14.0, 10.0), 2))
	_theme.set_type_variation(&"Plate", &"PanelContainer")
	_theme.set_stylebox(&"panel", &"Plate", flat(PLATE, INK, 0, Vector2(12.0, 8.0), 4))

	var groove := flat(RULE, INK, 0, Vector2(0.0, 2.0), 0)
	_theme.set_stylebox(&"slider", &"HSlider", groove)
	_theme.set_stylebox(&"grabber_area", &"HSlider", flat(INK, INK, 0, Vector2(0.0, 2.0), 0))
	_theme.set_stylebox(&"grabber_area_highlight", &"HSlider", flat(INK, INK, 0, Vector2(0.0, 2.0), 0))
	_theme.set_stylebox(&"focus", &"HSlider", focus)
	_theme.set_icon(&"grabber", &"HSlider", _knob(INK))
	_theme.set_icon(&"grabber_highlight", &"HSlider", _knob(ACCENT))
	for bar: StringName in [&"VScrollBar", &"HScrollBar"]:
		_theme.set_stylebox(&"scroll", bar, flat(SHADE, INK, 0, Vector2(4.0, 4.0), 0))
		_theme.set_stylebox(&"scroll_focus", bar, flat(SHADE, INK, 0, Vector2(4.0, 4.0), 0))
		_theme.set_stylebox(&"grabber", bar, flat(SOFT, INK, 0, Vector2(4.0, 4.0), 0))
		_theme.set_stylebox(&"grabber_highlight", bar, flat(INK, INK, 0, Vector2(4.0, 4.0), 0))
		_theme.set_stylebox(&"grabber_pressed", bar, flat(INK, INK, 0, Vector2(4.0, 4.0), 0))
	_theme.set_stylebox(&"background", &"ProgressBar", flat(RULE, INK, 0, Vector2.ZERO, 0))
	_theme.set_stylebox(&"fill", &"ProgressBar", flat(INK, INK, 0, Vector2.ZERO, 0))
	_set_sizes()


static func _set_sizes() -> void:
	theme()
	_theme.default_font_size = size_of(BASE_SIZE)
	_theme.set_font_size(&"font_size", &"Button", size_of(BASE_SIZE))
	_theme.set_font_size(&"font_size", &"Primary", size_of(17))
	_theme.set_font_size(&"font_size", &"Compact", size_of(14))
	_theme.set_font_size(&"font_size", &"LineEdit", size_of(BASE_SIZE))
	for variation: StringName in LABELS:
		_theme.set_font_size(&"font_size", variation, size_of(LABELS[variation][0]))


static func _style_button(kind: StringName, normal: StyleBox, hover: StyleBox, pressed: StyleBox, focus: StyleBox, text: Color) -> void:
	_theme.set_stylebox(&"normal", kind, normal)
	_theme.set_stylebox(&"hover", kind, hover)
	_theme.set_stylebox(&"pressed", kind, pressed)
	_theme.set_stylebox(&"hover_pressed", kind, pressed)
	_theme.set_stylebox(&"focus", kind, focus)
	for state: StringName in [&"font_color", &"font_hover_color", &"font_focus_color", &"font_pressed_color", &"font_hover_pressed_color"]:
		_theme.set_color(state, kind, text)


static func _knob(color: Color) -> ImageTexture:
	var picture := Image.create_empty(12, 24, false, Image.FORMAT_RGBA8)
	picture.fill(color)
	return ImageTexture.create_from_image(picture)
