class_name LabPlayer
extends CharacterBody3D
## The student's body and eyes. It walks with a steady camera: no bobbing, no swaying and no
## changes of the field of view, because those make people feel ill.

const EYE_M := 1.62
const CROUCH_EYE_M := 1.02
const BODY_M := 1.75
const CROUCH_BODY_M := 1.15
const WALK := 1.5                    # metres per second
const HURRY := 2.5
const DOUBLE_TAP_S := 0.3             # from one press of the forward key to the next
const CROUCH_WALK := 0.8
const LEAN_M := 0.38
const LEAN_DOWN_M := 0.12
const TURN_PER_PIXEL := 0.0022       # radians at sensitivity 1

var sensitivity := 1.0
var invert_y := false
var field_of_view := 70.0:
	set(value):
		field_of_view = clampf(value, 50.0, 100.0)
		camera.fov = field_of_view
## Menus switch this off. The student then stands still.
var enabled := true
## Close-up mode holds the body still and moves the camera itself.
var in_close_up := false

var camera := Camera3D.new()
var yaw := 0.0
var pitch := 0.0
var moving := false
## Running since the forward key was tapped twice, until it is let go.
var running := false

var _eye := EYE_M
var _lean := 0.0
var _since_tap := INF
var _capsule := CapsuleShape3D.new()
var _shape := CollisionShape3D.new()


func _init() -> void:
	collision_layer = 4
	collision_mask = 1
	_capsule.radius = 0.22
	_capsule.height = BODY_M
	_shape.shape = _capsule
	_shape.position.y = BODY_M * 0.5
	add_child(_shape)
	camera.name = "Eyes"
	camera.top_level = true
	camera.near = 0.02
	camera.far = 40.0
	camera.fov = field_of_view
	add_child(camera)


func stand_at(place: Transform3D) -> void:
	global_position = place.origin
	yaw = place.basis.get_euler().y
	pitch = 0.0
	velocity = Vector3.ZERO
	_aim_camera()


## Turns the head by a movement of the mouse, in pixels.
func look(pixels: Vector2) -> void:
	yaw = wrapf(yaw - pixels.x * TURN_PER_PIXEL * sensitivity, -PI, PI)
	pitch = clampf(pitch - pixels.y * TURN_PER_PIXEL * sensitivity * (-1.0 if invert_y else 1.0), -1.5, 1.5)


func _physics_process(delta: float) -> void:
	var free := enabled and not in_close_up
	var wish := Vector2.ZERO
	if free:
		wish = Input.get_vector(&"move_left", &"move_right", &"move_forward", &"move_back")
	var crouched := free and Input.is_action_pressed(&"crouch") or (in_close_up and _capsule.height < BODY_M - 0.1)
	if not crouched and _capsule.height < BODY_M and _is_blocked_above():
		crouched = true
	var tall := CROUCH_BODY_M if crouched else BODY_M
	if _capsule.height != tall:
		_capsule.height = tall
		_shape.position.y = tall * 0.5
	_notice_double_tap(delta, free and not crouched)
	var speed := CROUCH_WALK if crouched else HURRY if running or Input.is_action_pressed(&"hurry") else WALK
	var direction := Basis(Vector3.UP, yaw) * Vector3(wish.x, 0.0, wish.y)
	var flat := Vector3(velocity.x, 0.0, velocity.z).move_toward(direction * speed, 14.0 * delta)
	velocity = Vector3(flat.x, velocity.y - 9.81 * delta if not is_on_floor() else 0.0, flat.z)
	if velocity.length_squared() > 1e-6 or not is_on_floor():
		move_and_slide()
	moving = flat.length_squared() > 1e-4
	var ease_in := 1.0 - exp(-9.0 * delta)
	_eye = lerpf(_eye, CROUCH_EYE_M if crouched else EYE_M, ease_in)
	var lean := 0.0
	if free and Input.is_action_pressed(&"lean"):
		lean = _room_to_lean()
	_lean = lerpf(_lean, lean, ease_in)
	if absf(_lean - lean) > 0.001 or absf(_eye - (CROUCH_EYE_M if crouched else EYE_M)) > 0.001:
		moving = true


## Tapping the forward key twice and holding it makes the student run until the key is let go.
func _notice_double_tap(delta: float, can_run: bool) -> void:
	_since_tap += delta
	if not can_run:
		running = false
		_since_tap = INF
	elif Input.is_action_just_pressed(&"move_forward"):
		running = _since_tap <= DOUBLE_TAP_S
		_since_tap = 0.0
	elif not Input.is_action_pressed(&"move_forward"):
		running = false


func _process(_delta: float) -> void:
	if not in_close_up:
		_aim_camera()


## Where the eyes are when no close-up holds the camera.
func eye_transform() -> Transform3D:
	var forward := Basis(Vector3.UP, yaw) * Vector3.FORWARD
	var at := global_position + Vector3(0.0, _eye - LEAN_DOWN_M * _lean, 0.0) + forward * LEAN_M * _lean
	return Transform3D(Basis.from_euler(Vector3(pitch, yaw, 0.0)), at)


func _aim_camera() -> void:
	camera.global_transform = eye_transform()


## How far the head can go forward, 0 to 1, before it meets a wall or a shelf.
func _room_to_lean() -> float:
	var from := global_position + Vector3(0.0, _eye, 0.0)
	var way := Basis(Vector3.UP, yaw) * Vector3.FORWARD * (LEAN_M + 0.15) + Vector3.DOWN * LEAN_DOWN_M
	var hit := get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(from, from + way, 1))
	if hit.is_empty():
		return 1.0
	return clampf((from.distance_to(hit.position) - 0.15) / LEAN_M, 0.0, 1.0)


func _is_blocked_above() -> bool:
	var from := global_position + Vector3(0.0, CROUCH_BODY_M, 0.0)
	return not get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(from, global_position + Vector3(0.0, BODY_M, 0.0), 1)).is_empty()
