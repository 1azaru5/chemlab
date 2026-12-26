extends SceneTree
## Works at the bench with keys and mouse and checks what can be heard: each action has its sound,
## at the right moment, and lasting sounds end with what makes them.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/play_sound.gd [-- --part=1 or --part=2]

const LASTING: Array[StringName] = [&"pour_trickle", &"pour_stream", &"pour_solid", &"swirl", &"burner_flame"]

var d: LabDriver
var lab: LabGame
var heard: Array[StringName] = []


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	d = LabDriver.new(self)
	for what: StringName in LASTING:
		var loop := LabSound.LASTING[what] as AudioStreamWAV
		d.check(loop.loop_mode == AudioStreamWAV.LOOP_FORWARD and loop.format == AudioStreamWAV.FORMAT_16_BITS, "%s loops, uncompressed" % what)
	await d.open()
	lab = d.lab
	lab.sound.played.connect(func(what: StringName) -> void: heard.append(what))
	await d.walk_to(-0.75, 1.3)
	d.check(heard.is_empty() and _lasting() == [], "the lab begins in silence: %s %s" % [heard, _lasting()])

	var part := ""
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--part="):
			part = argument.trim_prefix("--part=")
	if part != "2":
		await _by_hand()
	if part != "1":
		if part == "":
			lab.start_session({"seed": 7, "guided": "", "ambient_C": 25.0, "pressure_kPa": 101.325})
			await d.walk_to(-0.75, 1.3)
			heard.clear()
		await _by_itself()
	await d.finish()


## What the hand does.
func _by_hand() -> void:
	# Putting down: small glass, large glass, and metal, which has no sound yet.
	await d.bring("apparatus", "burette_stand", Vector3(-0.75, 0.9, 0.42))
	_only([], "a metal stand")
	var beaker := await d.bring("apparatus", "beaker_100", Vector3(-0.35, 0.9, 0.45))
	_only([&"glass_down_small"], "a small beaker")
	var large := await d.bring("apparatus", "beaker_600", Vector3(-1.2, 0.9, 0.45))
	_only([&"glass_down_large"], "a large beaker")
	await d.bring("reagent", "water", Vector3(-0.05, 0.9, 0.45))
	_only([&"glass_down_large"], "a full bottle")

	# Pouring: a drop, a thin stream, a full pour, and grains.
	lab.hand.take("reagent", "water")
	await d.look(beaker, 0.05)
	await d.tap(&"use")
	_only([&"drop"], "a click with a bottle")
	d.send(&"use", true)
	await d.wait(0.5)
	d.mouse(Vector2(0.0, -400.0))
	await d.wait(0.5)
	d.check(_lasting() == [&"pour_trickle"], "a slow pour trickles: %s at %.1f mL/s" % [_lasting(), lab.hand.flow_mL_s])
	var loud := await _loudest(0.5)
	d.check(loud > -45.0 and loud < -3.0, "it comes out of the program: %.1f dB" % loud)
	d.send(&"use", false)
	await d.wait(0.4)
	d.check(_lasting() == [], "it ends with the pour: %s" % [_lasting()])
	await d.look(large, 0.1)
	d.send(&"use", true)
	await d.wait(0.3)
	d.mouse(Vector2(0.0, 120.0))
	await d.wait(0.5)
	d.check(&"pour_stream" in _lasting(), "a fast pour rushes: %s at %.1f mL/s" % [_lasting(), lab.hand.flow_mL_s])
	paused = true
	await create_timer(0.3).timeout
	loud = await _loudest(0.3)
	d.check(loud < -100.0, "nothing is heard while the lab is paused: %.1f dB" % loud)
	paused = false
	d.send(&"use", false)
	await d.wait(0.4)
	d.check(_lasting() == [], "and ends: %s" % [_lasting()])
	lab.hand.put_back()
	lab.hand.take("reagent", "nacl")
	await d.look(beaker, 0.05)
	d.send(&"use", true)
	await d.wait(1.0)
	d.check(_lasting() == [&"pour_solid"], "a solid is dry: %s" % [_lasting()])
	d.send(&"use", false)
	await d.wait(0.4)
	lab.hand.put_back()
	_only([], "pouring")

	# Swirling, then stirring with the rod.
	d.send(&"stir", false)
	await d.look(beaker, 0.05)
	d.send(&"stir", true)
	await d.wait(1.5)
	d.check(_lasting() == [&"swirl"], "liquid is swirled: %s" % [_lasting()])
	_only([], "swirling touches nothing")
	d.send(&"stir", false)
	lab.hand.take("apparatus", "stirring_rod")
	await d.look(beaker, 0.05)
	d.send(&"stir", true)
	await d.wait(3.0)
	d.check(heard.size() >= 2 and heard.size() <= 9 and heard.all(func(what: StringName) -> bool: return what == &"rod_touch"), "the rod touches the glass now and then: %s" % [heard])
	d.send(&"stir", false)
	await d.wait(0.3)
	d.check(_lasting() == [], "stirring ends: %s" % [_lasting()])
	lab.hand.put_back()
	heard.clear()


## What runs, burns and breaks.
func _by_itself() -> void:
	var beaker := await d.bring("apparatus", "beaker_100", Vector3(-0.35, 0.9, 0.45))
	await _burette(await d.bring("apparatus", "burette_stand", Vector3(-0.75, 0.9, 0.42)))
	await _burner()
	await _filter()
	await _last_of_it(beaker)

	# Dropped on the floor: it breaks, and is not heard standing.
	lab.hand.take("apparatus", "flask_125")
	await d.aim_at(Vector3(-0.75, 0.6, 1.0))
	await d.walk_to(-0.75, 1.9)
	heard.clear()
	await d.aim_at(Vector3(-0.75, 0.6, 1.5))
	await d.tap(&"let_go")
	await d.wait(0.3)
	_only([&"glass_break"], "a dropped flask")

	# The setting, and back to the menu.
	var settings := LabSettings.new()
	settings.set_value("volume", 0.5)
	settings.apply(root, null)
	d.check(is_equal_approx(AudioServer.get_bus_volume_linear(0), 0.5) and not AudioServer.is_bus_mute(0), "half the volume")
	settings.set_value("volume", 0.0)
	settings.apply(root, null)
	d.check(AudioServer.is_bus_mute(0), "no sound at all")
	settings.set_value("volume", 1.0)
	settings.apply(root, null)
	d.check(is_equal_approx(AudioServer.get_bus_volume_linear(0), 1.0) and not AudioServer.is_bus_mute(0), "full volume again")


## Every drop that lands in the flask is heard once, whether it falls alone or in a row.
func _burette(stand: LabItem) -> void:
	lab.hand.take("apparatus", "burette_50")
	var burette := lab.hand.held
	await d.put_into(stand, 0.008)
	lab.hand.take("apparatus", "flask_250")
	await d.put_into(stand, 0.008)
	lab.session.simulation.add_reagent(burette.id, "water", 20.0)
	lab.session.refresh(burette)
	heard.clear()
	var before := burette.liquid_mL()
	lab.session.release_drop(burette)
	await d.wait(0.1)
	d.check(heard.is_empty(), "the drop is still falling: %s" % [heard])
	await d.wait(0.8)
	_only([&"drop"], "one drop from the burette")
	for i: int in 3:
		lab.session.release_drop(burette)
		await d.wait(0.1)
	d.check(burette.view.is_animating(), "the drop is drawn while it falls")
	await d.wait(0.8)
	_only([&"drop", &"drop", &"drop"], "three quick drops")
	before = burette.liquid_mL()
	lab.session.turn_stopcock(burette, 0.5)
	await d.wait(4.0)
	lab.session.turn_stopcock(burette, 0.0)
	await d.wait(0.6)
	var drops := (before - burette.liquid_mL()) / 0.05
	d.check(heard.size() > 3 and absf(heard.size() - drops) <= 1.5, "as many drops are heard as have fallen: %d of %.1f" % [heard.size(), drops])
	heard.clear()


func _burner() -> void:
	var burner := await d.bring("apparatus", "bunsen_burner", Vector3(-0.05, 0.9, 0.45))
	heard.clear()
	await d.look(burner, 0.05)
	await d.tap(&"switch")
	await d.wait(0.5)
	_only([&"burner_light"], "lighting the burner")
	d.check(_lasting() == [&"burner_flame"], "the flame goes on: %s" % [_lasting()])
	await d.tap(&"switch")
	await d.wait(0.3)
	_only([&"burner_out"], "turning it off")
	d.check(_lasting() == [], "the flame is gone: %s" % [_lasting()])


## A suspension runs through a filter.
func _filter() -> void:
	var under := await d.bring("apparatus", "flask_250", Vector3(-1.2, 0.9, 0.7))
	lab.hand.take("apparatus", "filter_funnel")
	var funnel := lab.hand.held
	await d.put_into(under, 0.08)
	lab.hand.take("apparatus", "filter_paper")
	var paper := lab.hand.held
	await d.put_into(funnel, 0.18)
	heard.clear()
	lab.session.simulation.add_reagent(paper.id, "water", 2.0)
	lab.session.refresh(paper)
	var dripped := await d.until(func() -> bool: return &"drop" in heard or lab.sound.is_heard(&"pour_trickle"), 15.0)
	d.check(dripped, "a filter is heard: %.2f mL/s" % paper.state.get("flow_mL_per_s", 0.0))
	lab.session.set_time_scale(60)
	d.check(await d.until(func() -> bool: return paper.state.get("flow_mL_per_s", 0.0) <= 0.0, 120.0), "it runs dry")
	lab.session.set_time_scale(1)
	await d.wait(0.3)
	heard.clear()
	await d.wait(1.0)
	d.check(heard.is_empty() and _lasting() == [], "and is silent then: %s %s" % [heard, _lasting()])


## The last of a liquid sounds wet to the end, and nothing swirls in an empty glass.
func _last_of_it(into: LabItem) -> void:
	lab.hand.take("apparatus", "cylinder_10")
	var cylinder := lab.hand.held
	lab.session.simulation.add_reagent(cylinder.id, "water", 2.0)
	lab.session.refresh(cylinder)
	await d.look(into, 0.05)
	var dry := [false]
	d.send(&"stir", true)
	d.send(&"use", true)
	await d.until(func() -> bool:
		dry[0] = dry[0] or lab.hand.flow_g_s > 0.0
		return cylinder.liquid_mL() < 0.05, 20.0)
	await d.wait(0.3)
	d.check(not dry[0], "a liquid never sounds like grains")
	d.check(&"swirl" not in _lasting(), "nothing swirls in an empty cylinder: %s" % [_lasting()])
	d.send(&"use", false)
	d.send(&"stir", false)
	await d.wait(0.2)
	lab.hand.put_back()


func _only(expected: Array[StringName], what: String) -> void:
	d.check(heard == expected, "%s: heard %s, not %s" % [what, heard, expected])
	heard.clear()


func _lasting() -> Array[StringName]:
	return LASTING.filter(func(what: StringName) -> bool: return lab.sound.is_heard(what))


## What leaves the program, in dB under full scale.
func _loudest(seconds: float) -> float:
	var most := -200.0
	var end := Time.get_ticks_msec() + int(seconds * 1000.0)
	while Time.get_ticks_msec() < end:
		await process_frame
		most = maxf(most, maxf(AudioServer.get_bus_peak_volume_left_db(0, 0), AudioServer.get_bus_peak_volume_right_db(0, 0)))
	return most
