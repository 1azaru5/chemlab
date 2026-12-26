class_name LabItem
extends StaticBody3D
## One thing in the lab that the student can look at and take: an Apparatus, a Reagent bottle, or
## the electrode of a pH meter. It joins the ApparatusView, the shape that the hand's ray meets,
## and what stands on what. LabSession creates and moves it.

## Physics layer of everything the hand can reach. The room is on layer 1.
const LAYER := 2
const BOTTLE := "reagent_bottle"
## Apparatus that cannot stand by itself and is laid down on a bench.
const LYING: Array[String] = ["burette", "pipette", "funnel", "thermometer", "stirring_rod", "test_tube",
		"gas_tube", "stopper_tube"]
## More than this runs out when the thing is laid down, in mL.
const RUNS_OUT_ML := 1.0

var id := 0                          # in LabSimulation. 0 for a Reagent bottle
var kind := ""                       # id in apparatus.json
var shape := ""
var title := ""                      # what the student reads
var entry: Dictionary = {}           # from LabSimulation.apparatus()
var reagent: Dictionary = {}         # from LabSimulation.reagents(), for a Reagent bottle
var state: Dictionary = {}           # the latest LabSimulation.state()
var revision := -1
var look := 0                        # changes when something visible has changed
var view: ApparatusView
var fixed := false                   # stands where it is for the whole Session
var broken := false
var held := false

var host: LabItem                    # what this stands on, hangs in or is put into
var slot := ""
var guests: Array[LabItem] = []

var radius := 0.03                   # of the footprint
var height := 0.1
var bounds := AABB()                 # of the model, upright

## The electrode of a pH meter is an item of its own, drawn by its meter's view.
var meter: LabItem
var electrode: LabItem

var door := 0.0                      # of the drying oven, 0 closed to 1 open
var setpoint_C := 0.0                # of the drying oven
var _shapes: Array[CollisionShape3D] = []
var _door_shapes: Array[CollisionShape3D] = []
var _lit_at := Vector3.INF


func setup(new_kind: String, catalog_entry: Dictionary) -> void:
	kind = new_kind
	entry = catalog_entry
	shape = catalog_entry.get("shape", "")
	title = catalog_entry.get("name", new_kind)
	collision_layer = LAYER
	collision_mask = 0
	view = ApparatusView.new()
	add_child(view)
	view.setup(kind)
	var near := view.attachment("near") as MeshInstance3D
	bounds = near.transform * near.get_aabb()
	height = bounds.end.y
	radius = maxf(bounds.size.x, bounds.size.z) * 0.5
	if entry.get("holds_contents", false) and shape != "trough":
		radius = minf(bounds.end.x, bounds.end.z)
	_make_shapes()


## The electrode of `of`. It has the same id, because the simulation knows only the whole meter.
func setup_electrode(of: LabItem) -> void:
	meter = of
	of.electrode = self
	id = of.id
	kind = "electrode"
	shape = "electrode"
	title = "pH electrode"
	collision_layer = LAYER
	collision_mask = 0
	radius = 0.012
	height = 0.15
	bounds = AABB(Vector3(-0.012, 0.0, -0.012), Vector3(0.024, 0.15, 0.024))
	_cylinder(0.018, 0.15, 0.0)


func is_container() -> bool:
	return entry.get("holds_contents", false) and reagent.is_empty()


func is_bottle() -> bool:
	return not reagent.is_empty()


func is_probe() -> bool:
	return shape == "electrode" or shape == "thermometer"


func is_instrument() -> bool:
	return entry.get("class", "") == "instrument"


func is_heater() -> bool:
	return entry.get("class", "") == "heat_source"


func liquid_mL() -> float:
	if is_bottle():
		return 0.0 if reagent.unit == "g" else 500.0
	var sum := 0.0
	for layer: Dictionary in state.get("liquids", []):
		sum += layer.volume_mL
	return sum


func solid_g() -> float:
	return (state.get("solid", {}) as Dictionary).get("mass_g", 0.0)


func is_inverted() -> bool:
	return state.get("inverted", false)


func is_on() -> bool:
	return state.get("on", false)


func guest_in(place: String) -> LabItem:
	for guest: LabItem in guests:
		if guest.slot == place:
			return guest
	return null


## Whether it is laid down when it is put on a bench.
func lies_down() -> bool:
	return shape in LYING


## Moves the thing. An electrode takes its part of the meter's model along.
func set_pose(pose: Transform3D) -> void:
	global_transform = pose
	if meter != null:
		meter.view.attachment("electrode").global_transform = pose


## World position of a named place on the model, or of the item itself.
func place_of(attachment: String) -> Vector3:
	var node := view.attachment(attachment) if view != null else null
	return node.global_position if node != null else global_position


func mouth() -> Vector3:
	return place_of("mouth")


## Radius of the opening, in metres.
func mouth_radius() -> float:
	if view == null or view.attachment("mouth") == null:
		return 0.0
	match shape:
		"erlenmeyer":
			return 0.012 if kind == "flask_125" else 0.0135
		"bottle", "wash_bottle":
			return 0.015
	return radius


## Baked light at the new place. Skips movements too small to see.
func update_light(room: LabRoom) -> void:
	if view == null:
		return
	var middle := global_position + Vector3(0.0, height * 0.5, 0.0)
	if middle.distance_squared_to(_lit_at) > 0.0009:
		_lit_at = middle
		view.set_light(room.light_at(middle))


func set_reachable(on: bool) -> void:
	collision_layer = LAYER if on else 0


## Opens or closes the oven's door, 0 to 1.
func set_door(amount: float) -> void:
	door = amount
	view.set_part("door", amount)
	for one: CollisionShape3D in _door_shapes:
		one.disabled = amount > 0.5


## Shows broken glass: only the pieces can still be reached.
func shatter() -> void:
	broken = true
	for one: CollisionShape3D in _shapes:
		one.queue_free()
	_shapes.clear()
	_cylinder(maxf(radius, 0.07), 0.03, 0.0)


func _make_shapes() -> void:
	match shape:
		"burette_stand":
			_box(Vector3(0.2, 0.016, 0.13), Vector3(0.0, 0.008, 0.0))
			_box(Vector3(0.03, height, 0.03), Vector3(-0.078, height * 0.5, -0.018))
		"tripod":
			_cylinder(0.075, 0.012, height - 0.012)
		"balance":
			_box(Vector3(0.23, 0.065, 0.394), Vector3(0.0, 0.0325, 0.0))
			_box(Vector3(0.23, 0.29, 0.02), Vector3(0.0, 0.205, -0.187))
		"drying_oven":
			_box(Vector3(0.6, 0.104, 0.55), Vector3(0.0, 0.652, 0.0))
			_box(Vector3(0.6, 0.06, 0.55), Vector3(0.0, 0.03, 0.0))
			_box(Vector3(0.05, 0.6, 0.5), Vector3(-0.275, 0.3, 0.0))
			_box(Vector3(0.05, 0.6, 0.5), Vector3(0.275, 0.3, 0.0))
			_box(Vector3(0.6, 0.6, 0.05), Vector3(0.0, 0.3, -0.25))
			for y: float in [view.attachment("shelf").position.y, view.attachment("shelf_lower").position.y]:
				_box(Vector3(0.5, 0.008, 0.46), Vector3(0.0, y - 0.004, 0.0))
			_box(Vector3(0.6, 0.6, 0.04), Vector3(0.0, 0.3, 0.255))
			_door_shapes.append(_shapes[-1])
		_:
			if is_container() and shape != "trough" or shape == BOTTLE or kind == BOTTLE:
				_cylinder(maxf(radius, 0.018), height, 0.0)
			else:
				var size := bounds.size.max(Vector3.ONE * 0.025)
				_box(size, bounds.get_center())


func _box(size: Vector3, middle: Vector3) -> void:
	var box := BoxShape3D.new()
	box.size = size
	_add_shape(box, middle)


func _cylinder(wide: float, tall: float, bottom: float) -> void:
	var cylinder := CylinderShape3D.new()
	cylinder.radius = wide
	cylinder.height = tall
	_add_shape(cylinder, Vector3(0.0, bottom + tall * 0.5, 0.0))


func _add_shape(what: Shape3D, at: Vector3) -> void:
	var node := CollisionShape3D.new()
	node.shape = what
	node.position = at
	add_child(node)
	_shapes.append(node)
