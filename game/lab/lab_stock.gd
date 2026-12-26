class_name LabStock
extends Node3D
## What the room offers from the start: Reagent bottles on the shelves, the cabinet, sinks, the
## hooks with protective equipment, the fire extinguisher, the eyewash and the fume hood.

const SINKS: Array[Vector3] = [Vector3(1.15, 0.9, 0.0), Vector3(-3.24, 0.9, -3.11), Vector3(1.36, 0.9, -3.11)]
## Shelf of a Reagent (`shelf` in reagents.json) in the order in which the walls are filled.
const ORDER: Array[String] = ["water", "acids", "bases", "solutions", "buffers", "indicators", "solvents", "solids", "metals"]

var session: LabSession
var room: LabRoom
var sash_open := true

var _shelves: Array[ReagentShelf] = []
var _bottles: Dictionary[String, Array] = {}       # Reagent id: shelf, index, spot
var _worn: Dictionary[String, Array] = {}          # equipment: view, spot
var _sash: LabSpot


func setup(new_session: LabSession, new_room: LabRoom) -> void:
	session = new_session
	room = new_room
	_fill_shelves()
	_hang_equipment()
	LabSpot.make(self, &"cabinet", "", "cabinet", Transform3D(Basis.IDENTITY, Vector3(4.04, 1.05, -3.19)), Vector3(0.86, 2.1, 0.66))
	for at: Vector3 in SINKS:
		var size := Vector3(0.5, 0.012, 0.44) if at.x < 1.0 or at.z < -1.0 else Vector3(0.5, 0.012, 0.46)
		LabSpot.make(self, &"sink", "", "sink", Transform3D(Basis.IDENTITY, at + Vector3(0.0, 0.004, 0.0)), size)
	LabSpot.make(self, &"eyewash", "", "eyewash", Transform3D(Basis.IDENTITY, Vector3(4.30, 0.95, 2.65)), Vector3(0.44, 0.4, 0.42))
	LabSpot.make(self, &"extinguisher", "", "fire extinguisher", Transform3D(Basis.IDENTITY, Vector3(4.065, 0.79, 3.40)), Vector3(0.22, 0.6, 0.24))
	# Its front stands 5 mm before the room's own wall, or a look would hit either one by chance.
	LabSpot.make(self, &"hood", "", "fume hood", Transform3D(Basis.IDENTITY, Vector3(-3.66, 2.18, -1.62)), Vector3(0.03, 0.4, 1.62))
	_sash = LabSpot.make(self, &"hood", "", "fume hood", Transform3D(Basis.IDENTITY, Vector3(-3.70, 1.12, -1.62)), Vector3(0.02, 0.44, 1.5))
	_sash.set_reachable(false)
	for name_of: StringName in [&"periodic_table", &"whiteboard"]:
		for marker: Marker3D in room.places(name_of):
			LabSpot.make(self, name_of, "", String(name_of).replace("_", " "), marker.global_transform, Vector3(1.6, 1.0, 0.02))
	session.item_added.connect(_on_item_added)
	session.item_removed.connect(_on_item_removed)
	session.safety_changed.connect(_on_safety_changed)


## Name of the shelf a Reagent stands on, as in room.tscn, or empty.
func shelf_of(reagent: String) -> String:
	return String((_bottles[reagent][0] as Node).name) if _bottles.has(reagent) else ""


## Hides or shows the extinguisher on the wall.
func set_extinguisher_here(here: bool) -> void:
	(room.get_node("Model/Extinguisher") as Node3D).visible = here


func toggle_sash() -> void:
	sash_open = not sash_open
	room.set_sash(1.0 if sash_open else 0.0)
	_sash.set_reachable(not sash_open)
	session.changed = true


func _fill_shelves() -> void:
	var markers := room.places(&"shelf_place")
	var ids: Array = session.reagents.keys()
	ids.sort_custom(func(a: String, b: String) -> bool:
		var x := ORDER.find(session.reagents[a].shelf)
		var y := ORDER.find(session.reagents[b].shelf)
		return x < y if x != y else session.reagents[a].label.naturalnocasecmp_to(session.reagents[b].label) < 0)
	# The walls first, then the shelf on the island.
	var places: Array[Marker3D] = []
	for wall: String in ["ReagentWest", "ReagentSouth", "IslandShelf"]:
		for marker: Marker3D in markers:
			if String(marker.name).begins_with(wall):
				places.append(marker)
	var on_wall: Dictionary[String, Array] = {}
	for i: int in mini(ids.size(), places.size()):
		var wall := String(places[i].name).split("_")[0]
		if not on_wall.has(wall):
			on_wall[wall] = []
		on_wall[wall].append([ids[i], places[i].global_transform])
	for wall: String in on_wall:
		var bottles: Array[Dictionary] = []
		var shelf := ReagentShelf.new()
		shelf.name = wall
		add_child(shelf)
		for pair: Array in on_wall[wall]:
			var reagent := session.reagents[pair[0]]
			var at: Transform3D = pair[1]
			var spot := LabSpot.make(self, &"bottle", reagent.id, reagent.name, at * Transform3D(Basis.IDENTITY, Vector3(0.0, 0.087, 0.0)), Vector3(0.088, 0.174, 0.088))
			_bottles[reagent.id] = [shelf, bottles.size(), spot]
			bottles.append({"transform": at, "label": reagent.label, "color": reagent.color, "solid": reagent.unit == "g",
					"light": room.light_at(at.origin + Vector3(0.0, 0.08, 0.0))})
		shelf.set_bottles(bottles)
		_shelves.append(shelf)


func _hang_equipment() -> void:
	var hooks: Dictionary[String, Transform3D] = {}
	for marker: Marker3D in room.places(&"hook_place"):
		hooks[String(marker.name)] = marker.global_transform
	# How far each hangs below its hook.
	_hang("lab_coat", "lab coat", hooks["CoatHook_1"], Vector3(0.0, -1.04, 0.014))
	_hang("goggles", "goggles", hooks["GogglesHook_1"], Vector3(0.0, -0.075, 0.05))
	_hang("gloves", "gloves", hooks["GogglesHook_2"], Vector3(0.0, -0.243, 0.02))


func _hang(what: String, title: String, hook: Transform3D, offset: Vector3) -> void:
	var view := ApparatusView.new()
	view.name = what
	add_child(view)
	view.setup(what)
	view.global_transform = hook.orthonormalized() * Transform3D(Basis.IDENTITY, offset)
	var box := (view.attachment("near") as MeshInstance3D).get_aabb()
	view.set_light(room.light_at(view.global_transform * box.get_center()))
	var spot := LabSpot.make(self, &"hook", what, title, view.global_transform * Transform3D(Basis.IDENTITY, box.get_center()), box.size.max(Vector3.ONE * 0.06))
	_worn[what] = [view, spot]


func _on_item_added(item: LabItem) -> void:
	if item.is_bottle() and _bottles.has(item.reagent.id):
		_show_bottle(item.reagent.id, false)


func _on_item_removed(item: LabItem) -> void:
	if item.is_bottle() and _bottles.has(item.reagent.id):
		_show_bottle(item.reagent.id, true)


## The spot stays, so that the bottle can be put back by pointing at its gap.
func _show_bottle(reagent: String, here: bool) -> void:
	(_bottles[reagent][0] as ReagentShelf).set_present(_bottles[reagent][1], here)


func _on_safety_changed(safety: Dictionary) -> void:
	var ppe: Dictionary = safety.get("ppe", {})
	for what: String in _worn:
		(_worn[what][0] as Node3D).visible = not ppe.get(what, false)
