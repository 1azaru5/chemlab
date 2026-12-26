class_name ContainerEffects
extends Node3D
## Bubbles, steam, fumes, flames, drops and broken glass of one Apparatus. Each effect is made
## when it is first needed, then hidden and shown again. The shaders move everything, so an
## effect costs no processor time, and a hidden one costs nothing.

## A falling drop has reached the end of its fall.
signal drop_landed

const DROP_ML := 0.05
const DROP_RADIUS_M := 0.0023        # `size` in drop.gdshader
## Above this flow drops join into a stream.
const STREAM_ML_PER_S := 1.6
const FALLING_DROPS := 8

var _nodes: Dictionary[StringName, GeometryInstance3D] = {}
var _light := Vector4(0.6, 0.6, 0.6, 0.0)
var _flow := 0.0
var _clock := 0.0
var _single := -1.0
var _splash := -1.0
var _interval := 1.0                 # between two drops, as the shader has it
var _fall_s := 0.0                   # that a drop needs from the tip to where it lands


func _init() -> void:
	set_process(false)


func _process(delta: float) -> void:
	var busy := false
	if _flow > 0.0 and _flow < STREAM_ML_PER_S:
		_count_drops(_clock, _clock + delta)
		_clock += delta
		_give(&"drops", &"clock", _clock)
		busy = true
	elif _single >= 0.0:
		if _single < _interval + _fall_s and _single + delta >= _interval + _fall_s:
			drop_landed.emit()
		_single += delta
		_give(&"drops", &"clock", _single)
		busy = _single < 1.2
		if not busy:
			_single = -1.0
			_nodes[&"drops"].visible = false
	if _splash >= 0.0:
		_splash += delta
		_give(&"splash", &"clock", _splash)
		if _splash < 1.0:
			busy = true
		else:
			_splash = -1.0
			_nodes[&"splash"].visible = false
	if not busy:
		set_process(false)


## As in drop.gdshader: a drop leaves the tip at every multiple of the interval.
func _count_drops(from: float, to: float) -> void:
	if floorf((from - _fall_s) / _interval) < floorf((to - _fall_s) / _interval):
		drop_landed.emit()


func set_light(light: Vector4) -> void:
	_light = light
	for node: GeometryInstance3D in _nodes.values():
		node.set_instance_shader_parameter(&"tint", light)


func is_animating() -> bool:
	for node: GeometryInstance3D in _nodes.values():
		if node.visible:
			return true
	return false


## `strength` 0 to 1. `cone` is the wall as in VisualLibrary.cone_between.
func bubbles(strength: float, boiling: float, cone: Vector2, from: float, top: float, stain: Vector3, at: Vector3) -> void:
	var all := maxf(strength, boiling)
	var node := _swarm(&"bubbles", &"bubble", 72, all > 0.0 and top - from > 0.001)
	if node == null:
		return
	node.position = at
	# The library's strengths flatten out, so few bubbles mean a slow Reaction.
	(node as MultiMeshInstance3D).multimesh.visible_instance_count = clampi(roundi(72.0 * all), 5, 72)
	_give(&"bubbles", &"cone", cone)
	_give(&"bubbles", &"from", from)
	_give(&"bubbles", &"top", top)
	_give(&"bubbles", &"size", lerpf(0.0008, 0.0026, boiling))
	_give(&"bubbles", &"speed", lerpf(0.13, 0.24, boiling))
	_give(&"bubbles", &"stain", stain)


func steam(strength: float, mouth: float, at: Vector3) -> void:
	var node := _swarm(&"steam", &"puff", 12, strength > 0.02, 3)
	if node == null:
		return
	node.position = at
	_give(&"steam", &"color", Vector4(0.96, 0.97, 1.0, 0.55))
	_give(&"steam", &"strength", 0.25 + 0.75 * strength)
	_give(&"steam", &"mouth", mouth * 0.8)
	_give(&"steam", &"height", 0.10 + 0.14 * strength)
	_give(&"steam", &"size", 0.012 + mouth * 0.5)


func fumes(strength: float, color: Color, mouth: float, at: Vector3) -> void:
	var node := _swarm(&"fumes", &"puff", 20, strength > 0.0, 3)
	if node == null:
		return
	node.position = at
	_give(&"fumes", &"color", Vector4(color.r, color.g, color.b, 0.55))
	_give(&"fumes", &"strength", 0.2 + 0.8 * strength)
	_give(&"fumes", &"mouth", mouth)
	_give(&"fumes", &"height", 0.07)
	_give(&"fumes", &"period", 4.2)
	_give(&"fumes", &"size", 0.012 + mouth * 0.75)
	_give(&"fumes", &"heavy", 0.7)


## `wild` false draws a burner's flame, true the flame of burning Contents.
func flame(strength: float, color: Color, width: float, height: float, wild: bool, at: Vector3) -> void:
	if not _nodes.has(&"flame"):
		if strength <= 0.0:
			return
		_keep(&"flame", VisualLibrary.instance(VisualLibrary.square(), VisualLibrary.material(&"flame", 3), self, "Flame"))
	var node := _nodes[&"flame"]
	node.visible = strength > 0.0
	if not node.visible:
		return
	node.position = at
	_give(&"flame", &"color", VisualLibrary.rgb(color))
	_give(&"flame", &"strength", 0.55 + 0.45 * strength)
	_give(&"flame", &"width", width)
	_give(&"flame", &"height", height)
	_give(&"flame", &"wild", float(wild))


func set_ceiling(free_height: float) -> void:
	_give(&"flame", &"ceiling", free_height)


func has_flame() -> bool:
	return _nodes.has(&"flame") and _nodes[&"flame"].visible


## Drops or a stream leaving a tip at `at` and landing `fall` metres below.
func flow(mL_per_s: float, color: Color, cloud: Color, fall: float, at: Vector3) -> void:
	_flow = mL_per_s
	var dropping := mL_per_s > 0.0 and mL_per_s < STREAM_ML_PER_S
	# A single drop that is still falling is not taken away by the news that nothing flows.
	if dropping or _single < 0.0:
		_show_drops(dropping, color, cloud, fall, at)
	if dropping:
		_single = -1.0
		_interval = DROP_ML / mL_per_s
		_give(&"drops", &"interval", _interval)
		set_process(true)
	var pouring := mL_per_s >= STREAM_ML_PER_S
	if pouring and not _nodes.has(&"stream"):
		_keep(&"stream", VisualLibrary.instance(VisualLibrary.tube(), VisualLibrary.material(&"stream", 2), self, "Stream"))
	if _nodes.has(&"stream"):
		_nodes[&"stream"].visible = pouring
		if pouring:
			var from := to_global(at)
			_give(&"stream", &"from", from)
			_give(&"stream", &"to", from + Vector3.DOWN * fall)
			_give(&"stream", &"flow", mL_per_s)
			_give(&"stream", &"stain", VisualLibrary.stain(color))
			_give(&"stream", &"cover", Vector4(cloud.r, cloud.g, cloud.b, cloud.a))


## One drop: it swells for a moment and falls.
func drip(color: Color, cloud: Color, fall: float, at: Vector3) -> void:
	if _flow > 0.0:
		return
	if _single >= 0.0 and _single < _interval + _fall_s:
		# Only one is drawn at a time, but the one before has fallen as well.
		drop_landed.emit()
	_show_drops(true, color, cloud, fall, at)
	(_nodes[&"drops"] as MultiMeshInstance3D).multimesh.visible_instance_count = 1
	_interval = 0.25
	_give(&"drops", &"interval", _interval)
	_single = 0.0
	set_process(true)


func splash(color: Color, fall: float, at: Vector3) -> void:
	var node := _swarm(&"splash", &"drop", 26, true, 2, true)
	node.position = at
	var clear := VisualLibrary.stain(color)
	_give(&"splash", &"color", Vector4(clear.x, clear.y, clear.z, 0.0))
	_give(&"splash", &"burst", 1.0)
	_give(&"splash", &"fall", fall)
	_give(&"splash", &"size", 0.003)
	_splash = 0.0
	set_process(true)


## Pieces of a Container of this radius on the bench.
func shards(radius: float) -> void:
	if not _nodes.has(&"shards"):
		var look := VisualLibrary.material(&"shards", 1)
		var dark := VisualLibrary.instance(VisualLibrary.flat_square(), VisualLibrary.material(&"shadow", -2), self, "ShardsShadow")
		var below := dark.material_override as ShaderMaterial
		below.set_shader_parameter(&"footprint", Vector2.ONE * radius * 1.1)
		below.set_shader_parameter(&"spread", radius * 1.4)
		below.set_shader_parameter(&"strength", 0.5)
		dark.position.y = 0.0004
		dark.custom_aabb = AABB(Vector3(-0.2, -0.001, -0.2), Vector3(0.4, 0.002, 0.4))
		_keep(&"shards_shadow", dark)
		_keep(&"shards", VisualLibrary.instance(VisualLibrary.shards(), look, self, "Shards"))
	_nodes[&"shards"].scale = Vector3.ONE * radius
	_nodes[&"shards_shadow"].visible = true


func clear_shards() -> void:
	if _nodes.has(&"shards"):
		_nodes[&"shards"].visible = false
		_nodes[&"shards_shadow"].visible = false


func _show_drops(on: bool, color: Color, cloud: Color, fall: float, at: Vector3) -> void:
	var node := _swarm(&"drops", &"drop", FALLING_DROPS, on, 2, true)
	if node == null:
		return
	node.position = at
	(node as MultiMeshInstance3D).multimesh.visible_instance_count = -1
	var clear := VisualLibrary.stain(color)
	_give(&"drops", &"color", Vector4(clear.x, clear.y, clear.z, cloud.a) if cloud.a < 0.3 else Vector4(cloud.r, cloud.g, cloud.b, cloud.a))
	_give(&"drops", &"count", float(FALLING_DROPS))
	_give(&"drops", &"fall", fall)
	_fall_s = sqrt(maxf(fall - DROP_RADIUS_M, 0.0) / 4.905)


## Returns null while an effect that is off has never been needed.
func _swarm(key: StringName, shader: StringName, count: int, on: bool, priority: int = 0, balls: bool = false) -> GeometryInstance3D:
	if not _nodes.has(key):
		if not on:
			return null
		var made := MultiMeshInstance3D.new()
		made.name = String(key).capitalize()
		# Its own copy, because the number shown belongs to this one.
		made.multimesh = VisualLibrary.swarm(count, balls).duplicate() as MultiMesh
		made.material_override = VisualLibrary.material(shader, priority)
		made.sorting_offset = 0.2
		add_child(made)
		_keep(key, made)
	_nodes[key].visible = on
	return _nodes[key] if on else null


func _keep(key: StringName, node: GeometryInstance3D) -> void:
	node.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	# The shaders move the points, so the engine cannot work out where they are.
	if key != &"shards":
		node.custom_aabb = AABB(Vector3(-0.3, -0.9, -0.3), Vector3(0.6, 1.5, 0.6)) if key in [&"drops", &"stream"] \
				else AABB(Vector3(-0.15, -0.1, -0.15), Vector3(0.3, 0.6, 0.3))
	node.set_instance_shader_parameter(&"tint", _light)
	_nodes[key] = node


func _give(key: StringName, parameter: StringName, value: Variant) -> void:
	if _nodes.has(key):
		(_nodes[key].material_override as ShaderMaterial).set_shader_parameter(parameter, value)
