class_name LabSound
extends Node3D
## Everything that is heard in the lab. It listens to the Session and watches the hand, and never
## changes anything. The sounds themselves are made by art/sounds/bench.py.
##
## A short sound is played once with play(). A lasting one, such as a stream or a flame, is asked
## for again in every frame with _want(). As soon as nobody asks any more, it fades out.

## A short sound has begun. For tests.
signal played(what: StringName)

const ONCE: Dictionary[StringName, AudioStream] = {
	&"glass_down_small": preload("res://assets/sounds/glass_down_small.tres"),
	&"glass_down_large": preload("res://assets/sounds/glass_down_large.tres"),
	&"glass_break": preload("res://assets/sounds/glass_break.tres"),
	&"drop": preload("res://assets/sounds/drop.tres"),
	&"rod_touch": preload("res://assets/sounds/rod_touch.tres"),
	&"burner_light": preload("res://assets/sounds/burner_light.tres"),
	&"burner_out": preload("res://assets/sounds/burner_out.tres"),
}
const LASTING: Dictionary[StringName, AudioStream] = {
	&"pour_trickle": preload("res://assets/sounds/pour_trickle_01.wav"),
	&"pour_stream": preload("res://assets/sounds/pour_stream_01.wav"),
	&"pour_solid": preload("res://assets/sounds/pour_solid_01.wav"),
	&"swirl": preload("res://assets/sounds/swirl_01.wav"),
	&"burner_flame": preload("res://assets/sounds/burner_flame_01.wav"),
}
## Glass by its shape in apparatus.json. The rest is metal, plastic, foam or paper.
const GLASS: Array[String] = ["beaker", "erlenmeyer", "test_tube", "burette", "pipette", "cylinder", "funnel",
		"gas_tube", "bottle", "thermometer", "stirring_rod"]
const LARGE_ML := 500.0              # glass that holds this much sounds large
const VOICES := 12                   # short sounds at the same time
const NEAR_M := 1.0                  # full loudness up to here, then half at twice the distance
const FADE_S := 0.08
const CATCHES_S := 0.4               # a flame grows out of the sound of lighting it
const GRAINS_S := 0.25               # a few grains, or what is tipped off the spatula
const DROPPED_DB := 3.0              # dropped and still whole, against put down
const DRIPS_ML_S := 0.3               # a filter that runs faster trickles
const DROP_ML := 0.05
const SWIRLS_ML := 0.5               # more than the film that stays on emptied glass
const SLOW_ML_S := 0.5               # the hand pours between these, see LabHand
const FAST_ML_S := 80.0
const SLOW_G_S := 0.01
const FAST_G_S := 2.0

var session: LabSession
var hand: LabHand

var _voices: Array[AudioStreamPlayer3D] = []
var _next := 0
var _lasting: Dictionary[String, AudioStreamPlayer3D] = {}
var _gains: Dictionary[String, float] = {}        # how far each has faded in, 0 to 1
var _wanted: Dictionary[String, bool] = {}
var _landed: Dictionary[LabItem, float] = {}      # what has come down since the last frame, and how fast
var _lit: Dictionary[LabItem, bool] = {}
var _grains_s := 0.0
var _grains_at := Vector3.ZERO
var _until_touch := 0.0
var _filtered: Dictionary[int, float] = {}        # share of the next drop under each filter, by id


func setup(new_session: LabSession, new_hand: LabHand) -> void:
	session = new_session
	hand = new_hand
	for i: int in VOICES:
		_voices.append(_player(null))
	session.landed.connect(func(item: LabItem, speed: float) -> void:
		_landed[item] = maxf(speed, _landed.get(item, 0.0)))
	session.item_added.connect(func(item: LabItem) -> void:
		if item.view != null:
			item.view.drop_landed.connect(_on_drop_landed.bind(item)))
	session.item_removed.connect(func(item: LabItem) -> void:
		_filtered.erase(item.id)
		_landed.erase(item)
		_lit.erase(item))
	session.event_happened.connect(_on_event)
	session.started.connect(func(_options: Dictionary) -> void: silence())
	hand.drop_fell.connect(func(at: Vector3) -> void: play(&"drop", at))
	hand.grains_fell.connect(func(at: Vector3) -> void:
		_grains_s = GRAINS_S
		_grains_at = at)


## Plays a short sound at a place in the lab.
func play(what: StringName, at: Vector3, louder_db: float = 0.0) -> void:
	var voice := _voices[_next]
	_next = (_next + 1) % VOICES
	voice.stream = ONCE[what]
	voice.global_position = at
	voice.volume_db = linear_to_db(_nearness(at)) + louder_db
	voice.play()
	played.emit(what)


## Whether a lasting sound can be heard now.
func is_heard(what: StringName) -> bool:
	for key: String in _lasting:
		if key.get_slice(" ", 0) == what:
			return true
	return false


## Stops everything at once, for example on the way to the menu.
func silence() -> void:
	for voice: AudioStreamPlayer3D in _voices:
		voice.stop()
	for key: String in _lasting:
		_lasting[key].queue_free()
	_lasting.clear()
	_gains.clear()
	_landed.clear()
	_lit.clear()
	_filtered.clear()
	_grains_s = 0.0


## What the hand was doing ends when a menu opens, so it must not be heard again afterwards.
## Flames burn on.
func _notification(what: int) -> void:
	if what != NOTIFICATION_PAUSED:
		return
	_grains_s = 0.0
	for key: String in _lasting.keys():
		if not key.begins_with("burner_flame"):
			_end(key)


func _process(delta: float) -> void:
	if session == null:
		return
	_wanted.clear()
	if session.running:
		_hear_landings()
		_hear_pouring(delta)
		_hear_stirring(delta)
		_hear_burners(delta)
		_hear_filters(delta)
	for key: String in _lasting.keys():
		if not _wanted.has(key):
			_gains[key] -= delta / FADE_S
			if _gains[key] <= 0.0:
				_end(key)
			else:
				_lasting[key].volume_linear = minf(_lasting[key].volume_linear, _gains[key])


## Glass that broke when it came down is heard breaking, not standing.
func _hear_landings() -> void:
	for item: LabItem in _landed:
		if item.broken or item.shape not in GLASS or item.kind == "wash_bottle" or item.slot in ["trough", "paper"]:
			continue
		if item.slot == "probe":
			play(&"rod_touch", item.global_position)
			continue
		var large: bool = item.entry.get("capacity_mL", 0.0) >= LARGE_ML
		play(&"glass_down_large" if large else &"glass_down_small", item.global_position, DROPPED_DB if _landed[item] > 0.0 else 0.0)
	_landed.clear()


func _hear_pouring(delta: float) -> void:
	if hand.flow_mL_s > 0.0:
		var share := _share(hand.flow_mL_s, SLOW_ML_S, FAST_ML_S)
		var stream := smoothstep(0.35, 0.8, share)
		_want("pour_trickle", hand.flow_at, lerpf(0.55, 1.0, minf(share / 0.35, 1.0)) * sqrt(1.0 - 0.8 * stream), delta)
		if stream > 0.0:
			_want("pour_stream", hand.flow_at, sqrt(stream), delta)
	if hand.flow_g_s > 0.0:
		_want("pour_solid", hand.flow_at, lerpf(0.25, 1.0, _share(hand.flow_g_s, SLOW_G_S, FAST_G_S)), delta)
	elif _grains_s > 0.0:
		_grains_s -= delta
		_want("pour_solid", _grains_at, 0.6, delta)


func _hear_stirring(delta: float) -> void:
	var item := hand.stirred()
	if item == null or item.liquid_mL() < SWIRLS_ML:
		_until_touch = 0.15
		return
	var at := item.view.surface_point()
	_want("swirl", at, 1.0, delta)
	if hand.held != null and hand.held.kind == "stirring_rod":
		_until_touch -= delta
		if _until_touch <= 0.0:
			# About one turn of the rod, but never in step with it.
			_until_touch = randf_range(0.35, 1.0)
			play(&"rod_touch", at)


func _hear_burners(delta: float) -> void:
	for id: int in session.items:
		var item := session.items[id]
		if item.shape != "bunsen_burner":
			continue
		var at := item.place_of("flame")
		var on := item.is_on() and not item.broken
		if on != _lit.get(item, false):
			_lit[item] = on
			play(&"burner_light" if on else &"burner_out", at)
		if on:
			_want("burner_flame %d" % id, at, lerpf(0.45, 1.25, item.state.get("level", 0.5)), delta, CATCHES_S)


## What runs through a filter paper drips from the funnel around it. No drops are drawn there.
func _hear_filters(delta: float) -> void:
	for id: int in session.items:
		var paper := session.items[id]
		var flow: float = paper.state.get("flow_mL_per_s", 0.0) if paper.slot == "paper" else 0.0
		if flow <= 0.0 or paper.host.host == null:
			continue
		var at := paper.host.host.view.surface_point()
		if flow > DRIPS_ML_S:
			_want("pour_trickle %d" % id, at, 0.5, delta)
			continue
		_filtered[id] = _filtered.get(id, 0.0) + delta * flow / DROP_ML
		if _filtered[id] >= 1.0:
			_filtered[id] = fmod(_filtered[id], 1.0)
			play(&"drop", at)


func _on_drop_landed(item: LabItem) -> void:
	var into := session.receiver_of(item)
	if session.running and into != null:
		play(&"drop", into.view.surface_point())


func _on_event(event: Dictionary) -> void:
	var item: LabItem = session.items.get(int(event.get("apparatus", 0)))
	if event.type == "broke" and item != null:
		play(&"glass_break", item.global_position)


## Asks for a lasting sound in this frame. `key` begins with its name in LASTING; what follows
## tells two of the same kind apart.
func _want(key: String, at: Vector3, loudness: float, delta: float, grows_s: float = FADE_S) -> void:
	_wanted[key] = true
	if not _lasting.has(key):
		_lasting[key] = _player(LASTING[StringName(key.get_slice(" ", 0))])
		_gains[key] = 0.0
		# Not from the beginning, or two pours in a row would sound the same.
		_lasting[key].play(randf() * _lasting[key].stream.get_length())
	_gains[key] = minf(_gains[key] + delta / grows_s, 1.0)
	_lasting[key].global_position = at
	_lasting[key].volume_linear = _gains[key] * loudness * _nearness(at)


func _end(key: String) -> void:
	_lasting[key].queue_free()
	_lasting.erase(key)
	_gains.erase(key)


## Where a flow lies between the slowest and the fastest, 0 to 1. Each step multiplies it.
func _share(flow: float, slow: float, fast: float) -> float:
	return clampf(log(flow / slow) / log(fast / slow), 0.0, 1.0)


## The engine would make near things louder than they were made, and distant ones dull.
func _nearness(at: Vector3) -> float:
	var ear := get_viewport().get_camera_3d()
	return minf(NEAR_M / maxf(ear.global_position.distance_to(at), 0.01), 1.0) if ear != null else 1.0


func _player(stream: AudioStream) -> AudioStreamPlayer3D:
	var player := AudioStreamPlayer3D.new()
	player.stream = stream
	player.attenuation_model = AudioStreamPlayer3D.ATTENUATION_DISABLED
	player.attenuation_filter_cutoff_hz = 20500.0      # off
	player.panning_strength = 0.6
	add_child(player)
	return player
