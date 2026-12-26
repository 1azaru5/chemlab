extends SceneTree
## Plays the hands-on steps of calorimetry, gravimetric analysis and gas evolution with keys and
## mouse, and checks that the Guided Experiments see them.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/play_experiments.gd -- --only=gas [--shots=/abs/folder]

var d: LabDriver
var session: LabSession
var sim: LabSimulation


func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	var only := "calorimetry"
	for argument: String in OS.get_cmdline_user_args():
		if argument.begins_with("--only="):
			only = argument.trim_prefix("--only=")
	d = LabDriver.new(self)
	await d.open(only)
	session = d.lab.session
	sim = session.simulation
	for item: String in ["goggles", "gloves", "lab_coat"]:
		session.wear(item, true)
	await call("_" + only)
	await d.wait(0.3)
	var steps: Array = sim.guided_state().steps
	d.check(steps.slice(0, steps.size() - 1).all(func(s: Dictionary) -> bool: return s.done),
			"every hands-on step is done: %s" % str(steps.map(func(s: Dictionary) -> String: return "%s %s" % [s.id, s.done])))
	print("  Safety Score ", session.safety.score)
	await d.finish()


func _bottle(id: String, into: LabItem, amount_mL: float, pull: float = 60.0, up: float = -1.0) -> void:
	d.lab.hand.take("reagent", id)
	await d.look(into, up)
	await d.pour_until(func() -> bool: return into.liquid_mL() >= amount_mL, pull)
	d.lab.hand.put_back()


func _pour(from: LabItem, into: LabItem, back: Vector3, pull: float = 60.0) -> void:
	await d.pick_up(from)
	await d.look(into)
	await d.pour_until(func() -> bool: return from.liquid_mL() < 0.5, pull)
	await d.set_down(back)


func _calorimetry() -> void:
	await d.walk_to(0.35, 1.9)
	await d.walk_to(0.35, 1.25)
	var cup := await d.bring("apparatus", "calorimeter", Vector3(0.35, 0.9, 0.5))
	var acid := await d.bring("apparatus", "cylinder_100", Vector3(0.1, 0.9, 0.5))
	var base := await d.bring("apparatus", "cylinder_100", Vector3(0.6, 0.9, 0.5))
	await _bottle("hcl_1m", acid, 49.0)
	await _bottle("naoh_1m", base, 49.0)
	await _pour(acid, cup, Vector3(0.1, 0.9, 0.5))
	d.lab.hand.take("apparatus", "thermometer")
	var thermometer := d.lab.hand.held
	await d.put_into(cup, 0.08)
	await d.wait(16.0)
	await d.look(thermometer, 0.2)
	await d.tap(&"note_reading")
	var first: float = sim.read(thermometer.id).value
	await _pour(base, cup, Vector3(0.6, 0.9, 0.5), 110.0)
	await d.look(cup, 0.04)
	d.send(&"stir", true)
	await d.wait(16.0)
	d.send(&"stir", false)
	await d.look(thermometer, 0.2)
	await d.tap(&"note_reading")
	await d.tap(&"close_up")
	await d.wait(0.6)
	await d.picture("thermometer")
	await d.tap(&"close_up")
	await d.wait(0.6)
	var rise: float = sim.read(thermometer.id).value - first
	# 50 mL of 1 M each: 0.05 mol x 55.8 kJ/mol in 100 g of water gives about 6.5 K.
	d.check(rise > 5.0 and rise < 7.5, "the temperature rises by %.1f °C" % rise)


func _gravimetric() -> void:
	# Weigh the paper.
	await d.walk_to(1.0, 2.0)
	await d.walk_to(-3.4, 2.0)
	await d.walk_to(-3.75, 2.45)
	var balance: LabItem = null
	for id: int in session.items:
		if session.items[id].shape == "balance":
			balance = session.items[id]
	d.lab.hand.take("apparatus", "filter_paper")
	var paper := d.lab.hand.held
	await d.put_into(balance, 0.066)
	await d.wait(6.0)
	await d.look(paper)
	await d.tap(&"note_reading")
	await d.pick_up(paper)
	# Everything to the south bench, near the oven.
	await d.walk_to(-1.0, 2.1)
	await d.walk_to(-0.75, 2.4)
	await d.set_down(Vector3(-0.2, 0.9, 2.95))
	var beaker := await d.bring("apparatus", "beaker_250", Vector3(-0.5, 0.9, 2.95))
	var sample := await d.bring("apparatus", "beaker_100", Vector3(-0.75, 0.9, 2.95))
	var catcher := await d.bring("apparatus", "beaker_600", Vector3(-1.05, 0.9, 2.95))
	d.lab.hand.take("apparatus", "filter_funnel")
	var funnel := d.lab.hand.held
	await d.put_into(catcher, 0.08)
	await d.pick_up(paper)
	await d.put_into(funnel, 0.18)
	await _bottle("sulfate_unknown", sample, 40.0)
	d.lab.hand.take("apparatus", "pipette_25")
	var pipette := d.lab.hand.held
	await d.look(sample)
	d.send(&"switch", true)
	await d.until(func() -> bool: return pipette.liquid_mL() > 24.99, 15.0)
	d.send(&"switch", false)
	d.check(absf(pipette.liquid_mL() - 25.0) < 0.01, "the pipette is filled to the mark: %.3f mL" % pipette.liquid_mL())
	await d.look(beaker)
	await d.tap(&"use")
	await d.wait(3.0)
	await d.picture("pipette")
	d.check(await d.until(func() -> bool: return pipette.liquid_mL() < 0.02, 60.0), "the pipette runs out by itself")
	d.lab.hand.put_back()
	d.lab.hand.take("reagent", "bacl2_0_1m")
	await d.look(beaker)
	d.send(&"stir", true)
	await d.pour_until(func() -> bool: return beaker.liquid_mL() > 55.0, 40.0)
	d.send(&"stir", false)
	d.lab.hand.put_back()
	d.check(beaker.solid_g() > 0.1, "a precipitate forms: %.3f g" % beaker.solid_g())
	# Filter in portions, then rinse with water three times.
	sim.set_time_scale(10)
	var whole := beaker.solid_g()
	for round_of: int in 4:
		await d.pick_up(beaker)
		await d.look(funnel, 0.19)
		for portion: int in 6:
			if beaker.liquid_mL() < 0.3:
				break
			# Swirl while pouring, so that the solid comes along.
			d.send(&"stir", true)
			await d.wait(0.6)
			await d.pour_until(func() -> bool: return paper.liquid_mL() > 18.0 or beaker.liquid_mL() < 0.3, 60.0)
			d.send(&"stir", false)
			if round_of == 0 and portion == 1:
				await d.picture("filter")
			await d.until(func() -> bool: return paper.liquid_mL() < 3.0, 60.0)
		await d.set_down(Vector3(-0.5, 0.9, 2.95))
		if round_of < 3:
			await _bottle("water", beaker, beaker.liquid_mL() + 15.0)
	await d.wait(3.0)
	d.check(paper.solid_g() > whole * 0.9, "the solid is in the paper: %.3f of %.3f g" % [paper.solid_g(), whole])
	# Into the oven.
	var oven: LabItem = null
	for id: int in session.items:
		if session.items[id].shape == "drying_oven":
			oven = session.items[id]
	await d.walk_to(-1.7, 2.1)
	await d.aim_at(oven.global_transform * Vector3(0.1, 0.65, 0.275))
	await d.tap(&"switch")
	d.check(oven.is_on(), "the oven heats")
	await d.aim_at(oven.global_transform * Vector3(0.0, 0.3, 0.275))
	await d.tap(&"switch")
	await d.wait(0.8)
	d.check(oven.door > 0.9, "the oven is open")
	await d.look(funnel, 0.19)
	await d.tap(&"use")
	d.check(d.lab.hand.held == paper, "the paper is lifted out of the funnel")
	await d.aim_at(oven.global_transform * Vector3(0.0, 0.333, 0.05))
	await d.tap(&"use")
	d.check(paper.host == oven, "the paper is in the oven (%s)" % d.lab.prompt.message())
	await d.picture("oven")
	await d.aim_at(oven.global_transform * Vector3(-0.2, 0.05, 0.275))
	await d.tap(&"switch")
	await d.wait(0.8)
	d.check(oven.door < 0.1, "the oven is closed")
	sim.set_time_scale(60)
	await d.wait(100.0)
	await d.aim_at(oven.global_transform * Vector3(0.0, 0.3, 0.275))
	await d.tap(&"switch")
	await d.wait(0.8)
	await d.pick_up(paper)
	await d.walk_to(-3.4, 2.0)
	await d.walk_to(-3.75, 2.45)
	await d.put_into(balance, 0.066)
	await d.wait(8.0)
	sim.set_time_scale(1)
	await d.wait(3.0)
	await d.look(paper)
	await d.tap(&"note_reading")


func _gas() -> void:
	# Weigh the ribbon.
	await d.walk_to(1.0, 2.0)
	await d.walk_to(-3.4, 2.0)
	await d.walk_to(-3.75, 2.45)
	var balance: LabItem = null
	for id: int in session.items:
		if session.items[id].shape == "balance":
			balance = session.items[id]
	d.lab.hand.take("apparatus", "weighing_boat")
	var boat := d.lab.hand.held
	await d.put_into(balance, 0.066)
	await d.wait(6.0)
	await d.look(boat, 0.01)
	await d.tap(&"switch")
	d.lab.hand.take("reagent", "mg_ribbon")
	await d.look(boat, 0.01)
	await d.pour_until(func() -> bool: return boat.solid_g() > 0.036, -160.0)
	d.lab.hand.put_back()
	await d.wait(5.0)
	await d.look(boat, 0.01)
	await d.tap(&"note_reading")
	print("  magnesium: %.4f g" % boat.solid_g())
	await d.pick_up(boat, 0.01)
	await d.walk_to(-2.5, 1.9)
	await d.walk_to(1.8, 1.8)
	await d.walk_to(1.9, -1.9)
	await d.walk_to(1.3, -2.3)
	await d.set_down(Vector3(1.0, 0.9, -2.95))
	# The trough is filled at the sink.
	var sink := Vector3(1.36, 0.9, -3.0)
	d.lab.hand.take("apparatus", "water_trough")
	var trough := d.lab.hand.held
	await d.aim_at(sink)
	d.send(&"switch", true)
	await d.wait(1.0)
	await d.picture("sink")
	d.check(await d.until(func() -> bool: return trough.liquid_mL() > 4000.0, 30.0), "the trough fills up: %.0f mL" % trough.liquid_mL())
	d.send(&"switch", false)
	await d.walk_to(0.4, -2.3)
	await d.set_down(Vector3(0.45, 0.9, -3.0))
	var tube_result := d.lab.hand.take("apparatus", "gas_tube_50")
	var tube: LabItem = tube_result.item
	await d.look(trough, 0.09)
	await d.tap(&"switch")
	d.check(tube.liquid_mL() > 49.0, "the tube fills under water: %.1f mL" % tube.liquid_mL())
	await d.tap(&"use")
	d.check(tube.slot == "trough" and tube.is_inverted(), "it stands upside down in the trough")
	await d.picture("tube")
	var flask := await d.bring("apparatus", "flask_125", Vector3(0.1, 0.9, -2.95))
	var cylinder := await d.bring("apparatus", "cylinder_100", Vector3(-0.1, 0.9, -2.95))
	await _bottle("hcl_1m", cylinder, 49.0)
	await _pour(cylinder, flask, Vector3(-0.1, 0.9, -2.95))
	await d.pick_up(boat, 0.01)
	await d.look(flask, 0.06)
	await d.pour_until(func() -> bool: return boat.solid_g() < 0.0005, 260.0)
	await d.set_down(Vector3(-0.4, 0.9, -2.95))
	d.lab.hand.take("apparatus", "stopper_tube")
	await d.put_into(flask, 0.06)
	await d.picture("gas")
	sim.set_time_scale(10)
	await d.wait(30.0)
	sim.set_time_scale(1)
	d.check(tube.state.gas_volume_mL > 20.0, "hydrogen collects: %.1f mL" % tube.state.gas_volume_mL)
	await d.look(tube, 0.0)
	await d.tap(&"close_up")
	await d.wait(0.8)
	d.mouse(Vector2(0.0, d.lab.close_up.rise() / 0.0002))
	await d.wait(0.3)
	await d.picture("gas_level")
	sim.record_reading("gas", snappedf(tube.state.gas_volume_mL, 0.1), "mL")
	await d.wait(0.3)
