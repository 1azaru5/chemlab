class_name LabKey
extends Control
## A key or a button of the mouse, drawn by code. "Left", "Right" and "Wheel" show a mouse.

var key := "":
	set(value):
		if key != value:
			key = value
			update_minimum_size()
			queue_redraw()
var dark := false          # on a dark plate


static func make(new_key: String, on_dark: bool = false) -> LabKey:
	var made := LabKey.new()
	made.dark = on_dark
	made.key = new_key
	made.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	made.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return made


func _is_mouse() -> bool:
	return key in ["Left", "Right", "Wheel"]


func _get_minimum_size() -> Vector2:
	var high := 22.0 * LabUi.text_scale
	if _is_mouse():
		return Vector2(high, high)
	var font := LabUi.bold_font()
	return Vector2(maxf(high, font.get_string_size(key, HORIZONTAL_ALIGNMENT_LEFT, -1, LabUi.size_of(13)).x + 10.0), high)


func _notification(what: int) -> void:
	if what == NOTIFICATION_THEME_CHANGED:
		update_minimum_size()
		queue_redraw()


func _draw() -> void:
	var ink := LabUi.ON_PLATE if dark else LabUi.INK
	var box := Rect2(Vector2(0.5, 0.5), size - Vector2.ONE)
	if _is_mouse():
		var wide := size.y * 0.62
		var body := Rect2(Vector2((size.x - wide) * 0.5, 0.5), Vector2(wide, size.y - 1.0))
		var outline := LabUi.flat(Color.TRANSPARENT, ink, 1, Vector2.ZERO, int(wide * 0.45))
		outline.anti_aliasing = true
		var split := body.position.y + body.size.y * 0.45
		var middle := body.get_center().x
		if key == "Wheel":
			draw_rect(Rect2(middle - 2.0, body.position.y + 3.0, 4.0, body.size.y * 0.36), ink)
		else:
			var fill := LabUi.flat(ink, ink, 0, Vector2.ZERO, 0)
			var part := Rect2(body.position, Vector2(wide * 0.5, body.size.y * 0.45))
			if key == "Left":
				fill.corner_radius_top_left = int(wide * 0.45)
			else:
				fill.corner_radius_top_right = int(wide * 0.45)
				part.position.x = middle
			draw_style_box(fill, part)
			draw_line(Vector2(body.position.x, split), Vector2(body.end.x, split), ink)
		draw_style_box(outline, body)
		return
	draw_style_box(LabUi.flat(Color(ink, 0.10), Color(ink, 0.8), 1, Vector2.ZERO, 3), box)
	var font := LabUi.bold_font()
	var points := LabUi.size_of(13)
	var width := font.get_string_size(key, HORIZONTAL_ALIGNMENT_LEFT, -1, points).x
	var base := (size.y + font.get_ascent(points) - font.get_descent(points)) * 0.5
	draw_string(font, Vector2((size.x - width) * 0.5, base), key, HORIZONTAL_ALIGNMENT_LEFT, -1, points, ink)
