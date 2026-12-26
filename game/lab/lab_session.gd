class_name LabSession
extends Node3D
## Owns the LabSimulation of the running Session. It steps the simulation once per frame, gives
## each ApparatusView its state when that has changed, and keeps track of what stands on what.
## The hand and the screens act on the lab through the functions here.

signal started(options: Dictionary)
signal ended
## Everything LabSimulation.take_events() returns, one by one.
signal event_happened(event: Dictionary)
signal item_added(item: LabItem)
signal item_removed(item: LabItem)
signal item_changed(item: LabItem)
## Something was put down, put into something else, dropped or knocked over. `speed` is that of a
## fall in m/s, 0 when it was put there by hand.
signal landed(item: LabItem, speed: float)
## The Safety Score, the protective equipment or the active Hazards may have changed.
signal safety_changed(safety: Dictionary)
## Somebody answered a Hazard. `result` is that of LabSimulation.respond().
signal responded(hazard: int, action: String, result: Dictionary)
## Something was written into the Lab Notebook, or a new Session emptied it.
signal notebook_changed

const DATA := "res://data"
const DISPLAY_S := 0.2
const VIEWS_PER_FRAME := 2
## Longest step after a stall, so that a hiccup does not skip simulated minutes at 60x.
const LONGEST_FRAME_S := 0.25
## Fixed Apparatus and where it stands.
const FIXED: Dictionary[String, StringName] = {"drying_oven": &"oven_place", "balance": &"balance_place"}

var simulation := LabSimulation.new()
var room: LabRoom
var items: Dictionary[int, LabItem] = {}          # by id
var bottles: Dictionary[String, LabItem] = {}     # Reagent bottles that are off the shelf, by id
var spills: Array[LabSpill] = []
var catalog: Dictionary[String, Dictionary] = {}  # Apparatus by id
var reagents: Dictionary[String, Dictionary] = {}
var safety: Dictionary = {}
## What the student wrote, oldest first: time, label, value (as written) and unit, or time and note.
var notebook: Array[Dictionary] = []
## What stands on the lines of the Lab Notebook but is not written down yet.
var notebook_draft: Dictionary[String, String] = {}
var running := false
var loaded := false
## Whether something has changed on screen since the last look at it (see FrameSaver).
var changed := false

var _until_display := 0.0
var _safety_old := false
var _turn := 0
var _stepped_at := 0.0
var _waited := false


## Reads every file in res://data. Returns "" or what is wrong.
func load_data() -> String:
	var files: Dictionary = {}
	_read_folder(DATA, "", files)
	var problem := simulation.load_data(files)
	loaded = problem == ""
	if loaded:
		for one: Dictionary in simulation.apparatus():
			catalog[one.id] = one
		for one: Dictionary in simulation.reagents():
			reagents[one.id] = one
	return problem


## Options as in LabSimulation.start_session. Clears the lab first.
func start(options: Dictionary) -> Dictionary:
	for id: int in items.keys():
		_forget(items[id])
	for id: String in bottles.keys():
		_forget(bottles[id])
	for spill: LabSpill in spills:
		spill.queue_free()
	spills.clear()
	var result := simulation.start_session(options)
	running = result.get("ok", false)
	if not running:
		return result
	notebook.clear()
	notebook_draft.clear()
	notebook_changed.emit()
	for kind: String in FIXED:
		for marker: Marker3D in room.places(FIXED[kind]):
			var item := add_apparatus(kind)
			item.fixed = true
			put_down(item, marker.global_transform)
	var barometer := add_apparatus("barometer")
	barometer.fixed = true
	var place := room.places(&"balance_place")[0].global_transform
	put_down(barometer, place.translated_local(Vector3(0.27, 0.55, -0.36)))
	_safety_old = true
	started.emit(options)
	return result


## Ends the Session where it is. Nothing moves until the next start().
func stop() -> void:
	running = false


## Runs time at 1, 10 or 60 times its true speed.
## Not faster while a Hazard is going on, or it would grow faster than anyone can answer it.
func set_time_scale(factor: int) -> Dictionary:
	if factor > 1:
		for hazard: Dictionary in simulation.safety().active:
			if hazard.kind != "broken_glassware":
				return _refused("Deal with the Hazard first. Until then time runs at its true speed.")
	return simulation.set_time_scale(factor)


func _process(delta: float) -> void:
	if not running:
		return
	simulation.advance(minf(delta, LONGEST_FRAME_S))
	for event: Dictionary in simulation.take_events():
		_on_event(event)
	_until_display -= delta
	# One thing at a time, and not in the same frame as a step, unless the frames are so long that
	# every one has a step.
	var now := simulation.clock()
	if now == _stepped_at or _waited:
		_waited = false
		if _safety_old:
			_safety_old = false
			safety = simulation.safety()
			safety_changed.emit(safety)
		elif _until_display <= 0.0:
			_until_display = DISPLAY_S
			_show_displays()
		else:
			_refresh_some()
	else:
		_waited = true
	_stepped_at = now


## Hands on the states that have changed. The simulation steps ten times a second and may change
## everything at once, so the views take turns over the next few frames.
func _refresh_some() -> void:
	var ids := items.keys()
	var left := VIEWS_PER_FRAME
	for i: int in ids.size():
		_turn = (_turn + 1) % ids.size()
		var item := items[ids[_turn]]
		var revision := simulation.revision(item.id)
		if revision == item.revision:
			continue
		if revision == 0:
			_forget.call_deferred(item)
			continue
		refresh(item)
		left -= 1
		if left == 0:
			return


## Fetches the state of an item now, for example right after an action.
func refresh(item: LabItem) -> void:
	if item == null or item.id == 0 or item.meter != null:
		return
	item.revision = simulation.revision(item.id)
	var state := simulation.state(item.id)
	if state.is_empty():
		return
	if item.shape == "bunsen_burner" and not state.on:
		# `burning` is the heat that still reaches the glass and fades over seconds. The flame
		# itself is gone as soon as the gas is shut off.
		state.burning = 0.0
	item.state = state
	item.broken = state.broken
	item.view.apply_state(state)
	# Warming by a tenth of a degree is a new state, but nobody can see it.
	var look := _look_of(state)
	if look != item.look:
		item.look = look
		changed = true
	item_changed.emit(item)


func _look_of(state: Dictionary) -> int:
	var solid: Dictionary = state.solid
	var sum := hash(Vector4(solid.top_m * 1e4, solid.suspended * 20.0, float(state.stoppered), float(state.broken)).round())
	for layer: Dictionary in state.liquids:
		var color: Color = layer.color
		sum = hash(Vector3i(sum, hash(Vector4(color.r, color.g, color.b, color.a).snappedf(0.02)), roundi(layer.top_m * 1e4)))
	return hash(Vector4(sum, state.flow_mL_per_s, snappedf(state.burning, 0.05), snappedf(state.bubbling + state.boiling, 0.05)))


# ---- Coming and going ----------------------------------------------------------------------


## Takes a new Apparatus from the cabinet. It is nowhere yet: put it in the hand or down.
func add_apparatus(kind: String) -> LabItem:
	var id := simulation.place(kind)
	if id == 0:
		return null
	var item := LabItem.new()
	item.id = id
	item.name = "%s_%d" % [kind, id]
	add_child(item)
	item.setup(kind, catalog[kind])
	if item.shape == "calorimeter":
		item.view.set_part("lid", 0.0)
	items[id] = item
	if kind == "ph_meter":
		var electrode := LabItem.new()
		electrode.name = "electrode_%d" % id
		add_child(electrode)
		electrode.setup_electrode(item)
		var cable := ProbeCable.new()
		add_child(cable)
		cable.setup(item)
	refresh(item)
	item_added.emit(item)
	return item


## Takes a Reagent bottle off the shelf. It has no id, because the shelf never runs out.
func add_bottle(reagent: String) -> LabItem:
	if not reagents.has(reagent):
		return null
	if bottles.has(reagent):
		return bottles[reagent]
	var item := LabItem.new()
	item.name = "bottle_" + reagent
	add_child(item)
	item.setup(LabItem.BOTTLE, catalog[LabItem.BOTTLE])
	item.reagent = reagents[reagent]
	item.title = item.reagent.name
	item.view.set_label(item.reagent.label)
	set_bottle_open(item, false)
	bottles[reagent] = item
	item_added.emit(item)
	return item


## Draws a bottle with or without its stopper.
func set_bottle_open(item: LabItem, open: bool) -> void:
	var color: Color = item.reagent.color
	var state := {"stoppered": not open, "volume_mL": 450.0, "capacity_mL": 500.0, "revision": 1}
	if item.reagent.unit == "g":
		state["liquids"] = []
		state["solid"] = {"mass_g": 400.0, "volume_mL": 400.0, "top_m": ReagentShelf.FILL_M * 0.85, "color": color, "suspended": 0.0}
	else:
		state["liquids"] = [{"volume_mL": 450.0, "top_m": ReagentShelf.FILL_M, "color": color, "cloudiness": 0.0}]
		state["solid"] = {}
	item.view.apply_state(state)


## Puts an Apparatus back into the cabinet, or a bottle back on its shelf. Contents go to waste.
func put_away(item: LabItem) -> Dictionary:
	if item.meter != null:
		item = item.meter
	if item.fixed:
		return _refused("It stays where it is.")
	if item.broken:
		return _refused("Sweep up the broken glass instead.")
	if not item.guests.is_empty():
		return _refused("Take the %s away first." % item.guests[-1].title)
	if item.electrode != null and item.electrode.host != null:
		return _refused("Take the electrode out first.")
	if item.id != 0:
		var result := simulation.remove(item.id)
		if not result.ok:
			return result
	_leave_host(item)
	_forget(item)
	return {"ok": true, "message": ""}


func _forget(item: LabItem) -> void:
	if item == null or item.is_queued_for_deletion():
		return
	_leave_host(item)
	for guest: LabItem in item.guests.duplicate():
		guest.host = null
		guest.slot = ""
	if item.electrode != null:
		_leave_host(item.electrode)
		item.electrode.queue_free()
	if item.id != 0:
		items.erase(item.id)
	else:
		bottles.erase(item.reagent.get("id", ""))
	changed = true
	item_removed.emit(item)
	item.queue_free()


# ---- Putting down and taking up -----------------------------------------------------------


## Puts something on a free surface. It is not checked again whether there is room.
func put_down(item: LabItem, pose: Transform3D) -> Dictionary:
	if item.meter != null:
		return attach(item, item.meter, "rest")
	item.set_pose(pose)
	if item.electrode != null and item.electrode.host == null and not item.electrode.held:
		attach(item.electrode, item, "rest")
	_settled(item)
	return {"ok": true, "message": ""}


## Puts something on or into another Apparatus. Refused things stay where they are.
func attach(item: LabItem, to: LabItem, slot: String) -> Dictionary:
	var result := {"ok": true, "message": ""}
	match slot:
		"probe":
			result = simulation.insert_probe(item.id, to.id)
		"rest":
			# The electrode stands beside its meter and moves with it, so it is no guest.
			_leave_host(item)
			item.set_pose(Placement.pose_in(self, item, to, slot))
			_settled(item)
			return result
		"neck":
			result = simulation.set_drain(item.id, to.id)
		"paper":
			result = simulation.fit_filter_paper(item.id, to.id)
		"gas":
			var tube := Placement.collector_near(self, to)
			if tube == null:
				return _refused("Fill a gas collection tube with water and turn it upside down in the water trough first.")
			result = simulation.connect_gas(to.id, tube.id)
			if result.ok:
				# The delivery tube has one shape, so the flask moves right up to the trough.
				to.set_pose(Placement.beside_trough(to, tube.host))
				to.update_light(room)
				_tell_position(to)
		_:
			if item.id != 0:
				result = simulation.place_on(item.id, to.id)
	if not result.ok:
		return result
	item.host = to
	item.slot = slot
	to.guests.append(item)
	item.set_pose(Placement.pose_in(self, item, to, slot))
	_settled(item)
	refresh(to)
	return result


## Takes something away from where it stands, so that the hand can hold it.
func detach(item: LabItem) -> Dictionary:
	if item.fixed:
		return _refused("It stays where it is.")
	if not item.guests.is_empty():
		return _refused("Take the %s away first." % item.guests[-1].title)
	if item.electrode != null and item.electrode.host != null:
		return _refused("Take the electrode out first.")
	var result := {"ok": true, "message": ""}
	for other: int in items:
		# A burette that still runs would run onto the bench.
		if items[other].shape == "burette" and items[other].state.get("flow_mL_per_s", 0.0) > 0.0:
			if other == item.id or receiver_of(items[other]) == item:
				simulation.set_flow(other, 0, 0.0)
	if item.host != null:
		match item.slot:
			"probe":
				result = simulation.insert_probe(item.id, 0)
			"neck":
				result = simulation.set_drain(item.id, 0)
			"paper":
				result = simulation.fit_filter_paper(item.id, 0)
			"gas":
				result = simulation.connect_gas(item.host.id, 0)
			_:
				if item.id != 0:
					result = simulation.place_on(item.id, 0)
	if not result.ok:
		return result
	var before := item.host
	_leave_host(item)
	refresh(before)
	refresh(item)
	_update_tips()
	return result


## Tells the simulation where something is. Needed before pouring from the hand as well.
func tell_position(item: LabItem) -> void:
	_tell_position(item)


func _leave_host(item: LabItem) -> void:
	if item.host != null and is_instance_valid(item.host):
		item.host.guests.erase(item)
	item.host = null
	item.slot = ""


func _settled(item: LabItem) -> void:
	item.held = false
	item.set_reachable(true)
	if item.view != null:
		item.view.set_height_above(0.0)
	item.update_light(room)
	_tell_position(item)
	refresh(item)
	_update_tips()
	changed = true
	landed.emit(item, 0.0)


func _tell_position(item: LabItem) -> void:
	if item.id != 0 and item.meter == null:
		# The hood's box begins exactly at its work surface, so ask a little above it.
		simulation.set_position(item.id, item.global_position, room.is_in_fume_hood(item.global_position + Vector3.UP * 0.01))


## Where drops from burettes and funnels land, and how high a flame may reach.
func _update_tips() -> void:
	for id: int in items:
		var item := items[id]
		if item.broken:
			continue
		if item.shape == "burette":
			var below := receiver_of(item)
			item.view.set_fall(item.global_position.y - below.view.surface_point().y if below != null else 0.15)
		elif item.shape == "funnel" and item.slot == "neck":
			item.view.set_fall(item.global_position.y - item.host.view.surface_point().y)
		elif item.shape == "bunsen_burner":
			item.view.set_flame_ceiling(0.055 if item.host != null and item.host.shape == "tripod" else 10.0)


## The Container under a burette's tip, or null.
func receiver_of(burette: LabItem) -> LabItem:
	var tip := burette.global_position
	if burette.host == null or burette.held:
		return null
	for id: int in items:
		var item := items[id]
		if item == burette or not item.is_container() or item.broken or item.held or item.is_inverted():
			continue
		if item.slot == "paper" or item.shape in ["pipette", "burette"]:
			continue
		var top := item.mouth()
		if top.y <= tip.y + 0.004 and Vector2(top.x - tip.x, top.z - tip.z).length() < item.mouth_radius():
			return item
	return null


# ---- Burettes ------------------------------------------------------------------------------


## Turns a burette's stopcock, 0 closed to 1 fully open. The flow grows with the square of it, so
## that single drops are easy to set.
func turn_stopcock(burette: LabItem, opening: float) -> Dictionary:
	var full: float = burette.entry.get("full_flow_mL_per_s", 0.0)
	var below := receiver_of(burette)
	var flow := full * opening * opening
	var result := simulation.set_flow(burette.id, below.id if below != null else 0, flow)
	refresh(burette)
	return result


## Lets one drop fall into what stands below, or into the waste if nothing does.
func release_drop(burette: LabItem) -> Dictionary:
	var below := receiver_of(burette)
	var result := simulation.release_drop(burette.id, below.id if below != null else 0)
	if result.ok:
		burette.view.drip()
		refresh(burette)
		if below != null:
			below.view.disturb(0.3)
			refresh(below)
	return result


# ---- Actions with more than one step ------------------------------------------------------


## Lets something fall from `pose` onto the surface at `floor_y`. Glass breaks if it is fast enough.
func fall(item: LabItem, floor_y: float) -> Dictionary:
	var fallen := maxf(item.global_position.y - floor_y, 0.0)
	var pose := item.global_transform
	pose.origin.y = floor_y
	item.held = false
	put_down(item, pose)
	var speed := sqrt(2.0 * 9.81 * fallen)
	landed.emit(item, speed)
	if item.id == 0 or item.meter != null:
		return {"ok": true, "broke": false}
	return simulation.drop(item.id, speed)


## Knocks over a standing Apparatus. The rim of a falling rod hits at sqrt(3 g h).
func knock(item: LabItem) -> bool:
	if item.fixed or item.broken or item.id == 0:
		return false
	var speed := sqrt(3.0 * 9.81 * item.height)
	var result := simulation.drop(item.id, speed)
	landed.emit(item, speed)
	item.view.disturb(1.0)
	return result.get("broke", false)


## Answers an active Hazard, see LabSimulation.respond().
func respond(hazard: int, action: String) -> Dictionary:
	_safety_old = true
	var result := simulation.respond(hazard, action)
	responded.emit(hazard, action, result)
	return result


func wear(item: String, on: bool) -> Dictionary:
	_safety_old = true
	return simulation.wear(item, on)


## The active Hazard of one of these kinds that is nearest to a point, or an empty Dictionary.
func nearest_hazard(kinds: Array[String], from: Vector3, reach: float) -> Dictionary:
	var best: Dictionary = {}
	var nearest := reach
	for hazard: Dictionary in safety.get("active", []):
		if hazard.kind in kinds and String(hazard.get("answering", "")) == "":
			var distance := from.distance_to(hazard.position)
			if distance <= nearest:
				nearest = distance
				best = hazard
	return best


## Sweeps up broken glass or wipes up a spill.
func clean_up(apparatus: int) -> Dictionary:
	for hazard: Dictionary in safety.get("active", []):
		if hazard.apparatus == apparatus and hazard.kind in ["broken_glassware", "splash", "toxic_gas"]:
			return respond(hazard.id, "clean_up")
	if items.has(apparatus) and items[apparatus].broken:
		return simulation.remove(apparatus)
	return {"ok": true, "message": "It is wiped up."}


## Writes what an instrument shows into the Lab Notebook's list of readings.
func record_instrument(item: LabItem) -> Dictionary:
	var reading := simulation.read(item.id)
	if not reading.ok or not (reading.text as String).is_valid_float():
		return _refused("There is no reading to write down.")
	var result := write_reading(_what_is_read(item), reading.text, reading.unit)
	result["text"] = ("%s %s" % [reading.text, reading.unit]).strip_edges()
	return result


## Writes a reading into the Lab Notebook. `value` is a number as the student or a display wrote it.
func write_reading(label: String, value: String, unit: String) -> Dictionary:
	if not value.is_valid_float():
		return _refused("Write down a number.")
	var result := simulation.record_reading(label, value.to_float(), unit, value)
	if result.ok:
		notebook.append({"time": simulation.clock(), "label": label, "value": value, "unit": unit})
		notebook_changed.emit()
	return result


func write_note(text: String) -> Dictionary:
	var result := simulation.write_note(text)
	if result.ok:
		notebook.append({"time": simulation.clock(), "note": text})
		notebook_changed.emit()
	return result


## The instrument and what it measures, so that the student can tell the readings apart later.
func _what_is_read(item: LabItem) -> String:
	var title := item.title.left(1).to_upper() + item.title.substr(1)
	if item.shape == "balance":
		var on_pan := item.guests.filter(func(guest: LabItem) -> bool: return guest.slot == "pan")
		return title if on_pan.is_empty() else "%s, %s" % [title, on_pan[0].title]
	var probe := item.electrode if item.electrode != null else item
	return title if probe.host == null or not probe.host.is_container() else "%s, %s" % [title, probe.host.title]


# ---- What happens by itself ----------------------------------------------------------------


func _on_event(event: Dictionary) -> void:
	changed = true
	var item: LabItem = items.get(int(event.get("apparatus", 0)))
	match event.type:
		"broke":
			if item != null:
				_on_broke(item)
		"overflow":
			if item != null:
				_spill(item, event.get("volume_mL", 1.0))
		"hazard_raised":
			_safety_old = true
			if item != null and event.get("kind", "") == "splash" and not item.broken:
				item.view.splash()
		"hazard_cleared":
			_safety_old = true
			for spill: LabSpill in spills.duplicate():
				if spill.apparatus == int(event.get("apparatus", 0)):
					wipe(spill)
		"score_changed":
			_safety_old = true
		"session_ended":
			_safety_old = true
	event_happened.emit(event)
	if event.type == "session_ended":
		running = false
		safety = simulation.safety()
		safety_changed.emit(safety)
		ended.emit()


func _on_broke(item: LabItem) -> void:
	var volume := item.liquid_mL()
	var pour_color := item.view.pour_color()
	var cloud := item.view.pour_cloud()
	var guests := item.guests.duplicate()
	var at := item.global_position
	if item.host != null:
		# The pieces fall down onto whatever surface is below.
		at.y = surface_below(at + Vector3(0.0, 0.02, 0.0))
		_leave_host(item)
	item.set_pose(Transform3D(Basis.IDENTITY, at))
	item.shatter()
	refresh(item)
	_tell_position(item)
	for guest: LabItem in guests:
		_leave_host(guest)
		if guest.meter != null:
			attach(guest, guest.meter, "rest")
		else:
			put_down(guest, Placement.lying(guest, Transform3D(Basis.IDENTITY, at + Vector3(0.1, 0.0, 0.05))))
	if volume > 0.5:
		_add_spill(item.id, at, volume, pour_color, cloud)


func _spill(item: LabItem, volume_mL: float) -> void:
	var at := item.global_position
	at.y = surface_below(at + Vector3(0.0, 0.02, 0.0))
	_add_spill(item.id, at, volume_mL, item.view.pour_color(), item.view.pour_cloud())


func _add_spill(apparatus: int, at: Vector3, volume_mL: float, color: Color, cloud: Color) -> void:
	for spill: LabSpill in spills:
		if spill.apparatus == apparatus and spill.global_position.distance_to(at) < 0.3:
			spill.add(volume_mL, color, cloud)
			return
	var spill := LabSpill.new()
	spill.apparatus = apparatus
	add_child(spill)
	spill.global_position = at
	spill.add(volume_mL, color, cloud)
	spill.puddle.set_light(room.light_at(at))
	spills.append(spill)


func wipe(spill: LabSpill) -> void:
	spills.erase(spill)
	spill.queue_free()
	changed = true


## Height of the nearest surface of the room below a point.
func surface_below(point: Vector3) -> float:
	var query := PhysicsRayQueryParameters3D.create(point, point + Vector3.DOWN * 3.0, 1)
	var hit := get_world_3d().direct_space_state.intersect_ray(query)
	return (hit.position as Vector3).y if not hit.is_empty() else 0.0


func _show_displays() -> void:
	for id: int in items:
		var item := items[id]
		if item.shape == "drying_oven":
			item.view.set_display("%.0f °C" % item.state.get("temperature_C", 0.0))
		elif item.is_instrument() and not item.broken:
			var reading := simulation.read(id)
			var text: String = reading.text
			if reading.unit != "" and reading.unit != "pH" and text.is_valid_float():
				text += " " + reading.unit
			item.view.set_display(text)


func _refused(message: String) -> Dictionary:
	return {"ok": false, "message": message}


func _read_folder(folder: String, prefix: String, files: Dictionary) -> void:
	for file: String in DirAccess.get_files_at(folder):
		if file.ends_with(".json"):
			files[prefix + file] = FileAccess.get_file_as_string(folder.path_join(file))
	for inner: String in DirAccess.get_directories_at(folder):
		_read_folder(folder.path_join(inner), prefix + inner + "/", files)
