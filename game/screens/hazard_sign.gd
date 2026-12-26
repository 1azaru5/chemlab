class_name HazardSign
extends Control
## The sign for one kind of hazard of a Reagent, drawn by code: a diamond with a picture of our own
## in it. `WORDS` always stands beside it or in its tooltip.

const WORDS: Dictionary[String, String] = {
	"corrosive": "Corrosive",
	"irritant": "Irritant",
	"toxic": "Toxic",
	"health_hazard": "Harms health over time",
	"flammable": "Flammable",
	"environment": "Harms the environment",
}

var hazard := ""


static func make(new_hazard: String, side: float) -> HazardSign:
	var made := HazardSign.new()
	made.hazard = new_hazard
	made.custom_minimum_size = Vector2(side, side)
	made.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	made.mouse_filter = Control.MOUSE_FILTER_IGNORE
	made.accessibility_name = WORDS.get(new_hazard, new_hazard)
	return made


func _draw() -> void:
	var side := minf(size.x, size.y)
	var at := (size - Vector2(side, side)) * 0.5
	draw_colored_polygon(_shape(at, side, [0.5, 0.0, 1.0, 0.5, 0.5, 1.0, 0.0, 0.5]), LabUi.ACCENT)
	draw_colored_polygon(_shape(at, side, [0.5, 0.085, 0.915, 0.5, 0.5, 0.915, 0.085, 0.5]), Color.WHITE)
	var ink := LabUi.INK
	match hazard:
		"flammable":
			draw_colored_polygon(_shape(at, side, [0.52, 0.17, 0.60, 0.30, 0.59, 0.39, 0.66, 0.33, 0.71, 0.48, 0.66, 0.62, 0.55, 0.69,
					0.42, 0.68, 0.32, 0.60, 0.30, 0.48, 0.36, 0.37, 0.40, 0.45, 0.47, 0.33]), ink)
			draw_colored_polygon(_shape(at, side, [0.51, 0.47, 0.57, 0.57, 0.53, 0.65, 0.46, 0.65, 0.43, 0.57]), Color.WHITE)
			_box(at, side, 0.33, 0.73, 0.34, 0.045, ink)
		"corrosive":
			# A tilted tube dripping onto a surface that is eaten away.
			draw_colored_polygon(_shape(at, side, [0.26, 0.37, 0.52, 0.25, 0.56, 0.32, 0.30, 0.45]), ink)
			draw_circle(at + Vector2(0.60, 0.42) * side, 0.032 * side, ink)
			draw_circle(at + Vector2(0.60, 0.52) * side, 0.032 * side, ink)
			draw_colored_polygon(_shape(at, side, [0.26, 0.62, 0.50, 0.62, 0.55, 0.69, 0.65, 0.69, 0.70, 0.62, 0.74, 0.62, 0.74, 0.72, 0.26, 0.72]), ink)
		"toxic":
			# A skull above crossed bones.
			draw_circle(at + Vector2(0.5, 0.38) * side, 0.145 * side, ink)
			_box(at, side, 0.425, 0.46, 0.15, 0.11, ink)
			for x: float in [0.445, 0.555]:
				draw_circle(at + Vector2(x, 0.39) * side, 0.037 * side, Color.WHITE)
			_box(at, side, 0.487, 0.46, 0.026, 0.05, Color.WHITE)
			draw_line(at + Vector2(0.31, 0.61) * side, at + Vector2(0.69, 0.74) * side, ink, 0.05 * side)
			draw_line(at + Vector2(0.69, 0.61) * side, at + Vector2(0.31, 0.74) * side, ink, 0.05 * side)
		"irritant":
			draw_colored_polygon(_shape(at, side, [0.43, 0.22, 0.57, 0.22, 0.54, 0.60, 0.46, 0.60]), ink)
			draw_circle(at + Vector2(0.5, 0.705) * side, 0.06 * side, ink)
		"health_hazard":
			# Head and chest with a cross where the damage is.
			draw_circle(at + Vector2(0.5, 0.29) * side, 0.095 * side, ink)
			draw_colored_polygon(_shape(at, side, [0.31, 0.46, 0.40, 0.40, 0.60, 0.40, 0.69, 0.46, 0.69, 0.68, 0.31, 0.68]), ink)
			_box(at, side, 0.475, 0.45, 0.05, 0.18, Color.WHITE)
			_box(at, side, 0.41, 0.515, 0.18, 0.05, Color.WHITE)
		"environment":
			# A bare tree beside a fish on its back, above the water line.
			draw_line(at + Vector2(0.36, 0.64) * side, at + Vector2(0.36, 0.30) * side, ink, 0.045 * side)
			draw_line(at + Vector2(0.36, 0.48) * side, at + Vector2(0.26, 0.38) * side, ink, 0.035 * side)
			draw_line(at + Vector2(0.36, 0.42) * side, at + Vector2(0.46, 0.32) * side, ink, 0.035 * side)
			draw_colored_polygon(_shape(at, side, [0.46, 0.56, 0.53, 0.50, 0.62, 0.50, 0.68, 0.55, 0.76, 0.49, 0.76, 0.63, 0.68, 0.57, 0.62, 0.62, 0.53, 0.62]), ink)
			draw_circle(at + Vector2(0.52, 0.55) * side, 0.018 * side, Color.WHITE)
			_box(at, side, 0.26, 0.66, 0.48, 0.04, ink)


func _shape(at: Vector2, side: float, numbers: Array[float]) -> PackedVector2Array:
	var points: PackedVector2Array = []
	for i: int in range(0, numbers.size(), 2):
		points.append(at + Vector2(numbers[i], numbers[i + 1]) * side)
	return points


func _box(at: Vector2, side: float, x: float, y: float, wide: float, high: float, color: Color) -> void:
	draw_rect(Rect2(at + Vector2(x, y) * side, Vector2(wide, high) * side), color)
