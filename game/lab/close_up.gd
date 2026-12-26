class_name CloseUp
extends Node
## Close-up mode: the eyes move right in front of something, at arm's length or nearer. The mouse
## raises and lowers the eyes and moves them around the object. Readings are only true with the
## eyes level with the meniscus: the marks are on the glass and the liquid is behind it, so the
## parallax is that of a real burette. The student has to find the right height.

signal entered(item: LabItem)
signal left

const TRAVEL_S := 0.35
const FOV := 42.0
const RISE_M := 0.16               # furthest above or below the point in view
const TURN := 1.1                  # radians to either side
const START_ABOVE_M := 0.05        # a comfortable but wrong height for reading

var player: LabPlayer
var item: LabItem
var focus := 0                     # which of focus_points() is in view
var moving := false

var _rise := 0.0
var _turn := 0.0
var _zoom := 1.0
var _side := Vector3.BACK          # from the object to the student
var _share := 0.0                  # 0 at the student's own eyes, 1 at the close-up
var _point := Vector3.ZERO
var _distance := 0.3
var _hidden: LabItem               # the trough, while the eyes would be inside its wall


func is_on() -> bool:
	return item != null


func enter(new_item: LabItem) -> bool:
	if new_item == null or new_item.broken or new_item.held or new_item.view == null:
		return false
	item = new_item
	focus = 0
	_turn = 0.0
	_zoom = 1.0
	_side = player.eye_transform().origin - item.global_position
	if item.is_instrument() or item.is_heater():
		_side = item.global_basis.z
	_side.y = 0.0
	_side = _side.normalized() if _side.length() > 0.01 else Vector3.BACK
	_take_focus(true)
	player.in_close_up = true
	if item.is_container():
		item.view.set_close_up(true)
	entered.emit(item)
	return true


func leave() -> void:
	if item == null:
		return
	if is_instance_valid(item) and item.is_container():
		item.view.set_close_up(false)
	item = null
	_look_through(null)
	left.emit()


## Looks at the next point of the same thing, such as from the burette's scale to its stopcock.
func next_focus() -> void:
	focus = (focus + 1) % points().size()
	_take_focus(false)


## What can be looked at: name, height in the item's own space, distance.
func points() -> Array[Dictionary]:
	if item.shape == "burette":
		return [{"name": "scale", "distance": 0.16}, {"name": "stopcock", "distance": 0.42}]
	if item.view.attachment("screen") != null:
		return [{"name": "screen", "distance": 0.24}]
	if item.shape == "drying_oven" or item.is_heater():
		return [{"name": "whole", "distance": 0.4}]
	return [{"name": "surface", "distance": maxf(0.14, item.radius * 3.6)}]


func focus_name() -> String:
	return points()[focus].name if item != null else ""


## Movement of the mouse in pixels.
func look(pixels: Vector2) -> void:
	_turn = clampf(_turn - pixels.x * 0.0016 * player.sensitivity, -TURN, TURN)
	_rise = clampf(_rise - pixels.y * 0.0002 * player.sensitivity * (-1.0 if player.invert_y else 1.0), -RISE_M, RISE_M)


func zoom(steps: float) -> void:
	_zoom = clampf(_zoom * pow(0.88, steps), 0.55, 1.8)


## Height of the eyes above the point in view, in metres. 0 is level.
func rise() -> float:
	return _rise


func _take_focus(first: bool) -> void:
	var name_of: String = points()[focus].name
	_rise = START_ABOVE_M if name_of == "surface" or name_of == "scale" else 0.02
	if name_of == "surface" and item.height < item.radius:
		_rise = RISE_M * 0.8           # over the rim of a shallow dish
	if name_of == "stopcock":
		_rise = 0.08
	if first:
		_point = _aim_point()
		_distance = points()[focus].distance


func _aim_point() -> Vector3:
	match points()[focus].name:
		"screen":
			return item.place_of("screen")
		"stopcock":
			return item.global_position + Vector3(0.0, -0.035, 0.0)
		"whole":
			return item.global_transform * item.bounds.get_center()
	if item.liquid_mL() > 0.0:
		return item.view.surface_point()
	return item.global_transform * item.bounds.get_center()


## The trough around a gas tube whose level is below the trough's rim. Its wall cannot be seen
## through, and eyes level with the meniscus would be behind it.
func _wall_before() -> LabItem:
	var trough := item.host
	if trough == null or trough.shape != "trough" or trough.view == null:
		return null
	return trough if _aim_point().y < trough.mouth().y + 0.01 else null


func _look_through(what: LabItem) -> void:
	if what == _hidden:
		return
	if _hidden != null and is_instance_valid(_hidden) and _hidden.view != null:
		_hidden.view.visible = true
	_hidden = what
	if _hidden != null:
		_hidden.view.visible = false


func _process(delta: float) -> void:
	var goal := 1.0 if item != null else 0.0
	moving = _share != goal
	if item == null and _share == 0.0:
		return
	if item != null and (not is_instance_valid(item) or item.broken or item.is_queued_for_deletion()):
		leave()
		goal = 0.0
	_share = move_toward(_share, goal, delta / TRAVEL_S)
	if item != null:
		var follow := 1.0 - exp(-10.0 * delta)
		_point = _point.lerp(_aim_point(), follow)
		_look_through(_wall_before())
		_distance = lerpf(_distance, points()[focus].distance * _zoom, follow)
	var camera := player.camera
	var side := _side.rotated(Vector3.UP, _turn)
	var from := _point + side * _distance + Vector3(0.0, _rise, 0.0)
	var close := Transform3D(Basis.IDENTITY, from).looking_at(_point, Vector3.UP)
	var share := smoothstep(0.0, 1.0, _share)
	camera.global_transform = player.eye_transform().interpolate_with(close, share)
	camera.fov = lerpf(player.field_of_view, FOV, share)
	if _share == 0.0:
		player.in_close_up = false
