class_name Placement
extends RefCounted
## Where things can stand: free places on a surface, and the slots of other Apparatus.

const SLOPE := 0.9                 # a surface is flat enough above this
const GAP_M := 0.006
const IMMERSION_M := 0.03          # of the gas collection tube in the trough, as in the library


## The slot of `on` that would take `item`, or "" if there is none. `aim` picks between several.
static func slot_for(session: LabSession, item: LabItem, on: LabItem, aim: Vector3) -> String:
	if on == null or on.broken or on == item:
		return ""
	if on.meter != null:
		return "rest" if item == on else ""
	if on == item.meter:
		return "rest"
	match on.shape:
		"balance":
			return "pan" if on.guests.is_empty() and item.radius < 0.11 and not item.is_heater() and item.meter == null and not item.lies_down() else ""
		"hot_plate":
			return "plate" if on.guests.is_empty() and _stands(item) else ""
		"tripod":
			if item.shape == "bunsen_burner":
				return "base" if on.guest_in("base") == null else ""
			return "support" if on.guest_in("support") == null and _stands(item) else ""
		"burette_stand":
			if item.shape == "burette":
				return "burette" if on.guest_in("burette") == null else ""
			var room_below := on.view.attachment("burette").position.y - on.view.attachment("flask").position.y
			return "flask" if on.guest_in("flask") == null and _stands(item) and (item.height < room_below + 0.002 or on.guest_in("burette") == null) else ""
		"test_tube_rack":
			return _nearest_hole(on, aim) if item.shape in ["test_tube", "gas_tube"] else ""
		"drying_oven":
			return _oven_place(on, item, aim) if on.door > 0.5 and _bakes(item) else ""
		"trough":
			if item.is_probe():
				return "probe" if on.guest_in("probe") == null else ""
			return "trough" if item.shape == "gas_tube" and on.guest_in("trough") == null else ""
		"funnel":
			return "paper" if item.shape == "filter_paper" and on.guest_in("paper") == null else ""
	if on.is_container() and not on.is_inverted():
		if item.is_probe():
			return "probe" if on.shape not in ["pipette", "burette", "filter_paper"] else ""
		if item.shape == "funnel":
			return "neck" if on.guests.is_empty() and on.shape in ["beaker", "erlenmeyer", "cylinder", "calorimeter"] else ""
		if item.shape == "stopper_tube":
			return "gas" if on.guests.is_empty() and on.shape == "erlenmeyer" else ""
	return ""


## The pose of `item` in a slot of `on`.
static func pose_in(session: LabSession, item: LabItem, on: LabItem, slot: String) -> Transform3D:
	var base := on.global_transform.orthonormalized()
	match slot:
		"rest":
			return base * Transform3D(Basis.IDENTITY, Vector3(0.128, 0.0, 0.0))
		"probe":
			return _probe_pose(item, on, base)
		"neck":
			# A stem that is too long for the Container stands on its bottom, against the wall.
			var wide := on.mouth_radius()
			var side := maxf(wide - 0.004, 0.0) if wide > 0.02 else 0.0
			var bottom := on.view.attachment("liquid").position.y
			var cone_rest := on.view.attachment("mouth").position.y - (0.15 + (wide - 0.0038) / 0.577)
			return base * Transform3D(Basis.IDENTITY, Vector3(side, maxf(cone_rest, bottom + 0.003), 0.0))
		"gas":
			var tube := collector_near(session, on)
			var turn := base.basis
			if tube != null:
				var there := tube.global_position - on.global_position
				turn = Basis(Vector3.UP, atan2(-there.z, there.x))
			return Transform3D(turn, on.mouth())
		"trough":
			var surface := on.view.surface_point().y
			var turned := base.basis * Basis(Vector3.BACK, PI)
			return Transform3D(turned, Vector3(base.origin.x, surface - IMMERSION_M + item.view.attachment("mouth").position.y, base.origin.z))
		"base":
			return base
	if slot.begins_with("oven_"):
		var parts := slot.split("_")
		var shelf := on.view.attachment("shelf" if parts[1] == "upper" else "shelf_lower").position
		return base * Transform3D(Basis.IDENTITY, shelf + Vector3((int(parts[2]) - 1) * 0.15, 0.0, 0.04))
	return base * Transform3D(Basis.IDENTITY, on.view.attachment(slot).position)


## Laid down, with its long side along the X axis of `pose` and its scale up.
static func lying(item: LabItem, pose: Transform3D) -> Transform3D:
	var thick := maxf(item.bounds.end.z, 0.005) if item.shape != "stopper_tube" else 0.013
	var basis := pose.basis.orthonormalized() * Basis(Vector3.BACK, PI / 2.0)
	if item.shape == "stopper_tube":
		basis = pose.basis.orthonormalized() * Basis(Vector3.RIGHT, -PI / 2.0)
	return Transform3D(basis, pose.origin + pose.basis.x * item.height * 0.5 + Vector3(0.0, thick, 0.0))


## Looks for room for `item` around `point` on a flat surface. `facing` is the direction to the
## student. Returns {ok, pose, message}.
static func on_surface(session: LabSession, item: LabItem, point: Vector3, normal: Vector3, facing: Vector3) -> Dictionary:
	if normal.y < SLOPE:
		return {"ok": false, "message": ""}
	if item.meter != null:
		return {"ok": false, "message": "The electrode goes into a Container or back to its meter."}
	var turn := Basis(Vector3.UP, atan2(facing.x, facing.z))
	var lies := item.lies_down()
	if lies and item.liquid_mL() > LabItem.RUNS_OUT_ML:
		return {"ok": false, "message": "It would run out. Empty it first, or put it where it can stand."}
	var half := Vector2(item.height * 0.5, 0.02) if lies else Vector2(item.bounds.size.x, item.bounds.size.z) * 0.5
	var at := point
	# Move aside from neighbours, a few steps at most.
	for step: int in 4:
		var push := Vector3.ZERO
		for other: LabItem in _neighbours(session, item):
			if absf(other.global_position.y - at.y) > 0.25:
				continue
			var away := at - other.global_position
			away.y = 0.0
			var needed := _reach(item, half, lies) + _half_width(other) + GAP_M
			if away.length() < needed:
				push += (away.normalized() if away.length() > 0.001 else turn.x) * (needed - away.length())
		if push.length() < 0.001:
			break
		at += push
	if Vector2(at.x - point.x, at.z - point.z).length() > 0.25:
		return {"ok": false, "message": "There is no room here."}
	var space := session.get_world_3d().direct_space_state
	# Solid ground under all four corners.
	for corner: Vector2 in [Vector2(-1, -1), Vector2(1, -1), Vector2(-1, 1), Vector2(1, 1)]:
		var spot := at + turn * Vector3(corner.x * half.x * 0.8, 0.0, corner.y * half.y * 0.8)
		var ray := PhysicsRayQueryParameters3D.create(spot + Vector3.UP * 0.02, spot + Vector3.DOWN * 0.02, 1)
		if space.intersect_ray(ray).is_empty():
			return {"ok": false, "message": "It would fall off the edge."}
	# Nothing of the room, such as a shelf, in the way.
	var tall := 0.03 if lies else item.height
	var box := BoxShape3D.new()
	box.size = Vector3(half.x * 2.0, maxf(tall - 0.01, 0.01), half.y * 2.0) * 0.98
	var query := PhysicsShapeQueryParameters3D.new()
	query.shape = box
	query.transform = Transform3D(turn, at + Vector3(0.0, tall * 0.5 + 0.006, 0.0))
	query.collision_mask = 1
	if not space.intersect_shape(query, 1).is_empty():
		return {"ok": false, "message": "There is no room here."}
	for other: LabItem in _neighbours(session, item):
		if absf(other.global_position.y - at.y) < 0.25:
			var away := Vector2(at.x - other.global_position.x, at.z - other.global_position.z).length()
			if away < _reach(item, half, lies) + _half_width(other) - 0.004:
				return {"ok": false, "message": "There is no room here."}
	var pose := Transform3D(turn, at)
	return {"ok": true, "pose": lying(item, pose) if lies else pose, "message": ""}


## The tripod that stands over this point of the bench, or null.
static func tripod_over(session: LabSession, point: Vector3) -> LabItem:
	for id: int in session.items:
		var item := session.items[id]
		if item.shape == "tripod" and not item.held and absf(item.global_position.y - point.y) < 0.03:
			if Vector2(point.x - item.global_position.x, point.z - item.global_position.z).length() < item.radius:
				return item
	return null


## The upside-down gas tube nearest to a flask, not more than arm's length away.
static func collector_near(session: LabSession, flask: LabItem) -> LabItem:
	var best: LabItem = null
	var nearest := 0.7
	for id: int in session.items:
		var item := session.items[id]
		if item.shape == "gas_tube" and item.slot == "trough" and not item.broken:
			var distance := Vector2(item.global_position.x - flask.global_position.x, item.global_position.z - flask.global_position.z).length()
			if distance < nearest:
				nearest = distance
				best = item
	return best


## Next to the trough's short side, where the delivery tube ends below the middle of the trough.
static func beside_trough(flask: LabItem, trough: LabItem) -> Transform3D:
	var base := trough.global_transform.orthonormalized()
	var side := 1.0 if (base.affine_inverse() * flask.global_position).x >= 0.0 else -1.0
	return Transform3D(flask.global_basis.orthonormalized(), base * Vector3(side * maxf(0.196, 0.158 + flask.radius), 0.0, 0.0))


static func _neighbours(session: LabSession, item: LabItem) -> Array[LabItem]:
	var found: Array[LabItem] = []
	for id: int in session.items:
		var other := session.items[id]
		if other != item and not other.held and other.host == null and not other.broken:
			found.append(other)
	for id: String in session.bottles:
		var other := session.bottles[id]
		if other != item and not other.held and other.host == null:
			found.append(other)
	return found


static func _half_width(item: LabItem) -> float:
	return 0.02 if item.lies_down() else item.radius


static func _reach(item: LabItem, half: Vector2, lies: bool) -> float:
	return 0.02 if lies else item.radius if item.is_container() or item.is_bottle() else maxf(half.x, half.y)


static func _stands(item: LabItem) -> bool:
	return item.is_container() and not item.lies_down() and item.shape not in ["trough", "filter_paper", "weighing_boat"]


static func _bakes(item: LabItem) -> bool:
	return item.is_container() and not item.lies_down() and item.radius < 0.09


static func _nearest_hole(rack: LabItem, aim: Vector3) -> String:
	var best := ""
	var nearest := INF
	for i: int in range(1, 13):
		var hole := "place_%d" % i
		if rack.guest_in(hole) != null or rack.view.attachment(hole) == null:
			continue
		var distance := rack.place_of(hole).distance_to(aim)
		if distance < nearest:
			nearest = distance
			best = hole
	return best


static func _oven_place(oven: LabItem, item: LabItem, aim: Vector3) -> String:
	var local := oven.global_transform.affine_inverse() * aim
	var upper := local.y > 0.25
	var best := ""
	var nearest := INF
	for i: int in 3:
		var slot := "oven_%s_%d" % ["upper" if upper else "lower", i]
		var distance := absf(local.x - (i - 1) * 0.15)
		if oven.guest_in(slot) == null and distance < nearest and item.height < 0.25:
			nearest = distance
			best = slot
	return best


static func _probe_pose(item: LabItem, on: LabItem, base: Transform3D) -> Transform3D:
	if on.shape == "calorimeter":
		return base * Transform3D(Basis.IDENTITY, on.view.attachment("probe").position + Vector3(0.0, 0.006, 0.0))
	var bottom := on.view.attachment("liquid").position.y + 0.006
	if on.shape == "trough":
		# In a corner at the back, clear of the gas tube and of the delivery tube.
		var back := on.bounds.position.z + 0.006 + item.radius
		var tall := on.view.attachment("mouth").position.y - bottom
		return base * Transform3D(Basis(Vector3.RIGHT, -atan2(0.02, tall)), Vector3(on.bounds.position.x * 0.6, bottom, back + 0.02))
	var top := on.view.attachment("mouth").position.y
	var rim := maxf(on.mouth_radius() - item.radius - 0.002, 0.0)
	if on.guest_in("probe") != null:
		rim = -rim
	# It leans against the rim, with its tip on the other side of the bottom.
	var foot := -rim * 0.5
	var lean := atan2(rim - foot, top - bottom)
	return base * Transform3D(Basis(Vector3.BACK, -lean), Vector3(foot, bottom, 0.0))
