extends SceneTree
## Plays the whole titration with keys and mouse: protective equipment, weighing, dissolving,
## filling the burette, titrating to the first lasting pink in close-up mode.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/play_titration.gd [-- --shots=/abs/folder]

func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	var d := LabDriver.new(self)
	await d.open("titration")
	var lab := d.lab
	var session := lab.session
	await d.picture("start")

	# Protective equipment from the hooks.
	await d.walk_to(1.75, 2.6)
	for hook: String in ["lab_coat", "goggles", "gloves"]:
		var spot := lab.stock.get_node("Spot_hook_" + hook) as LabSpot
		await d.aim_at(spot.global_position)
		if hook == "lab_coat":
			await d.picture("hooks")
		await d.tap(&"use")
	await d.wait(0.2)
	d.check(session.safety.ppe == {"goggles": true, "gloves": true, "lab_coat": true}, "everything is worn: %s" % session.safety.ppe)

	# Weigh about 0.5 g of KHP.
	await d.walk_to(1.0, 2.0)
	await d.walk_to(-3.4, 2.0)
	await d.walk_to(-3.75, 2.45)
	var balance: LabItem = null
	for id: int in session.items:
		if session.items[id].shape == "balance" and (balance == null or session.items[id].global_position.x > balance.global_position.x):
			balance = session.items[id]
	d.lab.hand.take("apparatus", "weighing_boat")
	var boat := lab.hand.held
	await d.put_into(balance, 0.066)
	await d.wait(6.0)
	await d.look(boat, 0.01)
	await d.tap(&"switch")
	await d.wait(1.0)
	d.check(absf(session.simulation.read(balance.id).value) < 0.005, "the balance is set to zero: %s" % session.simulation.read(balance.id).text)
	d.lab.hand.take("reagent", "khp")
	await d.look(boat, 0.01)
	await d.pour_until(func() -> bool: return session.simulation.read(balance.id).value > 0.45, 0.0)
	lab.hand.put_back()
	await d.wait(6.0)
	await d.look(boat, 0.01)
	await d.tap(&"note_reading")
	await d.picture("weighed")
	await d.tap(&"close_up")
	await d.wait(0.6)
	print("  boat: ", boat.state.solid)
	await d.picture("balance_close")
	await d.tap(&"close_up")
	await d.wait(0.5)
	var grams: float = session.simulation.read(balance.id).value
	print("  weighed ", grams, " g")
	d.check(grams > 0.4 and grams < 0.7, "about 0.5 g")

	# To the bench: stand, burette and flask.
	await d.pick_up(boat, 0.01)
	await d.walk_to(-3.2, 2.0)
	await d.walk_to(-0.75, 1.3)
	await d.set_down(Vector3(-0.35, 0.9, 0.45))
	var stand := await d.bring("apparatus", "burette_stand", Vector3(-0.75, 0.9, 0.42))
	d.lab.hand.take("apparatus", "burette_50")
	var burette := lab.hand.held
	await d.aim_at(stand.global_position + Vector3(-0.078, 0.5, 0.0))
	await d.picture("ghost")
	await d.put_into(stand, 0.008)
	d.lab.hand.take("apparatus", "flask_250")
	var flask := lab.hand.held
	await d.put_into(stand, 0.008)
	d.check(session.receiver_of(burette) == flask, "the flask stands under the burette")

	# KHP, water and indicator into the flask.
	await d.pick_up(boat, 0.01)
	await d.look(flask, 0.05)
	await d.pour_until(func() -> bool: return boat.solid_g() < 0.002, 200.0)
	await d.set_down(Vector3(-0.35, 0.9, 0.45))
	d.lab.hand.take("reagent", "water")
	await d.look(flask, 0.05)
	await d.pour_until(func() -> bool: return flask.liquid_mL() > 50.0, 80.0)
	lab.hand.put_back()
	d.lab.hand.take("reagent", "phenolphthalein")
	await d.look(flask, 0.05)
	await d.tap(&"use")
	await d.tap(&"use")
	lab.hand.put_back()
	# Titrating before the solid is gone would show pink far too early.
	d.lab.hand.release_buttons()
	await d.look(flask, 0.05)
	d.send(&"stir", true)
	await d.wait(2.0)
	session.simulation.set_time_scale(10)
	d.check(await d.until(func() -> bool: return flask.solid_g() < 0.0005, 120.0), "the KHP dissolves: %.4f g left" % flask.solid_g())
	d.send(&"stir", false)
	session.simulation.set_time_scale(1)
	print("  dissolved at %.0f s" % session.simulation.clock())
	d.check(flask.liquid_mL() > 50.0 and flask.liquid_mL() < 58.0, "about 50 mL in the flask: %.2f" % flask.liquid_mL())

	# Fill the burette.
	d.lab.hand.take("reagent", "naoh_0_1m")
	await d.look(burette, 0.4)
	d.send(&"use", true)
	await d.wait(1.0)
	await d.picture("filling")
	d.send(&"use", false)
	await d.pour_until(func() -> bool: return burette.liquid_mL() > 49.0, 40.0)
	lab.hand.put_back()

	# Close-up: the scale, then the stopcock.
	await d.look(burette, 0.4)
	await d.tap(&"close_up")
	await d.wait(0.8)
	d.check(lab.close_up.is_on(), "close-up mode")
	await d.picture("meniscus_from_above")
	d.mouse(Vector2(0.0, lab.close_up.rise() / 0.0002))
	await d.wait(0.3)
	d.check(absf(lab.close_up.rise()) < 0.002, "eyes level with the meniscus")
	await d.picture("meniscus_level")
	session.simulation.record_reading("burette start", snappedf(53.83 - burette.liquid_mL(), 0.05), "mL")
	var start := burette.liquid_mL()
	await d.tap(&"next_focus")
	await d.wait(0.6)
	d.send(&"stir", true)
	var before := flask.liquid_mL()
	await d.tap(&"use")
	await d.wait(0.3)
	d.check(absf(flask.liquid_mL() - before - 0.05) < 0.01, "a click is one drop: %.3f mL" % (flask.liquid_mL() - before))
	# Hold and pull down: the stopcock opens. 0.1 M needs about 5 mL for each 0.1 g.
	d.send(&"use", true)
	await d.wait(0.25)
	d.mouse(Vector2(0.0, 240.0))
	await d.wait(0.3)
	d.send(&"use", false)
	await d.wait(0.5)
	d.check(burette.state.flow_mL_per_s > 0.3, "the stopcock stays open: %.2f mL/s" % burette.state.flow_mL_per_s)
	await d.picture("running")
	var expected := grams / 204.22 / 0.1 * 1000.0
	var said := [false]
	await d.until(func() -> bool:
		if not said[0] and flask.state.liquids[0].color.a > 0.02:
			said[0] = true
			print("  first pink at %.2f mL" % (start - burette.liquid_mL()))
		return start - burette.liquid_mL() > expected * 0.93, 90.0)
	await d.tap(&"switch")
	await d.wait(1.5)
	d.check(burette.state.flow_mL_per_s == 0.0, "the stopcock is closed")
	var pink := func() -> bool: return not flask.state.liquids.is_empty() and flask.state.liquids[0].color.a > 0.02
	d.check(not pink.call(), "still colorless before the end point")
	var drops := 0
	while not pink.call() and drops < 90:
		await d.tap(&"use")
		await d.wait(0.6)
		drops += 1
	await d.wait(3.0)
	d.send(&"stir", false)
	d.check(pink.call(), "the flask has turned pink and stays pink, after %d more drops" % drops)
	var used := start - burette.liquid_mL()
	print("  used %.2f mL, expected about %.2f mL at 0.1 mol/L (hidden strength within 5 %%)" % [used, expected])
	d.check(absf(used - expected) < expected * 0.06, "the volume fits the stoichiometry")
	await d.picture("pink")
	await d.tap(&"next_focus")
	session.simulation.record_reading("burette end", snappedf(53.83 - burette.liquid_mL(), 0.05), "mL")
	await d.tap(&"close_up")
	await d.wait(0.6)
	d.check(not lab.close_up.is_on(), "back to walking")
	await d.picture("end")
	var steps: Array = session.simulation.guided_state().steps
	print("  steps done: ", steps.filter(func(s: Dictionary) -> bool: return s.done).map(func(s: Dictionary) -> String: return s.id), " score ", session.safety.score)
	d.check(steps.slice(0, 6).all(func(s: Dictionary) -> bool: return s.done), "every hands-on step of the Guided Experiment is done")
	await d.finish()
