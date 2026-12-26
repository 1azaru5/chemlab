class_name LabDriver
extends RefCounted
## Plays the lab with simulated keys and mouse movements, for the tests in this folder.

var tree: SceneTree
var lab: LabGame
var failures := 0
var shots := ""                 # folder for pictures, or empty


func _init(new_tree: SceneTree) -> void:
	tree = new_tree
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--shots="):
			shots = argument.trim_prefix("--shots=")


func check(right: bool, what: String) -> bool:
	if not right:
		failures += 1
		printerr("FAILED: ", what)
	return right


func finish() -> void:
	print("%s failures" % failures if failures > 0 else "all checks passed")
	lab.queue_free()
	await tree.process_frame
	await tree.process_frame
	tree.quit(1 if failures > 0 else 0)


## Loads the lab and starts a Session.
func open(guided: String = "", seed_of: int = 7) -> void:
	lab = (load("res://lab/lab.tscn") as PackedScene).instantiate() as LabGame
	lab.start_at_once = false
	tree.root.add_child(lab)
	while not lab.is_prepared:
		await tree.process_frame
	lab.hand.message.connect(func(text: String) -> void: print("  message: ", text))
	lab.session.event_happened.connect(func(event: Dictionary) -> void:
		if event.type in ["broke", "hazard_raised", "score_changed", "session_ended", "overflow", "step_done", "ignited"]:
			print("  event: ", event.type, " ", event.text))
	check(lab.start_session({"seed": seed_of, "guided": guided, "ambient_C": 25.0, "pressure_kPa": 101.325}).ok, "the Session starts")
	await wait(0.3)


func wait(seconds: float) -> void:
	for i: int in ceili(seconds * 60.0):
		await tree.physics_frame


func until(condition: Callable, seconds: float) -> bool:
	for i: int in ceili(seconds * 60.0):
		if condition.call():
			return true
		await tree.physics_frame
	return condition.call()


func send(action: StringName, pressed: bool) -> void:
	var event := InputMap.action_get_events(action)[0].duplicate() as InputEvent
	event.set("pressed", pressed)
	Input.parse_input_event(event)


func tap(action: StringName) -> void:
	send(action, true)
	await wait(0.05)
	send(action, false)
	await wait(0.1)


func mouse(pixels: Vector2) -> void:
	var event := InputEventMouseMotion.new()
	event.relative = pixels
	Input.parse_input_event(event)


## Turns the head with the mouse until the crosshair is on a point.
func aim_at(point: Vector3) -> void:
	var player := lab.player
	for i: int in 40:
		var way := point - player.camera.global_position
		var yaw := atan2(-way.x, -way.z)
		var pitch := atan2(way.y, Vector2(way.x, way.z).length())
		var off := Vector2(wrapf(player.yaw - yaw, -PI, PI), player.pitch - pitch)
		if off.length() < 0.0012:
			break
		mouse((off / LabPlayer.TURN_PER_PIXEL).limit_length(120.0))
		await tree.physics_frame
	await wait(0.1)


func walk_to(x: float, z: float) -> void:
	var player := lab.player
	var goal := Vector3(x, 0.0, z)
	send(&"move_forward", true)
	var arrived := false
	for i: int in 900:
		var way := goal - player.global_position
		way.y = 0.0
		if way.length() < 0.08:
			arrived = true
			break
		var off := wrapf(player.yaw - atan2(-way.x, -way.z), -PI, PI)
		mouse(Vector2(clampf(off / LabPlayer.TURN_PER_PIXEL, -150.0, 150.0), 0.0))
		await tree.physics_frame
	send(&"move_forward", false)
	await wait(0.25)
	check(arrived, "walk to %.2f, %.2f, stopped at %s" % [x, z, player.global_position])


## Looks at an item, near its top unless said otherwise.
func look(item: Node3D, up: float = -1.0) -> void:
	var height := (item as LabItem).height * 0.6 if item is LabItem and up < 0.0 else maxf(up, 0.0)
	if item is LabItem and (item as LabItem).is_inverted():
		height = -0.3
	var top := Vector3(0.0, height, 0.0)
	await aim_at(item.global_transform * top if item is LabItem and (item as LabItem).is_probe() else item.global_position + top)
	check(lab.hand.target == item, "the crosshair is on %s, not on %s" % [item.name, lab.hand.target])


## Takes something new, as a screen would, and puts it down where the crosshair points.
func bring(what: String, id: String, to: Vector3) -> LabItem:
	var result := lab.hand.take(what, id)
	if not check(result.ok, "take %s: %s" % [id, result.message]):
		return null
	await wait(0.15)
	return await set_down(to)


func set_down(to: Vector3) -> LabItem:
	var item := lab.hand.held
	await aim_at(to)
	await tap(&"use")
	check(lab.hand.held == null and item.host == null or item.slot != "" , "%s is put down (%s)" % [item.name, lab.prompt.message()])
	return item


## Puts what is held into or onto another item.
func put_into(target: LabItem, up: float = -1.0) -> void:
	var item := lab.hand.held
	await look(target, up)
	await tap(&"use")
	check(lab.hand.held == null and item.slot != "", "%s goes to %s (%s)" % [item.name, target.name, lab.prompt.message()])


func pick_up(item: LabItem, up: float = -1.0) -> void:
	await look(item, up)
	await tap(&"use")
	check(lab.hand.held == item, "%s is in the hand (%s)" % [item.name, lab.prompt.message()])


## Holds the button and moves the mouse until a condition holds. `pull` tilts further, in pixels.
func pour_until(done: Callable, pull: float = 0.0, seconds: float = 30.0) -> void:
	send(&"use", true)
	await wait(0.22)
	mouse(Vector2(0.0, pull))
	var reached := await until(done, seconds)
	send(&"use", false)
	await wait(0.15)
	check(reached, "pouring reaches its end (%s)" % lab.prompt.message())


func picture(title: String) -> void:
	if shots == "":
		return
	await wait(0.3)
	await RenderingServer.frame_post_draw
	tree.root.get_texture().get_image().save_png(shots.path_join(title + ".png"))
	print("  picture ", title)
