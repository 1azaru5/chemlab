class_name ApparatusFigure
extends Control
## The outline of a Container, drawn from its inner profile, with its scale marks.

var entry: Dictionary = {}:          # of apparatus.json
	set(value):
		entry = value
		visible = value.has("inner_profile_mm")
		queue_redraw()


func _init() -> void:
	mouse_filter = Control.MOUSE_FILTER_IGNORE


func _draw() -> void:
	var profile: Array = entry.get("inner_profile_mm", [])
	if profile.size() < 2:
		return
	var high := 0.0
	var wide := 0.0
	for point: Array in profile:
		high = maxf(high, point[0])
		wide = maxf(wide, point[1] * 2.0)
	# Long thin things lie on their side, or nothing of them could be seen.
	var lies := high > wide * 6.0
	var room := size - Vector2(8.0, 8.0)
	var scale_of := minf(room.x / high, room.y / wide) if lies else minf(room.x / wide, room.y / high)
	# A burette is so thin that its width has to be drawn larger.
	var across := maxf(scale_of, 15.0 / wide)
	var place := func(up: float, out: float) -> Vector2:
		if lies:
			return Vector2(4.0 + up * scale_of, size.y * 0.5 + out * across)
		return Vector2(4.0 + (wide * 0.5 + out) * scale_of, size.y - 4.0 - up * scale_of)
	var left: PackedVector2Array = []
	var right: PackedVector2Array = []
	for point: Array in profile:
		left.append(place.call(point[0], -point[1]))
		right.append(place.call(point[0], point[1]))
	left.reverse()
	if left[-1].distance_to(right[0]) > 0.5:
		left.append(right[0])
	left.append_array(right)
	draw_polyline(left, LabUi.TEXT, 1.6, true)
	var marks: Array = (entry.get("graduations", {}) as Dictionary).get("marks_mm", [])
	for mark: Array in marks:
		var out := _radius_at(profile, mark[1])
		draw_line(place.call(mark[1], out), place.call(mark[1], out * (0.1 if marks.size() < 3 else 0.45)), LabUi.SOFT, 1.0)


func _radius_at(profile: Array, up: float) -> float:
	for i: int in range(1, profile.size()):
		var low: Array = profile[i - 1]
		var above: Array = profile[i]
		if up <= above[0]:
			return lerpf(low[1], above[1], inverse_lerp(low[0], above[0], up)) if above[0] > low[0] else above[1]
	return profile[-1][1]
