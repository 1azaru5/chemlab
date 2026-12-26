extends SceneTree
## Plays what a probe in a Container must not get in the way of, and small amounts from a bottle.
## Run: tools/godot.sh --path game --fixed-fps 60 -s res://tests/play_probes.gd [-- --shots=/abs/folder]

func _initialize() -> void:
	_play.call_deferred()


func _play() -> void:
	var d := LabDriver.new(self)
	await d.open()
	var lab := d.lab
	var session := lab.session
	var hand := lab.hand
	for item: String in ["goggles", "gloves", "lab_coat"]:
		session.wear(item, true)
	await d.walk_to(0.35, 1.25)

	# The gas tube is filled to its rim, and the thermometer goes into the water beside it.
	var trough := await d.bring("apparatus", "water_trough", Vector3(0.2, 0.9, 0.45))
	session.simulation.add_reagent(trough.id, "water", 3000.0)
	await d.wait(0.5)
	var tube := hand.take("apparatus", "gas_tube_50").item as LabItem
	await d.look(trough)
	d.tap(&"switch")
	await d.wait(0.5)
	d.check(tube.liquid_mL() > 53.7, "the tube is full to the rim: %.2f mL" % tube.liquid_mL())
	d.tap(&"use")
	await d.wait(1.0)
	d.check(tube.is_inverted(), "it stands upside down")
	var thermometer := hand.take("apparatus", "thermometer").item as LabItem
	await d.look(tube, 0.3)
	d.check(hand.target == tube and hand.options.get(&"use", {}).get("text", "") != "Put the probe in", "no probe is offered into the upside-down tube")
	await d.aim_at(trough.global_position + Vector3(-0.09, 0.05, 0.05))
	await d.wait(0.5)
	d.check(hand.options.get(&"use", {}).get("text", "") == "Put the probe in", "a probe is offered into the trough: %s" % hand.prompt())
	d.tap(&"use")
	await d.wait(3.0)
	d.check(thermometer.host == trough, "the thermometer stands in the trough")
	d.check(absf(session.simulation.read(thermometer.id).value - 25.0) < 0.5, "it shows the water: %s" % session.simulation.read(thermometer.id).text)
	await d.picture("probe_in_trough")

	# Pointing at the thermometer in a cup pours into the cup.
	var cup := await d.bring("apparatus", "calorimeter", Vector3(0.62, 0.9, 0.45))
	var probe := hand.take("apparatus", "thermometer").item as LabItem
	await d.put_into(cup)
	d.check(probe.host == cup, "a thermometer stands in the calorimeter")
	hand.take("reagent", "nacl")
	await d.look(probe, probe.height * 0.8)
	d.check(hand.target == probe, "the crosshair is on the thermometer")
	d.check((hand.options.get(&"use", {}).get("text", "") as String).begins_with("Hold to add"), "pouring is offered: %s" % hand.prompt())
	d.send(&"use", true)
	await d.wait(2.0)
	d.send(&"use", false)
	await d.wait(0.3)
	var grams: float = cup.solid_g()
	# It begins with a trickle, because the balance shows late what has fallen.
	d.check(grams > 0.003 and grams < 0.05, "two seconds with the spatula give %.3f g" % grams)
	hand.put_back()

	# A little white solid in a white boat, glass and broken pieces.
	var boat := await d.bring("apparatus", "weighing_boat", Vector3(0.45, 0.9, 0.62))
	session.simulation.add_reagent(boat.id, "khp", 0.53)
	await d.wait(0.3)
	await d.aim_at(Vector3(0.45, 0.9, 0.5))
	await d.picture("boat")

	# While a Hazard goes on, time cannot be made faster.
	d.check(session.set_time_scale(10).ok, "10 times the speed")
	session.set_time_scale(1)
	var beaker := session.add_apparatus("beaker_100")
	session.put_down(beaker, Transform3D(Basis.IDENTITY, Vector3(-0.2, 0.9, 0.5)))
	session.simulation.add_reagent(beaker.id, "ethanol", 5.0)
	var burner := session.add_apparatus("bunsen_burner")
	session.put_down(burner, Transform3D(Basis.IDENTITY, Vector3(-0.2, 0.9, 0.7)))
	session.simulation.set_heat(burner.id, true, 0.5)
	session.simulation.apply_flame(beaker.id)
	await d.until(func() -> bool: return not (session.safety.active as Array).is_empty(), 5.0)
	d.check(not (session.safety.active as Array).is_empty(), "burning ethanol is a Hazard")
	d.check(not session.set_time_scale(10).ok, "no faster time while it goes on")
	await d.finish()
