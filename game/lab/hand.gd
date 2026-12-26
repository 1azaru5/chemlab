class_name LabHand
extends Node3D
## The student's hand. It finds what the eyes rest on, says what can be done with it, holds one
## thing, shows where it would stand, and pours, taps, draws up and stirs. Every action goes
## through LabSession to the simulation.
##
## Buttons: `use` (left), `switch` (E), `stir` (R), `let_go` (G), `put_away` (X),
## `note_reading` (N), `close_up` (right or F), `next_focus` (Q in close-up), wheel.

signal held_changed(item: LabItem)
signal target_changed(target: Node3D)
## What the crosshair is on and what the buttons do now, as text.
signal prompt_changed(text: String)
## Something was refused, or there is a result to read.
signal message(text: String)
## The student wants to choose something. A screen may answer with take().
signal cabinet_requested
## The student wants the catalog at the shelf where this Reagent stands.
signal shelf_requested(reagent: String)
## The student wants to write down what they read on the scale of a Container.
signal reading_requested(item: LabItem)
signal board_requested(kind: StringName)
signal reading_noted(item: LabItem, text: String)
## A single drop, or a few grains, went from the hand into something.
signal drop_fell(at: Vector3)
signal grains_fell(at: Vector3)

const REACH_M := 2.1
const HOLD := Vector3(0.2, -0.2, -0.48)          # of the middle of a held thing, before the eyes
const TAP_S := 0.18                              # a shorter press is a single drop
const STEP_S := 0.1                              # as the simulation steps
const DROP_ML := 0.05
const SLOWEST_ML_S := 0.5
const FASTEST_ML_S := 80.0                       # careless, and the liquid splashes
const SLOWEST_G_S := 0.02
const FIRST_G_S := 0.004                         # solids begin with single grains, for targets of 0.04 g
const GROWS_PER_S := 0.08                        # and come faster by this share of what has fallen,
const GROWS_PER_G_S := 0.8                       # and more so once it is more than a pinch
const TILT_HURRIES := 40.0                       # times both, from the first tilt to the furthest
const FASTEST_G_S := 2.0
const TAP_WATER_ML_S := 60.0
const DRAW_ML_S := 4.0
const GENTLE := 0.45                             # tilt at which every pour begins
const GENTLE_SOLID := 0.25                       # the balance shows a pour late, so solids begin slowly
const TAP_NARROW_ML_S := 45.0                    # what the tap gives without splashing out
const TILT_PER_PIXEL := 0.0022
const SCOOP_G := 0.5                             # a heaped spatula, as in apparatus.json
const KNOCK_M_S := 2.0
const SPOT_TICKS := 3                            # physics ticks between two searches for a free place
const STOPCOCK_PER_PIXEL := 0.004
const KEYS: Dictionary[StringName, String] = {&"use": "Left", &"switch": "E", &"stir": "R", &"put_away": "X",
		&"close_up": "Right", &"next_focus": "Q", &"note_reading": "N", &"adjust": "Wheel"}

var session: LabSession
var stock: LabStock
var player: LabPlayer
var close_up: CloseUp
var enabled := true

var held: LabItem
var target: Node3D               # LabItem, LabSpot, LabSpill, or null for the bare room
var aim := Vector3.ZERO
var aim_normal := Vector3.UP
## What each button does now: {"text", "call"} and for lasting actions {"begin", "step", "end"}.
var options: Dictionary[StringName, Dictionary] = {}
var tilt := GENTLE               # how far the held thing is tilted, 0 to 1
var opening := 0.0               # of the stopcock that was turned last
var scoop := 0.4                 # how full the spatula is taken, 0 to 1
var cabinet_choice := 0
## What runs from the hand or the tap at this moment, and where it lands.
var flow_mL_s := 0.0
var flow_g_s := 0.0
var flow_at := Vector3.ZERO

var _ghost := MeshInstance3D.new()
var _ghost_look := StandardMaterial3D.new()
var _spot: Dictionary = {}       # where the held thing would go: ok, pose, on, slot, message
var _spot_at := Vector3.INF
var _until_spot := 0
var _doing: Dictionary = {}      # the lasting action under way
var _pressed_s := 0.0
var _owed_s := 0.0
var _tapping := false
var _receiver: LabItem
var _stream := PourStream.new()
var _cloud := ExtinguisherCloud.new()
var _stirred: LabItem
var _stir_phase := 0.0
var _load: Dictionary = {}       # on the spatula: source (LabItem) or reagent, g, color
var _load_heap: MeshInstance3D
var _spoon: ApparatusView
var _random := RandomNumberGenerator.new()
var _buffer := 7.0
var _dirty := true
var _until_options := 0.0
var _before := Vector3.ZERO
var _rest := 0.0
var _cabinet: Array[String] = []
var _doors: Array[LabItem] = []
var _ray := PhysicsRayQueryParameters3D.new()


func setup(new_session: LabSession, new_stock: LabStock, new_player: LabPlayer, new_close_up: CloseUp) -> void:
	session = new_session
	stock = new_stock
	player = new_player
	close_up = new_close_up
	_ray.collision_mask = 1 | LabItem.LAYER
	_ghost_look.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	_ghost_look.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	_ghost.material_override = _ghost_look
	_ghost.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	_ghost.top_level = true
	_ghost.visible = false
	add_child(_ghost)
	add_child(_stream)
	add_child(_cloud)
	for kind: String in session.catalog:
		var entry := session.catalog[kind]
		if kind not in ["reagent_bottle", "fume_hood", "eyewash", "fire_extinguisher", "lab_coat", "goggles", "gloves", "drying_oven", "barometer"]:
			_cabinet.append(entry.id)
	session.item_changed.connect(func(item: LabItem) -> void:
		if item == target or item == held:
			_dirty = true
			_spot_at = Vector3.INF)
	session.item_removed.connect(_on_item_removed)
	session.item_added.connect(func(_item: LabItem) -> void: _dirty = true)
	session.safety_changed.connect(func(_safety: Dictionary) -> void: _dirty = true)
	session.event_happened.connect(_on_event)
	session.started.connect(_on_started)
	close_up.entered.connect(func(_item: LabItem) -> void:
		# The highlight would tint the colours that the student has to judge.
		_highlight(target, false)
		_dirty = true)
	close_up.left.connect(func() -> void:
		_highlight(target, true)
		_dirty = true)


# ---- For screens ---------------------------------------------------------------------------


## Takes something into the hand: the one way for anything to come into the lab.
## `what` is "apparatus" with an id from apparatus(), or "reagent" with an id from reagents().
func take(what: String, id: String) -> Dictionary:
	if held != null:
		return _say({"ok": false, "message": "Your hand is full. Put the %s down first." % held.title})
	if not session.running:
		return _say({"ok": false, "message": "The Session is over."})
	var item: LabItem = null
	if what == "apparatus" and session.catalog.has(id):
		if id == LabItem.BOTTLE or session.catalog[id]["class"] == "safety":
			return _say({"ok": false, "message": "That is not in the cabinet."})
		item = session.add_apparatus(id)
	elif what == "reagent":
		if session.bottles.has(id):
			item = session.bottles[id]
			if not item.held:
				session.detach(item)
		else:
			item = session.add_bottle(id)
	if item == null:
		return _say({"ok": false, "message": "There is nothing like that in this lab."})
	_hold(item, true)
	return {"ok": true, "message": "", "item": item}


## True for Apparatus that the cabinet holds.
func can_take(kind: String) -> bool:
	return kind in _cabinet


## Puts what is in the hand back into the cabinet or onto its shelf.
func put_back() -> Dictionary:
	if held == null:
		return {"ok": false, "message": "Your hand is empty."}
	_stop()
	if held.kind == "fire_extinguisher":
		_hang_extinguisher()
		return {"ok": true, "message": ""}
	var item := held
	_release()
	var result := session.put_away(item)
	if not result.ok:
		_hold(item, true)
	return _say(result)


func is_busy() -> bool:
	return not _doing.is_empty() or _stirred != null or _stream.is_pouring() or _cloud.is_spraying() or (held != null and _rest < 0.4)


## Text for the crosshair, as in prompt_changed.
func prompt() -> String:
	var parts: PackedStringArray = []
	for action: StringName in options:
		if options[action].text != "":
			parts.append("[%s] %s" % [KEYS.get(action, String(action)), options[action].text])
	return (_title() + "\n" + "     ".join(parts)).strip_edges()


# ---- Buttons -------------------------------------------------------------------------------


func _unhandled_input(event: InputEvent) -> void:
	if not enabled or not session.running or event.is_echo():
		return
	for action: StringName in [&"use", &"switch", &"put_away", &"note_reading"]:
		if event.is_action_pressed(action):
			_press(action)
		elif event.is_action_released(action):
			_let_up(action)
	if event.is_action_pressed(&"stir"):
		_start_stirring()
	elif event.is_action_released(&"stir"):
		_stop_stirring()
	elif event.is_action_pressed(&"close_up"):
		_toggle_close_up()
	elif event.is_action_pressed(&"next_focus"):
		if close_up.is_on():
			close_up.next_focus()
			_dirty = true
	elif event.is_action_pressed(&"let_go"):
		_let_go()
	elif event.is_action_pressed(&"adjust_up"):
		_adjust(1)
	elif event.is_action_pressed(&"adjust_down"):
		_adjust(-1)


## Movement of the mouse in pixels. True if the hand used it, so that the head stays still.
func use_motion(pixels: Vector2) -> bool:
	if _doing.is_empty():
		return false
	if _doing.has("turns"):
		opening = clampf(opening + pixels.y * STOPCOCK_PER_PIXEL, 0.0, 1.0)
		_doing["turned"] = true
	else:
		tilt = clampf(tilt + pixels.y * TILT_PER_PIXEL, 0.0, 1.0)
	return true


func _press(action: StringName) -> void:
	if held != null and _doing.is_empty():
		# The crosshair may have moved since the last search.
		_spot_at = aim
		_spot = _find_spot()
	if not _doing.is_empty():
		if _doing.get("toggles", false) and _doing.action == action:
			_stop()
		return
	_refresh_options()
	if not options.has(action):
		return
	var option := options[action]
	if option.has("step"):
		_doing = option.duplicate()
		_doing["action"] = action
		_pressed_s = 0.0
		_owed_s = 0.0
		tilt = GENTLE_SOLID if option.has("tap") and held != null and _pours_solid() else GENTLE
		if option.has("begin"):
			(option.begin as Callable).call()
	elif option.has("call"):
		var result: Variant = (option.call as Callable).call()
		if result is Dictionary:
			_say(result)
	_dirty = true


func _let_up(action: StringName) -> void:
	if _doing.is_empty() or _doing.action != action or _doing.get("toggles", false):
		return
	if _pressed_s < TAP_S and _doing.has("tap"):
		_say((_doing.tap as Callable).call())
	_stop()


func _stop() -> void:
	if _doing.is_empty():
		return
	var last := _doing
	_doing = {}
	_flows_no_more()
	_stream.stop()
	if last.has("end"):
		(last.end as Callable).call()
	if _spoon != null:
		_spoon.visible = false
	if held != null and held.is_bottle():
		session.set_bottle_open(held, false)
	_receiver = null
	_dirty = true
	_spot_at = Vector3.INF


## Lets go of every button, for example when a menu opens. What is held stays in the hand.
func release_buttons() -> void:
	_stop()
	_stop_stirring()


func _adjust(way: int) -> void:
	if not _doing.is_empty():
		tilt = clampf(tilt + way * 0.06, 0.0, 1.0)
		return
	_refresh_options()
	if options.has(&"adjust"):
		var result: Variant = (options[&"adjust"].call as Callable).call(way)
		if result is Dictionary:
			_say(result)
		_dirty = true
	elif close_up.is_on():
		close_up.zoom(way)


func _toggle_close_up() -> void:
	_stop()
	if close_up.is_on():
		close_up.leave()
	elif target is LabItem:
		var item := target as LabItem
		close_up.enter(item.meter if item.meter != null else item)


# ---- Every frame ---------------------------------------------------------------------------


func _physics_process(delta: float) -> void:
	if session == null or not session.running:
		return
	_drop_freed_target()
	if _doing.is_empty():
		_look()
	_until_options -= delta
	if _dirty or _until_options <= 0.0:
		_refresh_options()
	_open_doors(delta)
	if held != null:
		_check_knock(delta)


func _process(delta: float) -> void:
	if session == null:
		return
	if not session.running:
		if not _doing.is_empty():
			_stop()
		_stop_stirring()
		return
	if not _doing.is_empty():
		_pressed_s += delta
		if _pressed_s >= TAP_S or not _doing.has("tap"):
			_owed_s += delta
			if _owed_s >= STEP_S:
				var seconds := _owed_s
				_owed_s = 0.0
				var result: Dictionary = (_doing.step as Callable).call(seconds)
				if not result.get("ok", true):
					_say(result)
					_stop()
	if _stirred != null:
		_move_stirred(delta)
	if held != null:
		_move_held(delta)
	_show_ghost()


## What the crosshair was on may be gone, such as a spill that has been wiped up.
func _drop_freed_target() -> void:
	if not is_instance_valid(target):
		target = null


func _look() -> void:
	var found: Node3D = null
	if close_up.is_on():
		found = close_up.item
		aim = found.global_position
	else:
		var eyes := player.camera.global_transform
		_ray.from = eyes.origin
		_ray.to = eyes.origin - eyes.basis.z * REACH_M
		var hit := get_world_3d().direct_space_state.intersect_ray(_ray)
		if hit.is_empty():
			aim = Vector3.INF
		else:
			aim = hit.position
			aim_normal = hit.normal
			if (hit.collider as CollisionObject3D).collision_layer & LabItem.LAYER:
				found = hit.collider
	if found != target:
		_highlight(target, false)
		target = found
		_highlight(target, not close_up.is_on())
		_dirty = true
		_spot_at = Vector3.INF
		target_changed.emit(target)
	_until_spot -= 1
	if held != null and _until_spot <= 0 and aim.distance_squared_to(_spot_at) > 4e-6:
		_until_spot = SPOT_TICKS
		_spot_at = aim
		var before := _spot
		_spot = _find_spot()
		if before.get("ok") != _spot.get("ok") or before.get("slot") != _spot.get("slot") or before.get("message") != _spot.get("message"):
			_dirty = true


func _highlight(what: Node3D, on: bool) -> void:
	if what is LabItem and is_instance_valid(what):
		var item := what as LabItem
		if item.view != null:
			item.view.set_highlighted(on)


## Where the held thing would stand, looking at `aim`.
func _find_spot() -> Dictionary:
	if aim == Vector3.INF or close_up.is_on() or held.kind == "fire_extinguisher":
		return {}
	if target is LabItem:
		var on := target as LabItem
		var slot := Placement.slot_for(session, held, on, aim)
		if slot == "" and on.host != null and on.host.shape in ["burette_stand", "tripod", "test_tube_rack", "drying_oven", "hot_plate"]:
			# Pointing at a burette that hangs in its stand means the stand.
			var other := Placement.slot_for(session, held, on.host, aim)
			if other != "" and not on.is_container():
				on = on.host
				slot = other
		if slot != "":
			return {"ok": true, "on": on, "slot": slot, "pose": Placement.pose_in(session, held, on, slot), "message": ""}
		return {}
	if target != null:
		return {}
	var facing := player.camera.global_position - aim
	facing.y = 0.0
	if held.shape == "bunsen_burner":
		var above := Placement.tripod_over(session, aim)
		if above != null:
			var under := Placement.slot_for(session, held, above, aim)
			if under != "":
				return {"ok": true, "on": above, "slot": under, "pose": Placement.pose_in(session, held, above, under), "message": ""}
	var free := Placement.on_surface(session, held, aim, aim_normal, _square(facing))
	return free


## The nearest direction along the room's axes, because everything in a lab stands squarely.
func _square(facing: Vector3) -> Vector3:
	if absf(facing.x) > absf(facing.z):
		return Vector3(signf(facing.x), 0.0, 0.0)
	return Vector3(0.0, 0.0, signf(facing.z) if facing.z != 0.0 else 1.0)


func _show_ghost() -> void:
	var show: bool = held != null and _doing.is_empty() and _spot.has("pose") and _spot.get("ok", false) and options.get(&"use", {}).get("places", false)
	_ghost.visible = show
	if show:
		_ghost.global_transform = (_spot.pose as Transform3D) * _held_mesh_offset()


func _held_mesh_offset() -> Transform3D:
	var node := held.meter.view.attachment("electrode") if held.meter != null else held.view.attachment("near")
	return Transform3D.IDENTITY if held.meter != null else node.transform


func _move_held(delta: float) -> void:
	var eyes := player.camera.global_transform
	var goal := Transform3D(Basis(Vector3.UP, player.yaw), eyes * HOLD - Vector3(0.0, held.height * 0.5, 0.0))
	if held.kind == "fire_extinguisher":
		goal.origin = eyes * Vector3(0.3, -0.2, -0.75) - Vector3(0.0, held.height * 0.8, 0.0)
	elif held.height > 0.4:
		goal.origin.y += 0.1
	if close_up.is_on():
		# Out of the way, at the side of the close-up.
		goal.origin = eyes * Vector3(0.17, -0.1, -0.3) - Vector3(0.0, held.height * 0.5, 0.0)
		goal.basis = Basis(Vector3.UP, eyes.basis.get_euler().y)
	if not _doing.is_empty() and _doing.has("pose"):
		goal = (_doing.pose as Callable).call()
	var follow := 1.0 - exp(-(9.0 if not _doing.is_empty() else 16.0) * delta)
	var now := held.global_transform.orthonormalized()
	var next := Transform3D(now.basis.slerp(goal.basis.orthonormalized(), follow), now.origin.lerp(goal.origin, follow))
	if now.origin.distance_squared_to(next.origin) + (now.basis.y - next.basis.y).length_squared() < 1e-9:
		_rest += delta
		return
	_rest = 0.0
	held.set_pose(next)
	held.update_light(session.room)


## A held thing that hits standing glass fast knocks it over.
func _check_knock(delta: float) -> void:
	var now := held.global_transform * Vector3(0.0, held.height * 0.5, 0.0)
	var speed := now.distance_to(_before) / maxf(delta, 0.001)
	var from := _before
	_before = now
	if speed < KNOCK_M_S or speed > 12.0 or not _doing.is_empty() or close_up.is_on() or close_up.moving:
		return
	# Five rays along the way: the middle, and both sides at the bottom and half way up.
	var aside := (now - from).cross(Vector3.UP).normalized() * held.radius * 0.8
	var space := get_world_3d().direct_space_state
	for offset: Vector3 in [Vector3.ZERO, aside, -aside, aside + Vector3.DOWN * held.height * 0.45, -aside + Vector3.DOWN * held.height * 0.45]:
		var hit := space.intersect_ray(PhysicsRayQueryParameters3D.create(from + offset, now + offset, LabItem.LAYER))
		if not hit.is_empty() and hit.collider is LabItem:
			var struck := hit.collider as LabItem
			if session.knock(struck):
				message.emit("You knocked over the %s." % struck.title)
			return


## Doors of the balance slide open while something is brought to it.
func _open_doors(delta: float) -> void:
	var near: LabItem = null
	if target is LabItem and not close_up.is_on():
		var item := target as LabItem
		if item.host != null and item.host.shape == "balance":
			item = item.host
		if item.shape == "balance" and (held != null or not item.guests.is_empty()):
			near = item
			if item not in _doors:
				_doors.append(item)
	for item: LabItem in _doors.duplicate():
		if not is_instance_valid(item):
			_doors.erase(item)
			continue
		item.door = move_toward(item.door, 1.0 if item == near else 0.0, delta * 3.0)
		item.view.set_part("door_right", item.door)
		item.view.set_part("door_top", item.door)
		if item.door == 0.0 and item != near:
			_doors.erase(item)


# ---- Holding -------------------------------------------------------------------------------


func _hold(item: LabItem, from_nowhere: bool = false) -> void:
	held = item
	item.held = true
	item.set_reachable(false)
	if item.electrode != null:
		item.electrode.set_reachable(false)
	if item.view != null:
		item.view.set_highlighted(false)
		item.view.set_height_above(1.0)
	var mesh := (item.meter.view.attachment("electrode") if item.meter != null else item.view.attachment("near")) as MeshInstance3D
	_ghost.mesh = mesh.mesh
	if from_nowhere:
		var eyes := player.camera.global_transform
		item.set_pose(Transform3D(Basis(Vector3.UP, player.yaw), eyes * (HOLD + Vector3(0.0, -0.15, 0.1)) - Vector3(0.0, item.height * 0.5, 0.0)))
		item.update_light(session.room)
	_before = item.global_transform * Vector3(0.0, item.height * 0.5, 0.0)
	_rest = 0.0
	_spot = {}
	_spot_at = Vector3.INF
	_dirty = true
	held_changed.emit(item)


func _release() -> void:
	var item := held
	held = null
	_load = {}
	_show_load()
	_spot = {}
	_dirty = true
	if item != null:
		item.held = false
	held_changed.emit(null)


func _pick_up(item: LabItem) -> Dictionary:
	var result := session.detach(item)
	if result.ok:
		_hold(item)
	return result


func _place() -> Dictionary:
	if not _spot.get("ok", false):
		return {"ok": false, "message": _spot.get("message", "")}
	var item := held
	var result: Dictionary
	if _spot.has("slot"):
		result = session.attach(item, _spot.on, _spot.slot)
	else:
		result = session.put_down(item, _spot.pose)
	if result.ok:
		_release()
	return result


## Opens the hand. Whatever it held falls to the surface below.
func _let_go() -> void:
	if held == null:
		return
	_stop()
	if held.kind == "fire_extinguisher":
		_hang_extinguisher()
		return
	var item := held
	var at := item.global_position
	# Held things may reach over a bench: what counts is the surface below the middle.
	var below := session.surface_below(at + Vector3(0.0, item.height * 0.5, 0.0))
	if item.meter == null and item.lies_down():
		var pose := Placement.lying(item, Transform3D(Basis(Vector3.UP, player.yaw), Vector3(at.x, below, at.z)))
		pose.origin.y = at.y
		var thick := maxf(item.bounds.end.z, 0.005)
		_release()
		item.set_pose(pose)
		_say(session.fall(item, below + thick))
	else:
		_release()
		_say(session.fall(item, below))


func _on_item_removed(item: LabItem) -> void:
	if item == held:
		_doing = {}
		_flows_no_more()
		_stream.stop()
		_release()
	if item == target:
		target = null
	if item == _stirred:
		_stirred = null
	if _load.get("source") == item:
		_load = {}
		_show_load()
	if close_up.item == item:
		close_up.leave()
	_doors.erase(item)
	_dirty = true


func _on_event(event: Dictionary) -> void:
	_dirty = true
	_spot_at = Vector3.INF
	if event.type == "broke" and held != null and held.id == int(event.get("apparatus", 0)):
		var item := held
		_doing = {}
		_flows_no_more()
		_stream.stop()
		_release()
		item.set_pose(Transform3D(Basis.IDENTITY, Vector3(item.global_position.x, session.surface_below(item.global_position), item.global_position.z)))
		item.set_reachable(true)


func _on_started(options_of: Dictionary) -> void:
	_random.seed = int(options_of.get("seed", 1))
	_doing = {}
	_flows_no_more()
	_stream.stop()
	held = null
	target = null
	_load = {}
	_stirred = null
	_spot = {}
	_dirty = true


# ---- What can be done ----------------------------------------------------------------------


func _title() -> String:
	if target == null or not is_instance_valid(target):
		return ""
	if target is LabItem:
		var item := target as LabItem
		if item.broken:
			return "Broken glass"
		if item.is_heater() and item.is_on():
			return "%s (on)" % _capital(item.title)
		return _capital(item.title)
	if target is LabSpot:
		return _capital((target as LabSpot).title)
	return "Spill"


func _capital(text: String) -> String:
	return LabUi.capital(text)


func _refresh_options() -> void:
	_dirty = false
	_until_options = 0.5
	_drop_freed_target()
	options.clear()
	if target is LabItem:
		_options_for_item(target as LabItem)
	elif target is LabSpot:
		_options_for_spot(target as LabSpot)
	elif target is LabSpill:
		var spill := target as LabSpill
		_offer(&"switch", "Wipe up", func() -> Dictionary: return _wipe(spill))
	var stirred := _to_stir()
	if stirred != null:
		options[&"stir"] = {"text": "Stir" if held != null and held.kind == "stirring_rod" else "Swirl it" if stirred == target else "Swirl the %s" % stirred.title}
	if held != null:
		if not options.has(&"use") and _spot.get("ok", false):
			_offer(&"use", "Put it under the tripod" if _spot.has("slot") else "Put down", _place)
			options[&"use"]["places"] = true
		elif not options.has(&"use") and _spot.get("message", "") != "":
			_offer(&"use", _spot.message, _place)
		if held.kind == "spatula" and not options.has(&"adjust"):
			_offer(&"adjust", _scoop_words(), _change_scoop)
		if held.is_heater() and held.shape == "bunsen_burner" and not options.has(&"switch"):
			_offer_switch(held)
		if held.kind == "fire_extinguisher":
			_offer(&"use", "Spray at the fire", _spray)
		elif not options.has(&"put_away") and target == null:
			_offer(&"put_away", "Put away", put_back)
	prompt_changed.emit(prompt())


func _offer(action: StringName, text: String, what: Callable) -> void:
	options[action] = {"text": text, "call": what}


func _options_for_item(item: LabItem) -> void:
	if item.broken:
		_offer(&"use", "Pick up the pieces by hand", func() -> Dictionary: return session.simulation.remove(item.id))
		_offer(&"switch", "Sweep up", func() -> Dictionary: return session.clean_up(item.id))
		return
	if held != null:
		# Pointing at a probe that stands in a Container means the Container.
		_options_with_held(item.host if item.slot == "probe" and item.host != null else item)
	else:
		if close_up.is_on():
			if item.shape == "burette":
				_offer_stopcock(item)
		elif item.is_container() and not item.guests.is_empty():
			var guest := item.guests[-1]
			_offer(&"use", "Take out the %s" % guest.title, func() -> Dictionary: return _pick_up(guest))
		elif not item.fixed:
			_offer(&"use", "Pick up", func() -> Dictionary: return _pick_up(item))
			if item.guests.is_empty():
				_offer(&"put_away", "Put away", func() -> Dictionary: return session.put_away(item))
	if options.has(&"switch"):
		pass          # what the hand does with the Container comes first
	elif item.is_heater():
		_offer_switch(item)
	elif item.shape == "balance" or item.slot == "pan":
		var balance := item if item.shape == "balance" else item.host
		_offer(&"switch", "Set to zero", func() -> Dictionary: return session.simulation.tare(balance.id))
	elif item.shape == "ph_meter" or item.shape == "electrode":
		_offer(&"switch", "Calibrate with buffer pH %.0f" % _buffer, func() -> Dictionary: return _calibrate(item.id))
		_offer(&"adjust", "Choose another buffer", _change_buffer)
	elif item.is_container() and _takes_stopper(item):
		var on: bool = item.state.get("stoppered", false)
		if on or held == null:
			_offer(&"switch", "Take out the stopper" if on else "Put in a stopper",
					func() -> Dictionary: return _set_stopper(item, not on))
	if item.is_instrument():
		_offer(&"note_reading", "Write down the reading", func() -> Dictionary: return _note(item))
	elif item.slot == "pan":
		_offer(&"note_reading", "Write down the reading", func() -> Dictionary: return _note(item.host))
	elif item.shape == "electrode":
		_offer(&"note_reading", "Write down the reading", func() -> Dictionary: return _note(item.meter))
	elif item.entry.has("graduations") and not reading_requested.get_connections().is_empty():
		_offer(&"note_reading", "Write down what you read", func() -> void: reading_requested.emit(item))
	if close_up.is_on():
		options[&"close_up"] = {"text": "Step back"}
		if close_up.points().size() > 1:
			options[&"next_focus"] = {"text": "Look at the " + ("stopcock" if close_up.focus == 0 else "scale")}
	elif item.meter == null and held == null:
		options[&"close_up"] = {"text": "Look closely"}


## Takes an item of the shapes that a rubber stopper fits.
func _takes_stopper(item: LabItem) -> bool:
	return item.shape in ["erlenmeyer", "test_tube"] and item.guests.is_empty() and not item.is_inverted()


func _set_stopper(item: LabItem, on: bool) -> Dictionary:
	var result := session.simulation.set_stopper(item.id, on)
	session.refresh(item)
	return result


func _offer_switch(item: LabItem) -> void:
	var on := item.is_on()
	if item.shape == "drying_oven":
		var panel := close_up.is_on() or (item.global_transform.affine_inverse() * aim).y > 0.6
		if panel:
			if item.setpoint_C == 0.0:
				item.setpoint_C = 110.0
			_offer(&"switch", "Switch off" if on else "Heat to %.0f °C" % item.setpoint_C, func() -> Dictionary: return _heat(item, not on))
			_offer(&"adjust", "Set to %.0f °C" % item.setpoint_C, func(way: int) -> Dictionary: return _set_oven(item, way))
		else:
			_offer(&"switch", "Close the door" if item.door > 0.5 else "Open the door", func() -> void: _swing_door(item))
		return
	var level: float = item.state.get("level", 0.0) if on else 0.5
	var words := "Light" if item.shape == "bunsen_burner" else "Switch on"
	_offer(&"switch", "Turn off" if on else words, func() -> Dictionary: return _heat(item, not on))
	if on:
		_offer(&"adjust", "Setting %.0f of 10" % (level * 10.0), func(way: int) -> Dictionary:
			var result := session.simulation.set_heat(item.id, true, clampf(level + way * 0.1, 0.1, 1.0))
			session.refresh(item)
			return result)


func _heat(item: LabItem, on: bool) -> Dictionary:
	var result: Dictionary
	if item.shape == "drying_oven" and on:
		result = session.simulation.set_oven(item.id, item.setpoint_C)
	else:
		result = session.simulation.set_heat(item.id, on, 0.5)
	session.refresh(item)
	return result


func _set_oven(oven: LabItem, way: int) -> Dictionary:
	oven.setpoint_C = clampf(oven.setpoint_C + way * 5.0, 40.0, 250.0)
	return session.simulation.set_oven(oven.id, oven.setpoint_C) if oven.is_on() else {"ok": true, "message": ""}


func _swing_door(oven: LabItem) -> void:
	var open := oven.door < 0.5
	var swing := create_tween()
	swing.tween_method(oven.set_door, oven.door, 1.0 if open else 0.0, 0.5).set_trans(Tween.TRANS_SINE)
	swing.finished.connect(func() -> void: _dirty = true)


func _calibrate(meter: int) -> Dictionary:
	var result := session.simulation.calibrate(meter, _buffer)
	if result.ok:
		result["message"] = "Calibrated with %d buffer%s." % [result.points, "" if result.points == 1 else "s"]
	return result


func _change_buffer(way: int) -> void:
	var buffers: Array[float] = [4.0, 7.0, 10.0]
	_buffer = buffers[posmod(buffers.find(_buffer) + way, 3)]


func _note(item: LabItem) -> Dictionary:
	var result := session.record_instrument(item)
	if result.ok:
		result["message"] = "Written down: %s" % result.text
		reading_noted.emit(item, result.text)
	return result


func _wipe(spill: LabSpill) -> Dictionary:
	var result := session.clean_up(spill.apparatus)
	if result.ok:
		session.wipe(spill)
	return result


# ---- With something in the hand ------------------------------------------------------------


func _options_with_held(item: LabItem) -> void:
	if _spot.get("ok", false) and _spot.has("slot"):
		var words := "Put it there"
		match _spot.slot:
			"probe":
				words = "Put the probe in"
			"neck":
				words = "Set the funnel on it"
			"paper":
				words = "Fit the paper"
			"gas":
				words = "Join the delivery tube"
			"trough":
				words = "Turn it upside down in the water"
			"rest":
				words = "Put the electrode back"
		_offer(&"use", words, _place)
		options[&"use"]["places"] = true
	if held.shape == "gas_tube" and item.shape == "trough":
		var brim: float = held.entry.brim_mL
		if held.liquid_mL() < brim - 0.1:
			_offer(&"switch", "Fill it under water, right up to the rim", func() -> Dictionary:
				var result := session.simulation.pour(item.id, held.id, brim - held.liquid_mL())
				session.refresh(held)
				session.refresh(item)
				return result)
		return
	if held.kind == "spatula":
		_options_with_spatula(item)
		return
	if held.shape == "bunsen_burner" and held.is_on() and item.is_container():
		_offer(&"use", "Hold the flame to it", func() -> Dictionary: return session.simulation.apply_flame(item.id))
		return
	if held.shape == "pipette":
		if item.is_container() and item.shape != "pipette":
			_offer_pipette(item)
		return
	if options.has(&"use") or not item.is_container() or item.is_inverted() or item.shape == "pipette":
		return
	_offer_pour(item)


func _offer_pour(into: LabItem) -> void:
	var solid := _pours_solid()
	if held.is_bottle():
		var amount := " with the spatula" if solid else ""
		options[&"use"] = {"text": "Hold to add %s%s, click for %s" % [held.title, amount, "a few grains" if solid else "a drop"]}
	elif held.is_container() and (held.liquid_mL() > 0.02 or held.solid_g() > 0.0):
		options[&"use"] = {"text": "Hold to tip the solid in, click for a few grains" if solid else "Hold to pour, click for a drop"}
	else:
		return
	options[&"use"].merge({"begin": _begin_pour.bind(into), "step": _pour_step, "end": _end_pour, "pose": _pour_pose,
			"tap": _pour_tap})


func _pours_solid() -> bool:
	if held.is_bottle():
		return held.reagent.unit == "g"
	return held.liquid_mL() <= 0.02 or held.shape in ["filter_paper", "weighing_boat"] and held.solid_g() > 0.0


func _begin_pour(into: LabItem) -> void:
	_receiver = into
	if held.is_bottle():
		session.set_bottle_open(held, true)
		if held.reagent.unit == "g":
			_show_spoon()
	else:
		# Where the hand holds it while pouring: height counts for splashes.
		held.set_meta(&"back", held.global_transform)
		held.global_transform = _pour_pose()
		session.tell_position(held)
		held.global_transform = held.get_meta(&"back")


## Mouse down tilts further. Each step moves ten times as much from one end to the other.
func rate() -> float:
	if held == null:
		return 0.0
	if _pours_solid():
		# The balance shows with a delay what has fallen. So it begins with a trickle that grows
		# with the amount: letting go at the wanted mass is then never far off, small or large.
		var hurry := pow(TILT_HURRIES, (tilt - GENTLE_SOLID) / (1.0 - GENTLE_SOLID))
		var fallen: float = _doing.get("moved", 0.0)
		var trickle := (FIRST_G_S + GROWS_PER_S * fallen + GROWS_PER_G_S * fallen * fallen) * hurry
		return minf(trickle, SLOWEST_G_S * pow(FASTEST_G_S / SLOWEST_G_S, tilt))
	return SLOWEST_ML_S * pow(FASTEST_ML_S / SLOWEST_ML_S, tilt)


func _pour_step(seconds: float) -> Dictionary:
	# Asked before the pour: what is left of a liquid afterwards may be too little to count as one.
	var solid := _pours_solid()
	var result := _transfer(rate() * seconds)
	if not result.ok:
		return result
	_doing["moved"] = _doing.get("moved", 0.0) + result.moved
	flow_at = _landing()
	flow_g_s = result.moved / seconds if solid else 0.0
	flow_mL_s = result.moved / seconds if not solid else 0.0
	if not solid and (_receiver != null or _doing.has("sink")):
		var speed: float = result.moved / seconds
		if speed > 0.0:
			_stream.pour(_lip(), _landing(), speed, held.view.pour_color(), held.view.pour_cloud())
			_stream.set_light(session.room.light_at(_landing()))
			if _receiver != null:
				_receiver.view.disturb(clampf(speed / 40.0, 0.05, 1.0))
	if result.moved <= 1e-6:
		_stream.stop()
		if not held.is_bottle():
			return {"ok": false, "message": "The %s is empty." % held.title}
	return result


func _pour_tap() -> Dictionary:
	if _pours_solid():
		var grains := _transfer(SLOWEST_G_S * 0.5)
		if grains.ok and grains.moved > 0.0:
			grains_fell.emit(_landing())
		return grains
	var result := _transfer(DROP_ML)
	if result.ok and _receiver != null:
		_receiver.view.disturb(0.3)
		if result.moved > 0.0:
			drop_fell.emit(_landing())
	return result


## Moves an amount, in mL or g, from the hand to the receiver. Adds `moved` to the result.
func _transfer(amount: float) -> Dictionary:
	var to := _receiver.id if _receiver != null else 0
	var result: Dictionary
	if held.is_bottle():
		result = session.simulation.add_reagent(to, held.reagent.id, amount)
		result["moved"] = result.get("added", 0.0)
	elif _pours_solid():
		result = session.simulation.transfer_solid(held.id, to, amount)
		result["moved"] = result.get("moved_g", 0.0)
	else:
		result = session.simulation.pour(held.id, to, amount)
		result["moved"] = result.get("poured_mL", 0.0)
	session.refresh(held)
	session.refresh(_receiver)
	return result


func _end_pour() -> void:
	if held != null:
		held.remove_meta(&"back")


## Where the lip of the held Container is now.
func _lip() -> Vector3:
	for place: String in ["spout", "tip"]:
		if held.view.attachment(place) != null and held.shape not in ["burette", "pipette", "funnel"]:
			return held.place_of(place)
	return held.global_transform * (Vector3(-held.mouth_radius(), 0.0, 0.0) + held.view.attachment("mouth").position)


func _landing() -> Vector3:
	if _receiver == null:
		return aim
	var there := _receiver.view.surface_point()
	var paper := _receiver.guest_in("paper")
	if paper != null:
		there = paper.view.surface_point()
	if _receiver.liquid_mL() <= 0.0 and paper == null:
		there = _receiver.global_position + Vector3(0.0, 0.004, 0.0)
	return there


## The held Container beside the receiver's mouth, tilted so far that its liquid reaches the lip.
func _pour_pose() -> Transform3D:
	var mouth := aim + Vector3(0.0, 0.12, 0.0)
	if _receiver != null:
		mouth = _receiver.mouth() + Vector3(0.0, 0.012, 0.0)
	var yaw := player.camera.global_basis.get_euler().y
	var angle := 0.35
	var solid_bottle := held.is_bottle() and _pours_solid()
	if not solid_bottle:
		var brim := held.view.attachment("mouth").position.y
		var top: float = brim
		if held.is_bottle():
			top = ReagentShelf.FILL_M
		else:
			top = held.view.to_local(held.view.surface_point()).y if held.liquid_mL() > 0.0 else 0.0
		angle = clampf(atan2(maxf(brim - top, 0.004), maxf(held.radius, 0.01)) * 0.95, 0.2, 1.45) + 0.25 * tilt
	var basis := Basis(Vector3.UP, yaw) * Basis(Vector3.BACK, angle)
	var lip := Vector3(-held.mouth_radius(), held.view.attachment("mouth").position.y, 0.0)
	for place: String in ["spout", "tip"]:
		if held.view.attachment(place) != null:
			lip = held.view.attachment(place).position
			break
	var right := Basis(Vector3.UP, yaw) * Vector3.RIGHT
	var at := mouth + right * minf(0.006, _receiver.mouth_radius() * 0.5 if _receiver != null else 0.006)
	if solid_bottle:
		at = mouth + right * 0.07 + Vector3(0.0, 0.0, 0.0)
	return Transform3D(basis, at - basis * lip)


func _offer_pipette(item: LabItem) -> void:
	if held.liquid_mL() > 0.02:
		options[&"use"] = {"text": "Let it run out (press again to stop)", "toggles": true, "begin": _begin_pipette.bind(item),
				"step": _dispense_step, "pose": _pipette_pose}
	if held.liquid_mL() < held.entry.capacity_mL - 0.01 and item.liquid_mL() > 0.0:
		options[&"switch"] = {"text": "Hold to draw up", "begin": _begin_pipette.bind(item), "step": _draw_step, "pose": _pipette_pose}


func _begin_pipette(item: LabItem) -> void:
	_receiver = item


## Stops at the mark, as a practised hand does.
func _draw_step(seconds: float) -> Dictionary:
	var missing: float = held.entry.capacity_mL - held.liquid_mL()
	if missing <= 0.0005:
		return {"ok": false, "message": "It is filled to the mark."}
	var result := session.simulation.draw_up(held.id, _receiver.id, minf(DRAW_ML_S * seconds, missing))
	session.refresh(held)
	session.refresh(_receiver)
	if result.ok and result.get("drawn_mL", 0.0) <= 0.0:
		return {"ok": false, "message": "There is nothing left to draw up."}
	return result


func _dispense_step(seconds: float) -> Dictionary:
	if held.liquid_mL() <= 1e-6:
		return {"ok": false, "message": "The pipette has run out."}
	var result := session.simulation.dispense(held.id, _receiver.id, held.entry.get("full_flow_mL_per_s", 0.7) * seconds)
	session.refresh(held)
	session.refresh(_receiver)
	if result.ok and result.get("dispensed_mL", 0.0) <= 1e-6:
		return {"ok": false, "message": "The pipette has run out."}
	if result.ok:
		_receiver.view.disturb(0.1)
		flow_at = _receiver.view.surface_point()
		flow_mL_s = result.get("dispensed_mL", 0.0) / seconds
	return result


func _pipette_pose() -> Transform3D:
	var draws: bool = _doing.get("action", &"") == &"switch"
	var at := _receiver.mouth() + Vector3(0.0, -0.01, 0.0)
	if draws:
		at = _receiver.view.surface_point() + Vector3(0.0, -minf(0.012, _receiver.view.surface_point().y - _receiver.global_position.y - 0.004), 0.0)
	return Transform3D(Basis(Vector3.UP, player.yaw), at)


# ---- Spatula -------------------------------------------------------------------------------


func _options_with_spatula(item: LabItem) -> void:
	if not _load.is_empty():
		if item.is_container():
			_offer(&"use", "Tip it in", _tip_load.bind(item))
	elif item.is_bottle() and item.reagent.unit == "g" or item.is_container() and item.solid_g() > 0.0:
		_offer(&"use", "Take some solid", _take_load.bind(item))
	_offer(&"adjust", _scoop_words(), _change_scoop)


func _scoop_words() -> String:
	return "Take %s" % ("a few grains" if scoop < 0.12 else "a small tip" if scoop < 0.35 else "half a spatula" if scoop < 0.75 else "a heaped spatula")


func _change_scoop(way: int) -> void:
	scoop = clampf(scoop * pow(1.5, way), 0.05, 1.0)


## No hand takes the same amount twice: about 15 % more or less.
func _take_load(from: LabItem) -> Dictionary:
	var grams := SCOOP_G * scoop * maxf(_random.randfn(1.0, 0.15), 0.3)
	var color: Color = from.reagent.color if from.is_bottle() else (from.state.solid as Dictionary).get("color", Color.WHITE)
	_load = {"g": grams, "color": color}
	if from.is_bottle():
		_load["reagent"] = from.reagent.id
	else:
		_load["source"] = from
		_load.g = minf(grams, from.solid_g())
	_show_load()
	return {"ok": true, "message": ""}


func _tip_load(into: LabItem) -> Dictionary:
	var result: Dictionary
	if _load.has("reagent"):
		result = session.simulation.add_reagent(into.id, _load.reagent, _load.g)
	else:
		var from: LabItem = _load.source
		result = session.simulation.transfer_solid(from.id, into.id, _load.g)
		session.refresh(from)
	if result.ok:
		_load = {}
		_show_load()
		session.refresh(into)
		grains_fell.emit(into.view.surface_point())
	return result


func _show_load() -> void:
	if _load.is_empty() or held == null or held.kind != "spatula":
		if _load_heap != null:
			_load_heap.queue_free()
			_load_heap = null
		return
	if _load_heap == null:
		_load_heap = VisualLibrary.instance(VisualLibrary.heap(), VisualLibrary.material(&"heap"), held.view.attachment("scoop"), "Load")
	var wide := 0.004 + 0.005 * float(_load.g) / SCOOP_G
	_load_heap.scale = Vector3(wide, wide * 0.6, wide)
	(_load_heap.material_override as ShaderMaterial).set_shader_parameter(&"color", VisualLibrary.rgb(_load.color))
	_load_heap.set_instance_shader_parameter(&"tint", VisualLibrary.light(session.room.light_at(held.global_position)))


## The spatula that taps solid out of a bottle in the hand.
func _show_spoon() -> void:
	if _spoon == null:
		_spoon = ApparatusView.new()
		_spoon.top_level = true
		add_child(_spoon)
		_spoon.setup("spatula")
		_spoon.set_height_above(1.0)
	_spoon.visible = true
	var right := Basis(Vector3.UP, player.camera.global_basis.get_euler().y)
	# The scoop is at +Z of the model: it reaches from the bottle on the right to the mouth.
	var basis := right * Basis(Vector3.BACK, 0.5) * Basis(Vector3.UP, -PI / 2.0)
	_spoon.global_transform = Transform3D(basis, _receiver.mouth() + Vector3(0.0, 0.012, 0.0) - basis * _spoon.attachment("scoop").position)
	_spoon.set_light(session.room.light_at(_spoon.global_position))


# ---- Stopcock and stirring -----------------------------------------------------------------


## A click lets one drop fall. Holding and pulling the mouse turns the stopcock, which then stays.
func _offer_stopcock(item: LabItem) -> void:
	var flow: float = item.state.get("flow_mL_per_s", 0.0)
	if flow <= 0.0:
		opening = 0.0
	options[&"use"] = {"text": "Click for a drop, hold and pull down to open", "turns": true, "turned": false,
			"step": _turn_step.bind(item), "tap": func() -> Dictionary: return session.release_drop(item)}
	_offer(&"adjust", "Turn the stopcock", func(way: int) -> Dictionary:
		opening = clampf(opening + way * 0.1, 0.0, 1.0)
		return session.turn_stopcock(item, opening))
	if flow > 0.0:
		_offer(&"switch", "Close the stopcock", func() -> Dictionary:
			opening = 0.0
			return session.turn_stopcock(item, 0.0))


func _turn_step(_seconds: float, item: LabItem) -> Dictionary:
	if not _doing.get("turned", false):
		return {"ok": true}
	_doing["turned"] = false
	return session.turn_stopcock(item, opening)


## What is being swirled or stirred by hand at this moment, or null.
func stirred() -> LabItem:
	return _stirred if is_instance_valid(_stirred) else null


func _flows_no_more() -> void:
	flow_mL_s = 0.0
	flow_g_s = 0.0


func _start_stirring() -> void:
	if not options.has(&"stir"):
		return
	var item := _to_stir()
	if item == null:
		return
	var result := session.simulation.stir(item.id, 0.8)
	if not result.ok:
		_say(result)
		return
	_stirred = item
	_stir_phase = 0.0
	item.view.set_stirring(0.8)


## What R moves: the Container in the hand, or with a rod or an empty hand the one in view.
func _to_stir() -> LabItem:
	if held != null and held.is_container() and held.shape != "pipette" and held.liquid_mL() > 0.0:
		return held
	var item := target as LabItem if target is LabItem else null
	if item == null or item.broken or not item.is_container() or item.is_inverted() or item.shape in ["filter_paper", "funnel", "pipette"]:
		return null
	if item.shape == "burette":
		item = session.receiver_of(item)
	return item if item != null and item.liquid_mL() > 0.0 else null


func _stop_stirring() -> void:
	if _stirred == null:
		return
	if is_instance_valid(_stirred):
		session.simulation.stir(_stirred.id, 0.0)
		if not _stirred.broken:
			_stirred.view.set_stirring(0.0)
			_stirred.view.position = Vector3.ZERO
	_stirred = null


## Swirling moves the flask in a small circle. A rod stirs without moving it.
func _move_stirred(delta: float) -> void:
	if not is_instance_valid(_stirred) or _stirred.broken:
		_stirred = null
		return
	_stir_phase += delta * 9.0
	if held != null and held.kind == "stirring_rod":
		var wide := _stirred.mouth_radius() * 0.45
		var foot := _stirred.view.surface_point()
		foot.y = _stirred.global_position.y + 0.008
		held.set_pose(Transform3D(Basis(Vector3.RIGHT, 0.12), foot + Vector3(cos(_stir_phase), 0.0, sin(_stir_phase)) * wide))
		_rest = 0.0
	elif _stirred.guests.is_empty():
		_stirred.view.position = Vector3(cos(_stir_phase), 0.0, sin(_stir_phase)) * 0.003


# ---- Places in the room --------------------------------------------------------------------


func _options_for_spot(spot: LabSpot) -> void:
	match spot.kind:
		&"bottle":
			if held == null:
				if session.bottles.has(spot.value):
					return
				_offer(&"use", "Take", func() -> Dictionary: return take("reagent", spot.value))
				if not shelf_requested.get_connections().is_empty():
					_offer(&"switch", "Open the catalog", func() -> void: shelf_requested.emit(spot.value))
			elif held.is_bottle() and held.reagent.id == spot.value:
				_offer(&"use", "Put back", put_back)
			elif held.kind == "spatula" and _load.is_empty() and session.reagents[spot.value].unit == "g":
				_offer(&"use", "Take the bottle to a bench first", func() -> void: pass)
		&"cabinet":
			if held != null:
				_offer(&"use", "Put away", put_back)
			else:
				var kind := _cabinet[cabinet_choice]
				_offer(&"use", "Take the %s" % session.catalog[kind].name, func() -> Dictionary: return take("apparatus", kind))
				_offer(&"adjust", "Choose", func(way: int) -> void: cabinet_choice = posmod(cabinet_choice - way, _cabinet.size()))
				if not cabinet_requested.get_connections().is_empty():
					_offer(&"switch", "Open the catalog", func() -> void: cabinet_requested.emit())
		&"sink":
			if held != null and held.is_container() and held.shape not in ["pipette", "filter_paper", "funnel"]:
				if held.liquid_mL() > 0.02 or held.solid_g() > 0.0:
					options[&"use"] = {"text": "Hold to pour it away", "sink": true, "begin": _begin_pour.bind(null), "step": _pour_step,
							"end": _end_pour, "pose": _pour_pose}
				if held.liquid_mL() < _full_mL() - 0.1:
					options[&"switch"] = {"text": "Hold to fill with deionized water", "step": _fill_step, "sink": true}
			elif held != null and held.shape == "pipette" and held.liquid_mL() > 0.02:
				_offer(&"use", "Empty it", func() -> Dictionary:
					var result := session.simulation.dispense(held.id, 0, held.liquid_mL())
					session.refresh(held)
					return result)
		&"hook":
			var on: bool = session.safety.get("ppe", {}).get(spot.value, false)
			_offer(&"use", "Hang it back" if on else "Put on", func() -> Dictionary: return session.wear(spot.value, not on))
		&"eyewash":
			_offer(&"use", "Rinse eyes and skin", _rinse)
		&"extinguisher":
			if held == null:
				_offer(&"use", "Take", _take_extinguisher)
			elif held.kind == "fire_extinguisher":
				_offer(&"switch", "Hang it back", _hang_extinguisher)
		&"hood":
			_offer(&"use", "Close the sash" if stock.sash_open else "Raise the sash", stock.toggle_sash)
			_offer(&"switch", "Fans at full speed", _ventilate)
		&"periodic_table", &"whiteboard":
			if not board_requested.get_connections().is_empty():
				_offer(&"use", "Look at it", func() -> void: board_requested.emit(spot.kind))


## A gas collection tube has to be full to the rim, or air stays in it. The rest is filled to its
## last mark.
func _full_mL() -> float:
	return held.entry.brim_mL if held.shape == "gas_tube" else held.entry.capacity_mL


func _fill_step(seconds: float) -> Dictionary:
	var room_mL := _full_mL() - held.liquid_mL()
	# A narrow neck fills slowly, a wide pan is held right under the tap.
	var speed := TAP_WATER_ML_S * clampf(held.entry.capacity_mL / 250.0, 0.25, 6.0)
	if held.shape != "trough":
		speed = minf(speed, TAP_NARROW_ML_S)
	if room_mL <= 0.01:
		return {"ok": false, "message": "It is full."}
	var result := session.simulation.add_reagent(held.id, "water", minf(speed * seconds, room_mL))
	session.refresh(held)
	flow_at = held.mouth()
	flow_mL_s = speed if result.ok else 0.0
	return result


func _rinse() -> Dictionary:
	var hazard := session.nearest_hazard(["splash", "broken_glassware"], player.global_position, INF)
	if hazard.is_empty():
		return {"ok": true, "message": "The eyewash works. There is nothing to rinse off now."}
	return session.respond(hazard.id, "eyewash")


func _ventilate() -> Dictionary:
	var hazard := session.nearest_hazard(["toxic_gas", "thermal_runaway"], player.global_position, INF)
	if hazard.is_empty():
		return {"ok": true, "message": "The air is clear."}
	return session.respond(hazard.id, "ventilate")


func _take_extinguisher() -> void:
	var item := LabItem.new()
	item.name = "extinguisher"
	session.add_child(item)
	item.setup("fire_extinguisher", session.catalog["fire_extinguisher"])
	stock.set_extinguisher_here(false)
	_hold(item, true)


func _hang_extinguisher() -> void:
	var item := held
	_stop()
	_release()
	item.queue_free()
	stock.set_extinguisher_here(true)


func _spray() -> Dictionary:
	var at := aim if aim != Vector3.INF else player.camera.global_transform * Vector3(0.0, 0.0, -2.0)
	var hazard := session.nearest_hazard(["fire"], at, 1.0)
	_cloud.set_light(session.room.light_at(at))
	_cloud.spray(held.place_of("nozzle"), at)
	if hazard.is_empty():
		return {"ok": true, "message": "Point it at the base of a fire."}
	return session.respond(hazard.id, "extinguisher")


## Passes on a message, if there is one, and returns the result.
func _say(result: Dictionary) -> Dictionary:
	var text: String = result.get("message", "")
	if text != "":
		message.emit(text)
	return result
