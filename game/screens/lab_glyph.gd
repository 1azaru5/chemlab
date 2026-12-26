class_name LabGlyph
extends Control
## A small sign drawn by code: `check`, `empty`, `current`, `warning`, `arrow`, `minus`.

var kind: StringName:
	set(value):
		kind = value
		queue_redraw()
var color := LabUi.INK


static func make(new_kind: StringName, side: float, new_color: Color = LabUi.INK) -> LabGlyph:
	var glyph := LabGlyph.new()
	glyph.kind = new_kind
	glyph.color = new_color
	glyph.custom_minimum_size = Vector2(side, side)
	glyph.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	glyph.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return glyph


func _draw() -> void:
	var side := minf(size.x, size.y)
	var at := (size - Vector2(side, side)) * 0.5
	var point := func(x: float, y: float) -> Vector2: return at + Vector2(x, y) * side
	var thick := maxf(1.5, side * 0.12)
	# A line thinner than a pixel of the screen would lose some of its sides.
	var thin := maxf(1.0, 1.0 / get_window().content_scale_factor)
	match kind:
		&"check":
			draw_rect(Rect2(at + Vector2.ONE, Vector2(side - 2.0, side - 2.0)), color, false, thin)
			draw_polyline(PackedVector2Array([point.call(0.24, 0.52), point.call(0.43, 0.72), point.call(0.78, 0.28)]), color, thick, true)
		&"empty":
			draw_rect(Rect2(at + Vector2.ONE, Vector2(side - 2.0, side - 2.0)), Color(color, 0.75), false, thin)
		&"current":
			draw_rect(Rect2(at, Vector2(side, side)), color)
		&"warning":
			draw_colored_polygon(PackedVector2Array([point.call(0.5, 0.06), point.call(0.98, 0.92), point.call(0.02, 0.92)]), color)
			var inside := LabUi.ACCENT if color == Color.WHITE else LabUi.PAPER if color.get_luminance() < 0.5 else LabUi.INK
			draw_rect(Rect2(point.call(0.455, 0.36), Vector2(0.09, 0.28) * side), inside)
			draw_rect(Rect2(point.call(0.455, 0.72), Vector2(0.09, 0.09) * side), inside)
		&"arrow":
			draw_polyline(PackedVector2Array([point.call(0.35, 0.2), point.call(0.68, 0.5), point.call(0.35, 0.8)]), color, thick, true)
		&"minus":
			draw_line(point.call(0.15, 0.5), point.call(0.85, 0.5), color, thick)
