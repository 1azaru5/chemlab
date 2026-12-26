class_name ApparatusView
extends Node3D
## Draws one Apparatus and its Contents. It knows nothing about the simulation: the game hands it
## the Dictionary from LabSimulation.state() whenever `revision` has changed.
##
## Nothing here runs every frame, except for a moment while a liquid sways or drops fall.

## A drop from the tip of a burette has fallen as far as set_fall() says.
signal drop_landed

const MODELS := "res://assets/apparatus/%s.glb"
## Apparatus that hangs, leans or is held, and therefore has no shadow of its own on the bench.
const NO_SHADOW: Array[String] = ["burette_50", "pipette_10", "pipette_25", "filter_funnel", "filter_paper",
		"gas_tube_50", "thermometer", "stopper_tube", "barometer", "lab_coat", "fume_hood", "eyewash"]
const SQUARE: Array[String] = ["weighing_boat", "goggles", "gloves", "spatula", "stirring_rod"]
## Containers with straight sides.
const ANGULAR: Array[String] = ["weighing_boat", "water_trough"]
## Movable parts: what `amount` 0 and 1 mean. "turn" is an axis times radians, "move" is metres,
## "lamp" is brightness, "show" hides the part at 0.
const PARTS: Dictionary[String, Dictionary] = {
	"stopcock_handle": {"turn": Vector3(PI / 2.0, 0.0, 0.0)},
	"door_left": {"move": Vector3(0.0, 0.0, -0.17)},
	"door_right": {"move": Vector3(0.0, 0.0, -0.17)},
	"door_top": {"move": Vector3(0.0, 0.0, -0.17)},
	"door": {"turn": Vector3(0.0, -1.95, 0.0)},
	"sash": {"move": Vector3(0.0, 0.6, 0.0)},
	"knob_heat": {"turn": Vector3(0.0, 0.0, -4.7)},
	"knob_stir": {"turn": Vector3(0.0, 0.0, -4.7)},
	"collar": {"turn": Vector3(0.0, PI, 0.0)},
	"gas_valve": {"turn": Vector3(0.0, PI / 2.0, 0.0)},
	"lever": {"turn": Vector3(0.0, 0.0, 0.3)},
	"paddle": {"turn": Vector3(0.6, 0.0, 0.0)},
	"light_on": {"lamp": true},
	"light_hot": {"lamp": true},
	"light_heat": {"lamp": true},
	"stopper": {"show": true},
	"lid": {"show": true},
	"safety_pin": {"show": true},
	"electrode": {"show": true},
}
const HOT_C := 50.0
const HEAP_SLOPE := 0.4
## Lies below the thinnest bottom of any model, 0.3 mm.
const SHADOW_M := 0.0002

var apparatus_id := ""

var _model: Node3D
var _meshes: Array[MeshInstance3D] = []
var _places: Dictionary[String, Node3D] = {}
var _rest: Dictionary[String, Transform3D] = {}
var _tint := Vector4(0.6, 0.6, 0.6, 0.0)

# Contents
var _liquid: MeshInstance3D
var _liquid_far: MeshInstance3D
var _line := PackedVector2Array()
var _absorb: ShaderMaterial        # near, followed by _body
var _absorb_far: ShaderMaterial    # far, without the bent room
var _body: ShaderMaterial
var _close: ShaderMaterial
var _surface: MeshInstance3D
var _border: MeshInstance3D        # between two liquid layers
var _heap: MeshInstance3D
var _bung: MeshInstance3D
var _wet := false
var _murky := false
var _top := 0.0
var _color := Color(1, 1, 1, 0)    # of the liquid that flows out of the bottom
var _cloud := Color(1, 1, 1, 0)
var _pour_color := Color(1, 1, 1, 0)
var _pour_cloud := Color(1, 1, 1, 0)

var _shadow: MeshInstance3D
var _shadow_strength := 0.6
var _effects: ContainerEffects
var _fall := 0.12
var _ceiling := 10.0
var _broken := false
var _close_up := false
var _text: Label3D

# Swaying of the liquid
var _sway := Vector2.ZERO
var _sway_speed := Vector2.ZERO
var _last_at := Vector3.ZERO
var _last_velocity := Vector3.ZERO
var _known_at := false
var _ripple := 0.0
var _boil_ripple := 0.0
var _stirring := 0.0
var _vortex := 0.0
var _still := 0.0


func _init() -> void:
	set_process(false)


## Builds the view. Call it once, before anything else.
func setup(id: String) -> void:
	assert(_model == null, "setup() is called once")
	apparatus_id = id
	_model = (load(MODELS % id) as PackedScene).instantiate() as Node3D
	add_child(_model)
	for node: Node in _model.find_children("*", "Node3D", true, false):
		_places[String(node.name)] = node as Node3D
		if node is MeshInstance3D:
			_meshes.append(node as MeshInstance3D)
	_liquid = _places.get("liquid") as MeshInstance3D
	_liquid_far = _places.get("liquid_far") as MeshInstance3D
	if _liquid != null:
		_line = VisualLibrary.inner_line(StringName(id), _liquid)
		set_notify_transform(true)
	if _places.has("screen_surface"):
		(_places["screen_surface"] as MeshInstance3D).material_override = VisualLibrary.material(&"screen")
	if _places.has("label_surface"):
		(_places["label_surface"] as MeshInstance3D).material_override = VisualLibrary.material(&"label")
	_make_shadow()
	_apply_tint()


## Shows a state from LabSimulation.state(). Call it when `revision` changed.
func apply_state(state: Dictionary) -> void:
	if state.is_empty():
		return
	if state.get("broken", false):
		_break()
		return
	if _broken:
		_mend()
	if _liquid != null:
		_show_contents(state)
	_show_stopper(state.get("stoppered", false))
	_show_effects(state)
	_show_switches(state)


## Light where the object is, from LabRoom.light_at(). Call it when the object has moved.
func set_light(color: Color) -> void:
	_tint = VisualLibrary.light(color, _tint.w)
	_apply_tint()


## Close-up view: glass and liquid bend the real picture behind them. For one object at a time.
func set_close_up(on: bool) -> void:
	if on == _close_up:
		return
	_close_up = on
	var near := _places.get("near") as MeshInstance3D
	if near != null:
		for surface: int in near.mesh.get_surface_count():
			var own := near.mesh.surface_get_material(surface) as ShaderMaterial
			if own != null and own.resource_name == "glass":
				near.set_surface_override_material(surface, _close_glass(own) if on else null)
	_choose_liquid_look()


## Lights the object up a little while the player looks at it.
func set_highlighted(on: bool) -> void:
	_tint.w = 1.0 if on else 0.0
	_apply_tint()


## Text on an instrument's screen. Costs nothing if it is the same as before.
func set_display(text: String) -> void:
	var surface := _places.get("screen_surface") as MeshInstance3D
	if surface == null:
		return
	if _text == null:
		_text = Label3D.new()
		_text.name = "Display"
		_text.font_size = 64
		_text.outline_size = 0
		_text.modulate = Color(0.045, 0.07, 0.055)
		_text.position.z = 0.0004
		_text.render_priority = 3
		_text.double_sided = false
		_text.visibility_range_end = 4.0
		_places["screen"].add_child(_text)
	if _text.text == text:
		return
	_text.text = text
	var box := surface.get_aabb().size
	var room := Vector2(box.x, Vector2(box.y, box.z).length())
	var needed := ThemeDB.fallback_font.get_multiline_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, _text.font_size)
	_text.pixel_size = minf(room.x * 0.84 / maxf(needed.x, 1.0), room.y * 0.86 / maxf(needed.y, 1.0))


## Text on a Reagent bottle, as in `label` of reagents(). Needs the view to be in the scene tree.
func set_label(text: String) -> void:
	var surface := _places.get("label_surface") as MeshInstance3D
	if surface == null:
		return
	var atlas := LabelAtlas.shared(get_tree())
	surface.material_override = atlas.look()
	surface.set_instance_shader_parameter(&"extra", atlas.cell(text))


## Moves a part, 0 to 1. The models are drawn with every part at 0, except stopper, lid,
## safety_pin and electrode: they are in place at 1 and taken away at 0. Lamps light up at 1.
func set_part(part: String, amount: float) -> void:
	var node := _places.get(part) as Node3D
	if node == null or not PARTS.has(part):
		return
	var rule := PARTS[part]
	if rule.has("show"):
		node.visible = amount > 0.5
		return
	if rule.has("lamp"):
		(node as MeshInstance3D).set_instance_shader_parameter(&"extra", Vector4(amount, 0.0, 0.0, 0.0))
		return
	if not _rest.has(part):
		_rest[part] = node.transform
	var rest := _rest[part]
	if rule.has("move"):
		node.transform = rest.translated((rule["move"] as Vector3) * amount)
	else:
		var turn: Vector3 = rule["turn"]
		node.transform = rest * Transform3D(Basis(turn.normalized(), turn.length() * amount), Vector3.ZERO)


## A place where something attaches, such as "mouth", "tip" or "flame". Null if there is none.
func attachment(place: String) -> Node3D:
	return _places.get(place)


## How far the object is above the surface below it, in metres. Its shadow fades as it is lifted.
func set_height_above(height: float) -> void:
	if _shadow == null:
		return
	var fade := clampf(1.0 - height / 0.12, 0.0, 1.0)
	_shadow.visible = fade > 0.01 and not _broken
	_shadow.position.y = SHADOW_M - height
	(_shadow.material_override as ShaderMaterial).set_shader_parameter(&"strength", _shadow_strength * fade * fade)


## Distance from the tip of a burette or funnel to where its drops land, in metres.
func set_fall(distance: float) -> void:
	_fall = maxf(distance, 0.005)


## Free height above a burner's flame, for example up to the gauze of a tripod, in metres. The
## flame spreads out below it.
func set_flame_ceiling(height: float) -> void:
	_ceiling = height
	if _effects != null:
		_effects.set_ceiling(height)


## Stirring as given to LabSimulation.stir(), 0 to 1: the surface turns hollow.
func set_stirring(intensity: float) -> void:
	_stirring = clampf(intensity, 0.0, 1.0)
	_wake()


## Rings on the surface, for example when a drop falls in. 1 is a strong knock.
func disturb(strength: float) -> void:
	_ripple = maxf(_ripple, 0.0009 * clampf(strength, 0.0, 1.0))
	_wake()


## One drop leaves the tip, for LabSimulation.release_drop().
func drip() -> void:
	_need_effects().drip(_color, _cloud, _fall, _tip())


## Liquid flies out of the Container: the picture of a splash Hazard.
func splash() -> void:
	_need_effects().splash(_pour_color, _mouth().y + 0.02, _mouth())


## Height of the surface of the Contents in the world, where a stream or drop should land.
func surface_point() -> Vector3:
	return _liquid.to_global(Vector3(0.0, _top, 0.0)) if _liquid != null else global_position


## Colour of the liquid on top, and of what floats in it, for PourStream.pour().
func pour_color() -> Color:
	return _pour_color


func pour_cloud() -> Color:
	return _pour_cloud


## Whether something here is moving, so that the game knows when it may draw fewer pictures.
func is_animating() -> bool:
	return is_processing() or _vortex > 0.0 or _boil_ripple > 0.0 or (_effects != null and _effects.is_animating())


func _notification(what: int) -> void:
	if what == NOTIFICATION_TRANSFORM_CHANGED and _wet and is_inside_tree():
		_wake()


func _wake() -> void:
	if not _wet:
		return
	_still = 0.0
	if not is_processing():
		_known_at = false
		set_process(true)


## Runs only while the liquid moves: a damped swing, pushed by the movement of the Container.
func _process(delta: float) -> void:
	var step := minf(delta, 0.05)
	var velocity := Vector3.ZERO
	if _known_at and step > 0.0:
		velocity = (global_position - _last_at) / step
	var push := (velocity - _last_velocity) / maxf(step, 0.001) if _known_at else Vector3.ZERO
	_last_at = global_position
	_last_velocity = velocity
	_known_at = true
	push = global_basis.inverse() * push.limit_length(12.0)
	var radius := maxf(VisualLibrary.radius_at(_line, _top), 0.004)
	var stiffness := clampf(18.0 / radius, 200.0, 900.0)
	var target := Vector2(push.x, push.z) / 9.81
	# Swing in small steps, so that a slow frame cannot make it explode.
	for i: int in 3:
		var h := step / 3.0
		_sway_speed += (stiffness * (target * 0.35 - _sway) - 5.0 * _sway_speed) * h
		_sway += _sway_speed * h
	_sway = _sway.limit_length(0.3)
	_ripple = move_toward(_ripple * exp(-2.2 * step), 0.0, step * 0.00002)
	var hollow := _stirring * minf(radius * 0.45, _top * 0.6)
	_vortex = lerpf(_vortex, hollow, 1.0 - exp(-2.5 * step))
	if absf(_vortex - hollow) < 0.0001:
		_vortex = hollow
	_set_liquid(&"slosh", _sway)
	_set_surface_motion()
	if velocity.length() > 0.01 or _ripple > 0.00001 or _vortex != hollow or _sway.length() + _sway_speed.length() * 0.05 > 0.0006:
		_still = 0.0
	else:
		_still += step
		if _still > 0.25:
			_sway = Vector2.ZERO
			_sway_speed = Vector2.ZERO
			_set_liquid(&"slosh", _sway)
			_set_surface_motion()
			set_process(false)


func _set_surface_motion() -> void:
	if _surface == null:
		return
	var look := _surface.material_override as ShaderMaterial
	look.set_shader_parameter(&"slosh", _sway)
	look.set_shader_parameter(&"ripple", _ripple + _boil_ripple + 0.0002 * _vortex / 0.01)
	look.set_shader_parameter(&"vortex", _vortex)
	_set_liquid(&"vortex", _vortex)
	if _border != null:
		(_border.material_override as ShaderMaterial).set_shader_parameter(&"slosh", _sway)


func _show_contents(state: Dictionary) -> void:
	var liquids: Array = state.get("liquids", [])
	var solid: Dictionary = state.get("solid", {})
	var solid_mL: float = solid.get("volume_mL", 0.0)
	var solid_color: Color = solid.get("color", Color.WHITE)
	var suspended: float = solid.get("suspended", 0.0)
	var bed: float = solid.get("top_m", 0.0) if solid_mL > 0.0 else 0.0
	_wet = not liquids.is_empty()
	var heaped := not _wet and solid_mL > 0.0 and _heap_radius(solid_mL) < _floor_radius()
	_show_heap(solid_mL if heaped else 0.0, solid_color)
	var filled := _wet or (bed > 0.0 and not heaped)
	_liquid.visible = filled
	_liquid_far.visible = filled
	if not filled:
		_top = bed
		_color = Color(1, 1, 1, 0)
		_cloud = _color
		_pour_color = _color
		_pour_cloud = _color
		if _surface != null:
			_surface.visible = false
		if _border != null:
			_border.visible = false
		return
	if _absorb == null:
		_make_liquid()

	# More than three layers cannot happen: the library has an aqueous and an organic Phase.
	var tops := Vector3.ONE * bed
	var murk := Vector3.ZERO
	var absorb: Array[Vector3] = [Vector3.ZERO, Vector3.ZERO, Vector3.ZERO]
	for i: int in mini(liquids.size(), 3):
		var layer: Dictionary = liquids[i]
		for k: int in range(i, 3):
			tops[k] = layer["top_m"]
		absorb[i] = VisualLibrary.absorption(layer["color"])
		murk[i] = -log(1.0 - clampf(layer.get("cloudiness", 0.0), 0.0, 0.9999)) * 100.0
	_top = maxf(tops.z, bed)
	var inverted := global_basis.y.y < -0.3 if is_inside_tree() else bool(state.get("inverted", false))
	var low := _top if inverted else 0.0
	var high := _line[_line.size() - 1].x if inverted else _top
	var cone := VisualLibrary.cone_between(_line, low, high)
	_set_liquid(&"cone", cone)
	_set_liquid(&"tops", tops)
	_set_liquid(&"absorb_0", absorb[0])
	_set_liquid(&"absorb_1", absorb[1])
	_set_liquid(&"absorb_2", absorb[2])
	_set_liquid(&"murk", murk)
	_set_liquid(&"murk_fall", 0.6 * (1.0 - suspended) if suspended > 0.0 else 0.0)
	_set_liquid(&"murk_color", VisualLibrary.rgb(solid_color))
	_set_liquid(&"solid_color", VisualLibrary.rgb(solid_color))
	_set_liquid(&"solid_top", bed)
	var radius := VisualLibrary.radius_at(_line, _top)
	_murky = murk != Vector3.ZERO or bed > 0.0
	if _wet:
		_color = liquids[0]["color"]
		_cloud = _cloud_of(liquids[0], solid_color)
		_pour_color = liquids[-1]["color"]
		_pour_cloud = _cloud_of(liquids[-1], solid_color)
		var last := mini(liquids.size(), 3) - 1
		_show_surface(radius, absorb[last], murk[last], solid_color)
	_choose_liquid_look()
	if _surface != null:
		_surface.visible = _wet
	_show_border(liquids, tops)


func _cloud_of(layer: Dictionary, color: Color) -> Color:
	var share: float = layer.get("cloudiness", 0.0)
	return Color(color.r, color.g, color.b, share)


func _show_surface(radius: float, absorb: Vector3, murk: float, solid_color: Color) -> void:
	if _surface == null:
		_surface = VisualLibrary.instance(VisualLibrary.disc(), VisualLibrary.material(&"surface"), _liquid.get_parent(), "Surface")
		_surface.transform = _liquid.transform
		_surface.sorting_offset = 0.1
		_surface.visibility_range_end = 3.0
		_meshes.append(_surface)
		_apply_tint()
	var highest := _line[_line.size() - 1].x
	var wide := _line[_line.size() - 1].y
	_surface.custom_aabb = AABB(Vector3(-wide, 0.0, -wide), Vector3(wide * 2.0, highest, wide * 2.0))
	var look := _surface.material_override as ShaderMaterial
	look.set_shader_parameter(&"top", _top)
	look.set_shader_parameter(&"radius", radius)
	look.set_shader_parameter(&"highest", highest)
	if apparatus_id in ANGULAR:
		var box := _liquid.get_aabb().size
		look.set_shader_parameter(&"half_size", Vector2(box.x, box.z) * 0.5 * radius / wide)
	look.set_shader_parameter(&"climb", minf(0.0022, radius * 0.75))
	look.set_shader_parameter(&"stain", Vector3(exp(-absorb.x * radius), exp(-absorb.y * radius), exp(-absorb.z * radius)))
	look.set_shader_parameter(&"cover", Vector4(solid_color.r, solid_color.g, solid_color.b, 1.0 - exp(-murk * radius)))


func _show_border(liquids: Array, tops: Vector3) -> void:
	var two := liquids.size() > 1
	if two and _border == null:
		var look := VisualLibrary.material(&"surface")
		look.set_shader_parameter(&"climb", 0.0006)
		look.set_shader_parameter(&"strength", 0.45)
		_border = VisualLibrary.instance(VisualLibrary.disc(), look, _liquid.get_parent(), "Border")
		_border.transform = _liquid.transform
		_border.custom_aabb = _surface.custom_aabb
		_border.sorting_offset = 0.05
		_border.visibility_range_end = 3.0
		_meshes.append(_border)
		_apply_tint()
	if _border != null:
		_border.visible = two
		if two:
			var look := _border.material_override as ShaderMaterial
			look.set_shader_parameter(&"top", tops.x)
			look.set_shader_parameter(&"radius", VisualLibrary.radius_at(_line, tops.x))


func _make_liquid() -> void:
	_absorb = VisualLibrary.material(&"liquid_absorb")
	_absorb_far = VisualLibrary.material(&"liquid_absorb")
	_body = VisualLibrary.material(&"liquid_body")
	_close = VisualLibrary.material(&"liquid_close")
	_absorb.next_pass = _body


func _choose_liquid_look() -> void:
	if _absorb == null:
		return
	_liquid.material_override = _close if _close_up else _absorb
	_absorb_far.next_pass = _body if _murky else null
	_liquid_far.material_override = _absorb_far


func _set_liquid(parameter: StringName, value: Variant) -> void:
	if _absorb == null:
		return
	for look: ShaderMaterial in [_absorb, _absorb_far, _body, _close]:
		look.set_shader_parameter(parameter, value)


## Dry solid that trickled down lies in a flat cone, with a slope of about 22 degrees.
func _heap_radius(volume_mL: float) -> float:
	return pow(3.0 * volume_mL * 1e-6 / (PI * HEAP_SLOPE), 1.0 / 3.0)


## Radius of the flat bottom, or 0 for a round or pointed one.
func _floor_radius() -> float:
	return VisualLibrary.radius_at(_line, 0.0008) * 0.95 if _line[0].y > 0.005 else 0.0


func _show_heap(volume_mL: float, color: Color) -> void:
	if volume_mL <= 0.0:
		if _heap != null:
			_heap.visible = false
		return
	if _heap == null:
		_heap = VisualLibrary.instance(VisualLibrary.heap(), VisualLibrary.material(&"heap"), _liquid.get_parent(), "Heap")
		_heap.position = _liquid.position
		_heap.visibility_range_end = 6.0
		# On a white boat only its shadow shows where a white solid lies.
		var dark := VisualLibrary.instance(VisualLibrary.flat_square(), VisualLibrary.material(&"shadow", -2), _heap, "HeapShadow")
		var below := dark.material_override as ShaderMaterial
		below.set_shader_parameter(&"footprint", Vector2.ONE * 0.95)
		below.set_shader_parameter(&"spread", 0.5)
		below.set_shader_parameter(&"strength", 0.55)
		dark.position.y = 0.02
		dark.custom_aabb = AABB(Vector3(-2.0, -0.1, -2.0), Vector3(4.0, 0.2, 4.0))
		_meshes.append(_heap)
		_apply_tint()
	var radius := _heap_radius(volume_mL)
	_heap.visible = true
	_heap.scale = Vector3(radius, radius * HEAP_SLOPE, radius)
	(_heap.material_override as ShaderMaterial).set_shader_parameter(&"color", VisualLibrary.rgb(color))


func _show_stopper(on: bool) -> void:
	if _places.has("stopper"):
		set_part("stopper", 1.0 if on else 0.0)
		return
	if _line.is_empty() or not _places.has("mouth"):
		return
	if _bung == null:
		if not on:
			return
		var neck := _line[_line.size() - 1].y
		var bung := CylinderMesh.new()
		bung.top_radius = neck * 1.12
		bung.bottom_radius = neck * 0.88
		bung.height = neck * 2.0
		bung.radial_segments = 24
		bung.rings = 0
		_bung = VisualLibrary.instance(bung, load("res://assets/apparatus/materials/rubber.tres") as Material, _places["mouth"], "Bung")
		_bung.position.y = neck * 0.15
		_meshes.append(_bung)
		_apply_tint()
	_bung.visible = on


func _show_effects(state: Dictionary) -> void:
	var bubbling: float = state.get("bubbling", 0.0)
	var boiling: float = state.get("boiling", 0.0)
	# Every open liquid evaporates a little, but only one well above room temperature is seen to.
	var steam: float = state.get("steam", 0.0) * smoothstep(40.0, 65.0, state.get("temperature_C", 100.0))
	if steam < 0.03:
		steam = 0.0
	var fumes: float = state.get("fumes", 0.0)
	var burning: float = state.get("burning", 0.0)
	var flow: float = state.get("flow_mL_per_s", 0.0)
	_boil_ripple = 0.0
	if _effects == null and maxf(maxf(maxf(bubbling, boiling), maxf(steam, fumes)), maxf(burning, flow)) <= 0.0:
		return
	var effects := _need_effects()
	if _places.has("flame"):
		var level: float = state.get("level", 1.0)
		effects.flame(burning, state.get("flame_color", Color(0.3, 0.5, 1.0)), 0.0085, 0.05 + 0.075 * level, false, _places["flame"].position)
		effects.set_ceiling(_ceiling)
	if _liquid == null:
		return
	var solid: Dictionary = state.get("solid", {})
	var bed: float = solid.get("top_m", 0.0)
	var cone := VisualLibrary.cone_between(_line, 0.0, maxf(_top, 0.001))
	var clear := VisualLibrary.stain(_pour_color)
	effects.bubbles(bubbling if _wet else 0.0, boiling if _wet else 0.0, cone, bed, _top, clear, _liquid.position)
	_boil_ripple = 0.0007 * boiling + 0.00015 * bubbling if _wet else 0.0
	_set_surface_motion()
	var rim := _line[_line.size() - 1].y
	effects.steam(steam, rim, _mouth())
	effects.fumes(fumes, state.get("fume_color", Color.WHITE), rim, _mouth())
	# Condensation on the cooler glass above hot Contents.
	var mist := clampf(steam * 0.9, 0.0, 1.0) if steam > 0.05 else 0.0
	var near := _places["near"] as MeshInstance3D
	near.set_instance_shader_parameter(&"extra", Vector4(mist, _liquid.position.y + _top, 0.0, 0.0))
	if burning > 0.0 or effects.has_flame():
		var wide := maxf(VisualLibrary.radius_at(_line, _top) * 0.8, 0.006)
		effects.flame(burning, state.get("flame_color", Color(1.0, 0.7, 0.25)), wide, 0.03 + wide * 2.5 + 0.12 * burning, true,
				_liquid.position + Vector3(0.0, _top, 0.0))
	if _places.has("tip"):
		effects.flow(flow, _color, _cloud, _fall, _tip())
		if _places.has("stopcock_handle"):
			set_part("stopcock_handle", clampf(0.2 + flow / 2.5, 0.0, 1.0) if flow > 0.0 else 0.0)


func _show_switches(state: Dictionary) -> void:
	if not state.has("on"):
		return
	var on: bool = state["on"]
	var level: float = state.get("level", 0.0) if on else 0.0
	match apparatus_id:
		"hot_plate":
			set_part("light_on", float(on))
			set_part("light_hot", float(state.get("temperature_C", 0.0) > HOT_C))
			set_part("knob_heat", level)
		"drying_oven":
			set_part("light_heat", float(on))
		"bunsen_burner":
			set_part("gas_valve", float(on))
			set_part("collar", level)


func _break() -> void:
	if _broken:
		return
	_broken = true
	_wet = false
	_model.visible = false
	if _shadow != null:
		_shadow.visible = false
	if _effects != null:
		_effects.queue_free()
		_effects = null
	set_process(false)
	var radius := 0.03
	for point: Vector2 in _line:
		radius = maxf(radius, point.y)
	_need_effects().shards(clampf(radius, 0.035, 0.06))


func _mend() -> void:
	_broken = false
	_model.visible = true
	if _shadow != null:
		_shadow.visible = true
	_effects.clear_shards()


func _need_effects() -> ContainerEffects:
	if _effects == null:
		_effects = ContainerEffects.new()
		_effects.name = "Effects"
		add_child(_effects)
		_effects.set_light(_tint)
		_effects.drop_landed.connect(drop_landed.emit)
	return _effects


func _mouth() -> Vector3:
	return _places["mouth"].position if _places.has("mouth") else Vector3(0.0, 0.05, 0.0)


func _tip() -> Vector3:
	return _places["tip"].position if _places.has("tip") else Vector3.ZERO


func _close_glass(own: ShaderMaterial) -> ShaderMaterial:
	var look := VisualLibrary.material(&"glass_close", own.render_priority)
	for parameter: StringName in [&"color", &"mirror", &"edge_from", &"edge_share", &"haze", &"milk"]:
		var value: Variant = own.get_shader_parameter(parameter)
		if value != null:
			look.set_shader_parameter(parameter, value)
	return look


func _make_shadow() -> void:
	if apparatus_id in NO_SHADOW:
		return
	var body := _places.get("near") as MeshInstance3D
	var box := body.get_aabb()
	var look := VisualLibrary.material(&"shadow", -2)
	var half := Vector2(box.size.x, box.size.z) * 0.5
	var round_one := _liquid != null and apparatus_id not in SQUARE
	if round_one:
		half = Vector2.ONE * minf(half.x, half.y)
	_shadow_strength = 0.3 if apparatus_id == "tripod" else 0.42 if round_one and apparatus_id != "calorimeter" else 0.62
	var spread := clampf(box.size.y * 0.22, 0.008, 0.035)
	look.set_shader_parameter(&"footprint", half)
	look.set_shader_parameter(&"corner", 1.0 if round_one else 0.25)
	look.set_shader_parameter(&"strength", _shadow_strength)
	look.set_shader_parameter(&"spread", spread)
	_shadow = VisualLibrary.instance(VisualLibrary.flat_square(), look, self, "Shadow")
	_shadow.position = Vector3(box.get_center().x, SHADOW_M, box.get_center().z)
	var reach := maxf(half.x, half.y) + spread
	_shadow.custom_aabb = AABB(Vector3(-reach, -0.001, -reach), Vector3(reach * 2.0, 0.002, reach * 2.0))
	_shadow.visibility_range_end = 6.0


func _apply_tint() -> void:
	for mesh: MeshInstance3D in _meshes:
		mesh.set_instance_shader_parameter(&"tint", _tint)
	if _effects != null:
		_effects.set_light(_tint)
